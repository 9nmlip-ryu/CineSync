#include "mumble_import.h"
#include "voice.h"
#include "vault.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QFileInfo>
#include <QDir>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QScopeGuard>

namespace {
constexpr auto undoKey="mumbleImport/undo";
bool equivalent(const QVariant &a,const QVariant &b){
    if(!a.isValid()||!b.isValid())return a.isValid()==b.isValid();
    if(a.typeId()==QMetaType::QByteArray||b.typeId()==QMetaType::QByteArray)return a.toByteArray()==b.toByteArray();
    return a.toString()==b.toString(); // INI scalar values may reload as strings.
}
QByteArray encode(const QVariantMap &map){
    QByteArray bytes;
    QDataStream stream(&bytes,QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_6_0);
    stream<<map;
    return bytes;
}
}
bool MumbleImport::busy() const{
    return v.socket||v.online()||v.trial||v.retry.isActive()||v.previewing;
}
bool MumbleImport::canUndo() const{return v.config.contains(undoKey);}
QByteArray MumbleImport::targetStamp() const{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for(const auto &key:v.config.allKeys())
        hash.addData(encode({{key,v.config.value(key)}}));
    QSettings native(QFileInfo(v.config.fileName()).dir().filePath("native.ini"),QSettings::IniFormat);
    for(const auto &key:native.allKeys())if(key.startsWith("keys/"))hash.addData(encode({{key,native.value(key)}}));
    return hash.result();
}
bool MumbleImport::preview(const MumbleSource &input,const QByteArray &password){
    source=input;
    identity.clear();fingerprint.clear();error.clear();result.clear();snapshot.clear();fallback.clear();
    warnings.clear();audioSummary.clear();servers.clear();audio.clear();members.clear();tokens.clear();passwords.clear();
    invalid=memberCount=tokenCount=trustCount=0;needsPassword=false;
    if(busy())return fail("请先断开语音或同步连接，停止试麦与重试。");
    if(source.description().isEmpty())return fail("未发现本机配置。请选择 Mumble 目录或文件。");
    generation=v.generation;
    target=targetStamp();
    const auto before=sourceStamp();
    if(before.isEmpty())return fail("请退出 Mumble 后重试。仅支持本地可读文件，数据库上限 128 MB，设置上限 8 MB。");
    if(!readSettings(password)||!readDatabase())return false;
    if(before!=sourceStamp())return fail("来源已改变，请刷新预览。");
    if(invalid)warnings<<QString("跳过 %1 个地址或端口无效的入口。").arg(invalid);
    if(servers.isEmpty()&&!identity.isEmpty()){
        for(const auto &profile:v.profiles()){
            auto p=profile.toMap();
            Server s;s.localOnly=true;s.title=p["title"].toString();s.host=p["address"].toString();
            s.port=p["port"].toInt();s.nick=p["nick"].toString();servers<<s;
        }
        if(servers.isEmpty())warnings<<"身份已识别。请另选 Mumble 数据库，或先添加一个目标服务器。";
        else warnings<<"没有可导入的收藏，以下为本机入口。请勾选需要关联身份的服务器。";
    }
    QMap<QString,int> first;
    for(int i=0;i<servers.size();++i){
        auto &s=servers[i];
        s.id=v.profileKey(s.host,s.port);
        const auto prefix="profiles/"+s.id+"/";
        s.existing=v.config.contains(prefix+"server");
        s.currentNick=v.config.value(prefix+"name").toString();
        s.currentTitle=v.config.value(prefix+"title").toString();
        s.hasIdentity=v.config.contains("identity/"+s.id);
        if(s.hasIdentity)s.existingFingerprint=mumbleIdentityFingerprint(vault(v.config.value("identity/"+s.id).toByteArray(),true),{});
        if(first.contains(s.id)){s.duplicate=true;servers[first[s.id]].duplicate=true;}
        else first[s.id]=i;
    }
    if(first.size()!=servers.size())warnings<<"同一地址和端口有多个入口，每组只能选一个。";
    if(fingerprint.isEmpty()&&!needsPassword)warnings<<"未找到个人证书，可另选 .p12 或仅导入配置。";
    if(!source.settings.isEmpty()&&!source.database.isEmpty()&&QFileInfo(source.settings).absolutePath()!=QFileInfo(source.database).absolutePath())
        warnings<<"数据库与设置来自不同位置，请确认身份指纹。";
    snapshot=before;
    return true;
}
bool MumbleImport::apply(const Options &options){
    error.clear();result.clear();
    if(snapshot.isEmpty()||busy()||generation!=v.generation)return fail("连接状态或预览已失效，请重新预览。");
    if(snapshot!=sourceStamp())return fail("Mumble 配置已变化，请刷新预览。");
    if(options.identity&&identity.isEmpty()&&!options.selected.isEmpty())return fail("身份不可用，请选择有效的 .p12 或取消导入身份。");
    if(options.selected.isEmpty()&&!options.audio)return fail("请选择要迁移的内容。");
    QSet<QString> chosen;
    QSet<qint64> secured;
    for(const auto &choice:options.selected){
        if(choice.index<0||choice.index>=servers.size())return fail("选择已失效。");
        const auto &s=servers.at(choice.index);
        if(chosen.contains(s.id))return fail("同一服务器只能选择一个昵称。");
        chosen.insert(s.id);
        const auto nick=s.existing&&!choice.replaceProfile?s.currentNick:choice.nick.trimmed();
        if(nick.isEmpty()||nick.size()>64||nick.contains(QRegularExpression(R"(\p{C})")))return fail("请检查选中入口的昵称。");
        if(options.passwords&&s.hasPassword){
            if(nick!=s.nick||s.nick.isEmpty())return fail("昵称不一致，不能关联保存的密码。请取消密码选项或核对昵称。");
            secured.insert(s.row);
        }
    }
    auto cleanup=qScopeGuard([this]{tokens.clear();passwords.clear();});
    if((!secured.isEmpty()||options.tokens)&&!readDatabase(&secured,options.tokens))return false;
    if(snapshot!=sourceStamp())return fail("迁移期间来源发生变化，请刷新预览。");
    v.config.sync();
    if(v.config.status()!=QSettings::NoError||targetStamp()!=target)return fail("CineSync 设置发生变化，请刷新预览。");
    QVariantMap changes;
    auto put=[&](const QString &path,const QVariant &value){
        if(!equivalent(v.config.value(path),value))changes.insert(path,value);
    };
    int newServers=0,updated=0,ids=0,secrets=0;
    QByteArray tokenData,protectedTokens;
    if(options.tokens&&!tokens.isEmpty()&&!chosen.isEmpty()){
        QJsonObject byKey;
        for(auto it=tokens.cbegin();it!=tokens.cend();++it)
            byKey.insert(it.key(),QJsonArray::fromStringList(it.value()));
        tokenData=QJsonDocument(byKey).toJson(QJsonDocument::Compact);
        if(tokenData.size()*chosen.size()>4*1024*1024)return fail("令牌数量过多，请分批选择服务器。");
        protectedTokens=vault(tokenData);
        if(protectedTokens.isEmpty())return fail("无法保护访问令牌，已取消。");
    }
    for(const auto &choice:options.selected){
        const auto &s=servers.at(choice.index);
        auto prefix="profiles/"+s.id+"/";
        const bool writeProfile=!s.localOnly&&(!s.existing||choice.replaceProfile);
        auto nick=writeProfile?choice.nick.trimmed():s.currentNick;
        if(writeProfile){
            auto before=changes.size();
            put(prefix+"server",s.host);put(prefix+"port",s.port);put(prefix+"name",nick);put(prefix+"title",s.title);
            if(!s.existing)++newServers;
            else if(changes.size()!=before)++updated;
        }
        if(!v.config.contains("server")&&!changes.contains("server")){
            put("server",s.host);put("port",s.port);put("name",nick);
        }else if(writeProfile&&v.profileKey(v.config.value("server").toString(),v.config.value("port",64738).toInt())==s.id)
            put("name",nick);
        if(options.identity&&(!s.hasIdentity||choice.replaceIdentity)&&
           (!s.hasIdentity||s.existingFingerprint!=fingerprint)){
            if(s.hasIdentity)put("identityBackup/"+s.id,v.config.value("identity/"+s.id));
            put("identity/"+s.id,identity);++ids;
        }
        if(options.trust&&!s.pin.isEmpty()&&!v.config.contains("pin/"+s.id))put("pin/"+s.id,s.pin);
        if(options.members&&memberCount)put(prefix+"mumbleMembers",true);
        if(secured.contains(s.row)){
            auto saved=prefix+"mumblePassword";
            if(!v.config.contains(saved)||vault(v.config.value(saved).toByteArray(),true)!=vault(passwords.value(s.row),true)){
                put(saved,passwords.value(s.row));++secrets;
            }
            put(prefix+"mumbleNick",nick);
        }
        if(!protectedTokens.isEmpty()&&vault(v.config.value(prefix+"mumbleTokens").toByteArray(),true)!=tokenData)
            put(prefix+"mumbleTokens",protectedTokens);
    }
    if(options.members&&!chosen.isEmpty()){
        for(auto it=members.cbegin();it!=members.cend();++it){
            auto prefix="mumbleMembers/"+v.profileKey(it.key(),0)+"/";
            for(auto pref=it->cbegin();pref!=it->cend();++pref)
                if(!v.config.contains(prefix+pref.key()))put(prefix+pref.key(),pref.value());
        }
    }
    if(options.audio)for(auto it=audio.cbegin();it!=audio.cend();++it)put("audio/"+it.key(),it.value());
    if(changes.isEmpty()){result="没有需要写入的变更，已保留现有配置和上次备份。";return true;}
    if(!commit(changes))return false;
    result=QString("已新增 %1 个入口，更新 %2 个入口，关联 %3 份身份，保存 %4 份密码。未自动连接。")
        .arg(newServers).arg(updated).arg(ids).arg(secrets);
    return true;
}
bool MumbleImport::commit(QVariantMap changes,bool restoring){
    auto &config=v.config;
    if(busy()||!config.isWritable())return fail("语音正在使用或设置不可写。");
    QVariantMap before;
    for(auto i=changes.cbegin();i!=changes.cend();++i)before[i.key()]=config.value(i.key());
    QVariant undo;
    if(!restoring){
        // Old and expected values travel in the same atomic INI write as the migration.
        const auto encrypted=vault(encode({{"schema","CineSync.Mumble.1"},{"old",before},{"expected",changes}}));
        if(encrypted.isEmpty())return fail("无法创建加密备份，已取消。");
        undo=encrypted;
    }
    before[undoKey]=config.value(undoKey);
    changes[undoKey]=undo;
    auto write=[&](const QVariantMap &values){
        for(auto it=values.cbegin();it!=values.cend();++it){
            if(it->isValid())config.setValue(it.key(),it.value());else config.remove(it.key());
        }
        config.sync();
    };
    config.setAtomicSyncRequired(true);
    write(changes);
    if(config.status()!=QSettings::NoError){
        write(before);
        return fail("原子保存失败，已恢复写入前的设置。请检查磁盘空间与权限。");
    }
    snapshot.clear();refresh();
    return true;
}
bool MumbleImport::undo(){
    error.clear();result.clear();
    if(busy())return fail("请先断开语音或同步连接，停止试麦与重试。");
    v.config.sync();
    if(v.config.status()!=QSettings::NoError||!canUndo())return fail("没有可读取的迁移备份。");
    const auto data=vault(v.config.value(undoKey).toByteArray(),true);
    if(data.isEmpty())return fail("此 Windows 账户无法解密备份。");
    QDataStream stream(data);stream.setVersion(QDataStream::Qt_6_0);
    QVariantMap backup;stream>>backup;
    auto old=backup.value("old").toMap(),expected=backup.value("expected").toMap();
    if(stream.status()!=QDataStream::Ok||backup["schema"]!="CineSync.Mumble.1"||old.isEmpty()||old.keys()!=expected.keys())
        return fail("迁移备份无效，未覆盖现有配置。");
    for(auto i=expected.cbegin();i!=expected.cend();++i)
        if(!equivalent(v.config.value(i.key()),i.value()))return fail("导入的项目已被修改。为保护后续变更，未执行撤销。");
    if(!commit(old,true))return false;
    result="已撤销上次导入，其他设置和原版 Mumble 保持不变。";
    return true;
}
void MumbleImport::refresh(){
    v.host=v.config.value("server").toString();v.port=v.config.value("port",64738).toInt();
    v.nick=v.config.value("name","观众").toString();
    v.identityRejected=v.passwordNeeded=false;v.protectedPass.clear();v.notice.clear();
    v.settings.clear();v.loadSettings();
    emit v.profilesChanged();emit v.audioChanged();emit v.changed();
}
