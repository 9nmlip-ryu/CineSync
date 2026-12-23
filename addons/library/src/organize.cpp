#include "titles.h"
#include "library.h"
#include "art_selection.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QCheckBox>
#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QDateTime>
#include <QJsonDocument>
#include <QStorageInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QtConcurrentRun>
#include <QJsonArray>
#include <QInputDialog>
#include <QCryptographicHash>

namespace {

const QStringList modes{"auto","link","copy","index"};
const QStringList choices{"优先硬链接，不可用时校验复制","只建硬链接","校验后复制","仅入库"};
QString taskLabel(QString mode){
    return mode=="link"?"硬链接":mode=="copy"?"复制":"迁移";
}
bool inside(QString path,QString root){
    if(root.isEmpty())return false;
    root=QDir::cleanPath(root);
    return path.startsWith(root.endsWith('/')?root:root+"/",Qt::CaseInsensitive);
}
QString mark(const QVariantMap &r){return pathKey(r["path"].toString()+"|"+r["sample"].toString());}
}

QLineEdit *Library::folderField(QFormLayout &form,QString label,QString value){
    auto edit=new QLineEdit(value);edit->setClearButtonEnabled(true);edit->setPlaceholderText("留空沿用上级规则");
    auto pick=new QPushButton("选择…");
    QObject::connect(pick,&QPushButton::clicked,edit,[edit]{
        auto v=QFileDialog::getExistingDirectory(edit,"选择目录",edit->text());
        if(!v.isEmpty())edit->setText(v);
    });
    auto line=new QHBoxLayout;line->addWidget(edit);line->addWidget(pick);form.addRow(label,line);return edit;
}
bool Library::setMediaRoot(const QString &path,const QString &watch){
    const auto requested=QDir::fromNativeSeparators(path.trimmed());
    if(requested.isEmpty()&&prefs.value("sort/default").toString().isEmpty())return true;
    const QFileInfo dir(requested);
    const auto root=dir.canonicalFilePath();
    if(!dir.isAbsolute()||!dir.isDir()||!dir.isWritable()||root.isEmpty()||
       root.compare(QDir::cleanPath(requested),Qt::CaseInsensitive)!=0){
        QMessageBox::warning(nullptr,"媒体库目录","请指定可写的本地目录，不能使用链接或失效的路径。");
        return false;
    }
    if(!watch.isEmpty()&&(root.compare(watch,Qt::CaseInsensitive)==0||inside(root,watch))){
        QMessageBox::warning(nullptr,"媒体库目录","媒体库目录不能位于监控源目录内。");return false;
    }
    if(root.split('/').contains(".CineSync-Downloads",Qt::CaseInsensitive)){
        QMessageBox::warning(nullptr,"媒体库目录","请选择下载缓存以外的目录。");return false;
    }
    prefs.setValue("sort/default",root);
    prefs.remove("saveDir");
    if(!prefs.value("roots").toStringList().contains(root,Qt::CaseInsensitive))saveRoot(root);
    prefs.sync();
    return true;
}
QString Library::requireMediaRoot(){
    auto root=prefs.value("sort/default").toString();
    if(root.isEmpty()||!QFileInfo(root).isDir()||!QFileInfo(root).isWritable())
        root=QFileDialog::getExistingDirectory(nullptr,"选择媒体库目录，后续下载、整理和迁移共用",prefs.value("saveDir",root).toString());
    if(root.isEmpty()||!setMediaRoot(root,prefs.value("sort/watch").toString()))return {};
    return prefs.value("sort/default").toString();
}
void Library::markDownloadSources(){
    // Match a specific source path with its own filed target. Identical
    // content, filename or episode alone must never hide another copy.
    QHash<QString,QVariantMap> indexed;
    for(const auto &value:library){
        auto r=value.toMap();indexed.insert(r["path"].toString(),r);
    }
    QHash<QString,QJsonObject> directories;
    QHash<int,QJsonObject> videos;
    for(auto it=tasks.cbegin();it!=tasks.cend();++it)
        if(it.value()["complete"].toBool())videos.insert(it.key(),it.value()["videoPaths"].toObject());
    for(auto collection:{&retainedDownloads,&tasks})for(const auto &job:*collection){
        if(job["complete"].toBool())directories.insert(job["path"].toString(),job);
    }
    if(directories.isEmpty())return;
    for(auto &value:library){
        auto row=value.toMap();auto file=QFileInfo(row["path"].toString());
        auto dir=file.absoluteDir();
        do{
            auto found=directories.constFind(dir.absolutePath());
            if(found==directories.cend())continue;
            const auto &job=found.value();
            row["downloadSource"]=true;
            row["retainedDownload"]=retainedDownloads.contains(job["id"].toInt());
            const auto source=file.absoluteFilePath();
            auto target=job["filePairs"].toObject().value(source).toObject()["target"].toString();
            if(target.isEmpty())target=prefs.value("filedTarget/"+mark(row)).toString();
            if(target.isEmpty()&&!job["libraryDir"].toString().isEmpty()&&prefs.value("filed/"+mark(row)).toBool())
                target=QDir(job["libraryDir"].toString()).filePath(file.fileName());
            const auto id=job["id"].toInt();
            if(videos.contains(id)){
                auto &history=videos[id];
                if(!target.isEmpty()||!history.contains(source))history.insert(source,target);
            }
            const auto other=indexed.value(target);
            bool visibleCopy=!other.isEmpty()&&target!=file.absoluteFilePath()&&other["sample"]==row["sample"]
                &&!prefs.value("items/"+other["ident"].toString()+"/hidden",false).toBool();
            row["hasLibraryCopy"]=visibleCopy;
            value=row;
            break;
        }while(dir.cdUp());
    }
    // Store one mapping per video, not per title or hash. Never count a subtitle
    // as a second episode. A missing library copy need not invalidate seeding.
    bool changed=false;
    for(auto it=videos.cbegin();it!=videos.cend();++it){
        auto &job=tasks[it.key()];
        const auto &paths=it.value();
        if(paths.isEmpty()||removals.contains(it.key())||!QFileInfo(job["path"].toString()).isDir())continue;
        int missing=0,missingSource=0;
        for(auto p=paths.constBegin();p!=paths.constEnd();++p){
            const auto target=p.value().toString();
            const bool sourceGone=!indexed.contains(p.key())&&!QFileInfo(p.key()).isFile();
            if(sourceGone)++missingSource;
            if(sourceGone||(!target.isEmpty()&&!indexed.contains(target)&&!QFileInfo(target).isFile()))++missing;
        }
        if(job["videoPaths"].toObject()==paths&&job["missingCount"].toInt()==missing&&job["sourceMissing"].toBool()==(missingSource>0))continue;
        job["videoPaths"]=paths;job["missingCount"]=missing;job["sourceMissing"]=missingSource>0;
        saveJob(it.key());changed=true;
    }
    if(changed)emit downloadsChanged();
}
QVariantMap Library::decorate(QVariantMap row) const{
    auto k="items/"+row.value("ident").toString()+"/";
    auto title=prefs.value(k+"name",row["title"]).toString();
    auto series=prefs.value(k+"seriesName").toString();
    // Older builds copied the automatic title into the manual field at
    // import. Let an equivalent spelling follow the current group again.
    if(!series.isEmpty()&&!prefs.value(k+"groupPinned").toBool()&&!prefs.contains(k+"name")&&
       !row.value("autoWork").toString().isEmpty()){
        const auto key=Titles::key(series);
        const auto names=row.value("aliases").toStringList();
        if(key==Titles::key(title)||std::any_of(names.cbegin(),names.cend(),[&](const auto &n){return Titles::key(n)==key;}))
            series.clear();
    }
    bool manual=!series.isEmpty()||prefs.contains(k+"name");
    auto episode=prefs.value(k+"episode",row["ep"]).toString();
    row["ep"]=episode;row["customEpisode"]=prefs.contains(k+"episode")&&prefs.value(k+"autoEpisode").toString()!=episode;
    row["episodeOrigin"]=row.value("customEpisode").toBool()?"manual":prefs.contains(k+"episode")?"organized":"scan";
    bool show=!episode.isEmpty();
    if(!show&&!manual&&!row.value("autoYear").toString().isEmpty())row["year"]=row["autoYear"];
    if(!show&&!manual)row["edition"]=row["autoEdition"];
    if(series.isEmpty()){
        if(!manual)series=row.value("autoWork").toString();
        if(series.isEmpty())series=Titles::names(title).value(0,title);
    }
    const bool known=Titles::animated(series)||(!manual&&row.value("autoAnime").toBool());
    auto id=workKey(series,show,row.value("year").toString());
    row["legacyGroup"]=id;
    if(!manual&&!show&&!Titles::filmNames(title,row.value("year").toString()).isEmpty())
        row["legacyGroup"]=workKey(Titles::names(title).value(0,title),false,row.value("year").toString());
    const auto ref=row.value("groupRef",row["autoId"]).toString();
    if(!manual&&!ref.isEmpty())id=workKey("@"+ref,show,row.value("year").toString());
    if(!manual){
        const auto replacement=row.value("filmGroup").toString();
        const auto oldRef=row.value("providerId").toString();
        const auto oldKey=oldRef.isEmpty()?id:workKey("@"+oldRef,show,row.value("year").toString());
        if(!show&&!replacement.isEmpty()){
            row["legacyGroup"]=id;id=replacement;
            if(row.value("year").toString().isEmpty())row["year"]=id.section('/',-1);
        }
        if(!oldRef.isEmpty()&&oldRef!=ref&&oldKey!=id)row["legacyGroup"]=oldKey;
    }
    auto match=prefs.value(k+"match").toMap();
    if(match.value("sample")!=row["sample"]||match["groupId"].toString().isEmpty())match.clear();
    if(!match.isEmpty()){
        manual=true;id=match["groupId"].toString();row["legacyGroup"]=id;
        series=match["work"].toString();
        for(auto field:{"edition","year","autoId","aliases","autoOriginal"})row[field]=match[field];
        row["providerId"]=row["autoId"];
        row["providerIds"]=QStringList{row.value("providerId").toString()};
        row["matched"]=true;
    }
    row["manualGroup"]=manual;
    row["work"]=series;row["groupId"]=id;
    if(row.value("countries").toStringList().isEmpty()){
        const auto stamp=pictures.value(id).toMap()["identityStamp"].toString();
        if(!stamp.isEmpty())row["countries"]=prefs.value("verifiedAreas/"+stamp).toStringList();
    }
    const auto wk="work/"+pathKey(id)+"/",prior="work/"+pathKey(row.value("legacyGroup").toString())+"/";
    // Keep group keys stable across language changes and online matches.
    auto display=prefs.value(wk+"displayName",prefs.value(prior+"displayName")).toString();
    const auto explicitName=display;
    if(display.isEmpty()&&!match.isEmpty())display=match["displayTitle"].toString();
    if(display.isEmpty()&&manual)display=prefs.value(k+"seriesName").toString().isEmpty()?title:series;
    if(display.isEmpty())display=row.value("nfoName").toString();
    if(display.isEmpty())display=prefs.value(wk+"zh",prefs.value(prior+"zh")).toString();
    if(display.isEmpty())display=row.value("autoDisplay").toString();
    if(display.isEmpty())display=builtinLocalizedName(title);
    row["displayTitle"]=display.isEmpty()?series:display;
    // The shelf can localize a label without changing the work, its alias
    // index, the original filename or a user-selected spelling.
    auto homeTitle=row.value("displayTitle").toString();
    if(!manual&&explicitName.isEmpty()){
        static const QRegularExpression han(QStringLiteral("[\\p{Han}]"));
        static const QRegularExpression kana(QStringLiteral("[\\p{Hiragana}\\p{Katakana}]"));
        for(auto candidate:{prefs.value(wk+"zh",prefs.value(prior+"zh")).toString(),
                            homeTitle,row.value("autoDisplay").toString(),series})
            if(han.match(candidate).hasMatch()&&!kana.match(candidate).hasMatch()){homeTitle=candidate;break;}
    }
    row["homeTitle"]=homeTitle;
    row["bilingualTitle"]=Titles::caption(row.value("displayTitle").toString(),manual&&match.isEmpty()?QString():row.value("autoOriginal").toString());
    QString kind=show?"电视剧":"电影",why=show?"季集编号":"单片";
    int rank=1;
    auto prefer=[&](const QString &name,int level,const QString &basis){
        if(level>rank&&categories.contains(name)){kind=name;rank=level;why=basis;}
    };
    prefer(row.value("typeHint").toString(),row.value("typeRank").toInt(),row.value("typeWhy").toString());
    // An identified episode can live in a mixed Films folder. Do not
    // override more specific genre evidence or a manual classification.
    if(show&&kind=="电影"&&why=="上级目录")prefer("电视剧",58,"季集编号");
    if(known)prefer("动画",87,"动画别名");
    prefer(prefs.value(wk+"matchedType").toString(),91,"匹配的在线作品");
    if(!match.isEmpty())prefer(match["category"].toString(),105,"手动匹配作品");
    auto suggestion=inferred.value(id);
    prefer(suggestion.first,100,suggestion.second);
    auto saved=prefs.value(wk+"category",prefs.value(prior+"category")).toString();
    prefer(saved=="剧集"?QString("电视剧"):saved,110,"手动指定");
    row["category"]=kind;row["typeWhy"]=why;row["typeRank"]=rank;
    const auto parent=row.take("extraParent").toMap();
    if(!parent.isEmpty()&&!manual&&!row.value("customEpisode").toBool()){
        const auto main=decorate(parent);
        for(auto field:{"groupId","work","displayTitle","bilingualTitle","category","year","aliases","edition"})
            row[field]=main[field];
        row["extraSeries"]=!main["ep"].toString().isEmpty();
        row["extraKind"]=row["badge"]=row["extraLabel"];
        row["ep"]="";
    }else if(row.value("extraOrphan").toBool()&&!row.value("extraLabel").toString().isEmpty()&&!manual&&!row.value("customEpisode").toBool()){
        // An extra without a unique work keeps its own group, listed as an
        // extra there instead of as a film or a version.
        row["extraSeries"]=false;
        row["extraKind"]=row["badge"]=row["extraLabel"];
        row["ep"]="";
    }
    row["omitted"]=row.contains("hasLibraryCopy")?row.value("hasLibraryCopy").toBool():
                   prefs.value("filed/"+mark(row),false).toBool();
    return row;
}
Filing Library::plan(const QVariantMap &row,QString task)const{
    auto folder=destination(prefs,row,task);
    auto mode=prefs.value("sort/mode","auto").toString();
    auto reserve=prefs.value("sort/reserve",0).toLongLong()*1024*1024*1024;
    auto available=[&](QString path){
        if(!QFileInfo(path).isDir())return false;
        auto free=QStorageInfo(path).bytesAvailable();
        return free>=reserve+(mode=="link"||(mode=="auto"&&QStorageInfo(path).device()==QStorageInfo(row["path"].toString()).device())?0:row["bytes"].toLongLong());
    };
    if(!folder.isEmpty()&&!available(folder)){
        auto backup=prefs.value("sort/spare").toString();
        if(!backup.isEmpty()&&available(backup))folder=backup;
        else {Filing j;j.source=row["path"].toString();j.error="目标不可用或剩余空间不足";return j;}
    }
    auto job=planFiling(row,mode=="index"?QString():folder,prefs.value("sort/folder","{类型}/{片名}/{季度}").toString(),
                       "{原名}",mode);
    job.reserve=reserve;
    return job;
}
void Library::organizeSettings(){
    QDialog dialog;dialog.setWindowTitle("自动整理与迁移目录");dialog.setMinimumWidth(530);
    auto layout=new QFormLayout(&dialog);auto &form=*layout;
    QFile f(":"+modulePage("organize").path());f.open(QFile::ReadOnly);auto defaults=QJsonDocument::fromJson(f.readAll()).object();
    form.addRow(new QLabel("下载与已有资源迁移共用媒体库目录。分类和作品目录留空即可沿用。"));
    QMap<QString,QLineEdit*> directories;
    auto add=[&](QString key,QString name){directories[key]=folderField(form,name,prefs.value("sort/"+key).toString());};
    add("default","媒体库目录");
    directories["default"]->setPlaceholderText("首次下载时选择，之后自动沿用");
    for(auto v:categories)add("category/"+v,v);
    add("spare","备用目标");
    auto reserve=new QSpinBox;reserve->setRange(0,100000);reserve->setSuffix(" GiB");reserve->setValue(prefs.value("sort/reserve").toInt());
    form.addRow("保留可用空间",reserve);
    auto mode=new QComboBox;mode->addItems(choices);
    mode->setCurrentIndex(qMax(0,int(modes.indexOf(prefs.value("sort/mode","auto").toString()))));form.addRow("保留下载源",mode);
    auto folder=new QLineEdit(prefs.value("sort/folder",defaults["folder"].toString()).toString());

    form.addRow("相对目录模板",folder);form.addRow("文件名",new QLabel("保留视频、字幕和外挂音轨的原始文件名"));
    form.addRow(new QLabel("可用变量    {类型}  {片名}  {年份}  {季度}  {季集}  {画质}  {原名}"));
    auto automatic=new QCheckBox("内置下载完成并校验后自动整理");automatic->setChecked(prefs.value("sort/auto",true).toBool());form.addRow(automatic);
    add("watch","监控源目录");
    directories["watch"]->setPlaceholderText("可选，仅整理新增且稳定的文件，留空关闭");
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    auto preview=buttons->addButton("保存并预览已有资源",QDialogButtonBox::ActionRole);
    form.addRow(buttons);
    QString watch;
    const auto oldWatch=prefs.value("sort/watch").toString();
    auto validate=[&](int code){
        watch=QDir::fromNativeSeparators(directories["watch"]->text().trimmed());
        for(auto it=directories.begin();it!=directories.end();++it){
            auto path=QDir::fromNativeSeparators(it.value()->text().trimmed());
            const QFileInfo info(path);
            if(path.isEmpty())continue;
            if(!info.isAbsolute()||!info.isDir()||!info.isReadable()||(it.key()!="watch"&&!info.isWritable())){
                QMessageBox::warning(&dialog,"无法保存","请指定可访问的绝对目录 "+path);
                it.value()->setFocus();it.value()->selectAll();return;
            }
            if(it.key()!="watch"&&!watch.isEmpty()&&(watch.compare(path,Qt::CaseInsensitive)==0||inside(path,watch))){
                QMessageBox::warning(&dialog,"无法保存","整理目标不能位于监控源目录内");
                it.value()->setFocus();return;
            }
        }
        if(setMediaRoot(directories["default"]->text(),watch))dialog.done(code);
    };
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{validate(1);});
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(preview,&QPushButton::clicked,&dialog,[&]{validate(2);});
    auto result=dialog.exec();if(!result)return;
    filingAttempts.clear();
    directories.remove("default");
    for(auto it=directories.begin();it!=directories.end();++it)
        prefs.setValue("sort/"+it.key(),QDir::fromNativeSeparators(it.value()->text().trimmed()));
    prefs.setValue("sort/reserve",reserve->value());prefs.setValue("sort/auto",automatic->isChecked());
    prefs.setValue("sort/mode",modes[mode->currentIndex()]);
    prefs.remove("sort/name");prefs.setValue("sort/folder",folder->text());
    if(!watch.isEmpty()){
        if(oldWatch!=watch)prefs.setValue("sort/since",QDateTime::currentMSecsSinceEpoch());
        stable.clear();saveRoot(watch);
    }
    if(result==2){
        QList<Filing> plans;
        for(auto &v:library){
            auto row=decorate(v.toMap());
            if(!row["omitted"].toBool()&&!prefs.value("items/"+row["ident"].toString()+"/hidden").toBool())plans<<plan(row);
        }
        filePlans(plans);
    }
}
void Library::fileMenu(const QVariantMap &row){
    QDialog d;d.setWindowTitle(row["work"].toString()+"  ·  整理");d.setMinimumWidth(490);
    auto form=new QFormLayout(&d);
    auto key="work/"+pathKey(row["groupId"].toString())+"/";
    auto cat=new QComboBox;cat->addItems(categories);cat->setCurrentText(row["category"].toString());form->addRow("作品分类",cat);
    auto automaticType=new QCheckBox("自动识别    ·    当前依据为"+row["typeWhy"].toString());
    automaticType->setChecked(!categories.contains(prefs.value(key+"category").toString())&&prefs.value(key+"category")!="剧集");
    connect(cat,&QComboBox::activated,automaticType,[automaticType]{automaticType->setChecked(false);});
    form->addRow(automaticType);
    auto ep=new QLineEdit(row["ep"].toString());form->addRow("本文件季集（S01E01）",ep);
    auto root=installed("organize")?folderField(*form,"作品专属目录",prefs.value(key+"target").toString()):nullptr;
    form->addRow("文件名",new QLabel("保持原名"));
    auto mode=new QComboBox;mode->addItems({"只保存分类与季集","移动选中文件","复制选中文件","为选中文件创建硬链接"});
    if(root)mode->addItem("按规则整理整部作品");
    form->addRow("操作",mode);
    auto box=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);form->addRow(box);
    connect(box,&QDialogButtonBox::accepted,&d,&QDialog::accept);connect(box,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    if(!d.exec())return;
    auto code=ep->text().trimmed().toUpper();
    if(!code.isEmpty()&&!QRegularExpression("^S[0-9]{2}E[0-9]{2,4}$").match(code).hasMatch()){notify("季集格式应为 S01E01");return;}
    if(code!=row["ep"].toString()){auto base="items/"+row["ident"].toString()+"/";prefs.remove(base+"autoEpisode");prefs.setValue(base+"episode",code);}
    if(automaticType->isChecked())prefs.remove(key+"category");
    else prefs.setValue(key+"category",cat->currentText());
    if(root)prefs.setValue(key+"target",QDir::fromNativeSeparators(root->text().trimmed()));
    render();
    if(mode->currentIndex()==0)return;
    if(mode->currentIndex()==4){
        QList<Filing> plans;
        for(auto &v:library){
            auto item=decorate(v.toMap());
            if(item["groupId"]==row["groupId"]&&!item["omitted"].toBool())plans<<plan(item);
        }
        filePlans(plans);return;
    }
    auto dest=QFileDialog::getExistingDirectory(nullptr,"选择目标目录，保留原文件名",prefs.value("sort/default",QFileInfo(row["path"].toString()).absolutePath()).toString());
    if(dest.isEmpty())return;
    filePlans({planFiling(row,dest,{},"{原名}",QStringList{"","move","copy","link"}[mode->currentIndex()])});
}
QString Library::planBlock(const Filing &j)const{
    if(!j.error.isEmpty())return j.error;
    if(!j.source.compare(playingPath,Qt::CaseInsensitive)||!j.source.compare(state("path").toString(),Qt::CaseInsensitive)
       ||!j.source.compare(opening["path"].toString(),Qt::CaseInsensitive))return "播放中";
    for(const auto &t:tasks){
        auto path=t["path"].toString();
        if(inside(j.target,path)||((j.mode=="move"||removals.contains(t["id"].toInt())||
           (!j.migration.isEmpty()&&!t["complete"].toBool()))&&inside(j.source,path)))return "下载任务占用";
    }
    if(inside(j.target,prefs.value("sort/watch").toString()))return "目标位于监控范围";
    return {};
}
void Library::filePlans(QList<Filing> plans,bool ask){
    QStringList details;QList<Filing> accepted;QSet<QString> targets;
    qint64 total=0;
    for(auto j:plans){
        j.error=planBlock(j);
        if(j.error.isEmpty())for(const auto &path:j.to)if(targets.contains(path.toCaseFolded()))j.error="同名目标冲突";
        if(j.error.isEmpty()){
            for(const auto &path:j.to)targets.insert(path.toCaseFolded());
            accepted<<j;
            if(j.mode!="link"&&!(j.mode=="move"&&j.sameVolume))for(const auto &stamp:j.stamps)total+=stamp.bytes;
        }
        details<<(j.error.isEmpty()?(j.allowCopy?"优先硬链接，失败时校验复制":taskLabel(j.mode)):"跳过 · "+j.error)+"  "+j.source+"\n    → "+j.target+
                     (j.from.size()>1?"    附带 "+QString::number(j.from.size()-1)+" 个字幕或音轨":"");
    }
    if(!ask&&accepted.isEmpty()&&!details.isEmpty()){
        auto reason=details.first().section("  ",0,0);
        if(!reason.contains("未设置目标"))note=reason;
        return;
    }
    if(ask){
        QDialog box;box.setWindowTitle("整理预览");box.resize(760,440);
        auto layout=new QVBoxLayout(&box);
        auto summary=new QLabel(QString("计划 %1 项，跳过 %2 项，预计新增 %3。硬链接不可用时，自动模式会校验复制并占用额外空间。同卷直接移动，跨卷移动会在校验后将源文件移至回收站。").arg(accepted.size()).arg(plans.size()-accepted.size()).arg(QLocale().formattedDataSize(total)));
        summary->setWordWrap(true);layout->addWidget(summary);
        auto edit=new QPlainTextEdit(details.join("\n\n"));edit->setReadOnly(true);layout->addWidget(edit);
        auto buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
        if(!accepted.isEmpty())buttons->addButton("确认执行",QDialogButtonBox::AcceptRole);
        layout->addWidget(buttons);
        connect(buttons,&QDialogButtonBox::accepted,&box,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&box,&QDialog::reject);
        if(!box.exec())return;
    }
    for(auto &j:accepted)if(current.source!=j.source&&std::none_of(waiting.cbegin(),waiting.cend(),[&](const Filing &v){return v.source==j.source;}))waiting<<j;
    if(!waiting.isEmpty())nextFiling();
}
void Library::nextFiling(){
    if(filing.isRunning()||!current.source.isEmpty()||quitting||paused)return;
    if(waiting.isEmpty()){
        if(filingActive){filingActive=false;refresh=false;scan();}
        return;
    }
    current=waiting.takeFirst();filingActive=true;
    current.error=planBlock(current);
    notify("正在整理 "+QFileInfo(current.source).fileName()+"，剩余 "+QString::number(waiting.size()));
    filing.setFuture(QtConcurrent::run(executeFiling,current,abortFile));
}
void Library::rememberFiling(const Filing &j,const QVariantMap &r){
    if(j.mode=="move"){
        recordCacheLinks(j);
        prefs.setValue("undo/source",j.source);prefs.setValue("undo/target",j.target);
        prefs.setValue("undo/sample",r["sample"]);prefs.setValue("undo/files",j.to);
    }
    const auto dest="relocated/"+pathKey(j.target)+"/";
    prefs.setValue(dest+"sample",r["sample"]);
    prefs.setValue(dest+"from",j.id);
    prefs.setValue(dest+"manual",r["manualGroup"].toBool()||r["corrected"].toBool());
    prefs.setValue(dest+"work",r["work"]);
    if(r.contains("extraKind"))prefs.remove(dest+"episode");
    else prefs.setValue(dest+"episode",r["ep"]);
    prefs.setValue(dest+"autoEpisode",!r["customEpisode"].toBool()&&!r["manualGroup"].toBool());
    if(r["corrected"].toBool())prefs.setValue(dest+"category",r["category"]);
    else prefs.remove(dest+"category");
    if(j.mode!="move"){
        prefs.setValue("filed/"+mark(r),true);
        if(r["downloadSource"].toBool()){
            prefs.setValue("filedTarget/"+mark(r),j.target);
            recordCacheLinks(j);
        }
    }
}
void Library::startHistory(){
    if(!prefs.contains("sort/category/电视剧")&&prefs.contains("sort/category/剧集"))
        prefs.setValue("sort/category/电视剧",prefs.value("sort/category/剧集"));
    connect(&verifier,&QFutureWatcher<QSet<int>>::finished,this,[this]{
        duplicates=verifier.result();note=QString("已确认 %1 个内容重复的文件，未自动删除").arg(duplicates.size());render();
    });
    connect(&filing,&QFutureWatcher<QString>::finished,this,[this]{
        const auto j=current;current={};
        auto result=filing.result();
        if(result.isEmpty()){
            filingAttempts.remove(j.source);
            auto roots=prefs.value("roots").toStringList();
            auto dir=QFileInfo(j.target).absolutePath();
            if(std::none_of(roots.cbegin(),roots.cend(),[&](const QString &root){
                return dir.compare(root,Qt::CaseInsensitive)==0||inside(dir,root);
            }))roots<<dir;
            prefs.setValue("roots",roots);
            for(auto it=tasks.begin();it!=tasks.end();++it){
                if(inside(j.source,it.value()["path"].toString())&&it.value()["libraryDir"]!=dir){
                    it.value()["libraryDir"]=dir;
                    saveJob(it.key());
                }
            }
            if(!j.migration.isEmpty())rememberFiling(j,j.migration);
            else for(const auto &v:library)if(v.toMap()["path"].toString()==j.source){
                rememberFiling(j,decorate(v.toMap()));break;
            }
        }
        auto note=result.isEmpty()?(j.allowCopy?QString("整理完成"):taskLabel(j.mode)+"完成"):result;
        QFile log(home+"/filing.log");
        if(log.size()>2*1024*1024){
            const auto target=log.fileName();
            QFile::remove(target+".previous");
            if(log.rename(target+".previous"))log.setFileName(target);
        }
        if(log.open(QIODevice::WriteOnly|QIODevice::Append))log.write((QDateTime::currentDateTime().toString(Qt::ISODate)+" "+note+" "+j.source+" → "+j.target+"\n").toUtf8());
        filingNote=note+"   ·   "+QFileInfo(j.source).fileName();
        prefs.sync();notify(filingNote);nextFiling();
    });
    if(installed("organize")){
        connect(&monitor,&QTimer::timeout,this,&Library::scanForNew);monitor.start(60000);
    }
}
void Library::scanForNew(){
    if(paused||watcher.isRunning()||filingActive||quitting||draining||(!foreground&&runMode()=="demand"))return;
    if(refreshAvailability())return;
    QStringList paths;
    const auto watch=prefs.value("sort/watch").toString();
    if(!watch.isEmpty()&&!offlineRoots.contains(watch))paths<<watch;
    for(const auto &dir:std::as_const(pendingRoots))
        if(!offlineRoots.contains(dir)&&QFileInfo(dir).isDir())paths<<dir;
    if(!paths.isEmpty())scanFolders(paths,true);
}
void Library::automaticFiling(const QStringList &nonVideoRoots,bool unchanged){
    if(draining)return;
    bool automation=installed("organize");
    auto watch=prefs.value("sort/watch").toString();
    auto since=prefs.value("sort/since").toLongLong();
    QSet<QString> now,seen,pending;
    // A watched folder can also contain a pending download. Guard both
    // filing paths, including a retained file whose check was interrupted.
    QStringList checking;
    for(const auto *group:{&tasks,&retainedDownloads})for(const auto &job:std::as_const(*group)){
        const auto path=job["path"].toString();
        if(job["pendingRecheck"].toBool()||(!job["complete"].toBool()&&pendingRoots.contains(path))){
            checking.append(path);
            pending.insert(path);
        }
    }
    QList<Filing> plans;
    auto available=[&](const QVariantMap &r,const QString &requested){
        const auto folder=destination(prefs,r,requested);
        if(prefs.value("sort/mode")=="index")return true;
        if(!folder.isEmpty()&&QFileInfo(folder).isDir())return true;
        notify("自动整理待处理 · 目标目录不可用");
        return false;
    };
    for(const auto &v:std::as_const(library)){
        const auto raw=v.toMap();
        const auto file=raw.value("path").toString();
        if(unchanged){
            const bool watched=raw.value("modified").toLongLong()>since&&inside(file,watch);
            const bool pendingFile=std::any_of(pendingRoots.cbegin(),pendingRoots.cend(),
                [&](const auto &root){return inside(file,root);});
            if(!watched&&!pendingFile)continue;
        }
        auto r=decorate(raw);
        for(const auto &path:std::as_const(pendingRoots))if(inside(file,path)){
            seen.insert(path);
            const auto target=prefs.value("filedTarget/"+mark(r)).toString();
            if(!r["omitted"].toBool()||r.value("offline").toBool()||
               (!target.isEmpty()&&!QFileInfo(target).isFile()))pending.insert(path);
        }
        if(r.value("offline").toBool()){
            filingAttempts.remove(file);
            if(!pending.isEmpty())notify("自动整理待处理 · 来源目录离线");
            continue;
        }
        if(r["omitted"].toBool())continue;
        auto target="relocated/"+pathKey(file)+"/";
        if(prefs.value(target+"sample")==r["sample"]){
            auto orig="items/"+prefs.value(target+"from").toString()+"/";
            auto k="items/"+r["ident"].toString()+"/";
            for(auto field:{"name","favorite","seen","later","played","position","match"})if(prefs.contains(orig+field))prefs.setValue(k+field,prefs.value(orig+field));
            if(prefs.value(target+"manual",true).toBool()){
                prefs.setValue(k+"seriesName",prefs.value(target+"work"));
                prefs.setValue(k+"groupPinned",true);
            }
            if(prefs.contains(target+"episode")){
                prefs.setValue(k+"episode",prefs.value(target+"episode"));
                if(prefs.value(target+"autoEpisode").toBool())prefs.setValue(k+"autoEpisode",prefs.value(target+"episode"));
                else prefs.remove(k+"autoEpisode");
            }
            if(prefs.contains(target+"category")){
                const auto work=decorate(v.toMap())["groupId"].toString();
                prefs.setValue("work/"+pathKey(work)+"/category",prefs.value(target+"category"));
            }
            prefs.remove(target.chopped(1));
            continue;
        }
        if(!automation)continue;
        if(std::any_of(checking.cbegin(),checking.cend(),[&](const auto &dir){return inside(file,dir);}))continue;
        for(const auto &path:std::as_const(pendingRoots))if(inside(file,path)&&!filingAttempts.contains(file)){
            for(const auto &job:std::as_const(tasks))if(!removals.contains(job["id"].toInt())&&job["path"]==path&&(!job["target"].toString().isEmpty()||prefs.value("sort/auto",true).toBool())){
                if(!available(r,job["target"].toString()))continue;
                plans<<plan(r,job["target"].toString());
                filingAttempts.insert(file);
            }
        }
        if(inside(file,watch)&&r["modified"].toLongLong()>since){
            auto sig=mark(r)+r["modified"].toString();now.insert(sig);
            if(stable.contains(sig)&&QFileInfo(file).lastModified().secsTo(QDateTime::currentDateTime())>120&&available(r,{}))plans<<plan(r);
        }
    }
    stable=now;
    if(!automation)return;
    // Persist pending jobs until a fresh scan confirms all their media were filed.
    // A failed copy or an interrupted shutdown must not silently mark them complete.
    for(auto id:tasks.keys()){
        const auto path=tasks[id]["path"].toString();
        const bool noVideo=pendingRoots.contains(path)&&nonVideoRoots.contains(path)
            &&tasks[id]["complete"].toBool()&&!tasks[id]["sourceMissing"].toBool()
            &&!removals.contains(id)&&!offlineRoots.contains(path);
        if((!seen.contains(path)&&!noVideo)||pending.contains(path))continue;
        tasks[id]["organized"]=true;saveJob(id);pendingRoots.removeAll(path);
    }
    if(pendingRoots.isEmpty())prefs.remove("sort/pending");
    else prefs.setValue("sort/pending",pendingRoots);
    if(!plans.isEmpty())filePlans(plans,false);
}
void Library::undoMove(){
    const auto target=prefs.value("undo/target").toString();
    const auto original=QFileInfo(prefs.value("undo/source").toString());
    for(auto &v:library){
        auto row=v.toMap();
        if(row["path"].toString()!=target||row["sample"]!=prefs.value("undo/sample"))continue;
        auto name=original.fileName()==QFileInfo(target).fileName()?QString("{原名}"):original.completeBaseName();
        auto j=planFiling(decorate(row),original.absolutePath(),{},name,"move");
        if(j.from!=prefs.value("undo/files").toStringList()){notify("文件或关联字幕已发生变化，无法撤销");return;}
        filePlans({j});return;
    }
    notify("未找到上次移动后的文件，请先重新扫描");
}
void Library::verifyDuplicates(){
    if(verifier.isRunning())return;
    notify("正在校验相同大小和指纹的文件…");
    verifier.setFuture(QtConcurrent::run([rows=library,cancel=stop]{
        QMap<QString,QList<QVariantMap>> buckets;
        for(const auto &v:rows){auto r=v.toMap();buckets[r["sample"].toString()]<<r;}
        QSet<int> result;
        for(auto &candidates:buckets){
            if(candidates.size()<2)continue;
            QMap<QByteArray,int> found;
            for(const auto &r:candidates){
                QFile file(r["path"].toString());if(!file.open(QFile::ReadOnly))continue;
                QCryptographicHash h(QCryptographicHash::Sha256);
                while(!file.atEnd()){
                    if(cancel->load())return result;
                    auto data=file.read(1024*1024);if(data.isEmpty())break;h.addData(data);
                }
                if(file.error()||file.pos()!=r["bytes"].toLongLong())continue;
                auto hash=h.result();int id=r["ident"].toInt();
                if(found.contains(hash))result<<id<<found[hash];
                found[hash]=id;
            }
        }
        return result;
    }));
}
void Library::importRoots(){
    auto path=qEnvironmentVariable("APPDATA")+"/CineSync 3 Preview/media.sqlite3";
    if(!QFileInfo::exists(path)){notify("未找到兼容版索引");return;}
    QStringList paths;
    {
        auto db=QSqlDatabase::addDatabase("QSQLITE","old");db.setConnectOptions("QSQLITE_OPEN_READONLY");db.setDatabaseName(path);
        if(db.open()){
            QSqlQuery q("SELECT path FROM roots",db);
            while(q.next())if(QFileInfo(q.value(0).toString()).isDir())paths<<QDir::fromNativeSeparators(q.value(0).toString());
        }
    }
    QSqlDatabase::removeDatabase("old");
    if(paths.isEmpty()){notify("没有可用的兼容版媒体目录");return;}
    if(QMessageBox::question(nullptr,"导入媒体目录","仅导入以下目录并重新索引，不迁移或更改媒体文件。\n"+paths.join("\n"))!=QMessageBox::Yes)return;
    auto roots=prefs.value("roots").toStringList();roots<<paths;roots.removeDuplicates();prefs.setValue("roots",roots);scan();
}

