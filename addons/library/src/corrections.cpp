#include "library.h"
#include "titles.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QUuid>

void Library::correctWork(const QVariantMap &row){
    QDialog dlg;
    dlg.setWindowTitle("修正识别");dlg.setMinimumWidth(560);
    auto form=new QFormLayout(&dlg);
    auto action=new QComboBox;action->setObjectName("matchMode");
    action->addItems({"归入已有作品","拆分为独立作品","按资料库编号匹配","恢复自动识别"});
    form->addRow("操作",action);
    auto target=new QComboBox;target->setObjectName("matchTarget");
    target->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    form->addRow("目标作品",target);
    auto title=new QLineEdit(row["displayTitle"].toString());title->setMaxLength(140);title->setObjectName("matchTitle");
    auto year=new QLineEdit(row["year"].toString());year->setMaxLength(4);year->setPlaceholderText("可留空");
    form->addRow("片名",title);form->addRow("年份",year);
    auto source=new QComboBox;source->addItems({"TMDB","IMDb","Bangumi"});source->setObjectName("matchSource");
    auto number=new QLineEdit;number->setMaxLength(14);number->setObjectName("matchNumber");
    const auto ref=row["autoId"].toString();
    for(int n=0;n<source->count();++n)if(ref.startsWith(source->itemText(n).toLower()+":")){
        source->setCurrentIndex(n);number->setText(ref.section(':',1));break;
    }
    form->addRow("资料库",source);form->addRow("作品编号",number);
    auto files=new QListWidget;files->setObjectName("matchFiles");files->setMinimumHeight(165);
    const bool series=!row["ep"].toString().isEmpty()||row["extraSeries"].toBool();
    QSet<QString> ids;
    for(const auto &v:std::as_const(library)){
        const auto item=decorate(v.toMap());
        const auto group=item["groupId"].toString();
        if(item["omitted"].toBool()||prefs.value("items/"+item["ident"].toString()+"/hidden").toBool())continue;
        if(group==row["groupId"]){
            const auto path=item["path"].toString();
            auto line=new QListWidgetItem(item["ep"].toString()+"   "+QFileInfo(path).fileName(),files);
            line->setData(Qt::UserRole,item);line->setToolTip(path);
            line->setCheckState(item["ident"]==row["ident"]?Qt::Checked:Qt::Unchecked);
        }else if(!ids.contains(group)&&!item.contains("extraKind")&&series==!item["ep"].toString().isEmpty()){
            ids.insert(group);
            QStringList label;
            for(auto field:{"bilingualTitle","year","edition","autoId"})if(!item[field].toString().isEmpty())label<<item[field].toString();
            target->addItem(label.join(" · ")+"  —  "+QFileInfo(item["path"].toString()).fileName(),item);
        }
    }
    auto all=new QPushButton("全选 / 取消全选");all->setAutoDefault(false);
    form->addRow("选择文件",all);form->addRow(files);
    connect(all,&QPushButton::clicked,&dlg,[=]{
        bool select=false;
        for(int i=0;i<files->count();++i)if(files->item(i)->checkState()!=Qt::Checked)select=true;
        for(int i=0;i<files->count();++i)files->item(i)->setCheckState(select?Qt::Checked:Qt::Unchecked);
    });
    auto summary=new QLabel;summary->setWordWrap(true);summary->setTextFormat(Qt::PlainText);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    auto apply=buttons->button(QDialogButtonBox::Ok);apply->setText("确认修改");
    form->addRow(summary);form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
    auto provider=[=]{return source->currentText().toLower()+":"+number->text().trimmed().toLower();};
    auto preview=[=]{
        const int mode=action->currentIndex();
        int count=0;
        for(int i=0;i<files->count();++i)if(files->item(i)->checkState()==Qt::Checked)++count;
        form->setRowVisible(target,mode==0);form->setRowVisible(title,mode==1||mode==2);
        form->setRowVisible(year,!series&&(mode==1||mode==2));form->setRowVisible(source,mode==2);form->setRowVisible(number,mode==2);
        number->setPlaceholderText(source->currentIndex()==1?"例如 tt1675434":"正整数");
        auto display=mode==0?target->currentData().toMap()["bilingualTitle"].toString():mode==3?QString("自动识别"):title->text().trimmed();
        bool valid=count&&!display.isEmpty();
        if((mode==1||mode==2)&&!series&&!year->text().isEmpty()&&(year->text().toInt()<1888||year->text().toInt()>2099))valid=false;
        if(mode==2){valid&=Titles::validId(provider());display+=" · "+provider();}
        summary->setText(valid?QString("将 %1 个文件归到「%2」。只更新本地索引，保留原文件名和位置。").arg(count).arg(display):
                         "请选择文件并核对目标作品、年份及编号。");
        apply->setEnabled(valid);
    };
    connect(action,&QComboBox::currentIndexChanged,&dlg,preview);
    connect(target,&QComboBox::currentIndexChanged,&dlg,preview);
    connect(source,&QComboBox::currentIndexChanged,&dlg,preview);
    for(auto box:{title,year,number})connect(box,&QLineEdit::textChanged,&dlg,preview);
    connect(files,&QListWidget::itemChanged,&dlg,preview);
    if(!target->count())action->setCurrentIndex(1);
    preview();
    if(!dlg.exec()||!apply->isEnabled()||draining||quitting)return;
    const int mode=action->currentIndex();
    QVariantMap chosen;
    if(mode==0){
        auto value=target->currentData().toMap();
        for(auto field:{"groupId","work","displayTitle","autoId","autoOriginal","category","year","edition","aliases"})chosen[field]=value[field];
    }else if(mode==1||mode==2){
        const auto label=title->text().trimmed(),date=series?QString():year->text().trimmed();
        const auto id=mode==2?provider():QString();
        const auto unique=id.isEmpty()?"manual"+QUuid::createUuid().toString(QUuid::Id128):id;
        chosen={{"groupId",workKey("@"+unique,series,date)},{"displayTitle",label},{"work",label},{"year",date},
                {"category",row["category"]},{"autoId",id},{"aliases",QStringList{label}}};
        for(const auto &v:titleRecords){
            const auto meta=v.toMap();
            if(id.isEmpty()||meta["providerId"]!=id||series!=meta["series"].toBool())continue;
            if(!date.isEmpty()&&meta["year"]!=date)continue;
            chosen["autoOriginal"]=meta["original"];chosen["aliases"]=meta["names"].toStringList()+QStringList{label};break;
        }
    }
    for(int i=0;i<files->count();++i){
        const auto line=files->item(i);
        if(line->checkState()!=Qt::Checked)continue;
        const auto item=line->data(Qt::UserRole).toMap();
        const auto key="items/"+item["ident"].toString()+"/";
        prefs.remove(key+"seriesName");prefs.remove(key+"groupPinned");prefs.remove(key+"name");
        if(mode==3)prefs.remove(key+"match");
        else{chosen["sample"]=item["sample"];prefs.setValue(key+"match",chosen);}
    }
    prefs.sync();indexTitles(library);render();refreshPictures();
    notify(prefs.status()==QSettings::NoError?"已更新作品归类，原文件保持不变":"无法保存识别修正，请检查数据目录");
}
