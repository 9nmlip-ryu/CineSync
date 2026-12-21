#include "voice.h"
#include <QCryptographicHash>
#include <QInputDialog>
#include <QFileDialog>
#include <QMessageBox>
#include <QSaveFile>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSslKey>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/pkcs12.h>
#include <openssl/x509.h>
#include "vault.h"
#undef X509_NAME

namespace {
struct Identity {
    EVP_PKEY *key=nullptr;
    X509 *cert=nullptr;
    ~Identity(){EVP_PKEY_free(key);X509_free(cert);}
    bool generate(){
        key=EVP_RSA_gen(2048);cert=X509_new();
        if(!key||!cert)return false;
        std::unique_ptr<X509_NAME,decltype(&X509_NAME_free)> subject(X509_NAME_new(),X509_NAME_free);
        auto name=subject.get();
        if(!name||!X509_NAME_add_entry_by_txt(name,"CN",MBSTRING_ASC,reinterpret_cast<const unsigned char*>("CineSync User"),-1,-1,0))return false;
        return X509_set_subject_name(cert,name)&&X509_set_version(cert,2)&&ASN1_INTEGER_set(X509_get_serialNumber(cert),QDateTime::currentSecsSinceEpoch())&&
            X509_gmtime_adj(X509_getm_notBefore(cert),-3600)&&X509_gmtime_adj(X509_getm_notAfter(cert),315360000)&&
            X509_set_issuer_name(cert,name)&&X509_set_pubkey(cert,key)&&X509_sign(cert,key,EVP_sha256())>0;
    }
    QByteArray pack(QByteArray password={}){
        auto p=PKCS12_create(password.constData(),"CineSync",key,cert,nullptr,0,0,0,0,0);
        if(!p)return {};
        unsigned char *ptr=nullptr;auto n=i2d_PKCS12(p,&ptr);PKCS12_free(p);
        QByteArray out;if(n>0)out=QByteArray(reinterpret_cast<char*>(ptr),n);
        OPENSSL_free(ptr);return out;
    }
    bool unpack(QByteArray data,QByteArray password={}){
        auto ptr=reinterpret_cast<const unsigned char*>(data.constData());
        auto p=d2i_PKCS12(nullptr,&ptr,data.size());if(!p)return false;
        bool ok=ptr==reinterpret_cast<const unsigned char*>(data.constData()+data.size())&&
            PKCS12_parse(p,password.constData(),&key,&cert,nullptr)&&cert&&key&&X509_check_private_key(cert,key)&&
            (EVP_PKEY_is_a(key,"RSA")||EVP_PKEY_is_a(key,"EC"));
        PKCS12_free(p);return ok;
    }
    bool use(QSslSocket *s){
        unsigned char *ptr=nullptr;
        int n=i2d_PrivateKey(key,&ptr);
        if(n<=0)return false;
        QSslKey k(QByteArray(reinterpret_cast<char*>(ptr),n),EVP_PKEY_is_a(key,"EC")?QSsl::Ec:QSsl::Rsa,QSsl::Der);
        OPENSSL_clear_free(ptr,n);ptr=nullptr;
        n=i2d_X509(cert,&ptr);if(n<=0)return false;
        QSslCertificate c(QByteArray(reinterpret_cast<char*>(ptr),n),QSsl::Der);OPENSSL_free(ptr);
        if(k.isNull()||c.isNull())return false;
        s->setLocalCertificate(c);s->setPrivateKey(k);return true;
    }
};
}
#ifdef Q_OS_WIN
// Keep the original certificate (and hence the registered Mumble identity).
// Exercise the same Qt TLS conversion as a real connection, without dialing.
QString mumbleIdentityFingerprint(const QByteArray &bundle,const QByteArray &password,QByteArray *normalized){
    Identity id;
    if(bundle.isEmpty()||bundle.size()>1024*1024||password.contains(char(0))||!id.unpack(bundle,password))return {};
    QSslSocket probe;
    if(!id.use(&probe))return {};
    const auto c=probe.localCertificate();
    const auto now=QDateTime::currentDateTimeUtc();
    if(normalized){
        if(c.effectiveDate()>now||c.expiryDate()<=now)return {};
        *normalized=id.pack();
        if(normalized->isEmpty())return {};
    }
    return QString::fromLatin1(c.digest(QCryptographicHash::Sha256).toHex(':').toUpper());
}
#endif
QString Voice::profileKey(QString server,int p)const{
    return QString::fromLatin1(QCryptographicHash::hash((server.toLower()+":"+QString::number(p)).toUtf8(),QCryptographicHash::Sha256).toHex());
}
// Resolve a persisted profile, never an address typed into the form. Only
// return availability to QML. Password decryption still requires pinned TLS.
QVariantMap Voice::syncPreference(QString id) const{
    if(id.isEmpty()){
        id=config.value("syncServer").toString();
        if(id.isEmpty()||!config.contains("profiles/"+id+"/server"))
            id=profileKey(config.value("server").toString(),config.value("port",64738).toInt());
    }
    const auto prefix="profiles/"+id+"/";
    const auto address=config.value(prefix+"server").toString();
    const auto p=config.value(prefix+"port",64738).toInt();
    const auto name=config.value(prefix+"name").toString();
    if(address.isEmpty()||id!=profileKey(address,p)||name.isEmpty())return {};
    const auto pin=config.value("pin/"+id).toString();
    bool saved=config.value(prefix+"mumbleNick").toString()==name&&config.contains(prefix+"mumblePassword");
    if(!saved&&!pin.isEmpty()&&!config.allKeys().filter(prefix+"password/").isEmpty()){
        Identity local;
        QSslSocket probe;
        if(local.unpack(vault(config.value("identity/"+id).toByteArray(),true))&&local.use(&probe))
            saved=config.contains(credentialPath(id,name,pin,probe.localCertificate()));
    }
    return {{"id",id},{"address",address},{"port",p},{"nick",name},{"hasPassword",saved},
            {"channel",config.value(prefix+"syncChannel").toMap()},
            {"channels",config.value(prefix+"channels").toList()}};
}
bool Voice::identity(QSslSocket *s){
    auto path="identity/"+endpoint;Identity id;
    if(!config.contains(path)){
        if(!id.generate())return false;
        auto bytes=vault(id.pack());if(bytes.isEmpty())return false;
        config.setValue(path,bytes);config.sync();
        if(config.status()!=QSettings::NoError)return false;
    }else if(!id.unpack(vault(config.value(path).toByteArray(),true)))return false;
    return id.use(s);
}
int Voice::importProfiles(const QJsonArray &profiles,const QString &folder,bool identities,int &certs,int &skipped){
    int added=0;
    for(auto row:profiles){
        if(added+skipped>=256)break;
        auto p=row.toObject();
        auto server=p["host"].toString().simplified(),name=p["nick"].toString().simplified();
        auto old=p["id"].toString();
        int vp=p["port"].toInt(64738);
        if(server.isEmpty()||server.size()>253||name.isEmpty()||name.size()>64||
           server.contains(QRegularExpression(R"([\s/\\?#@])"))||vp<1||vp>65535){++skipped;continue;}
        auto id=profileKey(server,vp),prefix="profiles/"+id+"/";
        if(config.contains("identity/"+id)){++skipped;continue;}
        if(identities&&!old.isEmpty()&&old.size()<=256){
            auto hash=QCryptographicHash::hash(old.toUtf8(),QCryptographicHash::Sha256).toHex().left(24);
            QFile file(QDir(folder).filePath("identity-"+QString::fromLatin1(hash)+".bin"));
            if(file.exists()){
                if(QFileInfo(file).isSymLink()||!file.open(QIODevice::ReadOnly)||file.size()>1024*1024){
                    ++skipped;continue;
                }
                auto blob=file.readAll();
                Identity test;
                if(!test.unpack(vault(blob,true))){++skipped;continue;}
                config.setValue("identity/"+id,blob);++certs;
            }
        }
        if(config.contains(prefix+"server"))continue;
        config.setValue(prefix+"server",server);config.setValue(prefix+"port",vp);
        config.setValue(prefix+"name",name);config.setValue(prefix+"tcp",p["tcp"].toBool());
        config.setValue(prefix+"title",p["title"].toString().simplified().left(80));
        config.setValue(prefix+"private",p["private"].toBool());
        if(!config.contains("server")){
            config.setValue("server",server);config.setValue("port",vp);config.setValue("name",name);
            host=server;port=vp;nick=name;
        }
        ++added;
    }
    config.sync();emit profilesChanged();emit changed();
    return config.status()==QSettings::NoError?added:-1;
}
void Voice::recoverIdentity(){
    if(identityRejected&&passwordNeeded&&!endpoint.isEmpty())changeIdentity(endpoint,nick,false);
}

