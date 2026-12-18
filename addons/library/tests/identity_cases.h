#include <QListWidget>
static int identityCases(){
    auto stop=std::make_shared<std::atomic_bool>(false);
    QTemporaryDir profile;CHECK(profile.isValid());
    const auto root=profile.filePath("Media"),db=profile.filePath("catalog.sqlite");
    CHECK(QDir().mkpath(root));
    const auto first=root+"/Alpha.1982.mkv",second=root+"/Beta.1982.[imdb-tt1234567].mkv";
    const auto third=root+"/Gamma.1982.[tmdb-789].mkv";
    for(auto file:{first,second,third})CHECK(writeFile(file,file.toUtf8()));
    CHECK(writeFile(root+"/Alpha.1982.nfo","<movie><uniqueid type=\"imdb\">tt1234567</uniqueid><uniqueid type=\"tmdb\">321</uniqueid></movie>"));
    auto indexed=indexMovies(db,{root},stop);
    CHECK(indexed.rows.size()==3&&indexed.inspected==3&&indexed.reused==0);
    auto cached=indexMovies(db,{root},stop);
    CHECK(cached.reused==3&&cached.inspected==0);
    auto more=root+"/Fourth.S01E09.[bangumi-88].mkv";
    CHECK(writeFile(more,"test"));
    auto added=indexMovies(db,{root},stop);CHECK(added.reused==3&&added.inspected==1);
    CHECK(writeFile(root+"/.cinesync-skip","[\"Alpha.1982.mkv\"]"));
    CHECK(indexMovies(db,{root},stop).rows.size()==3);
    CHECK(QFile::remove(root+"/.cinesync-skip"));
    const auto ref=Titles::resolve(added.rows);
    QMap<QString,QString> keys;
    for(int i=0;i<added.rows.size();++i)keys[added.rows[i].toMap()["path"].toString()]=ref[i].toMap()["providerId"].toString();
    CHECK(keys[first]=="tmdb:321"&&keys[second]==keys[first]&&keys[third]=="tmdb:789"&&keys[more]=="bangumi:88");
    QVariantList collision{
        QVariantMap{{"title","同名"},{"providerId","tmdb:1"},{"providerIds",QStringList{"imdb:tt1234567"}}},
        QVariantMap{{"title","同名"},{"providerId","tmdb:2"},{"providerIds",QStringList{"imdb:tt1234567"}}}};
    auto ambiguous=Titles::resolve(collision);
    CHECK(ambiguous[0].toMap()["providerId"]!=ambiguous[1].toMap()["providerId"]);
    QString label;
    CHECK(!download::torrentId("d4:infod4:name5:Movieee",&label).isEmpty()&&label=="Movie");
    QSettings settings(profile.filePath("native.ini"),QSettings::IniFormat);
    settings.setValue("roots",QStringList{root});settings.setValue("sort/default",root);settings.sync();
    auto read=[](Library &desk,const QString &path){
        for(const auto &v:desk.movies())if(v.toMap()["path"]==path)return v.toMap();
        return QVariantMap{};
    };
    auto scan=[](Library &desk){
        QSignalSpy scans(&desk,&Library::scanned);desk.action("scan");
        return QTest::qWaitFor([&]{return !scans.isEmpty();},6000);
    };
    auto correct=[&](Library &desk,int mode,QString target={}){
        int checked=-1;bool saved=false;
        QTimer t;
        QObject::connect(&t,&QTimer::timeout,[&]{
            if(auto m=qobject_cast<QMenu*>(QApplication::activePopupWidget())){
                for(auto a:m->actions())if(a->objectName()=="correctWork"){
                    m->setActiveAction(a);QTest::keyClick(m,Qt::Key_Return);return;
                }
                m->close();return;
            }
            auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!d)return;
            auto op=d->findChild<QComboBox*>("matchMode");
            if(!op){d->reject();return;}
            op->setCurrentIndex(mode);
            auto files=d->findChild<QListWidget*>("matchFiles");checked=0;
            for(int i=0;i<files->count();++i)checked+=files->item(i)->checkState()==Qt::Checked;
            if(mode==0){
                auto list=d->findChild<QComboBox*>("matchTarget");
                for(int i=0;i<list->count();++i)if(list->itemData(i).toMap()["groupId"]==target)list->setCurrentIndex(i);
            }
            d->findChild<QLineEdit*>("matchTitle")->setText("独立影片");
            d->findChild<QLineEdit*>("matchNumber")->setText("3456");
            auto ok=d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            saved=ok->isEnabled();if(saved)ok->click();else d->reject();
        });
        t.start(15);desk.action("item",read(desk,second)["ident"].toInt());
        return saved&&checked==1;
    };
    {
        Library desk(profile.path(),profile.filePath("missing"));CHECK(scan(desk));
        const auto original=read(desk,first)["groupId"];
        CHECK(original==read(desk,second)["groupId"]);
        CHECK(correct(desk,1)&&read(desk,second)["groupId"]!=original&&read(desk,first)["groupId"]==original);
        CHECK(scan(desk)&&read(desk,second)["displayTitle"]=="独立影片");
        auto target=read(desk,third)["groupId"].toString();
        CHECK(correct(desk,0,target)&&read(desk,second)["groupId"]==target);
        CHECK(correct(desk,2)&&read(desk,second)["autoId"]=="tmdb:3456");
        bool warned=false;
        QTimer close;
        QObject::connect(&close,&QTimer::timeout,[&]{
            if(auto ask=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())){
                warned=ask->objectName()=="versionConflict"&&ask->informativeText().contains("2160")==false&&ask->informativeText().contains("4K");
                ask->reject();
            }
        });
        close.start(20);
        desk.eventFromHost("link.receive",{{"url","magnet:?xt=urn:btih:0123456789012345678901234567890123456789&dn=Fourth.S01E09.4K.WEB-DL"}});
        CHECK(warned&&desk.jobs().isEmpty());
    }
    {
        Library desk(profile.path(),profile.filePath("missing"));CHECK(scan(desk));
        CHECK(read(desk,second)["autoId"]=="tmdb:3456");
        CHECK(correct(desk,3)&&read(desk,first)["groupId"]==read(desk,second)["groupId"]);
        CHECK(download::readFile(first)==first.toUtf8()&&download::readFile(second)==second.toUtf8());
    }
    return 0;
}
