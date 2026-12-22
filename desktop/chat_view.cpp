#include "desktop.h"
#include "chatlog.h"
#include <QtConcurrent>
#include <QSaveFile>
#include <QDirIterator>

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
    const int request=++chatRequest;
    auto watcher=new QFutureWatcher<QVariantMap>(this);
    const QVariantList live=archive.isEmpty()?(movie?room.messages():voice.messages()):QVariantList();
    connect(watcher,&QFutureWatcherBase::finished,this,[=,this]{
        watcher->deleteLater();
        if(scope==(movie?room.currentChatFile():voice.currentChatFile()))emit foundChat(request,watcher->result());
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
            if(++total<=qBound(1,limit,10000)){row.remove("image");hits<<row;}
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
// Called only after the local undo interval. A log can contain many snapshots
// of the same message (reactions). Preserve all unrelated bytes verbatim.
bool Desktop::removeLocalLine(bool movie,QString id){
    const auto path=movie?room.currentChatFile():voice.currentChatFile();
    if(!ChatLog::valid(id)||path.isEmpty()||QFileInfo(path).isSymLink())return false;
    QFile src(path);QSaveFile dest(path);
    if(!src.open(QFile::ReadOnly)||!dest.open(QFile::WriteOnly))return false;
    bool found=false;
    const auto bytes=src.size();
    while(!src.atEnd()){
        const auto line=src.readLine(131072);
        auto key=QJsonDocument::fromJson(line).object()["lineId"].toString();
        if(!ChatLog::valid(key)||!line.endsWith('\n'))return false;
        if(key==id){found=true;continue;}
        if(dest.write(line)!=line.size())return false;
    }
    if(!found||src.error()!=QFile::NoError||src.size()!=bytes)return false;
    src.close();
    if(!dest.commit())return false;
    if(movie)room.forgetChatLine(id);else voice.forgetChatLine(id);
    return true;
}
