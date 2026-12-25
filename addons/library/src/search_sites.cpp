#include "library.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QTreeWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QMessageBox>
#include <QDesktopServices>
#include <QApplication>
#include <QClipboard>

bool validSearchUrl(QString text){
    if(text.count("{q}")!=1||text.size()>1500)return false;
    const auto authority=text.section('/',2,2);
    QUrl url(text.replace("{q}","preview"),QUrl::StrictMode);
    return url.isValid()&&url.scheme()=="https"&&!url.host().isEmpty()&&url.userInfo().isEmpty()
        &&url.port(443)==443&&!authority.contains("{q}")
        &&url.host()!="api.themoviedb.org"&&url.host()!="images.metahub.space";
}

QVariantList Library::searchSites()const{
    if(!installed("search"))return {};
    QFile file(":"+modulePage("search").path());
    if(!file.open(QFile::ReadOnly))return {};
    QVariantList list;
    const auto disabled=prefs.value("search/disabled").toStringList();
    const auto customSites=prefs.value("search/custom").toList();
    for(auto entry:QJsonDocument::fromJson(file.readAll()).array()){
        auto row=entry.toObject().toVariantMap();
        // An existing manual subscription owns its enable switch after an upgrade.
        if(std::any_of(customSites.cbegin(),customSites.cend(),[&](const QVariant &v){
            const auto custom=v.toMap();
            return custom["kind"]==row["kind"]&&custom["url"]==row["url"];
        }))continue;
        row["builtin"]=true;
        row["enabled"]=!disabled.contains(row["name"].toString());
        list.append(row);
    }
    for(const auto &entry:customSites){
        auto row=entry.toMap();
        if(!validSearchUrl(row["url"].toString())||!QStringList{"rss","web"}.contains(row["kind"].toString()))continue;
        row["builtin"]=false;
        list.append(row);
    }
    return list;
}
void Library::editSearchSites(){
    if(!installed("search"))return;
    auto sites=searchSites();
    QDialog box;box.setWindowTitle("搜索来源");box.resize(680,550);
    QVBoxLayout layout(&box);
    layout.setContentsMargins(18,10,18,18);layout.setSpacing(11);
    auto tip=new QLabel("勾选启用来源。聚合搜索只发送给已启用的接口，网页站点需要单独选择。");
    tip->setWordWrap(true);layout.addWidget(tip);
    auto translate=new QCheckBox("用 Wikidata 查询搜索译名和本地作品编号、缺少译名的中文片名");
    const bool wasEnabled=prefs.value("search/translate",true).toBool();
    translate->setChecked(wasEnabled);layout.addWidget(translate);
    auto tree=new QTreeWidget;tree->setRootIsDecorated(false);
    tree->setHeaderLabels({"启用 · 站点","接入方式","地址"});
    tree->setColumnWidth(0,200);tree->setColumnWidth(1,115);tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    layout.addWidget(tree);
    auto website=new QWidget;auto browser=new QHBoxLayout(website);browser->setContentsMargins(0,0,0,0);
    auto term=new QLineEdit(lastSearch);term->setMaxLength(80);term->setPlaceholderText("网页搜索词");
    auto open=new QPushButton("打开网页");open->setAutoDefault(false);
    browser->addWidget(term);browser->addWidget(open);layout.addWidget(website);
    QDialogButtonBox actions(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
    auto add=actions.addButton("添加网站",QDialogButtonBox::ActionRole);
    auto edit=actions.addButton("编辑",QDialogButtonBox::ActionRole);
    auto remove=actions.addButton("移除",QDialogButtonBox::ActionRole);
    actions.button(QDialogButtonBox::Save)->setObjectName("brand");
    layout.addWidget(&actions);
    auto selected=[&]{return tree->indexOfTopLevelItem(tree->currentItem());};
    connect(open,&QPushButton::clicked,&box,[&]{
        auto site=sites.value(selected()).toMap();
        if(site["kind"]!="web"||!site["enabled"].toBool())return;
        auto link=site["url"].toString();
        const auto query=term->text().trimmed();
        if(link.contains("{q}")&&query.isEmpty()){term->setFocus();return;}
        if(!link.contains("{q}")&&!query.isEmpty())QApplication::clipboard()->setText(query);
        QUrl url=QUrl::fromEncoded(link.replace("{q}",QUrl::toPercentEncoding(query,{},".")).toUtf8(),QUrl::StrictMode);
        if(url.scheme()!="https"||!QDesktopServices::openUrl(url))QMessageBox::warning(&box,"网页搜索","无法打开该网站。");
    });
    auto update=[&]{
        int i=selected();
        auto site=sites.value(i).toMap();
        website->setVisible(site["kind"]=="web");open->setEnabled(site["enabled"].toBool());
        open->setText(site["url"].toString().contains("{q}")?"网页搜索":"复制搜索词并打开");
        const bool custom=i>=0&&!sites[i].toMap()["builtin"].toBool();
        edit->setEnabled(custom);remove->setEnabled(custom);add->setEnabled(sites.size()<29);
    };
    auto draw=[&](int focus){
        QSignalBlocker block(tree);tree->clear();
        for(const auto &data:std::as_const(sites)){
            auto site=data.toMap();auto type=site["kind"].toString();
            auto url=site["url"].toString();
            auto item=new QTreeWidgetItem(tree,{site["name"].toString(),type=="web"?"网页":type=="rss"?"自定义 RSS":"聚合搜索",QUrl(url).host()});
            item->setCheckState(0,site["enabled"].toBool()?Qt::Checked:Qt::Unchecked);
            item->setSizeHint(0,QSize(0,33));item->setToolTip(2,url.toHtmlEscaped());
        }
        tree->setCurrentItem(tree->topLevelItem(focus));update();
    };
    connect(tree,&QTreeWidget::currentItemChanged,&box,update);
    connect(tree,&QTreeWidget::itemChanged,&box,[&](QTreeWidgetItem *item){
        int i=tree->indexOfTopLevelItem(item);if(i<0)return;
        auto row=sites[i].toMap();row["enabled"]=item->checkState(0)==Qt::Checked;sites[i]=row;update();
    });
    auto configure=[&](int i){
        auto site=sites.value(i).toMap();
        QDialog dialog(&box);dialog.setWindowTitle(i<0?"添加网站":"编辑网站");dialog.setMinimumWidth(535);
        QFormLayout form(&dialog);form.setContentsMargins(16,10,16,16);form.setVerticalSpacing(12);
        auto name=new QLineEdit(site["name"].toString());name->setMaxLength(28);
        auto kind=new QComboBox;kind->addItems({"网页搜索","RSS 2.0 聚合搜索"});
        kind->setCurrentIndex(site["kind"]=="rss"?1:0);
        auto url=new QLineEdit(site["url"].toString());url->setPlaceholderText("https://example.org/search?q={q}");
        auto hint=new QLabel("用 {q} 表示搜索词。仅支持 HTTPS，不要填写密码或令牌。\nRSS 可读取磁力链接和同站 .torrent 附件。");
        form.addRow("名称",name);form.addRow("方式",kind);form.addRow("搜索地址",url);form.addRow(hint);
        auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
        form.addRow(buttons);connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        while(dialog.exec()){
            QString label=name->text().simplified(),link=url->text().trimmed();
            if(label.isEmpty()||!validSearchUrl(link)||(kind->currentIndex()&&link.contains('#'))){
                QMessageBox::warning(&dialog,"检查网站信息","请填写网站名和含一个 {q} 的 HTTPS 搜索地址。RSS 地址不能带 #。");continue;
            }
            bool duplicate=false;
            for(int n=0;n<sites.size();++n){
                auto t=sites[n].toMap();
                if(n!=i&&(t["name"].toString().compare(label,Qt::CaseInsensitive)==0||t["url"]==link))duplicate=true;
            }
            if(duplicate){QMessageBox::warning(&dialog,"已有来源","名称或搜索地址已存在。");continue;}
            QVariantMap row{{"name",label},{"url",link},{"kind",kind->currentIndex()?"rss":"web"},{"enabled",site.value("enabled",true)}};
            if(i<0){i=sites.size();sites.append(row);}else sites[i]=row;
            draw(i);break;
        }
    };
    connect(add,&QPushButton::clicked,&box,[&]{configure(-1);});
    connect(edit,&QPushButton::clicked,&box,[&]{configure(selected());});
    connect(remove,&QPushButton::clicked,&box,[&]{int i=selected();if(i>=0){sites.removeAt(i);draw(qMin(i,int(sites.size()-1)));}});
    connect(&actions,&QDialogButtonBox::accepted,&box,&QDialog::accept);
    connect(&actions,&QDialogButtonBox::rejected,&box,&QDialog::reject);
    draw(0);if(!box.exec())return;
    QStringList disabled;QVariantList custom;
    for(const auto &item:std::as_const(sites)){
        auto row=item.toMap();
        if(!row["builtin"].toBool())custom.append(row);
        else if(!row["enabled"].toBool())disabled<<row["name"].toString();
    }
    if(sites==searchSites()&&translate->isChecked()==wasEnabled)return;
    prefs.setValue("search/translate",translate->isChecked());
    if(!translate->isChecked()){movieTranslations.clear();identityQueue.clear();}
    else queueIdentities();
    prefs.setValue("search/custom",custom);prefs.setValue("search/disabled",disabled);prefs.sync();
    cancelSearch();sources.clear();emit searchSitesChanged();emit resultsReady({},lastSearch.isEmpty()?"":"搜索来源已更新，请重新搜索",false);
}

void Library::useSite(const QString &name,bool on){
    for(const auto &v:searchSites()){
        const auto site=v.toMap();
        if(site["name"]!=name||site["enabled"].toBool()==on)continue;
        if(site["builtin"].toBool()){
            auto off=prefs.value("search/disabled").toStringList();
            if(on)off.removeAll(name);else off<<name;
            prefs.setValue("search/disabled",off);
        }else{
            auto own=prefs.value("search/custom").toList();
            for(auto &entry:own){auto row=entry.toMap();if(row["name"]==name){row["enabled"]=on;entry=row;}}
            prefs.setValue("search/custom",own);
        }
        emit searchSitesChanged();return;
    }
}
QString Library::storeSite(const QString &old,const QVariantMap &site){
    const auto name=site["name"].toString().simplified().left(28),url=site["url"].toString().trimmed();
    const bool rss=site["kind"]=="rss";
    if(name.isEmpty())return "请填写名称";
    if(!validSearchUrl(url)||(rss&&url.contains('#')))return "地址要以 https:// 开头，并用 {q} 表示搜索词";
    const auto all=searchSites();
    for(const auto &v:all){
        const auto other=v.toMap();
        if(other["name"]!=old&&(other["name"].toString().compare(name,Qt::CaseInsensitive)==0||other["url"]==url))return "已经有这个来源";
    }
    auto own=prefs.value("search/custom").toList();
    QVariantMap row{{"name",name},{"url",url},{"kind",rss?"rss":"web"},{"enabled",true}};
    bool known=false;
    for(auto &entry:own)if(!old.isEmpty()&&entry.toMap()["name"]==old){row["enabled"]=entry.toMap().value("enabled",true);entry=row;known=true;}
    if(!known){
        if(!old.isEmpty())return "自带的来源不能编辑";
        if(all.size()>=29)return "来源已经够多了，请先移除一个";
        own<<row;
    }
    prefs.setValue("search/custom",own);emit searchSitesChanged();return {};
}
void Library::dropSite(const QString &name){
    auto own=prefs.value("search/custom").toList();
    if(own.removeIf([&](const QVariant &v){return v.toMap()["name"]==name;})){prefs.setValue("search/custom",own);emit searchSitesChanged();}
}
void Library::browseSite(const QString &name,const QString &query){
    for(const auto &v:searchSites()){
        const auto site=v.toMap();
        if(site["name"]!=name||site["kind"]!="web")continue;
        auto link=site["url"].toString();
        if(link.contains("{q}")&&query.trimmed().isEmpty())link="https://"+QUrl(link.section("{q}",0,0),QUrl::TolerantMode).host();
        const auto url=QUrl::fromEncoded(link.replace("{q}",QUrl::toPercentEncoding(query.trimmed(),{},".")).toUtf8(),QUrl::StrictMode);
        if(url.scheme()!="https"||!QDesktopServices::openUrl(url))emit toast("无法打开这个网站",false);
        return;
    }
}
QStringList Library::words(const QString &list)const{
    return list=="recent"||list=="tags"?prefs.value("search/"+list).toStringList():QStringList{};
}
void Library::keepWords(const QString &list,const QStringList &words){
    if(list!="recent"&&list!="tags")return;
    QStringList kept;
    for(const auto &word:words){const auto w=word.simplified().left(80);if(!w.isEmpty()&&!kept.contains(w,Qt::CaseInsensitive))kept<<w;}
    prefs.setValue("search/"+list,kept.mid(0,list=="recent"?6:30));
}
