#include "desktop.h"
#include <QtConcurrentRun>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QEventLoop>
#include <QProcess>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QTreeWidget>

namespace {
QString display(const QString &path){return QDir::toNativeSeparators(path);}
QString sizeText(qint64 bytes){return QLocale().formattedDataSize(bytes);}
bool within(const QString &path,const QString &root){
    if(root.isEmpty())return false;
    return !path.compare(root,Qt::CaseInsensitive)||path.startsWith(root.endsWith('/')?root:root+"/",Qt::CaseInsensitive);
}
bool validFolder(const QString &path){
    QFileInfo f(path);
    return f.isAbsolute()&&f.isDir()&&!f.isSymLink()&&!f.isJunction()&&f.isReadable()
        &&!path.compare(f.canonicalFilePath(),Qt::CaseInsensitive)
        &&!path.split('/').contains(".CineSync-Downloads",Qt::CaseInsensitive);
}
bool confirmMatch(QWidget *parent,QVariantMap &r,bool &group){
    QDialog d(parent);d.setWindowTitle("修正识别");d.setMinimumWidth(440);
    QFormLayout form(&d);
    auto name=new QLineEdit(r["displayTitle"].toString());form.addRow("作品名称",name);
    auto type=new QComboBox;type->addItems(categories);type->setCurrentText(r["category"].toString());form.addRow("分类",type);
    auto episode=new QLineEdit(r["ep"].toString());episode->setPlaceholderText("例如 S01E03，电影可留空");form.addRow("季集",episode);
    auto all=new QCheckBox("同时修改本组其他文件的作品名称和分类");form.addRow(all);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    form.addRow(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&d,[&]{
        auto ep=episode->text().trimmed().toUpper();
        if(cleanName(name->text()).isEmpty()||(!ep.isEmpty()&&!QRegularExpression("^S[0-9]{2}E[0-9]{2,4}$").match(ep).hasMatch())){
            QMessageBox::warning(&d,"修正识别","请检查作品名称及季集格式");return;
        }
        r["work"]=r["displayTitle"]=name->text().trimmed();r["category"]=type->currentText();r["ep"]=ep;
        r["corrected"]=true;group=all->isChecked();d.accept();
    });
    QObject::connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    return d.exec()==QDialog::Accepted;
}
}

bool Desktop::fileInUse(const QString &path,bool allowSeed)const{
    if(quitting||watcher.isRunning()||!path.compare(room.activePlayer().path,Qt::CaseInsensitive)||filingActive||!waiting.isEmpty()||
       !path.compare(playingPath,Qt::CaseInsensitive)||!path.compare(opening["path"].toString(),Qt::CaseInsensitive))return true;
    return downloadInUse(path)&&!(allowSeed&&seedingJob(path));
}

