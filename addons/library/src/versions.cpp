#include "library.h"
#include "titles.h"
#include <QJSEngine>
#include <QMessageBox>
#include <QCheckBox>
#include <QPushButton>
#include <QLocale>

namespace {
QStringList matchingKeys(QStringList names,bool series,const QString &year){
    QStringList keys;
    for(const auto &name:names){
        const auto group=series?Titles::names(name):Titles::filmNames(name,year);
        const auto clean=Titles::key(group.value(0,name));
        if(clean.size()>=2&&!keys.contains(clean))keys<<clean;
    }
    return keys;
}
}

bool Library::confirmVersion(const QString &title){
    if(prefs.value("bt/keepVersions",false).toBool())return true;
    if((library.isEmpty()&&tasks.isEmpty())||title=="磁力任务")return true;
    QFile script(":/Releases.js");if(!script.open(QIODevice::ReadOnly))return true;
    QJSEngine engine;
    auto parse=engine.evaluate(QString::fromUtf8(script.readAll())+"\nparse");
    auto decode=[&](const QString &name){
        QStringList ids;
        auto obj=engine.newObject();obj.setProperty("title",Titles::stripIds(name.left(1024),ids));
        auto r=parse.call({obj}).toVariant().toMap();
        r["providerId"]=ids.value(0);
        r["metaNames"]=r["names"];
        const auto resolved=resolveTitles({r}).value(0).toMap();
        r["aliases"]=resolved["names"];r["autoId"]=resolved["providerId"];
        if(!resolved["filmYear"].toString().isEmpty())r["year"]=resolved["filmYear"];
        if(r["episode"].toInt()>0)
            r["ep"]=QString("S%1E%2").arg(r["season"].toInt(),2,10,QChar('0')).arg(r["episode"].toInt(),2,10,QChar('0'));
        return r;
    };
    const auto incoming=decode(title);
    const bool series=incoming["series"].toBool();
    const auto ep=incoming["ep"].toString(),year=incoming["year"].toString(),ref=incoming["autoId"].toString();
    if(series&&ep.isEmpty()&&!incoming["pack"].toBool())return true;
    auto names=matchingKeys(incoming["aliases"].toStringList()+incoming["names"].toStringList(),series,year);
    auto matches=[&](const QVariantMap &row){
        auto code=row["ep"].toString();
        if(series!=row.value("series",!code.isEmpty()).toBool()||row.contains("extraKind"))return false;
        if(series){
            if(incoming["pack"].toBool()){
                const int season=incoming["season"].toInt();
                if(!code.startsWith(QString("S%1E").arg(season,2,10,QChar('0'))))return false;
                const auto span=incoming["span"].toString();
                if(!span.isEmpty()){
                    int n=code.section('E',1).toInt();
                    if(n<span.section("–",0,0).toInt()||n>span.section("–",1).section(' ',0,0).toInt())return false;
                }
            }else if(ep!=code)return false;
        }else if(!year.isEmpty()&&!row["year"].toString().isEmpty()&&year!=row["year"])return false;
        const auto local=row["autoId"].toString();
        if(!ref.isEmpty()&&!local.isEmpty()&&ref.section(':',0,0)==local.section(':',0,0))return ref==local;
        auto terms=row["aliases"].toStringList();
        terms<<row["work"].toString()<<row["displayTitle"].toString();
        const auto keys=matchingKeys(terms,series,row["year"].toString());
        return std::any_of(keys.cbegin(),keys.cend(),[&](const auto &key){return names.contains(key);});
    };
    QStringList details;
    int count=0;
    for(const auto &v:std::as_const(library)){
        auto row=decorate(v.toMap());
        if(row["omitted"].toBool()||!matches(row)||prefs.value("items/"+row["ident"].toString()+"/hidden").toBool())continue;
        const auto path=row["path"].toString();
        if(!QFileInfo(path).isFile())continue;
        if(++count<=5)details<<"本地 · "+row["quality"].toString()+" · "+QLocale().formattedDataSize(row["bytes"].toLongLong())+"\n"+path;
    }
    for(const auto &job:std::as_const(tasks)){
        if(job["complete"].toBool()||job["name"]=="磁力任务")continue;
        if(!matches(decode(job["name"].toString())))continue;
        if(++count<=5)details<<"任务 · "+job["state"].toString()+" · "+job["name"].toString();
    }
    if(!count)return true;
    if(count>5)details<<QString("另有 %1 项").arg(count-5);
    QMessageBox ask;ask.setObjectName("versionConflict");
    ask.setTextFormat(Qt::PlainText);ask.setWindowTitle("已有相似资源");
    ask.setText(QString("发现 %1 项可能重复的影片或剧集，仍要保留两个版本吗？").arg(count));
    ask.setInformativeText("准备下载 · "+incoming["quality"].toString()+" · "+incoming["version"].toString()+" · "+incoming["sub"].toString()+
                           "\n"+title.left(230)+"\n\n"+details.join("\n\n"));
    auto keep=ask.addButton("保留并下载",QMessageBox::AcceptRole);
    auto cancel=ask.addButton("取消下载",QMessageBox::RejectRole);
    ask.setDefaultButton(cancel);ask.setEscapeButton(cancel);
    auto remember=new QCheckBox("记住选择，以后保留已有版本并下载");
    ask.setCheckBox(remember);
    ask.exec();
    if(ask.clickedButton()!=keep)return false;
    if(remember->isChecked())prefs.setValue("bt/keepVersions",true);
    return true;
}
