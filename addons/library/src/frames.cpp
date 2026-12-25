#include "frames.h"
#include "art_selection.h"
#include "library.h"
#include "archive.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QScopeGuard>
#include <QUrl>
#include <QtConcurrentRun>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {
constexpr qint64 again=14*24*3600;       // a film without a picture is tried again after this
// Keeps the folder small: the oldest pictures go first.
void prune(const QString &folder){
    const auto files=QDir(folder).entryInfoList({"*.jpg"},QDir::Files,QDir::Time);
    qint64 sum=0;
    for(const auto &file:files){
        sum+=file.size();
        if(sum>Frames::limit)QFile::remove(file.filePath());
    }
}
bool store(const QImage &picture,const QString &path){
    QSaveFile out(path);
    if(!out.open(QIODevice::WriteOnly))return false;
    // An empty file says that this film has none.
    if(!picture.isNull()){
        const auto small=picture.width()>Frames::side?picture.scaledToWidth(Frames::side,Qt::SmoothTransformation):picture;
        if(!small.save(&out,"JPG",82))return false;
    }
    return out.commit()&&!picture.isNull();
}
}
Frames::Frames(Library *owner):QObject(owner),take(episodeStill),lib(owner){
    pool.setMaxThreadCount(1);pool.setThreadPriority(QThread::LowestPriority);pool.setExpiryTimeout(5000);
    // Cards that only pass by while the page is scrolled are gone again before that.
    rest.setSingleShot(true);rest.setInterval(260);
    connect(&rest,&QTimer::timeout,this,&Frames::next);
    connect(&work,&QFutureWatcher<bool>::finished,this,[this]{
        const int ident=current;current=0;
        if(ended)return;
        if(work.result())emit ready(ident,QUrl::fromLocalFile(file).toString());
        else none<<file;
        if(!queue.isEmpty())rest.start();
    });
}
Frames::~Frames(){stop();}
void Frames::stop(){ended=true;queue.clear();rest.stop();pool.clear();work.waitForFinished();}
QString Frames::fileOf(const QVariantMap &row)const{
    if(row.value("bytes").toLongLong()<=0)return {};
    const auto sample=row.value("sample").toString();
    return lib->home+"/frames/"+pathKey((sample.isEmpty()?row.value("path").toString():sample)+"|"+row.value("bytes").toString())+".jpg";
}
Frames::Film Frames::film(int ident)const{
    const auto it=lib->viewRows.constFind(ident);
    // Of a film that is gone there may still be the picture.
    if(it==lib->viewRows.cend())return {{},fileOf(lib->past->row(ident))};
    if(it->view.value("offline").toBool()||it->view.value("bytes").toLongLong()<=1024)return {};
    return {it->view.value("path").toString(),fileOf(it->view)};
}
QString Frames::look(int ident){
    const auto one=film(ident);
    if(one.file.isEmpty()||!QFileInfo(one.file).size())return {};
    return QUrl::fromLocalFile(one.file).toString();
}
void Frames::want(int ident){
    if(ended||ident<=0||ident==current||queue.contains(ident))return;
    const auto one=film(ident);
    if(one.path.isEmpty()||none.contains(one.file))return;
    const QFileInfo kept(one.file);
    if(kept.exists()&&(kept.size()||kept.lastModified().secsTo(QDateTime::currentDateTime())<again))return;
    queue<<ident;
    if(!current)rest.start();
}
void Frames::drop(int ident){queue.removeOne(ident);}
void Frames::resume(){if(!queue.isEmpty()&&!current)rest.start();}
void Frames::next(){
    if(ended||current||queue.isEmpty()||!lib->playingPath.isEmpty()||!lib->opening.isEmpty())return;
    const int ident=queue.takeFirst();
    const auto one=film(ident);
    if(one.path.isEmpty()){resume();return;}
    QDir().mkpath(QFileInfo(one.file).path());
    current=ident;file=one.file;++opened;
    work.setFuture(QtConcurrent::run(&pool,[picture=take,one,first=!pruned]{
#ifdef Q_OS_WIN
        // Also behind everybody else at the disk.
        SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN);
        const auto back=qScopeGuard([]{SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_END);});
#endif
        if(first)prune(QFileInfo(one.file).path());
        return store(picture(one.path),one.file);
    }));
    pruned=true;
}
