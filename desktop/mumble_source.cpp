#include "mumble_import.h"
#include "voice.h"
#include "vault.h"
#include <QDir>
#include <QCryptographicHash>
#include <QDataStream>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QUrl>
#include <QUuid>
#include <QtEndian>
#include <QKeySequence>
#include <mmdeviceapi.h>

namespace {
const QString registry="HKCU\\Software\\Mumble\\Mumble";
const QStringList oldKeys={"ui/username","net/certificate","audio/volume","audio/transmit",
    "audio/echo","audio/echooptionid","audio/noisecancelmode","wasapi/input","wasapi/output"};
// QSettings(NativeFormat) may create missing registry keys. Only open existing values.
QVariantMap oldSettings(){
    QVariantMap out;
    for(const auto &name:oldKeys){
        const auto key="Software\\Mumble\\Mumble\\"+name.section('/',0,0);
        const auto field=name.section('/',1);
        DWORD size=0,type=0;
        auto get=[&](void *bytes){return RegGetValueW(HKEY_CURRENT_USER,key.toStdWString().c_str(),
            field.toStdWString().c_str(),RRF_RT_REG_SZ|RRF_RT_REG_DWORD|RRF_RT_REG_BINARY,&type,bytes,&size);};
        if(get(nullptr)!=ERROR_SUCCESS||!size||size>2*1024*1024)continue;
        QByteArray data(size,0);
        if(get(data.data())!=ERROR_SUCCESS)continue;
        data.resize(size);
        if(type==REG_DWORD&&size==4)out[name]=qFromLittleEndian<quint32>(data.constData());
        else {
            // Qt writes @ByteArray(...) as UTF-16 REG_BINARY when it contains NULs.
            bool wide=type==REG_SZ||(!(size%2)&&data.startsWith(QByteArray("@\0B\0",4)));
            QString value=wide?QString::fromUtf16(reinterpret_cast<const char16_t*>(data.constData()),size/2):
                               QString::fromLatin1(data);
            if(value.endsWith(QChar(0)))value.chop(1);
            if(name=="net/certificate"){
                if(value.startsWith("@ByteArray(")&&value.endsWith(')'))out[name]=value.mid(11,value.size()-12).toLatin1();
                else if(type==REG_BINARY)out[name]=data;
            }else out[name]=value;
        }
    }
    return out;
}
bool localFile(const QString &path,qint64 maxBytes){
    const QFileInfo file(path);
    const auto local=[](QString name){
        name=QDir::toNativeSeparators(name);
        if(name.size()<3||name.mid(1,2)!=":\\"||name.mid(2).contains(':'))return false;
        auto drive=GetDriveTypeW(name.left(3).toStdWString().c_str());
        return drive==DRIVE_FIXED||drive==DRIVE_REMOVABLE||drive==DRIVE_RAMDISK;
    };
    return local(path)&&file.isFile()&&!file.isSymLink()&&local(file.canonicalFilePath())&&file.size()>0&&file.size()<=maxBytes;
}
QString firstFile(const QString &folder,const QStringList &names){
    for(const auto &name:names){
        QString path=QDir(folder).absoluteFilePath(name);
        if(QFileInfo(path).isFile())return path;
    }
    return {};
}
QString deviceName(QString id,bool capture){
    if(id.isEmpty()||id.size()>512)return {};
    auto names=VoiceAudio::devices(capture);
    if(names.count(id)==1)return id;
    // Resolve only installed endpoint IDs. Keep CineSync's device on any ambiguity.
    IMMDeviceEnumerator *enumerator=nullptr;
    IMMDevice *device=nullptr;
    IPropertyStore *props=nullptr;
    QString name;
    if(SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,
            __uuidof(IMMDeviceEnumerator),reinterpret_cast<void**>(&enumerator)))){
        if(SUCCEEDED(enumerator->GetDevice(id.toStdWString().c_str(),&device))){
            if(SUCCEEDED(device->OpenPropertyStore(STGM_READ,&props))){
                PROPVARIANT value{};
                static constexpr PROPERTYKEY friendly={{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
                if(SUCCEEDED(props->GetValue(friendly,&value))&&value.vt==VT_LPWSTR)
                    name=QString::fromWCharArray(value.pwszVal);
                PropVariantClear(&value);props->Release();
            }
            device->Release();
        }
        enumerator->Release();
    }
    if(names.count(name)==1)return name;
    name=name.left(31);
    return names.count(name)==1?name:QString();
}
// Mumble uses Qt_5_0 QVariant streams. Never deserialize arbitrary metatypes.
int pttKey(const QJsonObject &shortcut){
    auto keys=shortcut["buttons"].toArray();
    if(shortcut["index"].toInt()!=1||keys.size()!=1||shortcut["suppress"].toBool())return 0;
    auto encoded=keys.at(0).toString().toLatin1();
    if(encoded.size()>128)return 0;
    auto bytes=QByteArray::fromBase64(encoded,QByteArray::AbortOnBase64DecodingErrors);
    if(!bytes.startsWith(QByteArray::fromHex("0000040000")))return 0;
    if(bytes.mid(5,18)==QByteArray::fromHex("0000000e496e7075744b6579626f61726400")&&bytes.size()==26){
        const auto code=qFromBigEndian<quint16>(bytes.constData()+24);
        if(bytes[23])return code==0x1d?163:0;
        if(code>=0x3b&&code<=0x44)return 112+code-0x3b;
        if(code==0x57||code==0x58)return code==0x57?122:123;
    }
    if(bytes.mid(5,15)==QByteArray::fromHex("0000000b496e7075744d6f75736500")&&bytes.size()==24){
        int button=qFromBigEndian<quint32>(bytes.constData()+20);
        if(button==4||button==5)return button+1;
    }
    return 0;
}
}