void Desktop::deleteLocal(const QVariantMap &row,bool permanent){
    const auto path=row["path"].toString();
    auto refuse=[&](QString reason){notify(reason);emit toast(reason,false);};
    const auto video=fileStamp(path);
    if(!video.links||video.bytes!=row["bytes"].toLongLong()||video.modified!=row["modified"].toLongLong()||
       (row.contains("scanInode")&&(video.inode!=row["scanInode"].toULongLong()||video.volume!=row["scanVolume"].toULongLong()))){
        refuse("文件已改变，请重新扫描");return;
    }
    QDialog d;d.setWindowTitle(permanent?"彻底删除选中文件":"移至回收站");d.resize(720,370);
    QVBoxLayout layout(&d);
    layout.addWidget(new QLabel("仅处理选中文件及下方列出的对应缓存，保留下载历史和其他版本。"));
    auto list=new QTreeWidget;list->setRootIsDecorated(false);list->setHeaderLabels({"文件路径","大小"});layout.addWidget(list);
    list->header()->setStretchLastSection(false);list->header()->setSectionResizeMode(0,QHeaderView::Stretch);
    list->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);list->setTextElideMode(Qt::ElideMiddle);
    QMap<QString,FileStamp> before;
    QMap<QString,QString> pairs;
    QSet<QString> uncertain;
    QMap<QString,int> seeds;
    auto add=[&](const QString &file,FileStamp stamp){
        if(!stamp.links)return;
        bool unknown=false;
        const auto cache=pairedCache(file,&unknown);
        if(unknown)uncertain.insert(file);
        before.insert(file,stamp);seeds[file]=seedingJob(file);
        auto item=new QTreeWidgetItem(list,{display(file),sizeText(stamp.bytes)});
        item->setToolTip(0,display(file));item->setData(0,Qt::UserRole,file);
        item->setCheckState(0,file==path?Qt::Checked:Qt::Unchecked);
        if(file==path)item->setFlags(item->flags()&~Qt::ItemIsUserCheckable);
        if(!cache.isEmpty()){
            pairs[file]=cache;before[cache]=fileStamp(cache);seeds[cache]=seedingJob(cache);
            auto child=new QTreeWidgetItem(item,{"下载缓存  "+display(cache),sizeText(before[cache].bytes)});
            child->setToolTip(0,display(cache));item->setExpanded(true);
        }
    };
    add(path,video);
    if(permanent)for(const auto &file:relatedFiles(path))add(file,fileStamp(file));
    list->setItemsExpandable(false);
    auto selected=[&]{
        QStringList files;
        for(int i=0;i<list->topLevelItemCount();++i){
            auto item=list->topLevelItem(i);
            if(item->checkState(0)!=Qt::Checked)continue;
            const auto f=item->data(0,Qt::UserRole).toString();
            files<<f;
            if(pairs.contains(f))files<<pairs.value(f);
        }
        return files;
    };
    auto summary=[&]{
        const auto files=selected();
        QMap<QPair<quint64,quint64>,int> counts;
        bool stop=false,unknown=false;int caches=0;
        qint64 freed=0;
        for(const auto &f:files){
            const auto stamp=before.value(f);
            if(++counts[{stamp.volume,stamp.inode}]==stamp.links)freed+=stamp.bytes;
            stop|=seeds.value(f)>0;unknown|=uncertain.contains(f);
            if(pairs.contains(f))++caches;
        }
        QString text=QString("含 %1 个对应下载缓存。").arg(caches);
        if(stop)text+="确认后将停止相关任务做种。";
        if(unknown)text+="无法确认归属的缓存将保留。";
        return text+(permanent?"跳过回收站，预计释放 "+sizeText(freed)+"（同一文件的硬链接只计算一次）。":
                                 QString("清空回收站后才会释放空间。"));
    };
    for(const auto &f:selected())if(fileInUse(f,true)){refuse("文件正在使用或下载中，请稍后重试");return;}
    if(permanent){
        auto label=new QLabel;label->setWordWrap(true);layout.addWidget(label);
        auto update=[&]{label->setText(summary());};
        connect(list,&QTreeWidget::itemChanged,&d,update);update();
        auto buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
        auto next=buttons->addButton("继续删除…",QDialogButtonBox::DestructiveRole);
        buttons->button(QDialogButtonBox::Cancel)->setDefault(true);layout.addWidget(buttons);
        connect(next,&QPushButton::clicked,&d,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
        if(!d.exec()||quitting)return;
    }
    const auto files=selected();
    QStringList paths;
    const auto caches=pairs.values();
    for(const auto &file:files)paths<<(caches.contains(file)?"下载缓存  ":"")+display(file);
    QMessageBox box(permanent?QMessageBox::Warning:QMessageBox::Question,permanent?"最后确认":"回收选中的版本",{},QMessageBox::Cancel);
    box.setTextFormat(Qt::PlainText);
    box.setText((permanent?QString("永久删除以下文件？此操作无法撤销。"):QString("将以下文件移至回收站？字幕和其他版本会保留。"))+
                "\n"+summary()+"\n\n"+paths.join("\n"));
    auto confirm=box.addButton(permanent?"彻底删除":"移至回收站",QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);box.exec();
    if(box.clickedButton()!=confirm||quitting)return;
    auto valid=[&](bool allowSeed){
        if(quitting)return false;
        for(const auto &f:files){
            if(fileInUse(f,allowSeed)||!before.value(f).links||fileStamp(f)!=before.value(f)||
               (seedingJob(f)&&seedingJob(f)!=seeds.value(f)))return false;
            if(pairs.contains(f)&&pairedCache(f)!=pairs.value(f))return false;
        }
        return true;
    };
    if(!valid(true)){refuse("文件或下载任务已改变，已取消删除");return;}
    for(const auto &f:files){
        const int id=seeds.value(f);
        if(!id||!workers.contains(id))continue;
        QEventLoop loop;
        connect(workers.value(id),&QProcess::finished,&loop,&QEventLoop::quit);
        QTimer::singleShot(5500,&loop,&QEventLoop::quit);
        stopWorker(id);
        if(workers.contains(id))loop.exec(QEventLoop::ExcludeUserInputEvents);
        if(workers.contains(id)||quitting){refuse("未能停止做种，已取消删除");return;}
    }
    if(!valid(false)){refuse("文件已改变或正在使用，已取消删除");return;}
    int count=0;
    for(const auto &f:files){
        const auto stamp=before.value(f);
        if(fileStamp(f)!=stamp||!(permanent?QFile::remove(f):QFile::moveToTrash(f))){
            refuse(QString("已处理 %1 个文件，无法处理 %2，已停止").arg(count).arg(display(f)));break;
        }
        ++count;
        // Unlink reduces nlink. Moving into the recycle bin can keep it intact.
        for(auto it=before.begin();it!=before.end();++it)if(it.value()==stamp&&stamp.links>1){
            if(permanent||fileStamp(it.key()).links==stamp.links-1)--it.value().links;
        }
    }
    if(count==files.size())emit toast(QString(permanent?"已彻底删除 %1 个文件":"已将 %1 个文件移至回收站").arg(count),true);
    if(count)localVideoDeleted(count>1&&pairs.contains(path)?pairs.value(path):path);
}

