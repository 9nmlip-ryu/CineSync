#include "platform_paths.h"
#include "desktop.h"
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSaveFile>
#include <QMenu>
#include <QDialogButtonBox>
#include <QListWidget>
#include <QVBoxLayout>
#include <QDesktopServices>
#include <QTimer>
#include <QRandomGenerator>
#include <QPointer>
#include <QFormLayout>
#include <QSpinBox>
#include <QComboBox>
#include <QLabel>
#include <QCryptographicHash>

namespace {
QByteArray line(const QJsonObject &obj) {
    return QJsonDocument(obj).toJson(QJsonDocument::Compact)+"\n";
}
QString taskPath(const QString &base,int id) {
    return base+"/tasks/"+QString::number(id);
}
QString formatted(qint64 n) { return QLocale().formattedDataSize(n); }
}

void Desktop::loadJobs() {
    QDir root(home+"/tasks");
    for (auto dir:root.entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks)) {
        auto id=dir.toInt();
        if (id<=0 || QString::number(id)!=dir) continue;
        QFile fp(root.filePath(dir+"/job.json"));
        if (!fp.open(QIODevice::ReadOnly)) continue;
        auto job=QJsonDocument::fromJson(fp.readAll()).object();
        if (job["id"].toInt()!=id || !QDir::isAbsolutePath(job["path"].toString())) continue;
        job["state"]=job["complete"].toBool()?"已完成":"已暂停";
        job["speed"]=job["upload"]=0;
        tasks[id]=job;
    }
}

