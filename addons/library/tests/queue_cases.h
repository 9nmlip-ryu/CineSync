#pragma once
// Included by download_tests.cpp to use the same real menus and Qt event loop.
QMap<int,QJsonObject> transferBudgets(QSettings &,const QMap<int,QJsonObject> &,bool);

static int queueTest(const QString &worker){
    QTemporaryDir home;
    CHECK(home.isValid());
    QSettings prefs(home.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("down",900);
    prefs.setValue("up",120);
    prefs.setValue("bt/policy",1);
    prefs.setValue("bt/down",200);
    prefs.setValue("bt/up",30);
    const QMap<int,QJsonObject> jobs{{1,{{"downCap",100},{"upCap",5}}},{2,{}},{3,{{"complete",true}}}};
    auto budget=transferBudgets(prefs,jobs,false);
    CHECK(budget[1]["down"]==100*1024&&budget[2]["down"]==800*1024);
    CHECK(budget[1]["up"]==5*1024&&budget[2]["up"].toInt()+budget[3]["up"].toInt()==115*1024);
    auto measured=jobs;
    measured[1].remove("downCap");
    measured[2]["idleSeconds"]=24;
    measured[1]["speed"]=80000;
    budget=transferBudgets(prefs,measured,false);
    CHECK(budget[1]["down"].toInt()>budget[2]["down"].toInt()&&budget[2]["down"].toInt()>0);
    CHECK(budget[1]["down"].toInt()+budget[2]["down"].toInt()==900*1024);
    measured[1]["speed"]=0;
    budget=transferBudgets(prefs,measured,false);
    CHECK(budget[1]["down"]==450*1024&&budget[2]["down"]==450*1024);
    budget=transferBudgets(prefs,jobs,true);
    CHECK(budget[1]["down"]==100*1024&&budget[2]["down"]==100*1024);
    CHECK(budget[2]["up"].toInt()+budget[3]["up"].toInt()==25*1024);
    prefs.setValue("bt/policy",2);
    CHECK(transferBudgets(prefs,jobs,true)[1]["hold"].toBool());
    prefs.setValue("bt/active",1);
    prefs.setValue("bt/resume",QStringList{"41","41","42","43","44","45","46","98"});
    prefs.setValue("sort/auto",false);
    prefs.sync();
    auto cfg=[&](int id){return home.filePath("tasks/"+QString::number(id));};
    auto stage=[&](int id){return home.filePath("media/"+QString::number(id));};
    for(int id:{41,42,43,44,45,46}){
        CHECK(QDir().mkpath(cfg(id))&&QDir().mkpath(stage(id)));
        QJsonObject job{{"id",id},{"path",stage(id)},{"name",QString("离线任务 %1").arg(id)},
                        {"offline",true},{"testTimeout",120}};
        if(id==41)job["verify"]=QJsonValue::Null;
        if(id==44)job["owner"]="wrong-folder";
        CHECK(writeFile(cfg(id)+"/job.json",QJsonDocument(job).toJson()));
        CHECK(writeFile(cfg(id)+"/magnet.txt","magnet:?xt=urn:btih:"+QByteArray::number(id).rightJustified(40,'0')));
        CHECK(writeFile(stage(id)+"/original.mkv","kept"));
    }
    auto row=[](Library &desk,int id){
        for(const auto &r:desk.jobs())if(r.toMap()["ident"].toInt()==id)return r.toMap();
        return QVariantMap{};
    };
    auto status=[](Library &desk){return desk.property("transferStatus").toMap();};
    const QString shots=qEnvironmentVariable("LIBRARY_QA_SHOTS");
    {
        TestShell shell(nullptr);shell.busy=true;
        Library desk(home.path(),worker,&shell);
        shell.workspace=&desk;
        desk.setRunMode("demand");
        desk.activate(true);
        auto lamp=[&]{return desk.railActivity().value("state").toString();};
        CHECK(lamp().isEmpty());
        auto rank=[&](int id){return row(desk,id)["queuePosition"].toInt();};
        auto started=[&](int id){return row(desk,id)["sub"].toString().contains("已等待");};
        CHECK(status(desk)["active"]==0&&status(desk)["queued"]==6&&rank(46)==6);
        shell.busy=false;desk.eventFromHost("session.changed",{});
        CHECK(status(desk)["active"]==0&&status(desk)["queued"]==6);
        desk.setForeground(true);
        CHECK(QTest::qWaitFor([&]{return started(41);},6000));
        CHECK(lamp()=="busy"&&desk.railActivity()["detail"].toString().contains("获取元数据"));
        desk.preference("policy/backgroundTransfers",false);
        desk.setForeground(false);
        CHECK(QTest::qWaitFor([&]{return status(desk)["active"]==0;},6500));
        CHECK(rank(41)==1&&rank(46)==6&&!status(desk)["paused"].toBool()&&lamp().isEmpty());
        desk.setForeground(true);
        const bool resumed=QTest::qWaitFor([&]{return started(41);},6000);
        if(!resumed)qInfo()<<"resume state"<<row(desk,41)<<status(desk)<<desk.status();
        CHECK(resumed);
        desk.preference("policy/backgroundTransfers",true);
        desk.setRunMode("tasks");desk.setForeground(false);
        CHECK(status(desk)["active"]==1);
        CHECK(status(desk)["active"]==1&&rank(42)==1&&rank(46)==5);
        CHECK(command(desk,45,"队列置顶")&&rank(45)==1);
        CHECK(command(desk,45,"下移一位")&&rank(45)==2);
        CHECK(command(desk,45,"上移一位")&&rank(45)==1);
        CHECK(command(desk,45,"队列置底")&&rank(45)==5);
        CHECK(command(desk,42,"移除任务，保留")&&row(desk,42).isEmpty());
        CHECK(QFile::exists(stage(42)+"/original.mkv"));
        CHECK(command(desk,43,"移出队列并暂停")&&rank(43)==0);
        CHECK(rank(44)==1&&rank(46)==2);
        shell.busy=true;desk.eventFromHost("session.changed",{});
        CHECK(command(desk,41,"暂停"));
        CHECK(QTest::qWaitFor([&]{return status(desk)["active"]==0;},7000));
        CHECK(rank(44)==1&&QFileInfo(cfg(41)+"/resume.bin").size()>0);
        shell.busy=false;desk.eventFromHost("session.changed",{});
        CHECK(QTest::qWaitFor([&]{return started(46);},6000));
        CHECK(rank(44)==0&&rank(45)==1&&!QFile::exists(stage(44)+"/.cinesync-incomplete"));
        CHECK(lamp()=="error");
        desk.popupMenu();
        auto *quick=qobject_cast<QMenu*>(QApplication::activePopupWidget());
        CHECK(quick&&quick->objectName()=="libraryQuickMenu");
        for(auto *a:quick->actions())if(a->text()=="清除异常提示")a->trigger();
        quick->close();
        CHECK(lamp()=="busy");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("desk",&shell);
        engine.load(QUrl("qrc:/test.qml"));
        CHECK(!engine.rootObjects().isEmpty());
        auto win=qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        CHECK(win);
        win->setProperty("mode",0);win->show();
        auto library=win->findChild<QQuickItem *>("library");
        CHECK(library);
        library->setProperty("downloading",true);
        QTest::qWait(250);
        auto toggle=win->findChild<QQuickItem *>("pauseAll");
        CHECK(toggle&&toggle->isVisible());
        for(auto name:{"part-run","part-queue"}){
            auto part=win->findChild<QQuickItem *>(name);
            CHECK(part&&part->isVisible());
        }
        if(!shots.isEmpty())CHECK(win->grabWindow().save(shots+"/queue.png"));
        QTest::mouseClick(win,Qt::LeftButton,{},toggle->mapToScene(toggle->boundingRect().center()).toPoint());
        CHECK(QTest::qWaitFor([&]{return status(desk)["paused"].toBool()&&status(desk)["active"]==0;},7000));
        CHECK(lamp().isEmpty());
        if(rank(46)!=1||rank(45)!=2)qWarning()<<status(desk)<<row(desk,46)<<row(desk,45);
        CHECK(rank(46)==1&&rank(45)==2&&QFileInfo(cfg(46)+"/resume.bin").size()>0);
        CHECK(desk.quiesce());
    }
    prefs.sync();
    CHECK(!prefs.contains("bt/resume")&&prefs.value("bt/pausedQueue").toStringList()==QStringList({"46","45"}));
    {
        Library desk(home.path(),worker);desk.activate(true);
        CHECK(status(desk)["paused"].toBool()&&status(desk)["queued"]==2&&status(desk)["active"]==0);
        bool edited=false;
        QTimer::singleShot(60,&desk,[&]{
            auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if(!dialog)return;
            auto tabs=dialog->findChild<QTabWidget*>();
            auto active=dialog->findChild<QSpinBox*>("activeJobs");
            auto peers=dialog->findChild<QSpinBox*>("connections");
            auto cache=dialog->findChild<QSpinBox*>("cacheMiB");
            auto disk=dialog->findChild<QComboBox*>("diskThreads");
            auto upnp=dialog->findChild<QCheckBox*>("upnp");
            auto nat=dialog->findChild<QCheckBox*>("natpmp");
            if(!tabs||!active||!peers||!cache||!disk||!upnp||!nat){dialog->reject();return;}
            tabs->setCurrentIndex(1);
            edited=active->isVisible()&&active->value()==1&&peers->value()==64&&disk->currentData()==2&&!upnp->isChecked()&&!nat->isChecked();
            if(!shots.isEmpty())edited&=dialog->grab().save(shots+"/settings.png");
            edited&=cache->value()==32;
            cache->setValue(48);
            active->setValue(2);peers->setValue(150);disk->setCurrentIndex(disk->findData(4));
            upnp->setChecked(true);nat->setChecked(true);
            dialog->accept();
        });
        desk.action("limits");
        prefs.sync();
        CHECK(edited&&prefs.value("bt/connections")==150&&prefs.value("bt/diskThreads")==4);
        CHECK(prefs.value("bt/cacheMiB")==48);
        CHECK(prefs.value("bt/upnp").toBool()&&prefs.value("bt/natpmp").toBool()&&prefs.value("down")==900);
        desk.action("bt-queue");
        CHECK(QTest::qWaitFor([&]{return status(desk)["active"]==2&&row(desk,45)["sub"].toString().contains("已等待");},6000));
        CHECK(!row(desk,41)["active"].toBool()&&!row(desk,43)["active"].toBool());
        const auto blocked=cfg(46)+"/resume.bin.tmp";
        const auto prior=download::readFile(cfg(46)+"/resume.bin");
        CHECK(!prior.isEmpty()&&QDir().mkdir(blocked));
        CHECK(!desk.quiesce()&&status(desk)["paused"].toBool()&&status(desk)["queued"]==2);
        CHECK(download::readFile(cfg(46)+"/resume.bin")==prior&&QDir().rmdir(blocked));
        desk.action("bt-queue");
        CHECK(QTest::qWaitFor([&]{return status(desk)["active"]==2&&row(desk,46)["sub"].toString().contains("已等待");},6000));
        CHECK(desk.quiesce()&&QFileInfo(cfg(45)+"/resume.bin").size()>0);
    }
    prefs.sync();
    CHECK(prefs.value("bt/resume").toStringList()==QStringList({"46","45"})&&!prefs.contains("bt/pausedQueue"));
    // One finished local file should release its slot, even when a different
    // task fails to start or times out without receiving metadata.
    prefs.setValue("bt/active",1);
    prefs.setValue("bt/resume",QStringList{"47","48","41"});
    prefs.sync();
    for(int id:{47,48}){
        CHECK(QDir().mkpath(cfg(id))&&QDir().mkpath(stage(id)));
        QJsonObject job{{"id",id},{"path",stage(id)},{"offline",true},{"selected",QJsonArray{0}},{"testTimeout",1}};
        CHECK(writeFile(cfg(id)+"/job.json",QJsonDocument(job).toJson()));
        if(id==47){
            QByteArray payload="CineSync";
            auto hash=QCryptographicHash::hash(payload,QCryptographicHash::Sha1);
            CHECK(writeFile(cfg(id)+"/meta.torrent","d4:infod6:lengthi8e4:name8:test.bin12:piece lengthi16384e6:pieces20:"+hash+"ee"));
            CHECK(writeFile(stage(id)+"/test.bin",payload));
        }else CHECK(writeFile(cfg(id)+"/magnet.txt","magnet:?xt=urn:btih:"+QByteArray("48").rightJustified(40,'0')));
    }
    {
        Library desk(home.path(),worker);desk.activate(true);
        CHECK(QTest::qWaitFor([&]{return row(desk,47)["completed"].toBool()&&row(desk,41)["active"].toBool();},9000));
        CHECK(status(desk)["queued"]==0&&status(desk)["active"]==1);
        CHECK(row(desk,48)["sub"].toString().startsWith("错误"));
        CHECK(desk.railActivity()["state"]=="error");
        CHECK(desk.quiesce());
    }
    return 0;
}
