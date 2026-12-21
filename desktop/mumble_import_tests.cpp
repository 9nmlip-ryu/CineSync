#include "mumble_import.h"
#include "voice.h"
#include "mumble_wire.h"
#include "vault.h"
#include <QApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QPushButton>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QPointer>
#include <QMessageBox>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSslKey>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTest>
#include <QRegularExpression>
#include <QTreeWidget>
#include <openssl/pkcs12.h>

namespace {
QByteArray exported(const QByteArray &bundle,const char *password){
    auto ptr=reinterpret_cast<const unsigned char*>(bundle.constData());
    auto p=d2i_PKCS12(nullptr,&ptr,bundle.size());
    EVP_PKEY *key=nullptr;X509 *certificate=nullptr;
    if(!p||!PKCS12_parse(p,"",&key,&certificate,nullptr))return {};
    PKCS12_free(p);
    p=PKCS12_create(password,"Mumble Identity",key,certificate,nullptr,-1,-1,0,0,0);
    EVP_PKEY_free(key);X509_free(certificate);
    if(!p)return {};
    unsigned char *bytes=nullptr;
    auto n=i2d_PKCS12(p,&bytes);PKCS12_free(p);
    QByteArray result(reinterpret_cast<char*>(bytes),n);OPENSSL_clear_free(bytes,n);return result;
}
class MockServer final:public QTcpServer {
public:
    QSslSocket seed;
    QPointer<QSslSocket> peer;
    QByteArray buffer;
    mumble::Packet login,move;
    bool received=false;
    void incomingConnection(qintptr descriptor)override{
        peer=new QSslSocket(this);
        peer->setSocketDescriptor(descriptor);
        peer->setPrivateKey(seed.privateKey());peer->setLocalCertificate(seed.localCertificate());
        peer->setPeerVerifyMode(QSslSocket::QueryPeer);
        buffer.clear();received=false;move={};
        connect(peer,&QSslSocket::readyRead,this,[this,s=peer]{
            if(s!=peer)return;
            buffer+=peer->readAll();
            while(buffer.size()>=6){
                int size=qFromBigEndian<quint32>(buffer.constData()+2);
                if(size<0||buffer.size()<6+size)return;
                auto type=qFromBigEndian<quint16>(buffer.constData());
                if(type==2)received=login.parse(buffer.mid(6,size));
                if(type==9){
                    mumble::Packet p;
                    if(p.parse(buffer.mid(6,size))&&p.n.contains(5))move=p;
                }
                buffer.remove(0,6+size);
            }
        });
        peer->startServerEncryption();
    }
};
bool store(const QString &path,const QByteArray &bytes){
    QFile f(path);
    return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size();
}
QByteArray readFile(const QString &path){
    QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();
}
bool fixtures(QString path,int port,QByteArray key){
    auto db=QSqlDatabase::addDatabase("QSQLITE","fixture");db.setDatabaseName(path);
    if(!db.open())return false;
    QSqlQuery q(db);
    for(auto sql:{
        "CREATE TABLE servers (id INTEGER PRIMARY KEY, name TEXT, hostname TEXT, port INTEGER, username TEXT,password TEXT)",
        "CREATE TABLE friends (hash TEXT,name TEXT)","CREATE TABLE ignored (hash TEXT)","CREATE TABLE muted (hash TEXT)",
        "CREATE TABLE nicknames (hash TEXT,nickname TEXT)","CREATE TABLE volume (hash TEXT,volume FLOAT)",
        "CREATE TABLE cert (hostname TEXT,port INTEGER,digest TEXT)","CREATE TABLE tokens (digest BLOB, token TEXT)",
        "INSERT INTO servers VALUES(2,'影厅','cinema.invalid',64738,'','')",
        "INSERT INTO servers VALUES(3,'影厅二','CINEMA.invalid',64738,'Bob','')",
        "INSERT INTO servers VALUES(4,'无效','mumble://invalid',0,'Bob','')",
        "INSERT INTO cert VALUES('cinema.invalid',64738,'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa')",
        "INSERT INTO friends VALUES('aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa','friend')",
        "INSERT INTO muted VALUES('aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa')",
        "INSERT INTO ignored VALUES('aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa')",
        "INSERT INTO volume VALUES('aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa',0.55)",
        "INSERT INTO nicknames VALUES('aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa','小明')",
        "INSERT INTO tokens VALUES(zeroblob(20),'unrelated')"
    })if(!q.exec(sql))return false;
    if(!q.exec(QString("INSERT INTO servers VALUES(1,'本机演示','127.0.0.1',%1,'Alice','fixture-password')").arg(port)))return false;
    q.prepare("INSERT INTO tokens VALUES(?,'fixture-access')");
    q.addBindValue(QCryptographicHash::hash(key,QCryptographicHash::Sha1));return q.exec();
}
}
#define CHECK(e) do {if(!(e)){qCritical()<<"mumble import check failed"<<__LINE__<<#e;return 1;}}while(false)
struct VoiceChecks {
    static int run(){
        QTemporaryDir root;CHECK(root.isValid());
        auto folder=root.filePath("测试 Mumble #1");
        CHECK(QDir().mkpath(folder));
        QString db=folder+"/mumble.sqlite",json=folder+"/mumble_settings.json",dest=root.filePath("voice.ini");
        Voice seed(root.filePath("seed.ini"),true);
        MockServer server;CHECK(server.listen(QHostAddress::LocalHost,0));
        int port=server.serverPort();
        seed.endpoint="server";CHECK(seed.identity(&server.seed));
        QSslSocket sourceClient;seed.endpoint="client";CHECK(seed.identity(&sourceClient));
        auto bundle=vault(seed.config.value("identity/client").toByteArray(),true);
        auto fingerprint=mumbleIdentityFingerprint(bundle,{});
        CHECK(!fingerprint.isEmpty()&&!mumbleIdentityFingerprint(bundle,"bogus").size());
        CHECK(fixtures(db,port,server.seed.localCertificate().publicKey().toDer()));
        QSqlDatabase::removeDatabase("fixture");
        auto key=QByteArray::fromHex("00000400000000000e496e7075744b6579626f61726400000042");
        const auto original=exported(bundle,"");
        CHECK(!original.isEmpty()&&mumbleIdentityFingerprint(original,{})==fingerprint);
        QJsonObject config{{"certificate",QString::fromLatin1(original.toBase64())},
            {"audio",QJsonObject{{"volume",0.76},{"transmit_mode",2},{"echo_cancel_mode",1},{"noise_cancel_mode",0}}},
            {"shortcuts",QJsonObject{{"defined",QJsonArray{QJsonObject{{"index",1},{"buttons",QJsonArray{QString::fromLatin1(key.toBase64())}}}}}}},
            {"last_connection",QJsonObject{{"username","备用昵称"}}}};
        const auto settings=QJsonDocument(config).toJson();
        CHECK(store(json,settings));
        const auto dbBefore=readFile(db);auto sources=MumbleSource::discover({folder});
        CHECK(sources.size()==1);
        auto src=sources.first();CHECK(src.settings==json&&src.database==db);
        {
            // A page refresh may dispose of the button while the preview is open.
            // The QML handler must already have returned before the modal loop.
            Voice ui(folder+"/preview.ini",true);
            QQmlEngine engine;
            engine.rootContext()->setContextProperty("voice",&ui);
            QQmlComponent component(&engine);
            component.setData(R"(
                import QtQuick
                import QtQuick.Controls.Basic
                Loader {
                    id: page
                    property bool returned: false
                    sourceComponent: Button {
                        onClicked: { voice.importMumble(); page.returned = true }
                    }
                }
            )",QUrl());
            if(!component.isReady())qWarning()<<component.errors();
            CHECK(component.isReady());
            QScopedPointer<QObject> page(component.create());
            CHECK(page);
            QPointer<QObject> trigger=page->property("item").value<QObject*>();
            CHECK(trigger);
            int openings=0,ticks=0;
            bool returned=false,released=false,previewed=false;
            QTimer driver;
            QObject::connect(&driver,&QTimer::timeout,&ui,[&]{
                auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if(!dialog||dialog->objectName()!="mumbleImport")return;
                if(!ticks++){
                    ++openings;
                    returned=page->property("returned").toBool();
                    auto list=dialog->findChild<QTreeWidget*>();
                    previewed=list&&list->topLevelItemCount()>0;
                    if(returned)page->setProperty("active",false);
                    if(openings==1&&returned)ui.importMumble();
                    return;
                }
                if(trigger&&ticks<6)return;
                released=!trigger;
                dialog->reject();
                ticks=0;
            });
            driver.start(25);
            CHECK(QMetaObject::invokeMethod(trigger,"clicked",Qt::DirectConnection));
            CHECK(page->property("returned").toBool());
            ui.importMumble();
            CHECK(QTest::qWaitFor([&]{return openings>0&&ticks==0;},3000));
            CHECK(returned&&released&&previewed&&openings==1&&!ui.dialog.busy());
            ui.importMumble();
            CHECK(QTest::qWaitFor([&]{return openings==2&&!ui.dialog.busy();},3000));
            CHECK(ui.profiles().isEmpty()&&!ui.socket&&!QFileInfo::exists(ui.config.fileName()));
        }
        {
            // Exercise the actual modal buttons and verify that rejecting the
            // second step never writes, then accept the same preview and undo.
            Voice ui(root.filePath("dialog.ini"),true);
            MumbleImport dialog(ui);
            int step=0;
            bool clean=false;
            QTimer driver;
            QObject::connect(&driver,&QTimer::timeout,qApp,[&]{
                auto widget=QApplication::activeModalWidget();
                if(!widget)return;
                if(auto question=qobject_cast<QMessageBox*>(widget)){
                    if(step==1){step=2;question->button(QMessageBox::No)->click();}
                    else if(step==3||step==5){++step;question->button(QMessageBox::Yes)->click();}
                    else question->accept();
                }else if(widget->objectName()=="mumbleImport"){
                    if(step==0||step==2){
                        if(step==2)clean=ui.profiles().isEmpty()&&!dialog.canUndo()&&!QFileInfo::exists(ui.config.fileName());
                        ++step;
                        auto confirm=widget->findChild<QPushButton*>("brand");
                        QTimer::singleShot(0,confirm,&QPushButton::click);
                    }else if(step==4&&dialog.canUndo()){
                        for(auto button:widget->findChildren<QPushButton*>())if(button->text()=="撤销上次导入"){
                            ++step;QTimer::singleShot(0,button,&QPushButton::click);break;
                        }
                    }
                }
            });
            driver.start(25);
            dialog.show(sources);
            CHECK(step==4&&clean&&ui.profiles().size()==1&&!ui.socket&&dialog.canUndo());
            dialog.show(sources);driver.stop();
            CHECK(step==6&&ui.profiles().isEmpty()&&!dialog.canUndo());
        }
        QString id,second;
        using Options=MumbleImport::Options;
        Options first;first.selected={{0,"Alice"},{1,"备用昵称"}};first.audio=first.members=true;
        {
            Voice v(dest,true);
            MumbleImport m(v);
            bool ok=m.preview(src);if(!ok)qWarning()<<m.error;
            CHECK(ok&&m.servers.size()==3&&m.invalid==1&&m.servers[1].duplicate&&m.servers[2].duplicate);
            CHECK(m.memberCount==1&&m.tokenCount==2&&!m.trustCount&&m.servers[1].nick=="备用昵称");
            CHECK(m.fingerprint==fingerprint&&!QFileInfo::exists(dest));
            bool previewed=false;
            QTimer::singleShot(120,qApp,[&]{
                auto dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
                if(!dlg)return;
                auto list=dlg->findChild<QTreeWidget*>("mumbleServers");
                auto confirm=dlg->findChild<QPushButton*>("brand");
                previewed=list&&list->topLevelItemCount()==3&&confirm&&confirm->isEnabled();
                if(qApp->arguments().contains("--snapshot"))dlg->grab().save("mumble-preview.png");
                if(previewed){
                    list->topLevelItem(1)->setCheckState(0,Qt::Checked);
                    list->topLevelItem(2)->setCheckState(0,Qt::Checked);
                    previewed=!confirm->isEnabled();
                }
                dlg->reject();
            });
            m.show(sources);CHECK(previewed&&!QFileInfo::exists(dest));
            auto dup=first;dup.selected<<MumbleImport::Selection{2,"Bob"};
            CHECK(!m.apply(dup)&&!QFileInfo::exists(dest));
            CHECK(store(json,settings+"\n")&&!m.apply(first)&&!QFileInfo::exists(dest));
            CHECK(store(json,settings)&&m.preview(src));
            v.option("volume",111);
            CHECK(!m.apply(first)&&v.profiles().isEmpty());
            CHECK(m.preview(src)&&m.apply(first)&&m.canUndo());
            id=m.servers[0].id;second=m.servers[1].id;
            CHECK(v.profiles().size()==2&&v.settings["volume"].toInt()==76&&v.settings["pttKey"].toInt()==119);
            CHECK(!v.settings["noise"].toBool()&&v.settings["echo"].toBool()&&v.settings["ptt"].toBool());
            CHECK(v.host=="127.0.0.1"&&v.nick=="Alice"&&!v.socket&&!v.mic);
            CHECK(!v.config.contains("pin/"+second)&&!v.config.contains("profiles/"+id+"/mumblePassword"));
            CHECK(!v.config.contains("profiles/"+id+"/mumbleTokens"));
            CHECK(mumbleIdentityFingerprint(vault(v.config.value("identity/"+id).toByteArray(),true),{})==fingerprint);
            auto written=readFile(dest);
            CHECK(!written.contains(bundle.toBase64().left(48))&&!written.contains("fixture-password"));
            CHECK(m.preview(src)&&m.apply(first)&&written==readFile(dest));
            v.endpoint=id;v.users[2].registration=8;v.users[2].hash=QString(40,'a');v.userConfig(2);
            CHECK(v.users[2].muted&&v.users[2].ignored&&v.users[2].friendMark&&v.users[2].note=="小明");
            v.config.setValue("mute/"+v.userKey(2),false);v.userConfig(2);
            CHECK(v.users[2].percent==55&&v.users[2].muted==false);
        }
        Voice v(dest,true);MumbleImport m(v);
        CHECK(m.canUndo()&&m.undo()&&!m.canUndo()&&v.profiles().isEmpty()&&v.settings["volume"].toInt()==111);
        CHECK(!v.config.contains("identity/"+id));
        v.endpoint=id;QSslSocket old;
        CHECK(v.identity(&old));auto previous=v.config.value("identity/"+id);
        auto prefix="profiles/"+id+"/";
        v.config.setValue(prefix+"name","Existing");
        v.config.setValue(prefix+"title","已有入口");
        v.config.setValue(prefix+"server","127.0.0.1");v.config.setValue(prefix+"port",port);v.config.sync();
        CHECK(m.preview(src)&&m.servers[0].existing&&m.servers[0].hasIdentity);
        Options keep;keep.selected={{0,"Alice"}};
        CHECK(m.apply(keep)&&v.nick=="Existing"&&v.config.value("identity/"+id)==previous);
        Options replace;replace.selected={{0,"Alice",true,true}};replace.passwords=replace.tokens=true;
        CHECK(m.preview(src)&&m.apply(replace));
        CHECK(v.config.value("identityBackup/"+id)==previous&&v.nick=="Alice");
        CHECK(!readFile(dest).contains("fixture-password")&&!readFile(dest).contains("fixture-access"));
        v.server("join",id);
        CHECK(QTest::qWaitFor([&]{return !v.pending.isEmpty();},5000));
        CHECK(QTest::qWaitFor([&]{return server.peer&&server.peer->isEncrypted();},3000));
        CHECK(!server.received&&server.peer->peerCertificate().toDer()==sourceClient.localCertificate().toDer());
        CHECK(!m.undo()&&!m.preview(src));
        v.trust(v.pending);
        CHECK(QTest::qWaitFor([&]{return server.received;},3000));
        CHECK(server.login.text(1)=="Alice"&&server.login.text(2)=="fixture-password");
        CHECK(server.login.fields[3].size()==1&&server.login.text(3)=="fixture-access");
        v.leave();server.received=false;
        v.enter("127.0.0.1",port,"Alice",{});
        CHECK(QTest::qWaitFor([&]{return server.received;},3000));
        CHECK(!server.login.t.contains(2)&&!server.login.t.contains(3));v.leave();
        server.received=false;
        v.enter(QString("mumble://127.0.0.1:%1/room").arg(port),0,"Alice",{});
        CHECK(QTest::qWaitFor([&]{return server.received;},3000));
        CHECK(!server.login.t.contains(2)&&!server.login.t.contains(3));v.leave();
        v.config.setValue(prefix+"title","changed");CHECK(!m.undo()&&m.canUndo());
        v.config.setValue(prefix+"title","本机演示");
        CHECK(m.undo()&&v.config.value("identity/"+id)==previous&&v.config.value(prefix+"name")=="Existing");
        CHECK(v.config.contains("pin/"+id)&&!v.config.contains(prefix+"mumblePassword"));
        MumbleSource manual;manual.certificate=folder+"/import.p12";
        CHECK(store(manual.certificate,bundle)&&m.preview(manual)&&m.servers.size()==1&&m.servers[0].localOnly);
        CHECK(store(manual.certificate,exported(bundle,"fixture-unlock")));
        CHECK(m.preview(manual,"incorrect")&&m.needsPassword&&m.fingerprint.isEmpty());
        CHECK(m.preview(manual,"fixture-unlock")&&m.fingerprint==fingerprint);
        CHECK(m.apply(replace)&&v.config.value("identity/"+id)!=previous&&m.undo());
        CHECK(store(manual.certificate,"bad cert")&&m.preview(manual)&&m.needsPassword&&m.fingerprint.isEmpty());
        CHECK(!m.apply(keep));
        QString ini=folder+"/mumble.ini";
        {QSettings legacy(ini,QSettings::IniFormat);legacy.setValue("net/certificate",bundle);legacy.setValue("ui/username","Legacy");legacy.sync();}
        auto bytes=readFile(ini);CHECK(m.preview({db,ini,{}})&&m.fingerprint==fingerprint&&m.servers[1].nick=="Legacy");
        CHECK(bytes==readFile(ini));
        QSettings prefs(root.filePath("native.ini"),QSettings::IniFormat);
        prefs.setValue("keys/0","F8");prefs.sync();
        CHECK(m.preview(src)&&!m.audioSummary.join(" ").contains("F8"));
        CHECK(m.warnings.join(" ").contains("快捷键"));
        CHECK(store(db+"-wal","active")&&!m.preview(src));
        CHECK(readFile(db)==dbBefore&&readFile(json)==settings);
        CHECK(!m.preview({json,{},{}})&&!m.preview({}));
        // New credentials are separate from the imported Mumble fields.
        server.received=false;
        v.enterSync("127.0.0.1",port,"Existing","test-only-pass",id,true);
        CHECK(QTest::qWaitFor([&]{return server.received;},3500));
        const auto protectedKey=v.credentialKey();
        CHECK(!protectedKey.isEmpty()&&!v.config.contains(protectedKey));
        CHECK(server.login.text(2)=="test-only-pass");
        using namespace mumble;
        auto roster=[](QString parent){
            return frame(7,num(1,0)+str(3,"Lobby"))+frame(7,num(1,3)+num(2,0)+str(3,parent))+
                   frame(7,num(1,8)+num(2,3)+str(3,"Room"))+frame(9,num(1,1)+str(3,"Existing")+num(5,0))+frame(5,num(1,1));
        };
        server.peer->write(roster("Cinema"));
        CHECK(QTest::qWaitFor([&]{return v.online()&&v.config.contains(protectedKey);},2500));
        CHECK(v.dataOnly&&!v.mic);
        const auto tokenKey=v.credentialKey(8);
        v.changeChannelWithToken(8,"test-only-token");
        v.pendingToken=vault("test-only-token");
        CHECK(QTest::qWaitFor([&]{return server.move.n.value(5)==8;},2000));
        CHECK(!v.config.contains(tokenKey)&&v.current()==0);
        server.peer->write(frame(9,num(1,1)+num(5,8)));
        CHECK(QTest::qWaitFor([&]{return v.current()==8&&v.config.contains(tokenKey);},2000));
        CHECK(!tokenKey.isEmpty()&&v.credentialKey(9)!=tokenKey);
        v.saveSyncPreference();
        CHECK(v.syncPreference({})["channel"].toMap()["path"]=="/Cinema/Room");
        v.channels[8]="New";CHECK(v.credentialKey(8)!=tokenKey);
        v.channels[8]="Room";
        CHECK(!readFile(dest).contains("test-only-pass")&&!readFile(dest).contains("test-only-token"));
        v.leave();server.received=false;
        v.server("join",id);
        CHECK(QTest::qWaitFor([&]{return server.received;},3500));
        CHECK(server.login.text(2)=="test-only-pass");
        v.leave();server.received=false;
        qInfo()<<"PASS local TLS: explicit saved card reuses password in same session";
        {
            // Read a separate on-disk copy to exclude QSettings' in-process cache.
            const auto snapshot=root.filePath("restart.ini");
            v.config.sync();CHECK(QFile::copy(dest,snapshot));
            Voice reload(snapshot,true);
            auto preference=reload.syncPreference({});
            CHECK(preference["id"]==id&&preference["hasPassword"].toBool()&&!preference.contains("password"));
            const auto channel=preference["channel"].toMap();
            CHECK(channel["id"]==8&&channel["name"]=="Room"&&channel["path"]=="/Cinema/Room");
            auto login=[&](QString profile,bool remember,QString nick="Existing",QString pw={}){
                reload.leave();server.received=false;
                reload.enterSync("127.0.0.1",port,nick,pw,profile,remember,channel);
                return QTest::qWaitFor([&]{return server.received;},3500);
            };
            CHECK(login(id,true)&&server.login.text(2)=="test-only-pass");
            server.peer->write(roster("Cinema"));
            CHECK(QTest::qWaitFor([&]{return server.move.n.value(5)==8;},2000));
            CHECK(server.move.text(20)=="test-only-token"&&reload.pendingChannel==8);
            server.peer->write(frame(12,num(2,8)+num(5,1)));
            CHECK(QTest::qWaitFor([&]{return reload.guard&&reload.pendingChannel<0;},2000));
            reload.saveSyncPreference();
            CHECK(reload.syncPreference({})["channel"].toMap()==channel);
            CHECK(login(id,true));server.peer->write(roster("NewParent"));
            CHECK(QTest::qWaitFor([&]{return reload.online();},2000));
            CHECK(reload.guard&&reload.pendingChannel<0&&reload.current()==0);
            CHECK(login(id,false)&&!server.login.t.contains(2));
            reload.leave();server.received=false;
            reload.enterSync("127.0.0.1",port,"Existing",{},"other",true,channel);
            CHECK(!reload.socket&&!server.received);
            reload.enterSync("127.0.0.1",port,"Other",{},id,true,channel);
            CHECK(!reload.socket&&!server.received);
            CHECK(login(id,true,"Existing","incorrect")&&server.login.text(2)=="incorrect");
            server.peer->write(frame(4,num(1,4)));
            CHECK(QTest::qWaitFor([&]{return reload.passwordNeeded;},2000));
            CHECK(login(id,true)&&server.login.text(2)=="test-only-pass");
            reload.leave();server.received=false;
            reload.config.setValue("identity/"+id,seed.config.value("identity/client"));
            CHECK(!reload.syncPreference(id)["hasPassword"].toBool());
            CHECK(login(id,true)&&!server.login.t.contains(2));
            reload.leave();server.received=false;
            reload.config.setValue("identity/"+id,v.config.value("identity/"+id));
            reload.config.setValue("pin/"+id,"changed-pin");
            CHECK(!reload.syncPreference(id)["hasPassword"].toBool());
            reload.enterSync("127.0.0.1",port,"Existing",{},id,true,channel);
            CHECK(QTest::qWaitFor([&]{return !reload.socket;},2500));
            CHECK(!server.received&&reload.notice.contains("证书"));
            reload.config.setValue("pin/"+id,v.config.value("pin/"+id));
            reload.server("join",id);
            CHECK(QTest::qWaitFor([&]{return server.received;},3500));
            CHECK(server.login.text(2)=="test-only-pass");
            reload.leave();server.received=false;
            reload.enterSync("127.0.0.1",port,"Existing",{});
            CHECK(QTest::qWaitFor([&]{return server.received;},3500));
            CHECK(!server.login.t.contains(2));reload.leave();
            reload.manageIdentity(id,"忘记服务器密码");
            CHECK(!reload.config.contains(protectedKey)&&reload.config.contains(tokenKey));
            CHECK(!reload.syncPreference({})["hasPassword"].toBool());
            CHECK(login(id,true)&&!server.login.t.contains(2));reload.leave();
            reload.manageIdentity(id,"忘记此服务器的频道令牌");CHECK(!reload.config.contains(tokenKey));
        }
        qInfo()<<"PASS local TLS: delayed credential save, scoped token, restart, manual isolation, selective forget";
        qInfo()<<"Mumble migration: preview, conflict, persistence, undo and loopback TLS passed";
        return 0;
    }
};
int main(int argc,char **argv){
    QApplication app(argc,argv);app.setProperty("offlineArtwork",true);
    QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
    // Qt 6.8.3/MinGW can corrupt the heap on shutdown when reselecting
    // the default backend. Let Qt resolve it first, then switch only if needed.
    if(QSslSocket::activeBackend()!="openssl")QSslSocket::setActiveBackend("openssl");
    QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/msyh.ttc");
    app.setFont(QFont("Microsoft YaHei UI",10));
    app.setStyle("Fusion");
    auto css=QString::fromUtf8(readFile(":/ui/dark.qss"));
    css.replace("@ink@","#101216").replace(QRegularExpression("@[a-zA-Z]+@"),"#5aa7ff");
    app.setStyleSheet(css);
    extern void setupDialogs(QApplication &);setupDialogs(app);
    return VoiceChecks::run();
}