QStringList MumbleSource::windowsRoots(){
    QStringList dirs;
    for(const auto &name:{"LOCALAPPDATA","APPDATA","ProgramFiles","ProgramFiles(x86)"}){
        const auto root=qEnvironmentVariable(name);
        if(!root.isEmpty())dirs<<root+"/Mumble/Mumble"<<root+"/Mumble";
    }
    dirs<<QDir::homePath()+"/.config/Mumble"<<QDir::homePath();
    return dirs;
}
MumbleSource MumbleSource::folder(const QString &path){
    MumbleSource s;
    s.database=firstFile(path,{".mumble.sqlite","mumble.sqlite"});
    s.settings=firstFile(path,{"mumble_settings.json","mumble.ini","mumble.conf"});
    return s;
}
QList<MumbleSource> MumbleSource::discover(const QStringList &roots,bool legacyRegistry){
    QList<MumbleSource> sources;
    QStringList dbs,configs;
    for(const auto &dir:roots){
        auto s=folder(dir);
        if(!s.database.isEmpty()&&!dbs.contains(s.database,Qt::CaseInsensitive))dbs<<s.database;
        if(!s.settings.isEmpty()&&!configs.contains(s.settings,Qt::CaseInsensitive))configs<<s.settings;
    }
    if(legacyRegistry&&!oldSettings().isEmpty())configs<<registry;
    for(auto &db:dbs){
        auto match=folder(QFileInfo(db).absolutePath());
        // A legacy database and the new settings may be in different AppData directories.
        if(match.settings.isEmpty()&&configs.size()==1&&dbs.size()==1)match.settings=configs.first();
        sources<<match;
    }
    for(const auto &config:configs){
        if(std::none_of(sources.begin(),sources.end(),[&](auto s){return s.settings==config;}))
            sources<<MumbleSource{dbs.size()==1?dbs.first():QString(),config,{}};
    }
    return sources;
}
QString MumbleSource::description() const{
    QStringList names;
    for(const auto &f:{database,settings,certificate})if(!f.isEmpty())names<<QDir::toNativeSeparators(f);
    return names.join("\n");
}
QByteArray MumbleImport::sourceStamp() const{
    QCryptographicHash digest(QCryptographicHash::Sha256);
    for(const auto &name:{source.settings,source.database,source.certificate}){
        if(name.isEmpty())continue;
        if(name==registry){
            QByteArray bytes;
            QDataStream stream(&bytes,QIODevice::WriteOnly);stream<<oldSettings();
            digest.addData(bytes);continue;
        }
        QFile f(name);
        if(!localFile(name,name==source.database?128*1024*1024:8*1024*1024)||
           !f.open(QIODevice::ReadOnly)||!digest.addData(&f))return {};
    }
    if(!source.database.isEmpty())
        for(auto suffix:{"-wal","-journal"})if(QFileInfo(source.database+suffix).size()>0)return {};
    return digest.result();
}
bool MumbleImport::readSettings(const QByteArray &password){
    QByteArray p12;
    QVariantMap prefs;
    QJsonArray shortcuts;
    if(source.settings.endsWith(".json",Qt::CaseInsensitive)){
        QFile f(source.settings);
        if(!f.open(QIODevice::ReadOnly))return fail("无法读取 Mumble 设置。");
        const auto doc=QJsonDocument::fromJson(f.read(8*1024*1024));
        if(!doc.isObject())return fail("设置文件损坏，请重新选择或只选择数据库。");
        const auto root=doc.object();
        fallback=root["last_connection"].toObject()["username"].toString();
        auto encoded=root["certificate"].toString();
        p12=QByteArray::fromBase64(encoded.toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
        if(!encoded.isEmpty()&&p12.isEmpty()&&source.certificate.isEmpty())warnings<<"证书编码无效，可另选身份文件。";
        prefs=root["audio"].toObject().toVariantMap();
        auto backend=root["audio_backend"].toObject();
        for(auto k:{"wasapi_input","wasapi_output"})prefs[k]=backend[k].toString();
        shortcuts=root["shortcuts"].toObject()["defined"].toArray();
        if(!root["misc"].toObject()["database_location"].toString().isEmpty())
            warnings<<"原版设置了自定义数据库，请核对所选 .sqlite。";
    }else if(!source.settings.isEmpty()){
        QVariantMap legacy;
        if(source.settings==registry)legacy=oldSettings();
        else{
            QFile file(source.settings);
            if(!file.open(QIODevice::ReadOnly))return fail("无法读取旧版配置。");
            // Only scalar settings and Qt byte arrays are accepted in the sections we read.
            const auto raw=file.read(8*1024*1024);
            if(raw.contains("@Variant(")||raw.contains("@DateTime("))
                return fail("旧版配置包含不支持的序列化字段。请改选数据库和导出的 .p12。");
            QSettings ini(source.settings,QSettings::IniFormat);
            ini.setFallbacksEnabled(false);
            for(auto &key:oldKeys)if(ini.contains(key))legacy[key]=ini.value(key);
            if(ini.status()!=QSettings::NoError)return fail("旧版配置格式不正确。");
        }
        fallback=legacy["ui/username"].toString();
        p12=legacy["net/certificate"].toByteArray();
        prefs={{"volume",legacy["audio/volume"]},{"transmit_mode",legacy["audio/transmit"]},
               {"noise_cancel_mode",legacy["audio/noisecancelmode"]},{"echo_cancel_mode",legacy["audio/echooptionid"]},
               {"wasapi_input",legacy["wasapi/input"]},{"wasapi_output",legacy["wasapi/output"]}};
        if(!prefs["echo_cancel_mode"].isValid()&&legacy.contains("audio/echo"))prefs["echo_cancel_mode"]=int(legacy["audio/echo"].toBool());
    }
    if(!source.certificate.isEmpty()){
        QFile f(source.certificate);
        if(!f.open(QIODevice::ReadOnly))return fail("无法读取身份文件。");
        p12=f.read(1024*1024+1);
    }
    if(!p12.isEmpty()){
        QByteArray normalized;
        fingerprint=mumbleIdentityFingerprint(p12,password,&normalized);
        p12.fill(0);
        if(fingerprint.isEmpty()){
            needsPassword=true;
            warnings<<"身份未通过验证，请检查密码、有效期及私钥，或选择另一个 .p12。";
        }else{
            identity=vault(normalized);normalized.fill(0);
            if(identity.isEmpty())return fail("Windows 无法保护导入的身份。");
        }
    }
    bool ok=false;
    double volume=prefs["volume"].toDouble(&ok);
    if(ok&&volume>=0&&volume<=2){
        audio["volume"]=qRound(volume*100);
        audioSummary<<QString("输出 %1%").arg(audio["volume"].toInt());
    }
    for(auto k:{QString("noise"),QString("echo")}){
        int mode=prefs[k+"_cancel_mode"].toInt(&ok);
        if(ok&&mode>=0&&mode<=3){
            audio[k]=mode!=0;
            audioSummary<<(k=="noise"?"降噪":"回声消除")+QString(mode?"开":"关");
        }
    }
    for(auto k:{QString("input"),QString("output")}){
        auto value=prefs["wasapi_"+k].toString();
        if(value.isEmpty())continue;
        auto name=deviceName(value,k=="input");
        if(name.isEmpty())warnings<<QString("%1设备无法唯一匹配，保留当前选择。").arg(k=="input"?"输入":"输出");
        else {audio[k]=name;audioSummary<<name;}
    }
    int mode=prefs["transmit_mode"].toInt(&ok);
    if(ok&&mode>=0&&mode<=2){
        if(mode==2){
            QSet<int> keys;
            for(auto s:shortcuts)if(int vk=pttKey(s.toObject()))keys.insert(vk);
            int vk=keys.size()==1?*keys.begin():0;
            QString key=vk>=112?"F"+QString::number(vk-111):"鼠标侧键 "+QString::number(vk-4);
            if(vk==163)key="右 Ctrl";
            if(vk>=112&&vk<=123){
                QSettings native(QFileInfo(v.config.fileName()).dir().filePath("native.ini"),QSettings::IniFormat);
                for(auto &k:native.allKeys())if(k.startsWith("keys/")&&QKeySequence(native.value(k).toString())==QKeySequence(key))vk=0;
            }
            if(vk){audio["pttKey"]=vk;audio["ptt"]=true;audioSummary<<"按住 "+key+" 说话";}
            else warnings<<"按键说话快捷键冲突或不兼容，保留当前说话方式，请手动检查。";
        }else{
            audio["ptt"]=false;audio["gate"]=mode==1;audioSummary<<(mode?"语音激活":"持续发送");
        }
    }
    if(shortcuts.size()>(audio.contains("pttKey")?1:0))warnings<<"仅支持可匹配的单键按住说话，已跳过其他快捷键。";
    return true;
}
bool MumbleImport::readDatabase(const QSet<qint64> *passwordRows,bool includeTokens){
    if(source.database.isEmpty())return true;
    const auto connection=QUuid::createUuid().toString();
    auto load=[&]()->bool{
        auto db=QSqlDatabase::addDatabase("QSQLITE",connection);
        db.setConnectOptions("QSQLITE_OPEN_READONLY;QSQLITE_OPEN_URI;QSQLITE_BUSY_TIMEOUT=250");
        auto url=QUrl::fromLocalFile(source.database);
        url.setQuery("immutable=1&mode=ro");
        db.setDatabaseName(url.toString(QUrl::FullyEncoded));
        if(!db.open())return fail("打开数据库失败。请退出 Mumble 后重试。");
        QSqlQuery q(db);
        if(!q.exec("PRAGMA query_only=ON")||!q.exec("PRAGMA trusted_schema=OFF")||
           !q.exec("PRAGMA temp_store=MEMORY")||!q.exec("SELECT name FROM sqlite_master WHERE type='table' AND sql LIKE 'CREATE TABLE%'"))
            return fail("无法只读解析数据库。");
        QSet<QString> tables;
        while(q.next())tables.insert(q.value(0).toString());
        if(!tables.contains("servers"))return fail("未找到 Mumble 收藏服务器表，请选择正确的 mumble.sqlite。");
        if(passwordRows){
            if(!passwordRows->isEmpty()){
                if(!q.prepare("SELECT password FROM servers WHERE rowid=? AND length(CAST(password AS BLOB)) BETWEEN 1 AND 1024"))return false;
                for(auto row:*passwordRows){
                    q.bindValue(0,row);
                    if(!q.exec()||!q.next())return false;
                    auto secret=q.value(0).toByteArray();
                    passwords[row]=vault(secret);secret.fill(0);
                    if(passwords[row].isEmpty())return false;
                }
            }
            if(includeTokens&&tables.contains("tokens")){
                if(!q.exec("SELECT digest,token FROM tokens WHERE length(digest)=20 AND length(CAST(token AS BLOB)) BETWEEN 1 AND 256 ORDER BY rowid LIMIT 1025"))return false;
                while(q.next())tokens[QString::fromLatin1(q.value(0).toByteArray().toHex())]<<q.value(1).toString();
                if(q.lastError().isValid())return false;
            }
            return true;
        }
        bool hasPassword=false;
        if(!q.exec("PRAGMA table_info(servers)"))return false;
        while(q.next())if(q.value(1).toString()=="password")hasPassword=true;
        const auto field=hasPassword?"length(CAST(password AS BLOB)) BETWEEN 1 AND 1024":"0";
        if(!q.exec(QString("SELECT rowid,substr(name,1,80),substr(hostname,1,256),port,substr(username,1,65),%1 "
                           "FROM servers ORDER BY rowid LIMIT 513").arg(field)))return fail("服务器表结构不兼容。");
        static const QRegularExpression unsafe(R"([\s/\\?#@\p{C}])");
        static const QRegularExpression control(R"([\p{C}])");
        int rows=0;
        while(q.next()){
            if(++rows>512)return fail("超过 512 条服务器记录，请分批整理后导入。");
            Server s;
            s.row=q.value(0).toLongLong();s.title=q.value(1).toString().simplified().remove(control);
            s.host=q.value(2).toString().trimmed();
            s.port=q.value(3).isNull()?64738:q.value(3).toInt();
            s.nick=q.value(4).toString().trimmed();
            if(s.nick.isEmpty())s.nick=fallback.trimmed();
            s.hasPassword=q.value(5).toBool();
            if(s.host.startsWith('[')&&s.host.endsWith(']')&&s.host.contains(':'))s.host=s.host.mid(1,s.host.size()-2);
            if(s.host.isEmpty()||s.host.size()>253||s.host.contains(unsafe)||s.port<=0||s.port>65535||
                (s.host.contains(':')?QHostAddress(s.host).isNull():QUrl::toAce(s.host).isEmpty())){
                ++invalid;continue;
            }
            if(s.nick.size()>64||s.nick.contains(control))s.nick.clear();
            servers<<s;
        }
        if(q.lastError().isValid())return false;
        if(tables.contains("tokens")&&q.exec("SELECT count(*) FROM tokens WHERE length(digest)=20 AND length(CAST(token AS BLOB)) BETWEEN 1 AND 256")&&q.next()){
            tokenCount=q.value(0).toInt();
            if(tokenCount>1024){tokenCount=0;warnings<<"访问令牌过多，已跳过。";}
        }
        if(tables.contains("cert")&&q.exec("SELECT hostname,port,digest FROM cert WHERE length(hostname)<=255 AND length(digest)<=95 LIMIT 2048")){
            int rejected=0;
            QMap<QString,QString> pins;
            while(q.next()){
                auto pin=q.value(2).toString().remove(':').toUpper();
                if(!pin.contains(QRegularExpression("^[A-F0-9]{64}$"))){++rejected;continue;}
                const auto id=v.profileKey(q.value(0).toString(),q.value(1).toInt());
                pin=QString::fromLatin1(QByteArray::fromHex(pin.toLatin1()).toHex(':').toUpper());
                if(pins.contains(id)&&pins[id]!=pin)pin.clear();
                pins[id]=pin;
            }
            for(auto &s:servers){
                auto id=v.profileKey(s.host,s.port);
                if(!pins.value(id).isEmpty()&&!v.config.contains("pin/"+id)){s.pin=pins[id];++trustCount;}
            }
            if(rejected)warnings<<QString("%1 条旧指纹无法用于 SHA-256 校验，首次连接需核对。").arg(rejected);
        }
        static const QRegularExpression hashPattern("^[a-f0-9]{40}$");
        for(auto table:QStringList{"friends","muted","ignored","volume","nicknames"}){
            if(!tables.contains(table))continue;
            const auto col=table=="volume"?"volume":table=="nicknames"?"substr(nickname,1,60)":"1";
            if(!q.exec(QString("SELECT hash,%1 FROM %2 WHERE length(hash)=40 LIMIT 4097").arg(col,table))){
                warnings<<"部分成员偏好格式不兼容，已跳过。";continue;
            }
            int count=0;
            while(q.next()){
                if(++count>4096){warnings<<"成员记录超出上限，已截断。";break;}
                auto hash=q.value(0).toString().toLower();
                if(!hash.contains(hashPattern))continue;
                auto &member=members[hash];
                if(table=="volume"){
                    bool ok=false;
                    double factor=q.value(1).toDouble(&ok);
                    if(ok&&factor>=0&&factor<=100)member["people"]=qRound(qMin(2.,factor)*100);
                }else if(table=="nicknames")member["note"]=q.value(1).toString().trimmed().remove(control);
                else member[table=="friends"?"friend":table=="muted"?"mute":"ignore"]=true;
            }
            if(q.lastError().isValid())return false;
        }
        memberCount=members.size();
        return true;
    };
    const bool ok=load();
    QSqlDatabase::removeDatabase(connection);
    if(!ok&&error.isEmpty())return fail("读取 Mumble 数据失败，未写入任何内容。");
    return ok;
}
