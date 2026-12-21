#include <QListWidget>
static int groupCases(){
    auto film=[](QString year,int seconds=0,QString id={}){
        return QVariantMap{{"title","晴空回聲"},{"autoWork","晴空回声"},{"year",year},{"duration",seconds},{"autoId",id}};
    };
    auto group=[](QVariantList list,int index){
        Titles::groupFilms(list);
        return list[index].toMap()["filmGroup"].toString();
    };
    CHECK(group({film(""),film("2001")},0)==workKey("晴空回声",false,"2001"));
    CHECK(group({film(""),film("2001"),film("2026")},0).isEmpty());
    CHECK(group({film("2001"),film("2002")},1).isEmpty());
    CHECK(group({film("2001",3901),film("2002",4021)},1)==workKey("晴空回声",false,"2001"));
    CHECK(group({film("2001",3900),film("2002",4021)},1).isEmpty());
    CHECK(group({film("2001",3901),film("2002",3901),film("2003",3901)},1).isEmpty());
    CHECK(group({film("2001",0,"tmdb:3"),film("2002",0,"tmdb:3")},1)==workKey("@tmdb:3",false,"2001"));
    CHECK(group({film("2001",5000,"tmdb:3"),film("2002",5000,"tmdb:4")},1).isEmpty());
    auto manual=film("");manual["skipGrouping"]=true;
    CHECK(group({manual,film("2025")},0).isEmpty());
    auto row=film("2023");const auto q=Titles::identityQuery(row);
    CHECK(q["name"]=="晴空回聲");
    auto bad=row;bad["title"]="D:/私有/资源.mp4";CHECK(Titles::identityQuery(bad).isEmpty());
    auto entry=QJsonDocument::fromJson(R"json({
      "labels":{"zh":{"value":"晴空回声"},"en":{"value":"Sky Echo"}},
      "claims":{"P31":[{"mainsnak":{"datavalue":{"value":{"id":"Q11424"}}}}],
        "P1476":[{"mainsnak":{"datavalue":{"value":{"text":"Sky Echo","language":"en"}}}}],
        "P495":[{"mainsnak":{"datavalue":{"value":{"id":"Q142"}}}},{"mainsnak":{"datavalue":{"value":{"id":"Q30"}}}}],
        "P345":[{"mainsnak":{"datavalue":{"value":"tt1234567"}}}],
        "P4947":[{"mainsnak":{"datavalue":{"value":"42"}}}],
        "P4983":[{"mainsnak":{"datavalue":{"value":"87"}}}],
        "P577":[{"mainsnak":{"datavalue":{"value":{"time":"+2024-01-01T00:00:00Z","precision":11}}}}]}
      })json").object();
    QJsonObject results{{"Q1",entry}};
    auto record=Titles::wikiRecord(q,results);
    CHECK(record["countries"].toStringList()==QStringList({"法国","美国"})&&record["languages"].toStringList().isEmpty());
    auto translated=entry;auto facts=entry["claims"].toObject();facts.remove("P1476");translated["claims"]=facts;
    CHECK(Titles::wikiRecord(q,{{"Q1",translated}})["original"].toString().isEmpty());
    CHECK(record["original"]=="Sky Echo"&&record["providerIds"].toStringList().contains("tmdb:42"));
    CHECK(Titles::wikiRecord(q,{{"Q1",entry},{"Q2",entry}}).isEmpty());
    CHECK(Titles::wikiRecord(Titles::identityQuery(film("1990")),results).isEmpty());
    auto other=q;other["name"]="晴空";CHECK(Titles::wikiRecord(other,results).isEmpty());
    auto request=Titles::identityQuery(film("2023",0,"tmdb:42"));
    CHECK(Titles::wikiRecord(request,results)["providerId"]=="imdb:tt1234567");
    request["id"]="tmdb:43";CHECK(Titles::wikiRecord(request,results).isEmpty());
    request["series"]=true;request["id"]="tmdb:87";CHECK(Titles::wikiRecord(request,results).isEmpty());
    auto tv=QJsonDocument::fromJson(QJsonDocument(entry).toJson().replace("Q11424","Q5398426")).object();
    CHECK(Titles::wikiRecord(request,{{"Q4",tv}})["providerIds"].toStringList().contains("tmdb:87"));
    auto latin=film("2023");latin["title"]="Sky Echo";
    CHECK(Titles::identityQuery(latin)["english"].toBool());
    auto dirty=latin;dirty["title"]="Sky Echo BluRay HEVC";
    CHECK(Titles::identityQuery(dirty).isEmpty());
    QVariantList raw{row,latin};
    auto found=Titles::resolve(raw,{record});
    CHECK(found[0].toMap()["providerId"]=="tmdb:42"&&found[1].toMap()["providerId"]=="tmdb:42");
    row["providerId"]="imdb:tt1234567";latin["providerId"]="tmdb:42";
    raw={row,latin};found=Titles::resolve(raw,{record});
    CHECK(found[0].toMap()["providerId"]==found[1].toMap()["providerId"]);
    auto conflict=record;conflict["providerIds"]=QStringList{"imdb:tt1234567","tmdb:43"};
    found=Titles::resolve(raw,{record,conflict});
    CHECK(found[0].toMap()["providerId"]!=found[1].toMap()["providerId"]);
    return 0;
}
static int identityCases(){
    CHECK(groupCases()==0);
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
    {
        QTemporaryDir test;CHECK(test.isValid());
        auto dir=test.filePath("films");CHECK(QDir().mkpath(dir));
        CHECK(writeFile(dir+"/Inception.2010.mkv","cinema"));
        CHECK(writeFile(dir+"/晴空回声.mkv","undated"));
        CHECK(writeFile(dir+"/晴空回声.2023.mkv","dated"));
        QSettings s(test.filePath("native.ini"),QSettings::IniFormat);
        s.setValue("roots",QStringList{dir});
        s.setValue("work/"+pathKey(workKey("晴空回声",false,""))+"/displayName","保留名称");
        s.sync();
        TestShell shell(nullptr);Library lib(test.path(),test.filePath("missing"),&shell);CHECK(scan(lib));
        const auto un=read(lib,dir+"/晴空回声.mkv"),dated=read(lib,dir+"/晴空回声.2023.mkv");
        CHECK(!un.isEmpty()&&!dated.isEmpty()&&un["groupId"]==dated["groupId"]&&un["displayTitle"]=="保留名称");
        QVariantMap item;
        for(const auto &v:shell.catalogue)if(v.toMap()["path"]==dir+"/Inception.2010.mkv")item=v.toMap();
        CHECK(item.contains("matchIds")&&item["matchNames"].toStringList().contains("inception"));
        CHECK(item["matchNames"].toStringList().contains("盗梦空间"));
        CHECK(item["homeTitle"]=="盗梦空间"&&un["homeTitle"]=="保留名称");
        lib.eventFromHost("media.open",{{"id",item["ident"]}});
        CHECK(QTest::qWaitFor([&]{return !shell.played.isEmpty();},5000));
        CHECK(shell.played["matchNames"]==item["matchNames"]&&shell.played.contains("matchIds"));
        auto old=item;
        old["_playId"]="23";old["duration"]=1200.;old["position"]=441.;
        lib.eventFromHost("media.opened",old);lib.eventFromHost("media.position",old);
        const auto before="items/"+old["ident"].toString()+"/position";
        CHECK(s.value(before).toInt()==441);
        QFile replacementFile(dir+"/Inception.2010.mkv");
        CHECK(replacementFile.open(QFile::WriteOnly|QFile::Truncate));
        CHECK(replacementFile.write("a different movie")==17);
        replacementFile.close();
        CHECK(scan(lib));
        auto replacement=read(lib,dir+"/Inception.2010.mkv");
        CHECK(!replacement.isEmpty()&&replacement["ident"]!=old["ident"]&&replacement["sample"]!=old["sample"]);
        old["position"]=609.;lib.eventFromHost("media.position",old);
        CHECK(s.value(before).toInt()==441&&!s.contains("items/"+replacement["ident"].toString()+"/position"));
    }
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