void Library::indexTitles(QVariantList &rows)const{
    if(rows.isEmpty())return;
    // A pinned file must not act as a conflicting alias bridge for its old group.
    auto inputs=rows;
    for(auto &v:inputs){
        auto row=v.toMap();
        const auto key="items/"+row["ident"].toString()+"/match";
        if(prefs.contains(key)&&prefs.value(key).toMap()["sample"]==row["sample"])v=QVariantMap{};
    }
    const auto resolved=resolveTitles(inputs);
    for(int i=0;i<rows.size();++i){
        auto row=rows[i].toMap();
        const auto name=resolved.at(i).toMap();
        row.remove("extraParent");row.remove("extraLabel");row.remove("extraOrphan");
        row.remove("filmGroup");
        const auto prefix="items/"+row["ident"].toString()+"/";
        row["skipGrouping"]=inputs.at(i).toMap().isEmpty()||prefs.value(prefix+"groupPinned").toBool()||
            prefs.contains(prefix+"name")||prefs.contains(prefix+"episode")||!prefs.value(prefix+"seriesName").toString().isEmpty();
        row["autoWork"]=name["canonical"];
        row["aliases"]=name["names"];
        row["autoDisplay"]=name["display"];
        row["autoEdition"]=name["edition"];
        row["autoYear"]=name["filmYear"];
        row["autoOriginal"]=row["nfoOriginal"].toString().isEmpty()?name["original"]:row["nfoOriginal"];
        row["autoId"]=name["providerId"];
        if(!row["skipGrouping"].toBool()&&!row["autoId"].toString().isEmpty()){
            const auto scope=row["ep"].toString().isEmpty()?"film/"+row["year"].toString()+"/":QString("series/");
            auto trusted=titleRecords.value(pathKey(scope+row["autoId"].toString())).toMap();
            for(auto field:{"countries","languages"})if(row[field].toStringList().isEmpty())row[field]=trusted[field];
        }
        row.remove("groupRef");if(name.contains("groupRef"))row["groupRef"]=name["groupRef"];
        row["autoAnime"]=name["animated"];
        rows[i]=row;
    }
    linkExtras(rows);
    Titles::groupFilms(rows);
    // linkExtras embeds a snapshot of its parent. Keep it on the same view key.
    QHash<int,QString> groups;
    for(const auto &v:std::as_const(rows)){
        const auto r=v.toMap();
        if(r.contains("filmGroup"))groups.insert(r["ident"].toInt(),r["filmGroup"].toString());
    }
    if(!groups.isEmpty())for(auto &v:rows){
        auto r=v.toMap(),parent=r.value("extraParent").toMap();
        const auto key=groups.value(parent.value("ident").toInt());
        if(!parent.isEmpty()&&!key.isEmpty()){parent["filmGroup"]=key;r["extraParent"]=parent;v=r;}
    }
}