bool Desktop::smokeTransfer() {
    const QString dest=home+"/接收";
    const QString config=taskPath(home,7);
    if (!QDir().mkdir(config) || !QDir().mkdir(dest)) return false;
    QByteArray content="CineSync";
    auto hash=QCryptographicHash::hash(content,QCryptographicHash::Sha1);
    const QByteArray meta="d4:infod6:lengthi8e4:name8:test.mkv12:piece lengthi16384e6:pieces20:"+hash+"ee";
    auto write=[](const QString &path,const QByteArray &data) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly|QIODevice::NewOnly) && f.write(data)==data.size();
    };
    if (!write(config+"/meta.torrent",meta) || !write(dest+"/test.mkv",content)) return false;
    tasks[7]={{"id",7},{"name","loopback"},{"path",dest},{"offline",true},{"selected",QJsonArray{0}}};
    startJob(7);
    return true;
}
QVariantList Desktop::jobs() const {
    QVariantList rows;
    for (auto id:tasks.keys()) {
        auto j=tasks.value(id);
        QString name=j["name"].toString();
        if (!name.contains(taskQuery,Qt::CaseInsensitive)) continue;
        const qint64 size=j["size"].toInteger(),received=j["received"].toInteger();
        double fraction=size?qBound(0.,double(received)/size,1.):0.;
        QString sub=j["state"].toString()+"   ·   "+QString::number(fraction*100,'f',1)+"%   ·   "+formatted(received)+" / "+formatted(size);
        QString rates="↓ "+formatted(j["speed"].toInteger())+"/s     ↑ "+formatted(j["upload"].toInteger())+"/s";
        rows<<QVariantMap{{"ident",id},{"title",name},{"sub",sub},{"detail",rates},
                          {"fraction",fraction},{"badge","BT"},{"poster",""}};
    }
    return rows;
}
void Desktop::saveJob(int id) {
    QSaveFile fp(taskPath(home,id)+"/job.json");
    auto bytes=line(tasks.value(id));
    if (!fp.open(QIODevice::WriteOnly) || fp.write(bytes)!=bytes.size() || !fp.commit())
        notify("未能保存任务状态，请检查磁盘空间");
}
void Desktop::addJob(bool magnet,QString source) {
    if (!enabled()) return;
    if (magnet) {
        if(source.isEmpty())source=QInputDialog::getText(nullptr,"添加磁力链接","magnet:?xt=urn:…").trimmed();
        if (source.isEmpty()) return;
        if (!source.startsWith("magnet:?",Qt::CaseInsensitive) || !source.contains("xt=urn:bt") || source.size()>8192) {
            QMessageBox::warning(nullptr,"下载管理","磁力链接无效");
            return;
        }
    } else {
        if(source.isEmpty())source=QFileDialog::getOpenFileName(nullptr,"添加种子",{},"种子文件 (*.torrent)");
        if (source.isEmpty()) return;
        if (QFileInfo(source).size()>16*1024*1024) {
            QMessageBox::warning(nullptr,"下载管理","请选择小于 16 MiB 的种子");
            return;
        }
    }
    auto parent=QFileDialog::getExistingDirectory(nullptr,"选择下载位置，将创建独立文件夹",prefs.value("saveDir").toString());
    if (parent.isEmpty()) return;
    QString custom;
    if(installed("organize")){
        auto answer=QMessageBox::question(nullptr,"完成后整理","为本次任务单独指定入库目录？选择“否”沿用作品、分类和全局规则。",QMessageBox::Yes|QMessageBox::No|QMessageBox::Cancel,QMessageBox::No);
        if(answer==QMessageBox::Cancel)return;
        if(answer==QMessageBox::Yes){
            custom=QFileDialog::getExistingDirectory(nullptr,"选择本次任务的入库目录");
            if(custom.isEmpty())return;
        }
    }
    prefs.setValue("saveDir",parent);
    int id=QRandomGenerator::global()->bounded(1,2000000000);
    const auto config=taskPath(home,id);
    const auto target=QFileInfo(parent).canonicalFilePath()+"/CineSync-"+QString::number(id);
    if (!QDir().mkdir(config) || !QDir().mkdir(target) ||
            !QFile(target+"/.cinesync-incomplete").open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
        QMessageBox::warning(nullptr,"下载管理","无法创建独立的下载目录");
        return;
    }
    if (magnet) {
        QFile dest(config+"/magnet.txt");
        if (!dest.open(QIODevice::WriteOnly|QIODevice::NewOnly) || dest.write(source.toUtf8())<0) return;
    } else if (!QFile::copy(source,config+"/meta.torrent")) {
        QMessageBox::warning(nullptr,"下载管理","读取种子失败");
        return;
    }
    tasks[id]={{"name",magnet?QString("磁力任务"):QFileInfo(source).completeBaseName()},
               {"path",target},{"state","已暂停"},{"id",id},{"seed",false},{"complete",false}};
    tasks[id]["target"]=custom;
    saveJob(id);
    startJob(id);
    emit openDownloads();
}
QJsonObject transferLimits(QSettings &prefs,QJsonObject job,int count,bool busy){
    QJsonObject out;
    int policy=busy?prefs.value("bt/policy",0).toInt():0;
    out["hold"]=policy==2;
    auto smaller=[](int x,int y){return x&&y?qMin(x,y):qMax(x,y);};
    for(QString k:{"down","up"}){
        int global=qBound(0,prefs.value(k,0).toInt(),1000000);
        if(policy==1)global=smaller(global,qBound(1,prefs.value("bt/"+k,k=="down"?1024:128).toInt(),1000000));
        int allowed=smaller(global*1024/qMax(1,count),qBound(0,job[k+"Cap"].toInt(),1000000)*1024);
        out[k]=allowed;
    }
    return out;
}
void Desktop::applyLimits(){
    for(auto i=workers.cbegin();i!=workers.cend();++i)
        i.value()->write(line(transferLimits(prefs,tasks.value(i.key()),workers.size(),room.online()||voice.online())));
}
void Desktop::downloadSettings(int id){
    if(id&&!tasks.contains(id))return;
    QDialog d;d.setWindowTitle(id?"任务限速":"下载限速与联机策略");d.setMinimumWidth(390);
    QFormLayout form(&d);
    form.addRow(new QLabel(id?"0 表示只遵守全局限速。":"0 表示不限速。全局带宽由活动任务均分。"));
    auto number=[&](QString label,int value,int min=0){
        auto field=new QSpinBox;field->setRange(min,1000000);field->setValue(value);field->setSuffix(" KiB/s");form.addRow(label,field);return field;
    };
    auto down=number("下载",id?tasks[id]["downCap"].toInt():prefs.value("down").toInt());
    auto up=number("上传",id?tasks[id]["upCap"].toInt():prefs.value("up").toInt());
    QComboBox *policy=nullptr;QSpinBox *quietDown=nullptr,*quietUp=nullptr;
    if(!id){
        policy=new QComboBox;policy->addItems({"照常下载","限制带宽","暂停传输"});
        policy->setCurrentIndex(prefs.value("bt/policy",0).toInt());form.addRow("通话或观影时",policy);
        quietDown=number("联机下载上限",prefs.value("bt/down",1024).toInt(),1);
        quietUp=number("联机上传上限",prefs.value("bt/up",128).toInt(),1);
        auto sync=[=]{quietDown->setEnabled(policy->currentIndex()==1);quietUp->setEnabled(policy->currentIndex()==1);};
        connect(policy,&QComboBox::currentIndexChanged,&d,sync);sync();
        form.addRow(new QLabel("结束最后一个连接时恢复。手动暂停的任务保持暂停。"));
    }
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    form.addRow(buttons);connect(buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    if(!d.exec())return;
    if(!id){
        prefs.setValue("down",down->value());prefs.setValue("up",up->value());
        prefs.setValue("bt/policy",policy->currentIndex());
        prefs.setValue("bt/down",quietDown->value());prefs.setValue("bt/up",quietUp->value());
    }else if(tasks.contains(id)){
        tasks[id]["downCap"]=down->value();tasks[id]["upCap"]=up->value();saveJob(id);
    }
    applyLimits();emit downloadsChanged();
}
void Desktop::completeDownload(int id){
    auto &j=tasks[id];auto path=j["path"].toString();
    auto marker=path+"/.cinesync-incomplete";
    if(QFileInfo::exists(marker)&&!QFile::remove(marker)){j["state"]="无法解除未完成标记";return;}
    if(quitting)return;
    if(!j["organized"].toBool()&&installed("organize")){
        pendingRoots<<path;pendingRoots.removeDuplicates();prefs.setValue("sort/pending",pendingRoots);
    }
    saveRoot(path);
}
void Desktop::chooseFiles(int id,QVariantList files) {
    if (quitting || !workers.contains(id)) return;
    QPointer<QProcess> process=workers[id];
    QDialog dlg;
    dlg.setWindowTitle("选择下载文件");
    dlg.resize(560,420);
    auto layout=new QVBoxLayout(&dlg);
    auto list=new QListWidget(&dlg);
    layout->addWidget(list);
    for (auto &entry:files) {
        auto data=entry.toList();
        if (data.size()!=3) continue;
        auto item=new QListWidgetItem(data[1].toString()+"    ·    "+formatted(data[2].toLongLong()),list);
        item->setData(Qt::UserRole,data[0]);
        item->setCheckState(Qt::Checked);
    }
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dlg);
    layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
    QJsonArray selected;
    if (dlg.exec()==QDialog::Accepted) {
        for (int i=0;i<list->count();++i)
            if (list->item(i)->checkState()==Qt::Checked) selected.append(list->item(i)->data(Qt::UserRole).toInt());
    }
    if (!process || workers.value(id)!=process) return;
    if (selected.isEmpty()) { stopJob(id); return; }
    tasks[id]["selected"]=selected;
    saveJob(id);
    process->write(line({{"selected",selected}}));
}
void Desktop::readJob(int id) {
    auto p=workers.value(id);
    while (p && p->canReadLine()) {
        auto m=QJsonDocument::fromJson(p->readLine()).object();
        auto &j=tasks[id];
        if (m.contains("files")) {
            auto data=m["files"].toArray().toVariantList();
            QTimer::singleShot(0,this,[this,id,data]{chooseFiles(id,data);});
        } else if (m.contains("error")) j["state"]="错误 · "+m["error"].toString();
        else if(m["verified"].toBool()){j["complete"]=true;j["verify"]=false;completeDownload(id);saveJob(id);}
        else if (m.contains("stopped")) j["complete"]=m["complete"];
        else for (QString key:{"state","speed","upload","received","size","name"})
            if (m.contains(key)) j[key]=m[key];
    }
    emit downloadsChanged();
}
void Desktop::stopJob(int id) {
    if (auto p=workers.value(id)) p->write(line({{"stop",true}}));
}
void Desktop::startJob(int id) {
    if (workers.contains(id) || !tasks.contains(id) || quitting) return;
    if (workers.size()>=3) {
        QMessageBox::information(nullptr,"下载管理","已有 3 个活动任务。暂停其中一个即可继续。");
        return;
    }
    auto &j=tasks[id];
    const auto path=j["path"].toString();
    if (!QFileInfo(path).isDir() || QFileInfo(path).canonicalFilePath().compare(path,Qt::CaseInsensitive)!=0 ||
        !QFile(path+"/.cinesync-incomplete").open(QIODevice::WriteOnly|QIODevice::Append)) {
        j["state"]="目录不可用";
        emit downloadsChanged();
        return;
    }
    j["state"]="启动中";
    j["complete"]=false;
    saveJob(id);
    auto p=new QProcess(this);
    workers[id]=p;
    connect(p,&QProcess::readyReadStandardOutput,this,[this,id]{readJob(id);});
    auto finish=[this,id,p,path](int code){
        if (workers.value(id)!=p) return;
        readJob(id);
        workers.remove(id);
        p->deleteLater();
        auto &j=tasks[id];
        if (!code && j["complete"].toBool()) {
            j["state"]="已完成";
            j["verify"]=false;
            if(QFileInfo::exists(path+"/.cinesync-incomplete"))completeDownload(id);
        } else if (!code) j["state"]="已暂停";
        else if (!j["state"].toString().startsWith("错误")) j["state"]="下载进程异常退出，可重试";
        j["speed"]=0;
        j["upload"]=0;
        saveJob(id);
        if (!quitting) { applyLimits(); emit downloadsChanged(); }
    };
    connect(p,&QProcess::finished,this,[finish](int code,QProcess::ExitStatus){finish(code);});
    connect(p,&QProcess::errorOccurred,this,[finish](QProcess::ProcessError err){
        if (err==QProcess::FailedToStart) finish(1);
    });
    auto config=j;
    config["config"]=taskPath(home,id);
    const auto rates=transferLimits(prefs,j,workers.size(),room.online()||voice.online());
    for(auto it=rates.begin();it!=rates.end();++it)config[it.key()]=it.value();
    p->start(helper+platform::worker,QStringList{});
    p->write(line(config));
    applyLimits();
    emit downloadsChanged();
}
void Desktop::jobMenu(int id) {
    if (!tasks.contains(id)) return;
    QMenu menu;
    const bool active=workers.contains(id);
    auto resume=menu.addAction(active?"暂停 / 停止做种":tasks[id]["complete"].toBool()?"开始做种":"继续下载");
    auto cap=menu.addAction("任务下载与上传限速…");
    auto verify=menu.addAction("重新校验");
    auto folder=menu.addAction("打开保存目录");
    auto target=menu.addAction("指定本次任务的整理目录…");
    target->setVisible(installed("organize"));
    auto remove=menu.addAction("移除任务，保留文件");
    verify->setEnabled(!active);
    remove->setEnabled(!active);
    auto item=menu.exec(QCursor::pos());
    if (!item || workers.contains(id)!=active) return;
    if(item==cap)downloadSettings(id);
    else if (item==resume && active) stopJob(id);
    else if (item==target) {
        auto dest=QFileDialog::getExistingDirectory(nullptr,"整理到");
        if(dest.isEmpty())return;
        tasks[id]["target"]=dest;tasks[id]["organized"]=false;saveJob(id);
        if(tasks[id]["complete"].toBool()){pendingRoots<<tasks[id]["path"].toString();prefs.setValue("sort/pending",pendingRoots);scan();}
    }
    else if (item==folder) QDesktopServices::openUrl(QUrl::fromLocalFile(tasks[id]["path"].toString()));
    else if (item==remove) {
        if (QFile::rename(taskPath(home,id)+"/job.json",taskPath(home,id)+"/removed.json")) {
            tasks.remove(id);
            emit downloadsChanged();
        }
    } else if (item==verify || item==resume) {
        auto &j=tasks[id];
        j["seed"]=item==resume && (j["complete"].toBool() || j["seed"].toBool());
        j["verify"]=item==verify || j["complete"].toBool();
        startJob(id);
    }
}
