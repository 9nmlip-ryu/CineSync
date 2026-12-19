#include "mumble_import.h"
#include "voice.h"
#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFileDialog>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QTreeWidget>
#include <QFileInfo>
#include <QLineEdit>
#include <QScrollArea>

void Voice::importMumble(){
    dialog.open(this,[this]{
        MumbleImport migration(*this);
        if(migration.busy()){
            QMessageBox::information(nullptr,"从 Mumble 导入","请先断开语音或同步连接，停止试麦与重试。");
            return;
        }
        // Simulated voices must never discover the user's Mumble files or registry.
        migration.show(simulated
            ? MumbleSource::discover({QFileInfo(config.fileName()).absolutePath()})
            : MumbleSource::discover(MumbleSource::windowsRoots(),true));
    });
}

void MumbleImport::show(QList<MumbleSource> sources){
    QDialog dlg;
    dlg.setObjectName("mumbleImport");dlg.setWindowTitle("从 Mumble 导入");
    dlg.setWindowModality(Qt::ApplicationModal);dlg.setAttribute(Qt::WA_QuitOnClose,false);
    auto screen=dlg.screen()->availableGeometry();
    dlg.resize(qMin(900,screen.width()-24),qMin(690,screen.height()-30));
    QVBoxLayout main(&dlg);main.setContentsMargins(16,12,16,15);main.setSpacing(10);
    QScrollArea area;
    area.setWidgetResizable(true);area.setFrameShape(QFrame::NoFrame);
    main.addWidget(&area,1);
    auto content=new QWidget;
    area.setWidget(content);
    auto form=new QVBoxLayout(content);
    form->setContentsMargins(1,1,8,1);form->setSpacing(9);
    auto text=[&](QString value){
        auto label=new QLabel(value);label->setTextFormat(Qt::PlainText);label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addWidget(label);
        return label;
    };
    auto row=[&](QVBoxLayout *parent){
        auto layout=new QHBoxLayout;layout->setSpacing(8);parent->addLayout(layout);return layout;
    };
    auto button=[&](QHBoxLayout *line,QString title){
        auto b=new QPushButton(title);b->setAutoDefault(false);line->addWidget(b);
        return b;
    };
    text("只读预览  ·  保留原版配置，导入后不会自动连接或开麦。");
    auto top=row(form);
    auto detect=new QComboBox;detect->setMinimumContentsLength(12);
    detect->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    top->addWidget(detect,1);
    auto browse=button(top,"选择目录");auto files=button(top,"选择文件");auto refresh=button(top,"刷新预览");
    auto pathLabel=text({});
    auto certRow=row(form);
    auto useCert=new QCheckBox("导入个人身份");certRow->addWidget(useCert);
    auto fingerprintLabel=new QLabel;fingerprintLabel->setTextFormat(Qt::PlainText);
    fingerprintLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);certRow->addWidget(fingerprintLabel,1);
    auto unlock=button(certRow,"输入证书密码");
    auto browseId=button(certRow,"选择 .p12 / .pfx");
    auto list=new QTreeWidget;
    list->setObjectName("mumbleServers");
    list->setRootIsDecorated(false);list->setMinimumHeight(170);list->setSelectionMode(QAbstractItemView::NoSelection);
    list->setHeaderLabels({"服务器与地址","昵称","服务器资料","个人身份"});
    list->header()->setStretchLastSection(false);
    list->header()->setSectionResizeMode(0,QHeaderView::Stretch);list->header()->setMinimumSectionSize(128);
    list->setColumnWidth(1,150);list->setColumnWidth(2,152);list->setColumnWidth(3,175);
    list->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    form->addWidget(list,1);
    auto opts=row(form);
    auto all=button(opts,"全选");auto clear=button(opts,"全不选");opts->addSpacing(5);
    auto people=new QCheckBox;opts->addWidget(people);
    auto audioOption=new QCheckBox("使用原版音频设置");opts->addWidget(audioOption);opts->addStretch();
    auto settingsLabel=text({});
    auto optional=row(form);
    auto passwordsBox=new QCheckBox;auto tokensBox=new QCheckBox;auto pinsBox=new QCheckBox;
    optional->addWidget(passwordsBox);optional->addWidget(tokensBox);optional->addWidget(pinsBox);optional->addStretch();
    auto security=text("密码与令牌默认不导入。勾选后由 Windows 加密保存，仅从侧栏主动连接并验证服务器后使用。");
    auto notes=text({});
    auto actions=row(&main);
    auto rollback=button(actions,"撤销上次导入");rollback->setVisible(canUndo());
    auto summary=new QLabel;summary->setWordWrap(true);actions->addWidget(summary,1);
    auto cancel=button(actions,"取消");auto confirm=button(actions,"确认导入");confirm->setObjectName("brand");
    struct Controls {QTreeWidgetItem *item;QLineEdit *nick;QComboBox *profile,*identity;};
    QList<Controls> controls;
    auto read=[&]{
        Options selection;
        for(int i=0;i<controls.size();++i){
            auto &c=controls[i];
            if(c.item->checkState(0)!=Qt::Checked)continue;
            selection.selected<<Selection{i,c.nick->text(),c.profile->currentIndex()==1,c.identity->currentIndex()==1};
        }
        selection.identity=useCert->isChecked();selection.members=people->isChecked();selection.audio=audioOption->isChecked();
        selection.passwords=passwordsBox->isChecked();selection.tokens=tokensBox->isChecked();selection.trust=pinsBox->isChecked();
        return selection;
    };
    bool updating=false,valid=false;
    auto review=[&]{
        if(updating)return;
        updating=true;
        const auto selected=read();
        int count=0,overwrites=0;
        QSet<QString> ids;
        QString problem;
        for(int i=0;i<controls.size();++i){
            const auto &s=servers.at(i);auto &c=controls[i];
            bool active=c.item->checkState(0)==Qt::Checked;
            bool write=!s.existing||c.profile->currentIndex()==1;
            c.nick->setEnabled(active&&write&&!s.localOnly);
            c.profile->setEnabled(active&&c.profile->count()>1);
            c.identity->setEnabled(active&&selected.identity&&c.identity->count()>1);
            c.identity->setVisible(selected.identity);
            c.item->setText(3,selected.identity?"":s.hasIdentity?"保留本机":"不导入");
            if(!active)continue;
            ++count;
            if(ids.contains(s.id))problem="同一服务器请只选一个入口";
            ids.insert(s.id);
            if(write&&c.nick->text().trimmed().isEmpty())problem="请填写昵称";
            if(selected.identity&&c.identity->currentIndex()==1)++overwrites;
        }
        if(!valid)problem="请先选择有效的配置";
        if(!count&&!selected.audio&&valid)problem="请勾选要导入的项目";
        summary->setText(problem.isEmpty()?QString("已选 %1 / %2 个入口%3").arg(count).arg(controls.size())
            .arg(overwrites?QString("  ·  替换 %1 份身份").arg(overwrites):QString()):problem);
        confirm->setEnabled(problem.isEmpty());
        updating=false;
    };
    auto load=[&](QByteArray password=QByteArray()){
        updating=true;
        controls.clear();list->clear();
        const auto input=sources.value(detect->currentIndex());
        pathLabel->setToolTip(input.description());
        QStringList shortNames;
        for(auto &file:{input.database,input.settings,input.certificate})
            if(!file.isEmpty())shortNames<<(file.startsWith("HKCU")?"旧版注册表":QFileInfo(file).fileName());
        pathLabel->setText(shortNames.join("   ·   "));pathLabel->setVisible(!shortNames.isEmpty());
        valid=preview(input,password);password.fill(0);
        const bool hasId=valid&&!fingerprint.isEmpty();
        fingerprintLabel->setText(hasId?"SHA-256   "+fingerprint.left(23)+"…"+fingerprint.right(8):"未识别到有效身份");
        fingerprintLabel->setToolTip(fingerprint);
        unlock->setVisible(needsPassword);useCert->setEnabled(hasId);useCert->setChecked(hasId);
        int saved=0;
        for(int i=0;valid&&i<servers.size();++i){
            const auto &s=servers.at(i);
            auto item=new QTreeWidgetItem(list);
            const auto address=(s.host.contains(':')?"["+s.host+"]":s.host)+":"+QString::number(s.port);
            auto caption=(s.title.isEmpty()?QString():s.title+"\n")+address;
            item->setText(0,caption);item->setToolTip(0,caption+(s.hasPassword?"\n含已保存的密码":""));
            item->setSizeHint(0,QSize(120,52));
            item->setCheckState(0,s.duplicate||s.localOnly?Qt::Unchecked:Qt::Checked);
            auto nick=new QLineEdit(s.nick);nick->setPlaceholderText("填写昵称");nick->setMaxLength(64);
            auto profile=new QComboBox;
            if(!s.existing)profile->addItem("新增");
            else if(s.localOnly)profile->addItem("本机入口");
            else{
                profile->addItems({"保留本机","用原版替换"});
                profile->setToolTip("本机："+s.currentTitle+"  ·  "+s.currentNick+"\n原版："+s.title+"  ·  "+s.nick);
                nick->setText(s.currentNick);
            }
            auto cert=new QComboBox;
            if(!s.hasIdentity)cert->addItem("关联原版身份");
            else if(hasId&&s.existingFingerprint==fingerprint)cert->addItem("身份相同");
            else {
                cert->addItems({"保留本机身份","替换为原版身份"});
                cert->setToolTip("本机 SHA-256\n"+(s.existingFingerprint.isEmpty()?"无法读取":s.existingFingerprint)+"\n原版 SHA-256\n"+fingerprint);
            }
            list->setItemWidget(item,1,nick);list->setItemWidget(item,2,profile);list->setItemWidget(item,3,cert);
            controls<<Controls{item,nick,profile,cert};
            QObject::connect(profile,&QComboBox::currentIndexChanged,&dlg,[&,i,nick](int index){
                nick->setText(index?servers.at(i).nick:servers.at(i).currentNick);review();
            });
            QObject::connect(cert,&QComboBox::currentIndexChanged,&dlg,review);
            QObject::connect(nick,&QLineEdit::textChanged,&dlg,review);
            saved+=s.hasPassword;
        }
        auto option=[&](QCheckBox *box,int count,QString name,bool on=false){
            box->setText(QString("%1  ·  %2").arg(name).arg(count));box->setEnabled(valid&&count>0);
            box->setChecked(valid&&count&&on);
        };
        option(people,memberCount,"好友及成员偏好",true);
        audioOption->setChecked(false);audioOption->setEnabled(valid&&!audio.isEmpty());
        settingsLabel->setText("可用音频设置    "+audioSummary.join("  ·  "));settingsLabel->setVisible(valid&&!audioSummary.isEmpty());
        option(passwordsBox,saved,"已保存密码");option(tokensBox,tokenCount,"访问令牌");option(pinsBox,trustCount,"信任 SHA-256 指纹");
        tokensBox->setToolTip("令牌按原版服务器公钥匹配。导入全部令牌，仅对勾选的入口启用。");
        security->setVisible(valid&&(saved||tokenCount));
        notes->setText(valid?warnings.join("\n"):error);
        notes->setVisible(!notes->text().isEmpty());
        updating=false;review();
    };
    auto add=[&](const MumbleSource &s){
        sources<<s;
        auto file=!s.database.isEmpty()?s.database:!s.settings.isEmpty()?s.settings:s.certificate;
        auto dir=QDir::toNativeSeparators(QFileInfo(file).absolutePath());
        if(dir.size()>38)dir="…"+dir.right(37);
        detect->addItem(file.startsWith("HKCU")?"旧版 Mumble（注册表）":dir);
        detect->setItemData(detect->count()-1,s.description(),Qt::ToolTipRole);
        detect->setCurrentIndex(detect->count()-1);
    };
    auto original=sources;sources.clear();
    for(auto &s:original)add(s);
    if(sources.isEmpty()){sources<<MumbleSource{};detect->addItem("未检测到 Mumble");}
    detect->setCurrentIndex(0);
    QObject::connect(detect,&QComboBox::currentIndexChanged,&dlg,[&]{load();});
    QObject::connect(browse,&QPushButton::clicked,&dlg,[&]{
        auto dir=QFileDialog::getExistingDirectory(&dlg,"选择 Mumble 配置目录");
        if(!dir.isEmpty())add(MumbleSource::folder(dir));
    });
    QObject::connect(files,&QPushButton::clicked,&dlg,[&]{
        auto selected=QFileDialog::getOpenFileNames(&dlg,"选择数据库或设置（可多选）",{},"Mumble (*.sqlite *.db *.json *.ini *.conf)");
        if(selected.isEmpty())return;
        MumbleSource s;
        for(auto &file:selected){
            auto suffix=QFileInfo(file).suffix().toLower();
            auto &field=(suffix=="sqlite"||suffix=="db")?s.database:s.settings;
            if(!field.isEmpty()){QMessageBox::information(&dlg,"选择来源","每次最多选择一份数据库和一份设置。");return;}
            field=file;
        }
        add(s);
    });
    QObject::connect(browseId,&QPushButton::clicked,&dlg,[&]{
        auto path=QFileDialog::getOpenFileName(&dlg,"选择原版导出的个人身份",{},"PKCS#12 (*.p12 *.pfx *.pkcs12)");
        if(!path.isEmpty()){auto s=sources.value(detect->currentIndex());s.certificate=path;add(s);}
    });
    QObject::connect(unlock,&QPushButton::clicked,&dlg,[&]{
        bool ok=false;
        auto key=QInputDialog::getText(&dlg,"验证个人身份","证书密码（仅本次使用）",QLineEdit::Password,{},&ok);
        if(ok)load(key.toUtf8());
        key.fill(QChar(0));
    });
    QObject::connect(refresh,&QPushButton::clicked,&dlg,[&]{load();});
    QObject::connect(list,&QTreeWidget::itemChanged,&dlg,review);
    for(auto box:{useCert,people,audioOption,passwordsBox,tokensBox,pinsBox})QObject::connect(box,&QCheckBox::toggled,&dlg,review);
    auto toggle=[&](bool on){
        updating=true;QSet<QString> ids;
        for(int i=0;i<controls.size();++i){
            auto id=servers[i].id;controls[i].item->setCheckState(0,on&&!ids.contains(id)?Qt::Checked:Qt::Unchecked);ids.insert(id);
        }
        updating=false;review();
    };
    QObject::connect(all,&QPushButton::clicked,&dlg,[&]{toggle(true);});
    QObject::connect(clear,&QPushButton::clicked,&dlg,[&]{toggle(false);});
    QObject::connect(cancel,&QPushButton::clicked,&dlg,&QDialog::reject);
    auto finish=[&](bool ok){
        if(!ok){QMessageBox::warning(&dlg,"未执行迁移",error);return;}
        QMessageBox::information(&dlg,"Mumble 配置与身份",result);dlg.accept();
    };
    QObject::connect(rollback,&QPushButton::clicked,&dlg,[&]{
        if(QMessageBox::question(&dlg,"撤销上次导入","恢复导入前的资料和身份？后续修改过的项目会阻止撤销。",
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)finish(undo());
    });
    QObject::connect(confirm,&QPushButton::clicked,&dlg,[&]{
        auto selected=read();
        QStringList details;
        if(selected.identity&&!selected.selected.isEmpty())details<<"将个人身份关联到尚无证书的入口，仅覆盖明确选择替换的身份。";
        if(!selected.identity&&!selected.selected.isEmpty())details<<"本次不导入个人身份。缺少原证书时，注册昵称可能无法登录。";
        if(selected.members&&!selected.selected.isEmpty())details<<"导入好友及成员偏好，保留本机已有设置。";
        if(selected.audio)details<<"将应用预览中的音频设置。";
        if(selected.passwords)details<<"将保存选中入口的原版密码。";
        if(selected.tokens)details<<"将保存原版的全部访问令牌，按服务器公钥匹配。";
        if(selected.trust){
            for(auto &choice:selected.selected){
                const auto &s=servers[choice.index];
                if(!s.pin.isEmpty())details<<"信任 "+s.host+"  "+s.pin;
            }
        }
        details<<"保存变更时将更新最近一次撤销备份。确认继续？";
        if(QMessageBox::question(&dlg,"导入到 CineSync",summary->text()+"\n"+details.join("\n"),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)finish(apply(selected));
    });
    load();
    dlg.exec();
}