void Library::rememberTitle(QVariantMap metadata){
    const auto id=metadata["providerId"].toString();
    const bool series=metadata["series"].toBool();
    const auto year=series?QString():metadata["year"].toString();
    if(id.isEmpty()||(!series&&year.size()!=4))return;
    const auto key=pathKey((series?"series/":"film/"+year+"/")+id);
    const auto old=titleRecords.value(key).toMap();
    QStringList names=old["names"].toStringList();
    for(auto name:metadata["names"].toStringList()){
        name=name.simplified();
        if(name.size()<2||name.size()>140||name.contains("://")||name.contains('\\')||names.size()>=32)continue;
        if(!names.contains(name))names<<name;
    }
    for(auto k:{"countries","languages","original"})
        if(!old[k].toStringList().isEmpty()||!old[k].toString().isEmpty())metadata[k]=old[k];
    auto links=old["providerIds"].toStringList();
    // Preserve conflicting evidence so reconcile can reject the entire bridge.
    for(const auto &link:metadata["providerIds"].toStringList())
        if(Titles::validId(link)&&!links.contains(link))links<<link;
    metadata["providerIds"]=links;
    if(names.isEmpty()||(names==old["names"].toStringList()&&metadata["original"]==old["original"]&&
                         metadata["countries"]==old["countries"]&&metadata["languages"]==old["languages"]&&metadata["providerIds"]==old["providerIds"]))return;
    metadata["year"]=year;metadata["names"]=names;
    titleRecords[key]=metadata;
    QSettings index(home+"/titles.ini",QSettings::IniFormat);
    index.setValue(key,metadata);
    // Wait for current artwork requests to settle before rebuilding the view.
    titleRefresh.start(700);
}

