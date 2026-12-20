#pragma once
// Explicit opt-in smoke test only. No caller-supplied media or identity.
// All artwork must arrive via the real library implementation.
class PublicArtNetwork final : public QNetworkAccessManager {
public:
    QStringList requests;
    QNetworkReply *createRequest(Operation op,const QNetworkRequest &request,QIODevice *data)override{
        const auto u=request.url();
        const QStringList allowed{"v3.sg.media-imdb.com","v3-cinemeta.strem.io","api.bgm.tv","graphql.anilist.co","s4.anilist.co",
                                  "images.metahub.space","live.metahub.space","lain.bgm.tv","lain.bangumi.tv"};
        if(!allowed.contains(u.host())||u.scheme()!="https"||!u.userInfo().isEmpty()||u.port(443)!=443||
           request.hasRawHeader("Authorization"))qFatal("unexpected destination");
        requests<<u.toString();
        auto reply=QNetworkAccessManager::createRequest(op,request,data);
        connect(reply,&QNetworkReply::finished,this,[reply,u]{
            qInfo().noquote()<<"response"<<reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()
                <<u.toEncoded()<<int(reply->error())<<(reply->error()?reply->errorString():QString());
        });
        return reply;
    }
};
static int publicArtTest(){
    CHECK(QApplication::platformName()=="offscreen"&&qApp->property("offlineArtwork").toBool());
    qApp->setProperty("labArtworkOptIn",true);
    QTemporaryDir temp;CHECK(temp.isValid());
    const auto root=temp.filePath("Films");
    CHECK(QDir().mkpath(root));
    const QStringList files{
        "The.Naked.Gun.From.the.Files.of.Police.Squad.1988.1080p.BluRay.HEVC.x265.5.1.mkv",
        "The Naked Gun From the Files of Police Squad (1988).720p.mp4",
        "The Naked Gun 2.1.2.The.Smell.of.Fear.1991.1080p.mkv",
        "The Naked Gun 33.1.3.The.Final.Insult.1994.1080p.mkv",
        "The.Naked.Gun.2025.1080p.mkv",
        "The.Sheep.Detectives.2026.1080p.mkv",
        "Cowboy.Bebop.S01E01.mkv",
        "Breaking.Bad.2008.S01E01.mkv"
    };
    for(const auto &f:files)CHECK(writeFile(root+"/"+f,f.toUtf8()));
    QSettings prefs(temp.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("roots",QStringList{root});prefs.setValue("sort/default",root);
    prefs.setValue("policy/scanOnStartup",false);prefs.sync();
    auto net=std::make_unique<PublicArtNetwork>();auto transport=net.get();
    Library lib(temp.path(),temp.filePath("no-worker"),nullptr,std::move(net));
    lib.activate(true);
    QSignalSpy scanned(&lib,&Library::scanned);lib.scan();CHECK(scanned.wait(10000));
    QTest::qWait(350);CHECK(lib.movies().size()==8&&transport->requests.isEmpty());
    QMap<QString,QString> works;
    for(auto v:lib.movies()){
        auto row=v.toMap();
        const auto key=row["groupId"].toString();
        const auto filename=row["filename"].toString();
        CHECK(row["category"]==(filename.startsWith("Cowboy.")?"动画":filename.startsWith("Breaking.")?"电视剧":"电影"));
        works[row["category"]=="动画"?"anime":row["ep"].toString().isEmpty()?row["year"].toString():"tv"]=key;
        qInfo().noquote()<<"scan"<<row["filename"].toString()<<key<<row["displayTitle"].toString()<<row["year"].toString();
    }
    CHECK(works.size()==7);
    QTimer dialog;bool optIn=false;
    QObject::connect(&dialog,&QTimer::timeout,[&]{
        if(auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget())){
            auto box=d->findChild<QCheckBox*>();
            if(box&&!box->isChecked()){optIn=true;box->setChecked(true);d->accept();}
            else d->reject();
        }
    });
    dialog.start(50);lib.action("artSettings");dialog.stop();
    CHECK(optIn&&qApp->property("offlineArtwork").toBool());
    auto ready=[&]{
        for(const auto &k:works){
            auto entry=lib.artwork().value(k).toMap();
            if(!entry.contains("poster")||!entry.contains("banner"))return false;
        }
        return true;
    };
    const auto done=QTest::qWaitFor(ready,34000);
    TestShell shell(&lib);QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("desk",&shell);
    engine.load(QUrl("qrc:/test.qml"));CHECK(!engine.rootObjects().isEmpty());
    auto win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());CHECK(win);
    win->resize(1610,745);win->show();
    auto page=win->findChild<QQuickItem*>("library");CHECK(page);
    CHECK(QMetaObject::invokeMethod(page,"switchPage",Q_ARG(QVariant,QVariant(1))));
    page->setProperty("posters",true);page->setProperty("sortMode",1);
    prefs.sync();
    for(auto it=works.cbegin();it!=works.cend();++it){
        const auto key=it.value();
        auto entry=lib.artwork().value(key).toMap();
        for(const auto kind:{"poster","banner"}){
            const auto path=entry[kind].toUrl().toLocalFile();
            const auto source=prefs.value("work/"+pathKey(key)+"/art/"+kind).toMap();
            QImage image;if(!path.isEmpty())image.load(path);
            qInfo().noquote()<<"art"<<it.key()<<kind<<image.size()<<source["source"].toString()<<source["ids"].toStringList();
        }
        CHECK(QMetaObject::invokeMethod(page,"choose",Q_ARG(QVariant,QVariant(key))));
        QTest::qWait(480);
        CHECK(win->grabWindow().save("wall-"+it.key()+".png"));
    }
    page->setProperty("posters",false);
    CHECK(QMetaObject::invokeMethod(page,"choose",Q_ARG(QVariant,QVariant(works["1988"]))));
    QTest::qWait(450);CHECK(win->grabWindow().save("list.png"));
    CHECK(done&&transport->requests.filter("https://v3.sg.media-imdb.com/suggestion/t/tt").size()==6);
    auto count=transport->requests.size();
    lib.scan();CHECK(scanned.wait(10000));QTest::qWait(600);
    CHECK(ready()&&transport->requests.size()==count);
    qInfo()<<"PASS Lab opt-in, public art and cache reuse across a rescan";
    return 0;
}
