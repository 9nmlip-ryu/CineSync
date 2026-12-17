#include "library_update.h"
#include "module_key.h"
#include <QtCore>
#include <QNetworkReply>
#ifdef Q_OS_WIN
#include <openssl/evp.h>
#endif

namespace {
constexpr int maxPackage=2*1024*1024,maxHeader=64*1024;
const QString origin="https://raw.githubusercontent.com/9nmlip-ryu/CineSync/modules/win-x64/";
QString sha(const QByteArray &bytes){
    return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
}
bool isDigest(const QString &s){
    static const QRegularExpression re("\\A[a-f0-9]{64}\\z");
    return re.match(s).hasMatch();
}
QString builtIn(){return QFile::exists(":/SubtitleProviders.js")?"1.1.2":QFile::exists(":/LibraryCaptions.qml")?"1.1.1":"1.1.0";}
bool newer(const QString &v,const QString &base){return QVersionNumber::fromString(v)>QVersionNumber::fromString(base);}
bool physical(const QFileInfo &f){
    return !f.isSymLink()&&!f.isJunction()&&!f.canonicalFilePath().isEmpty()
        &&!f.absoluteFilePath().compare(f.canonicalFilePath(),Qt::CaseInsensitive);
}
QJsonObject signedData(const QByteArray &raw,const QString &format){
#ifdef Q_OS_WIN
    if(raw.isEmpty()||raw.size()>maxHeader)return {};
    const auto env=QJsonDocument::fromJson(raw).object();
    const auto bytes=[&](const char *k){return QByteArray::fromBase64(env[k].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);};
    auto body=bytes("body"),sig=bytes("sig"),key=QByteArray::fromHex(moduleVerificationKey);
    if(env.size()!=2||sig.size()!=64||body.isEmpty()||key.size()!=32)return {};
    const auto ptr=[](const QByteArray &b){return reinterpret_cast<const unsigned char*>(b.constData());};
    auto pub=EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519,nullptr,ptr(key),key.size());
    auto ctx=EVP_MD_CTX_new();
    bool ok=pub&&ctx&&EVP_DigestVerifyInit(ctx,nullptr,nullptr,nullptr,pub)==1&&
        EVP_DigestVerify(ctx,ptr(sig),sig.size(),ptr(body),body.size())==1;
    EVP_MD_CTX_free(ctx);EVP_PKEY_free(pub);
    if(!ok)return {};
    const auto obj=QJsonDocument::fromJson(body).object();
    static const QRegularExpression version("\\A1\\.(?:0|[1-9][0-9]{0,3})\\.(?:0|[1-9][0-9]{0,3})\\z");
    if(obj["format"]==format&&obj["api"].toInt()==2&&obj["platform"]=="win-x64"&&obj["id"]=="library"
        &&version.match(obj["version"].toString()).hasMatch())return obj;
#endif
    return {};
}
struct Bundle {QString version;QMap<QString,QByteArray> files;};
Bundle unpack(const QByteArray &pkg){
    if(pkg.size()<9||pkg.size()>maxPackage||!pkg.startsWith("CSM1"))return {};
    const auto size=qFromBigEndian<quint32>(pkg.constData()+4);
    if(!size||size>maxHeader||size+8>pkg.size())return {};
    const auto doc=signedData(pkg.mid(8,size),"cine-module/1");
    if(doc.isEmpty())return {};
    QSet<QString> required{"Library.qml","LibraryCaptions.qml","Art.qml","Series.js","series-aliases.json","DragBar.qml"};
    Bundle out;out.version=doc["version"].toString();
    if(newer(out.version,"1.1.1"))required.unite(QSet<QString>{"SubtitleProviders.js","Search.qml","Releases.js","Collection.qml","feeds.json","images.json","organize.json"});
    int offset=8+size;
    for(auto f:doc["files"].toArray()){
        const auto row=f.toObject();auto name=row["name"].toString();
        const int n=row["bytes"].toInt(),packed=row["packed"].toInt();
        if(!required.remove(name)||n<=0||n>1024*1024||packed<=0||packed>pkg.size()-offset)return {};
        QByteArray data(4,0);qToBigEndian<quint32>(n,data.data());
        data.append(pkg.constData()+offset,packed);offset+=packed;
        auto raw=qUncompress(data);
        if(raw.size()!=n||sha(raw)!=row["sha256"].toString())return {};
        out.files[name]=raw;
    }
    if(!required.isEmpty()||offset!=pkg.size())return {};
    return out;
}
}
LibraryUpdate::LibraryUpdate(QString profile,bool enabled,QObject *parent,QNetworkAccessManager *mock):
    QObject(parent),dir(profile+"/library-updates"),current(builtIn()),
    state(profile+"/library-updates.ini",QSettings::IniFormat),net(mock?mock:new QNetworkAccessManager(this)){
    if(!enabled)return;
    // Active is changed only after the actual QML page loads. A trial left behind
    // by an interrupted boot never becomes the working version.
    if(state.contains("trial")){
        state.remove("trial");state.remove("pending");
        note="上次启动未完成，已恢复原影视库";
    }
    const auto active=state.value("active").toString();
    if(!active.isEmpty()&&!activate(active)){
        state.remove("active");note="已恢复内置影视库";
    }
    const auto next=state.value("pending").toString();
    if(!next.isEmpty()){
        state.remove("pending");
        if(activate(next)){
            trial=next;state.setValue("trial",trial);
            note="已更新影视库至 "+current;
        }else note="更新包校验失败或已过期，保留当前影视库";
    }
    state.sync();
}
bool LibraryUpdate::activate(QString digest){
    if(!isDigest(digest)||!physical(QFileInfo(dir)))return false;
    QFile f(dir+"/"+digest+".csmodule");
    if(!physical(QFileInfo(f))||!f.open(QIODevice::ReadOnly)||f.size()>maxPackage)return false;
    auto pkg=f.read(maxPackage+1);if(sha(pkg)!=digest)return false;
    auto bundle=unpack(pkg);if(bundle.files.isEmpty()||!newer(bundle.version,current))return false;
    current=bundle.version;files=bundle.files;
    return true;
}
void LibraryUpdate::loaded(){
    if(trial.isEmpty())return;
    state.setValue("active",trial);state.remove("trial");state.sync();trial.clear();
}
void LibraryUpdate::failed(){
    if(files.isEmpty())return;
    if(trial.isEmpty())state.remove("active");
    state.remove("trial");state.remove("pending");state.sync();trial.clear();
    say("影视库加载失败，重启后恢复上一版");
}
void LibraryUpdate::say(QString message,bool active){note=message;working=active;emit changed();}
void LibraryUpdate::check(){if(!working&&!staged){update={};request(false);}}
void LibraryUpdate::install(){if(!working&&!staged&&newer(offer(),current))request(true);}
void LibraryUpdate::request(bool package){
    say(package?"正在下载影视库 "+offer()+"…":"正在检查影视库更新…",true);
    QUrl url(origin+(package?"library-"+offer()+".csmodule":"library.json"));
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute,QNetworkRequest::AlwaysNetwork);
    req.setRawHeader("Cache-Control","no-cache");
    req.setTransferTimeout(15000);
    auto reply=net->get(req);
    const int limit=package?update.value("bytes").toInt():maxHeader;
    reply->setReadBufferSize(limit+1);
    QTimer::singleShot(30000,reply,&QNetworkReply::abort);
    connect(reply,&QNetworkReply::readyRead,this,[reply,limit]{if(reply->bytesAvailable()>limit)reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[this,reply,package,limit]{
        reply->deleteLater();
        if(reply->error()!=QNetworkReply::NoError||reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200){
            say("无法获取影视库更新，请检查网络后重试");return;
        }
        receive(reply->read(limit+1),package);
    });
}
void LibraryUpdate::receive(QByteArray bytes,bool package){
    if(!package){
        const auto doc=signedData(bytes,"cine-library/1");
        if(!isDigest(doc["sha256"].toString())||doc["bytes"].toInt()<=0||doc["bytes"].toInt()>maxPackage){
            say("清单签名或版本不兼容，已拒绝");return;
        }
        if(!newer(doc["version"].toString(),current)){say("影视库已是最新版本");return;}
        update=doc;say("发现影视库 "+offer()+"，可单独安装");return;
    }
    const auto digest=update.value("sha256").toString();
    if(bytes.size()!=update.value("bytes").toInt()||sha(bytes)!=digest||unpack(bytes).version!=offer()){
        say("更新包签名或内容不匹配，未安装");return;
    }
    if(!QDir().mkpath(dir)||!physical(QFileInfo(dir))){say("无法使用模组目录");return;}
    auto path=dir+"/"+digest+".csmodule";
    if(QFileInfo(path).isSymLink()||QFileInfo(path).isJunction()){say("模组路径异常");return;}
    QSaveFile out(path);
    if(!out.open(QIODevice::WriteOnly)||out.write(bytes)!=bytes.size()||!out.commit()){
        say("保存更新失败，已保留原版本");return;
    }
    state.setValue("pending",digest);state.sync();
    if(state.status()!=QSettings::NoError){say("无法保存更新状态");return;}
    staged=true;say("影视库 "+offer()+" 已验签，完全退出并重新启动后生效");
}