void Library::editAliases(const QVariantMap &row){
    const bool series=!row["ep"].toString().isEmpty();
    const auto year=series?QString():row["year"].toString();
    auto identity=row["autoId"].toString();
    if(identity.isEmpty())identity="local:"+pathKey(row["groupId"].toString()).left(24);
    const auto storage="manual-"+pathKey(identity+year+(series?"/s":"/m"));
    const auto existing=titleRecords.value(storage).toMap();
    const auto anchor=existing.value("anchor",row["work"]).toString();
    QDialog d;d.setWindowTitle("编辑作品别名");d.resize(560,380);
    QVBoxLayout form(&d);
    auto title=new QLabel;title->setTextFormat(Qt::PlainText);
    title->setText(row["displayTitle"].toString()+"   ·   "+(series?"剧集":year+" 电影"));
    form.addWidget(title);
    auto note=new QLabel("每行填写一个同一作品的其他译名。本地归组和搜索结果都会使用，不改动文件。清空后保存可移除手动别名。");
    note->setWordWrap(true);form.addWidget(note);
    auto recognized=row["aliases"].toStringList();recognized.removeAll(anchor);recognized.removeDuplicates();
    for(const auto &term:existing["custom"].toStringList())recognized.removeAll(term);
    auto info=new QLabel;info->setTextFormat(Qt::PlainText);info->setWordWrap(true);
    info->setText("当前识别  "+anchor+(recognized.isEmpty()?QString():"  ·  "+recognized.mid(0,4).join("  /  ")));
    form.addWidget(info);
    auto input=new QPlainTextEdit;input->setObjectName("titleAliases");
    input->setPlainText(existing["custom"].toStringList().join("\n"));form.addWidget(input);
    QMap<QString,QString> options;
    for(const auto &v:visible){
        const auto other=v.toMap();
        if(other["web"].toBool()||row["groupId"]==other["groupId"]||series==other["ep"].toString().isEmpty()||
           (!series&&other["year"].toString()!=year)||!other["providerId"].toString().isEmpty())continue;
        const auto name=other["work"].toString();
        if(!name.isEmpty())options[other["displayTitle"].toString()+"  ·  "+name]=name;
    }
    if(!options.isEmpty()){
        auto pick=new QComboBox;pick->addItem("从本地作品选择另一个译名…");
        for(auto it=options.cbegin();it!=options.cend();++it)pick->addItem(it.key(),it.value());
        connect(pick,&QComboBox::activated,input,[pick,input](int i){
            auto name=pick->itemData(i).toString();pick->setCurrentIndex(0);
            if(!name.isEmpty()&&!input->toPlainText().split('\n').contains(name))input->appendPlainText(name);
        });
        form.addWidget(pick);
    }
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);form.addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    if(!d.exec()||quitting)return;
    QStringList custom;
    for(auto name:input->toPlainText().split('\n')){
        name=name.simplified();
        if(name.isEmpty())continue;
        if(name.size()>140||Titles::key(name).size()<2||name.contains("://")||custom.size()>=40){
            QMessageBox::warning(nullptr,"未保存","请填写 2 到 140 个字符的片名，最多 40 行。");return;
        }
        custom<<name;
    }
    custom.removeDuplicates();
    QSettings index(home+"/titles.ini",QSettings::IniFormat);
    if(custom.isEmpty()){titleRecords.remove(storage);index.remove(storage);}
    else{
        const QVariantMap record{{"providerId",identity},{"series",series},{"year",year},{"anchor",anchor},
                                 {"custom",custom},{"names",QStringList{anchor}+custom}};
        titleRecords[storage]=record;index.setValue(storage,record);
    }
    titleRefresh.start(0);
}