void Desktop::migrationWizard(){
    QDialog setup;setup.setWindowTitle("扫描与迁移");setup.resize(600,340);
    QFormLayout form(&setup);
    auto src=folderField(form,"搜索目录",{});src->setObjectName("migrationSource");
    src->setPlaceholderText("选择已下载完成的视频目录");
    const auto defaultRoot=prefs.value("sort/default").toString();
    auto dst=folderField(form,"目标目录",defaultRoot);dst->setObjectName("migrationTarget");
    dst->setPlaceholderText("选择现有的媒体库目录");
    auto mode=new QComboBox;mode->setObjectName("migrationMode");
    mode->addItems({"移动到媒体库","硬链接，保留原文件（同卷）","校验复制，保留原文件"});
    form.addRow("整理方式",mode);
    auto recursive=new QCheckBox("扫描子目录");recursive->setChecked(true);form.addRow(recursive);
    auto extras=new QCheckBox("同时整理同名字幕和外挂音轨");extras->setChecked(true);form.addRow(extras);
    auto persist=new QCheckBox("将目标设为后续下载和整理的媒体库目录");
    persist->setChecked(defaultRoot.isEmpty());form.addRow(persist);
    auto hint=new QLabel("保留全部原始文件名。仍需做种时请选择硬链接或复制。搜索目录不会加入长期监控，确认计划前不会移动文件。");
    hint->setWordWrap(true);form.addRow(hint);
    auto start=new QDialogButtonBox(QDialogButtonBox::Cancel);
    start->addButton("开始扫描",QDialogButtonBox::AcceptRole);form.addRow(start);
    connect(start,&QDialogButtonBox::rejected,&setup,&QDialog::reject);
    QString source,target;
    connect(start,&QDialogButtonBox::accepted,&setup,[&]{
        source=QDir::cleanPath(QDir::fromNativeSeparators(src->text().trimmed()));
        target=QDir::cleanPath(QDir::fromNativeSeparators(dst->text().trimmed()));
        if(!validFolder(source)||!validFolder(target)||!QFileInfo(target).isWritable()){
            QMessageBox::warning(&setup,"目录不可用","请选择有效的搜索目录和可写的目标目录，避开链接和下载缓存。");return;
        }
        if(within(target,source)||within(source,target)||within(target,prefs.value("sort/watch").toString())){
            QMessageBox::warning(&setup,"目录冲突","搜索目录与目标目录不能相同或互相包含，目标也不能位于监控源目录中。");return;
        }
        setup.accept();
    });
    if(!setup.exec()||quitting)return;
    auto abort=std::make_shared<std::atomic_bool>(false);
    QProgressDialog busy("正在读取影片、季集和文件信息…","取消",0,0);
    busy.setWindowTitle("扫描外部目录");busy.setMinimumDuration(0);
    QFutureWatcher<ScanResult> pending;
    connect(&pending,&QFutureWatcher<ScanResult>::finished,&busy,&QDialog::accept);
    connect(&busy,&QProgressDialog::canceled,&busy,[&]{abort->store(true);busy.reject();});
    pending.setFuture(QtConcurrent::run(scanForImport,source,recursive->isChecked(),abort));
    if(!busy.exec()||abort->load()||quitting){abort->store(true);return;}
    auto scanResult=pending.result();
    indexTitles(scanResult.rows);
    if(!scanResult.error.isEmpty()||scanResult.rows.isEmpty()){
        QMessageBox::information(nullptr,"扫描与迁移",scanResult.error.isEmpty()?"没有找到可迁移的完整视频文件":scanResult.error);return;
    }
    const auto method=QStringList{"move","link","copy"}.at(mode->currentIndex());
    const auto pattern=prefs.value("sort/folder","{类型}/{片名}/{季度}").toString();
    const auto reserve=prefs.value("sort/reserve",0).toLongLong()*1024*1024*1024;
    QHash<QString,int> existing;
    QMultiHash<QString,QString> samples;
    for(const auto &v:library){
        const auto r=v.toMap();existing.insert(r["path"].toString(),r["ident"].toInt());
        samples.insert(r["sample"].toString(),r["path"].toString());
    }
    QList<QVariantMap> rows;
    for(const auto &v:scanResult.rows){
        auto r=v.toMap();const auto path=r["path"].toString();
        r["ident"]=existing.value(path);r=decorate(r);
        const auto sample=r["sample"].toString();
        for(const auto &other:samples.values(sample))if(other!=path){r["similar"]=other;break;}
        samples.insert(sample,path);
        rows<<r;
    }
    QDialog box;box.setWindowTitle("迁移计划");box.resize(1010,645);
    QVBoxLayout layout(&box);
    auto route=new QLabel;route->setTextFormat(Qt::PlainText);route->setWordWrap(true);
    route->setText(display(source)+"  →  "+display(target)+"    ·    "+mode->currentText()+"    ·    文件名保持原样");
    layout.addWidget(route);
    auto bar=new QHBoxLayout;auto summary=new QLabel;bar->addWidget(summary,1);
    auto filter=new QComboBox;filter->addItems({"全部文件","可迁移","待确认","冲突或跳过","疑似重复"});bar->addWidget(filter);
    auto change=new QPushButton("修正识别…");bar->addWidget(change);layout.addLayout(bar);
    auto tree=new QTreeWidget;tree->setObjectName("migrationPlan");
    tree->setHeaderLabels({"作品 / 原文件","目标目录","大小","状态"});
    tree->setTextElideMode(Qt::ElideMiddle);tree->setUniformRowHeights(true);tree->setAlternatingRowColors(true);
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);tree->header()->setSectionResizeMode(1,QHeaderView::Stretch);
    tree->setColumnWidth(2,106);tree->setColumnWidth(3,210);layout.addWidget(tree,1);
    auto details=new QPlainTextEdit;details->setReadOnly(true);details->setMaximumHeight(120);
    details->setPlaceholderText("选中一项，核对视频和关联文件的完整路径");layout.addWidget(details);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto submit=buttons->addButton("确认迁移",QDialogButtonBox::AcceptRole);
    submit->setObjectName("commitMigration");buttons->button(QDialogButtonBox::Cancel)->setDefault(true);layout.addWidget(buttons);
    QList<Filing> plans;
    QList<QTreeWidgetItem*> items;
    QHash<QString,bool> choices;
    auto selected=[&]{
        QList<Filing> out;
        for(int i=0;i<items.size();++i)if(plans[i].error.isEmpty()&&items[i]->checkState(0)==Qt::Checked)out<<plans[i];
        return out;
    };
    auto update=[&]{
        int count=0; qint64 total=0,needed=0;
        for(int i=0;i<items.size();++i){
            auto &j=plans[i];
            if(!j.error.isEmpty())continue;
            choices[j.source]=items[i]->checkState(0)==Qt::Checked;
            if(!choices[j.source])continue;
            ++count;
            for(const auto &stamp:j.stamps){
                total+=stamp.bytes;
                if(j.mode=="copy"||(j.mode=="move"&&!j.sameVolume))needed+=stamp.bytes;
            }
        }
        const bool space=needed==0||QStorageInfo(target).bytesAvailable()>=needed+reserve;
        summary->setText(QString("共 %1 项  ·  已选 %2  ·  %3  ·  需额外空间 %4%5")
            .arg(rows.size()).arg(count).arg(sizeText(total),sizeText(needed),space?"":"  ·  空间不足"));
        submit->setEnabled(count&&space);
    };
    auto showFilter=[&]{
        for(auto item:items)item->setHidden(filter->currentIndex()&&item->data(3,Qt::UserRole).toInt()!=filter->currentIndex());
        for(int i=0;i<tree->topLevelItemCount();++i){
            auto g=tree->topLevelItem(i);bool visible=false;
            for(int k=0;k<g->childCount();++k)if(!g->child(k)->isHidden()){visible=true;break;}
            g->setHidden(!visible);
        }
    };
    auto index=[&]{
        auto item=tree->currentItem();
        return item&&item->parent()?item->data(0,Qt::UserRole).toInt():-1;
    };
    auto showDetail=[&]{
        const int i=index();change->setEnabled(i>=0);details->clear();
        if(i<0)return;
        QStringList text;const auto &j=plans[i];
        if(!j.error.isEmpty())text<<j.error;
        if(rows[i].contains("similar"))text<<"抽样相同，请核对  "+display(rows[i]["similar"].toString());
        if(j.from.isEmpty())text<<display(j.source);
        for(int n=0;n<j.from.size();++n)text<<display(j.from[n])+"\n    →  "+display(j.to[n]);
        details->setPlainText(text.join("\n"));
    };
    auto populate=[&](int focus){
        QSignalBlocker block(tree);
        tree->clear();items.clear();plans.clear();
        QMap<QString,QTreeWidgetItem*> groups;
        QSet<QString> reserved;
        for(int i=0;i<rows.size();++i){
            const auto &r=rows[i];
            auto j=planFiling(r,target,pattern,"{原名}",method,extras->isChecked());
            j.reserve=reserve;j.migration=r;j.error=planBlock(j);
            if(j.error.isEmpty()&&(j.stamps.first().bytes!=j.bytes||j.stamps.first().modified!=j.mtime))
                j.error="扫描后文件已变化";
            if(j.error.isEmpty()){
                for(const auto &file:j.to)if(reserved.contains(file.toCaseFolded()))j.error="计划内同名冲突";
                if(j.error.isEmpty())for(const auto &file:j.to)reserved.insert(file.toCaseFolded());
            }
            plans<<j;
            const QString name=r["displayTitle"].toString();
            const QString group=r["category"].toString()+"  ·  "+name+"  "+r["year"].toString();
            if(!groups.contains(group)){
                auto head=new QTreeWidgetItem(tree,{group});
                head->setFlags(head->flags()|Qt::ItemIsAutoTristate|Qt::ItemIsUserCheckable);
                head->setExpanded(true);groups[group]=head;
            }
            const bool uncertain=!r["corrected"].toBool()&&(name.isEmpty()||
                QRegularExpression("^(?:unknown|movie|video|sample|未命名|未知|[0-9._ -]+)$",QRegularExpression::CaseInsensitiveOption).match(name.trimmed()).hasMatch());
            const int state=!j.error.isEmpty()?3:r.contains("similar")?4:uncertain?2:1;
            auto status=state==3?j.error:state==4?QString("疑似重复"):state==2?QString("待确认"):QString("可迁移");
            if(j.from.size()>1)status+=QString("  + %1 附件").arg(j.from.size()-1);
            auto item=new QTreeWidgetItem(groups[group],{QFileInfo(j.source).fileName(),
                j.target.isEmpty()?QString():display(QFileInfo(j.target).absolutePath()),sizeText(j.bytes),status});
            items<<item;item->setData(0,Qt::UserRole,i);item->setData(3,Qt::UserRole,state);
            item->setToolTip(0,display(j.source));item->setToolTip(1,display(j.target));item->setToolTip(3,status);
            if(state!=3)item->setCheckState(0,choices.value(j.source,state==1)?Qt::Checked:Qt::Unchecked);
            else item->setFlags(item->flags()&~Qt::ItemIsUserCheckable);
        }
        showFilter();
        if(focus>=0&&focus<items.size())tree->setCurrentItem(items[focus]);
        showDetail();update();
    };
    connect(tree,&QTreeWidget::itemChanged,&box,update);
    connect(tree,&QTreeWidget::currentItemChanged,&box,showDetail);
    connect(filter,&QComboBox::currentIndexChanged,&box,showFilter);
    connect(change,&QPushButton::clicked,&box,[&]{
        int i=index();if(i<0)return;
        auto group=items[i]->parent();bool all=false;
        if(!confirmMatch(&box,rows[i],all))return;
        if(all)for(int n=0;n<items.size();++n)if(items[n]->parent()==group){
            for(const auto key:{"work","displayTitle","category","corrected"})rows[n][key]=rows[i][key];
        }
        filter->setCurrentIndex(0);populate(i);
    });
    connect(tree,&QTreeWidget::itemDoubleClicked,&box,[&]{if(index()>=0)change->click();});
    connect(buttons,&QDialogButtonBox::rejected,&box,&QDialog::reject);
    connect(submit,&QPushButton::clicked,&box,[&]{
        if(quitting||!validFolder(target)||!validFolder(source)){box.reject();return;}
        for(const auto &j:selected()){
            if(!planBlock(j).isEmpty()){QMessageBox::warning(&box,"任务占用","请关闭相关播放或下载，重新预览。");return;}
            for(int i=0;i<j.from.size();++i){
                if(fileStamp(j.from[i])!=j.stamps[i]||QFileInfo::exists(j.to[i])||QFileInfo(j.to[i]).isSymLink()){
                    QMessageBox::warning(&box,"计划失效","文件或目标已变化，请重新扫描。\n"+display(j.from[i]));return;
                }
            }
        }
        box.accept();
    });
    populate(0);
    if(!box.exec()||quitting)return;
    auto accepted=selected();
    if(accepted.isEmpty())return;
    auto watch=prefs.value("sort/watch").toString();
    if(persist->isChecked()&&!setMediaRoot(target,watch))return;
    filePlans(accepted,false);
    emit toast(QString("已提交 %1 项，可在整理记录中查看结果").arg(accepted.size()),true);
}
void Desktop::filingHistory(){
    QDialog d;d.setWindowTitle("整理记录");d.resize(800,480);
    QVBoxLayout layout(&d);
    auto content=new QPlainTextEdit;content->setReadOnly(true);content->setPlaceholderText("暂无整理记录");
    layout.addWidget(content);
    QFile log(home+"/filing.log");
    if(log.open(QFile::ReadOnly)){
        if(log.size()>1024*1024){log.seek(log.size()-1024*1024);log.readLine();}
        auto lines=QString::fromUtf8(log.readAll()).split('\n',Qt::SkipEmptyParts);
        std::reverse(lines.begin(),lines.end());
        content->setPlainText(lines.join("\n\n"));
    }
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    auto undo=buttons->addButton("撤销最近一次移动…",QDialogButtonBox::ActionRole);
    undo->setEnabled(prefs.contains("undo/target")&&!filingActive&&waiting.isEmpty());
    layout.addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    connect(undo,&QPushButton::clicked,&d,&QDialog::accept);
    if(d.exec()&&!quitting&&!filingActive&&waiting.isEmpty())undoMove();
}
