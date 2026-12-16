#include "voice.h"
#include <QCryptographicHash>
#include <QInputDialog>
#include <QFileDialog>
#include <QMessageBox>
#include <QSaveFile>
#include <QDir>
#include <QJsonArray>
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
        bool ok=PKCS12_parse(p,password.constData(),&key,&cert,nullptr)&&cert&&key&&X509_check_private_key(cert,key)&&EVP_PKEY_is_a(key,"RSA");
        PKCS12_free(p);return ok;
    }
    bool use(QSslSocket *s){
        unsigned char *ptr=nullptr;
        int n=i2d_PrivateKey(key,&ptr);
        if(n<=0)return false;
        QSslKey k(QByteArray(reinterpret_cast<char*>(ptr),n),QSsl::Rsa,QSsl::Der);
        OPENSSL_clear_free(ptr,n);ptr=nullptr;
        n=i2d_X509(cert,&ptr);if(n<=0)return false;
        QSslCertificate c(QByteArray(reinterpret_cast<char*>(ptr),n),QSsl::Der);OPENSSL_free(ptr);
        if(k.isNull()||c.isNull())return false;
        s->setLocalCertificate(c);s->setPrivateKey(k);return true;
    }
};
}
QString Voice::profileKey(QString server,int p)const{
    return QString::fromLatin1(QCryptographicHash::hash((server.toLower()+":"+QString::number(p)).toUtf8(),QCryptographicHash::Sha256).toHex());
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
void Voice::manageIdentity(QString id,QString op){
    if(id.isEmpty())return;
    bool ok=true;
    if(op.isEmpty())op=QInputDialog::getItem(nullptr,"管理身份","选择操作",{"导出带密码的身份备份","导入身份备份","重新核对服务器指纹"},0,false,&ok);
    if(!ok)return;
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