void Voice::changeIdentity(QString id,QString user,bool rollback){
    auto fail=[&](QString message){QMessageBox::information(nullptr,"语音身份",message);};
    if(socket||online()||retry.isActive())return fail("请先断开语音连接。");
    const auto stamp=generation;
    const auto key="identity/"+id,backup="identityBackup/"+id;
    const auto original=config.value(key).toByteArray();
    const auto previous=config.value(backup).toByteArray();
    const auto trusted=config.value("pin/"+id).toString();
    QByteArray replacement;
    if(rollback)replacement=previous;
    else{
        const auto root=qEnvironmentVariable("APPDATA");
        if(root.isEmpty())return fail("未找到此 Windows 账户的旧版配置。");
        QDir folder(root+"/CineSync 3");
        QFile source(folder.filePath("config.json"));
        if(QFileInfo(source).isSymLink()||!source.open(QIODevice::ReadOnly)||source.size()>8*1024*1024)
            return fail("未找到可读取的旧版配置。也可以从旧版导出 .p12，在服务器设置中导入身份。");
        const auto servers=QJsonDocument::fromJson(source.readAll()).object()["servers"].toArray();
        QString alias;
        for(const auto &row:servers){
            auto p=row.toObject();
            if(p["nick"].toString().trimmed()!=user||profileKey(p["host"].toString().trimmed(),p["port"].toInt(64738))!=id)continue;
            if(!alias.isEmpty())return fail("旧版有多个同名入口。请从需要的入口导出 .p12 后手动导入。");
            const auto pin=trusted.toLower().remove(':');
            if(pin.size()!=64||pin!=p["pin"].toString().toLower().remove(':'))
                return fail("旧版与当前服务器的信任记录不一致。请先核对服务器指纹。");
            alias=p["id"].toString();
            if(alias.isEmpty()||alias.size()>256)return fail("旧版身份标识无效。");
        }
        if(alias.isEmpty())return fail("没有找到服务器、端口和昵称均匹配的 Beta 2.6 入口。");
        auto hash=QCryptographicHash::hash(alias.toUtf8(),QCryptographicHash::Sha256).toHex().left(24);
        QFile f(folder.filePath("identity-"+QString::fromLatin1(hash)+".bin"));
        if(QFileInfo(f).isSymLink()||!f.open(QIODevice::ReadOnly)||f.size()>1024*1024)
            return fail("无法读取旧版身份文件。请从旧版导出 .p12 后手动导入。");
        replacement=f.readAll();
    }
    Identity next,current;
    if(replacement.isEmpty()||!next.unpack(vault(replacement,true)))
        return fail("无法验证此 Windows 账户的加密身份，未作更改。");
    if(original==replacement||(current.unpack(vault(original,true))&&X509_cmp(current.cert,next.cert)==0))
        return fail("正在使用这份证书。请核对注册昵称、用户密码或联系服务器管理员。");
    if(!previous.isEmpty()&&previous!=replacement&&!rollback)
        return fail("已有另一份待恢复的身份，请先导出需要保留的身份，再手动导入。");
    QMessageBox confirm(QMessageBox::Question,"切换语音身份",{},QMessageBox::Yes|QMessageBox::No);
    confirm.setTextFormat(Qt::PlainText);confirm.setDefaultButton(QMessageBox::No);
    confirm.setText(QString("为 %1 %2？\n切换会影响该服务器的所有昵称。当前身份将保留在本机，可在“身份与证书”中切回。服务器信任记录保持不变。")
                    .arg(user,rollback?"切回上一次的身份":"恢复 Beta 2.6 身份"));
    if(confirm.exec()!=QMessageBox::Yes)return;
    if(stamp!=generation||socket||retry.isActive()||config.value(key).toByteArray()!=original||
       config.value(backup).toByteArray()!=previous||config.value("pin/"+id).toString()!=trusted)
        return fail("连接或身份已变化，请重新操作。");
    if(!original.isEmpty())config.setValue(backup,original);
    config.setValue(key,replacement);config.sync();
    if(config.status()!=QSettings::NoError){
        if(original.isEmpty())config.remove(key);else config.setValue(key,original);
        if(previous.isEmpty())config.remove(backup);else config.setValue(backup,previous);
        return fail("保存失败，已取消身份切换。");
    }
    notice="身份已切换。请重新连接，使用证书时用户密码可留空。";
    emit changed();
}
void Voice::manageIdentity(QString id,QString op){
    if(id.isEmpty())return;
    bool ok=true;
    QStringList actions{"导出带密码的身份备份","导入身份备份","恢复 Beta 2.6 身份","重新核对服务器指纹"};
    const auto prefix="profiles/"+id+"/";
    if(!config.allKeys().filter(prefix+"password/").isEmpty())actions<<"忘记服务器密码";
    QMap<QString,QString> tokens;
    for(const auto &key:config.allKeys()){
        if(!key.startsWith(prefix+"channelToken/"))continue;
        const auto tag=key.section('/',-1);
        const auto path=QString::fromUtf8(vault(config.value(prefix+"tokenNames/"+tag).toByteArray(),true));
        const auto option="忘记频道令牌 · "+(path.isEmpty()?QString("频道"):path.left(60))+" · "+tag.left(8);
        tokens.insert(option,tag);actions<<option;
    }
    if(!tokens.isEmpty())actions<<"忘记此服务器的频道令牌";
    const auto forget=QStringLiteral("清除导入的密码和令牌");
    if(config.contains(prefix+"mumblePassword")||config.contains(prefix+"mumbleTokens"))actions<<forget;
    if(config.contains("identityBackup/"+id))actions<<"切回上一次的身份";
    if(op.isEmpty())op=QInputDialog::getItem(nullptr,"管理身份","选择操作",actions,0,false,&ok);
    if(!ok)return;
    if(tokens.contains(op)){
        config.remove(prefix+"channelToken/"+tokens[op]);config.remove(prefix+"tokenNames/"+tokens[op]);config.sync();return;
    }
    if(op=="忘记服务器密码"||op=="忘记此服务器的频道令牌"){
        if(op!="忘记服务器密码")config.remove(prefix+"tokenNames");
        config.remove(prefix+(op=="忘记服务器密码"?"password":"channelToken"));config.sync();emit profilesChanged();return;
    }
    if(op==forget){
        if(socket||online()||retry.isActive()){
            QMessageBox::information(nullptr,"管理身份","请先断开语音连接并停止重试。");return;
        }
        if(QMessageBox::question(nullptr,"管理身份","清除此入口导入的密码和令牌？个人证书和原版配置会保留。上次导入的撤销备份也会清除。",
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes){
            for(auto k:{"mumblePassword","mumbleNick","mumbleTokens"})config.remove(prefix+k);
            config.remove("mumbleImport/undo");config.sync();emit profilesChanged();
            if(config.status()!=QSettings::NoError)QMessageBox::warning(nullptr,"管理身份","无法保存更改，请检查配置目录。");
        }
        return;
    }
    if(op.startsWith("恢复")||op.startsWith("切回"))
        return changeIdentity(id,config.value("profiles/"+id+"/name").toString(),op.startsWith("切回"));
    if(op.startsWith("重")){
        if(QMessageBox::question(nullptr,"重置信任","清除本机对此入口的信任？下次连接必须重新核对指纹。",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)config.remove("pin/"+id);
        return;
    }
    auto path="identity/"+id;Identity identity;
    bool saving=op.startsWith("导出");
    auto file=saving?QFileDialog::getSaveFileName(nullptr,"备份身份","CineSync.p12","PKCS#12 (*.p12)"):
        QFileDialog::getOpenFileName(nullptr,"恢复身份",{},"PKCS#12 (*.p12 *.pfx)");
    if(file.isEmpty())return;
    auto pass=QInputDialog::getText(nullptr,"身份密码","备份密码",QLineEdit::Password,{},&ok).toUtf8();
    if(!ok)return;
    if(saving){
        if(pass.size()<8){QMessageBox::warning(nullptr,"身份备份","请使用至少 8 字节的密码");return;}
        auto b=vault(config.value(path).toByteArray(),true);
        if(identity.unpack(b)){
            auto data=identity.pack(pass);QSaveFile out(file);
            if(!data.isEmpty()&&out.open(QIODevice::WriteOnly)&&out.write(data)==data.size()&&out.commit())return;
        }
    }else{
        QFile in(file);
        if(in.open(QIODevice::ReadOnly)&&in.size()<1024*1024&&identity.unpack(in.readAll(),pass)){
            auto data=vault(identity.pack());
            if(data.isEmpty())return;
            if(QMessageBox::question(nullptr,"恢复身份","覆盖当前服务器的本机身份？建议先导出原身份。",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)
                config.setValue(path,data);
            return;
        }
    }
    QMessageBox::warning(nullptr,"身份管理","请检查文件、密码和证书类型");
}
