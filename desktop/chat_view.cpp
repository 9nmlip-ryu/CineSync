#include "desktop.h"
#include "chatlog.h"
#include <QtConcurrent>
#include <QSaveFile>
#include <QDirIterator>
#include <QMessageBox>
#include <QFileDialog>
#include <QDesktopServices>
#include <QTimer>

namespace {
bool damaged(const QString &path){
    if(path.isEmpty()||!QFile::exists(path))return false;
    QFile f(path);
    if(!f.open(QFile::ReadOnly))return true;
    if(!f.size())return false;
    return !ChatLog::valid(QJsonDocument::fromJson(f.readLine(131072)).object()["lineId"].toString());
}
}
bool Desktop::chatUnreadable(bool movie)const {
    return damaged(movie?room.currentChatFile():voice.currentChatFile());
}
QString Desktop::chatUsage()const{
    qint64 total=0;
    for(const auto &root:{home+"/chat",home+"/screenings"}){
        QDirIterator it(root,{"*.jsonl"},QDir::Files|QDir::NoSymLinks,QDirIterator::Subdirectories);
        while(it.hasNext()){it.next();total+=it.fileInfo().size();}
    }
    return QLocale().formattedDataSize(total,1);
}
// The UI receives message data only. It cannot request an arbitrary path.
int Desktop::findChat(bool movie,QString archive,QString text,QString user,QString date,QString film,int limit){
    const auto scope=movie?room.currentChatFile():voice.currentChatFile();
    QString file=scope;
    if(!archive.isEmpty()){
        file.clear();
        if(movie&&!scope.isEmpty()&&archive.size()==64&&ChatLog::valid(archive.left(32))&&ChatLog::valid(archive.mid(32))){
            QFileInfo f(QFileInfo(scope).absoluteDir(),archive+".jsonl");
            if(f.isFile()&&!f.isSymLink())file=f.absoluteFilePath();
        }
    }
    const int request=++chatRequest,generation=chatGeneration;
    auto watcher=new QFutureWatcher<QVariantMap>(this);
    const QVariantList live=archive.isEmpty()?(movie?room.messages():voice.messages()):QVariantList();
    connect(watcher,&QFutureWatcherBase::finished,this,[=,this]{
        watcher->deleteLater();
        if(scope!=(movie?room.currentChatFile():voice.currentChatFile()))return;
        if(generation==chatGeneration)emit foundChat(request,watcher->result());
        else emit foundChat(request,{{"invalidated",true}});
    });
    watcher->setFuture(QtConcurrent::run([=]{
        QSet<QString> ids,people,dates,films;
        QVariantList hits;int total=0;
        const bool filtered=!text.isEmpty()||!user.isEmpty()||!date.isEmpty()||!film.isEmpty();
        auto scan=[&](QVariantMap row){
            auto id=row["lineId"].toString(),name=row["name"].toString(),day=row["date"].toString(),title=row["movie"].toString();
            if(ids.contains(id)||row["system"].toBool())return;
            ids.insert(id);
            if(!name.isEmpty())people.insert(name);
            if(!day.isEmpty())dates.insert(day);
            if(!title.isEmpty())films.insert(title);
            if(!filtered||(!user.isEmpty()&&user!=name)||(!film.isEmpty()&&title!=film)||(!date.isEmpty()&&day!=date))return;
            const QString body=row["body"].toString()+" "+row["text"].toString()+" "+row["quote"].toString();
            if(!text.isEmpty()&&!body.contains(text,Qt::CaseInsensitive)&&!name.contains(text,Qt::CaseInsensitive)&&!title.contains(text,Qt::CaseInsensitive))return;
            if(++total<=qBound(1,limit,10000)){row.remove("image");row["_archive"]=archive;hits<<row;}
        };
        for(auto i=live.crbegin();i!=live.crend();++i)scan(i->toMap());
        // Iterate accepted snapshots backwards, without retaining every body.
        ChatLog::read(file,{},std::numeric_limits<int>::max(),scan);
        auto days=dates.values();std::sort(days.begin(),days.end());
        return QVariantMap{{"total",total},{"hits",hits},{"people",people.values()},{"dates",days},
                           {"films",films.values()},{"error",damaged(file)}};
    }));
    return request;
}
namespace {
bool plainDir(const QString &p){
    QFileInfo d(p);
    return d.isDir()&&!d.isSymLink()&&!d.isJunction()&&
        !d.canonicalFilePath().isEmpty()&&d.canonicalFilePath().compare(d.absoluteFilePath(),Qt::CaseInsensitive)==0;
}
QStringList logs(const QString &base){
    QStringList paths;
    auto collect=[&](QString dir){
        if(!plainDir(dir))return;
        for(const auto &f:QDir(dir).entryInfoList({"*.jsonl"},QDir::Files|QDir::NoSymLinks)){
            if(f.completeBaseName().size()==64&&ChatLog::valid(f.baseName().left(32))&&ChatLog::valid(f.baseName().mid(32)))
                paths<<f.absoluteFilePath();
        }
    };
    collect(base+"/chat");
    const QString movies=base+"/screenings";
    if(plainDir(movies))for(auto dir:QDir(movies).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks))
        if(plainDir(dir.absoluteFilePath())&&dir.fileName().size()==64&&ChatLog::valid(dir.fileName().left(32))&&ChatLog::valid(dir.fileName().mid(32)))
            collect(dir.absoluteFilePath()+"/chat");
    return paths;
}
}
// The ticket captures the owning log before a channel change. QML never receives a path.
int Desktop::pendingDelete(bool movie,QString id,QString archive){
    if(!ChatLog::valid(id))return 0;
    auto path=movie?room.currentChatFile():voice.currentChatFile();
    if(!archive.isEmpty()){
        if(!movie||path.isEmpty()||archive.size()!=64||!ChatLog::valid(archive.left(32))||!ChatLog::valid(archive.mid(32)))return 0;
        QFileInfo original(QFileInfo(path).absoluteDir(),archive+".jsonl");
        if(!original.isFile()||original.isSymLink())return 0;
        path=original.absoluteFilePath();
    }
    const int key=++deleteSerial;
    removals.insert(key,{path,id,movie});
    // The delegate may disappear during navigation.
    QTimer::singleShot(5400,this,[this,key]{if(removals.contains(key)&&!finishDelete(key,false))notify("未能删除本机记录");});
    return key;
}
void Desktop::finishDeletes(){
    for(int key:removals.keys())finishDelete(key,false);
}
bool Desktop::finishDelete(int token,bool undo){
    if(!removals.contains(token))return false;
    auto item=removals.take(token);
    if(undo)return true;
    const bool here=item.path==(item.movie?room.currentChatFile():voice.currentChatFile());
    if(!item.path.isEmpty()&&!changeChatFile(item.path,item.id))return false;
    if(here){
        if(item.movie)room.forgetChatLine(item.id);else voice.forgetChatLine(item.id);
    }else if(!item.movie)voice.forgetStoredLine(item.path,item.id);
    ++chatGeneration;
    return true;
}
bool Desktop::removeLocalLine(bool movie,QString id){
    return finishDelete(pendingDelete(movie,id),false);
}
bool Desktop::changeChatFile(const QString &path,const QString &id,qint64 before){
    QFileInfo info(path);
    if(info.isSymLink()||(!id.isEmpty()&&!ChatLog::valid(id)))return false;
    if(!info.exists())return true;
    if(!plainDir(info.absolutePath())||!info.isFile())return false;
    QFile src(path);QSaveFile dest(path);
    if(!src.open(QFile::ReadOnly)||!dest.open(QFile::WriteOnly))return false;
    bool found=false,overflow=false;
    const auto bytes=src.size();
    while(!src.atEnd()){
        const auto line=src.readLine(4*1024*1024);
        if(line.isEmpty())return false;
        bool partial=!line.endsWith('\n')&&!src.atEnd();
        if(!overflow&&!partial){
            auto row=QJsonDocument::fromJson(line).object();
            const auto key=row["lineId"].toString();
            auto date=QDate::fromString(row["date"].toString(),Qt::ISODate);
            auto at=row["sentAt"].toInteger();
            if(at<=0&&date.isValid())at=date.endOfDay().toMSecsSinceEpoch();
            if(ChatLog::valid(key)&&(key==id||(before>0&&at>0&&at<before))){found=true;continue;}
        }
        overflow=partial;
        if(dest.write(line)!=line.size())return false;
    }
    if(src.error()!=QFile::NoError||src.size()!=bytes)return false;
    src.close();
    if(!found){dest.cancelWriting();return true;}
    return dest.commit();
}
void Desktop::expireHistory(int days){
    if(days!=30&&days!=90)return;
    bool ok=true;
    const auto before=QDateTime::currentDateTime().addDays(-days).toMSecsSinceEpoch();
    for(auto file:logs(home))ok=changeChatFile(file,{},before)&&ok;
    voice.expireChat(before);room.expireChat(before);
    ++chatGeneration;emit historyReset();
    if(!ok)notify("部分聊天记录未能清理，请检查存储目录。");
}
void Desktop::chatPolicy(QString action,int days){
    if(action=="save"){
        voice.saveChat=room.saveChat=days!=0;prefs.setValue("chat/save",voice.saveChat);
    }else if(action=="export"){
        const auto path=days?room.currentChatFile():voice.currentChatFile();
        if(path.isEmpty()||!logs(home).contains(path)){notify("当前会话还没有已保存的记录");return;}
        const auto target=QFileDialog::getExistingDirectory(nullptr,"将当前会话的已保存记录导出到…");
        if(target.isEmpty())return;
        if(path!=(days?room.currentChatFile():voice.currentChatFile())||!logs(home).contains(path)){
            notify("会话已切换，请重试");return;
        }
        auto file=QDir(target).filePath("CineSync-"+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")+".jsonl");
        notify(QFile::copy(path,file)?"已导出本机会话副本，请妥善保管":"导出失败，请检查文件夹或重试");
        return;
    }else if(action=="folder"){
        const auto path=home+(days?"/screenings":"/chat");
        if(QDir().mkpath(path)&&plainDir(path))QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        return;
    }else if(action=="retention"&&(days==0||days==30||days==90)){
        if(days&&QMessageBox::question(nullptr,"修改保留期限",QString("将清理超过 %1 天的本机聊天记录。清理后无法恢复，继续吗？").arg(days),
           QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes){emit historyOptionsChanged();return;}
        finishDeletes();prefs.setValue("chat/retention",days);expireHistory(days);
    }else if(action=="clear"||action=="voice"||action=="room"){
        const bool all=action=="clear",movie=action=="room";
        auto path=movie?room.currentChatFile():voice.currentChatFile();
        if(!all&&path.isEmpty()){notify("请先打开对应会话");return;}
        if(QMessageBox::question(nullptr,"清空聊天记录",all?"清空这台电脑上所有语音、私信与影厅聊天记录？此操作不可撤销。":"清空当前会话的本机记录？此操作不可撤销。",
           QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
        if(!all&&path!=(movie?room.currentChatFile():voice.currentChatFile())){notify("会话已切换，请重试");return;}
        finishDeletes();bool ok=true;
        const auto files=logs(home);
        if(!all&&QFileInfo::exists(path)&&!files.contains(path)){notify("记录目录不可用，未做更改");return;}
        for(const auto &f:files)if(all||path==f)ok=QFile::remove(f)&&ok;
        if(all||movie)room.clearChatMemory();
        if(all||!movie)voice.clearChatMemory(all);
        ++chatGeneration;emit historyReset();
        notify(ok?"已清空本机记录":"部分记录未能删除，请检查存储目录。");
    }else return;
    emit historyOptionsChanged();
}
QString Desktop::lastUpdateCheck()const{
    auto channel=prefs.value("updates/channel",betaBuild()?"beta":"stable").toString();
    auto t=prefs.value("updates/last/"+channel).toLongLong();
    return t?QDateTime::fromSecsSinceEpoch(t).toString("yyyy-MM-dd HH:mm"):QStringLiteral("尚未成功检查");
}
