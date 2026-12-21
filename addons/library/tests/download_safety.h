#pragma once
// All requests terminate in this fake network. No external transport or
// real library directory is ever used.
class AttachmentTransport final: public QNetworkAccessManager {
public:
    int requests=0,mode=0;
    QByteArray meta="d4:infod6:lengthi8e4:name8:test.bin12:piece lengthi16384e6:pieces20:"+
        QCryptographicHash::hash("CineSync",QCryptographicHash::Sha1)+"ee";
    QNetworkReply *createRequest(Operation,const QNetworkRequest &request,QIODevice *)override{
        auto url=request.url();
        QByteArray data;
        if(url.path().endsWith(".torrent")){
            ++requests;
            if(mode==0&&requests==1)data="invalid";
            else if(mode==1||(mode==0&&requests==2)){data=meta;data.replace("test.bin","also.bin");}
            else data=meta;
        }else{
            data="<rss><channel>";
            for(int i=0;i<4;++i){
                data+="<item><title>Test.2020</title><link>https://"+url.host().toUtf8()+"/item</link><infohash>"+
                    download::torrentId(meta).toLatin1()+"</infohash><enclosure url=\"https://"+url.host().toUtf8()+
                    "/Download/"+QByteArray::number(i)+".torrent\"/></item>";
            }
            data+="</channel></rss>";
        }
        return new SearchFixtureReply(request,data,this);
    }
};

static int attachmentRaceTest(){
    const QString base="magnet:?xt=urn:btih:"+QString(40,'a');
    auto tracker=[](QString url){return "&tr="+QUrl::toPercentEncoding(url);};
    auto good=tracker("https://127.0.0.1:1/announce");
    QString link=base+good+good;
    for(auto url:{"http://name@127.0.0.1/announce","https://127.0.0.1/announce?x=1","https://127.0.0.1/x/announce",
                  "https://127.0.0.1/%78/announce","https://127.0.0.1/announce#private","file:///announce"})link+=tracker(url);
    CHECK(download::magnet(link)==base+good);
    CHECK(download::magnet(base,"magnet:?xt=urn:btih:"+QString(40,'b')+good)==base);
    for(int i=2;i<52;++i)link+=tracker(QString("udp://127.0.0.1:%1/announce").arg(i));
    CHECK(download::magnet(link).count("&tr=")==32);
    for(int mode:{0,1,2,3}){
        QTemporaryDir temp;CHECK(temp.isValid());
        auto network=std::make_unique<AttachmentTransport>();
        auto *fixture=network.get();
        fixture->mode=mode;
        QSettings prefs(temp.filePath("native.ini"),QSettings::IniFormat);
        const auto root=temp.filePath("library");CHECK(QDir().mkpath(root));
        prefs.setValue("roots",QStringList{root});prefs.setValue("sort/default",root);prefs.sync();
        Library desk(temp.path(),temp.filePath("no-worker"),nullptr,std::move(network));
        desk.activate(true);
        QSignalSpy ready(&desk,&Library::resultsReady);
        desk.request("lookup","Test 2020",0);
        CHECK(QTest::qWaitFor([&]{return !ready.isEmpty()&&!ready.last()[2].toBool();},3000));
        const auto rows=ready.last()[0].toList();
        CHECK(rows.size()==1&&rows[0].toMap()["attachments"].toStringList().size()==3);
        QElapsedTimer elapsed;elapsed.start();
        desk.request("get","",0);desk.request("get","",0);
        CHECK(fixture->requests==3);
        if(mode==3){
            desk.request("cancel","",0);QTest::qWait(100);
            CHECK(desk.jobs().isEmpty());
            continue;
        }
        CHECK(QTest::qWaitFor([&]{return desk.jobs().size()==1;},2000));
        const auto id=desk.jobs().first().toMap()["ident"].toString();
        const auto config=temp.filePath("tasks/"+id);
        CHECK(QFile::exists(config+"/magnet.txt"));
        CHECK(QFile::exists(config+"/meta.torrent")==(mode!=1));
        CHECK(desk.jobs().size()==1);
        qInfo()<<"Attachment fixture"<<mode<<"requests"<<fixture->requests<<"elapsed ms"<<elapsed.elapsed();
    }
    return 0;
}

static int redistributionTest(){
    QTemporaryDir temp;CHECK(temp.isValid());
    QSettings prefs(temp.filePath("policy.ini"),QSettings::IniFormat);
    constexpr int M=1024*1024;
    prefs.setValue("down",12*1024);prefs.setValue("up",3*1024);
    prefs.setValue("bt/policy",1);prefs.setValue("bt/down",6*1024);prefs.setValue("bt/up",768);
    QMap<int,QJsonObject> jobs;
    for(int i:{1,2,3})jobs[i]={{"windowDown",i==1?4*M:0},{"windowUp",i==2?M:0}};
    auto budget=transferBudgets(prefs,jobs,false);
    auto sum=[&](QString k){return budget[1][k].toInt()+budget[2][k].toInt()+budget[3][k].toInt();};
    CHECK(sum("down")==12*M&&budget[1]["down"].toInt()>11*M);
    CHECK(sum("up")==3*M&&budget[2]["up"].toInt()>2*M);
    jobs[1]["downCap"]=7*1024;
    CHECK(transferBudgets(prefs,jobs,false)[1]["down"]==7*M);
    jobs[1].remove("downCap");
    budget=transferBudgets(prefs,jobs,true);
    CHECK(sum("down")==6*M&&sum("up")==768*1024);
    int previous=0;
    for(int level:{1,2,3}){
        for(int i:{2,3}){jobs[i]["windowDown"]=M;jobs[i]["recoverDown"]=level;}
        budget=transferBudgets(prefs,jobs,false);
        CHECK(sum("down")==12*M&&budget[2]["down"].toInt()>previous);
        previous=budget[2]["down"].toInt();
    }
    CHECK(previous==4*M);
    prefs.setValue("down",0);prefs.setValue("up",0);
    budget=transferBudgets(prefs,jobs,false);
    CHECK(sum("down")==0&&sum("up")==0);
    return 0;
}

static int queueHandoffTest(const QString &worker,bool measure=false){
    QTemporaryDir temp;CHECK(temp.isValid());
    auto stage=[&](int n){return temp.filePath("payload/"+QString::number(n));};
    auto cfg=[&](int n){return temp.filePath("tasks/"+QString::number(n));};
    for(int n:{1,2,3,4,5})CHECK(QDir().mkpath(stage(n))&&QDir().mkpath(cfg(n)));
    const int pieces=measure?768:1;
    QByteArray data(measure?262144:16384,'4');
    const auto hashes=QCryptographicHash::hash(data,QCryptographicHash::Sha1).repeated(pieces);
    QByteArray info="d6:lengthi"+QByteArray::number(pieces*data.size())+"e4:name8:test.bin12:piece lengthi"+
        QByteArray::number(data.size())+"e6:pieces"+QByteArray::number(hashes.size())+":"+hashes+"e";
    CHECK(writeFile(stage(5)+"/.cinesync-incomplete",{}));
    QFile source(stage(5)+"/test.bin");CHECK(source.open(QIODevice::NewOnly|QIODevice::WriteOnly));
    for(int i=0;i<pieces;++i)CHECK(source.write(data)==data.size());
    source.close();
    CHECK(writeFile(cfg(5)+"/meta.torrent","d4:info"+info+"e"));
    int port=0;bool ready=false;
    QProcess seeder;
    QObject::connect(&seeder,&QProcess::readyReadStandardOutput,[&]{
        while(seeder.canReadLine()){
            auto msg=QJsonDocument::fromJson(seeder.readLine()).object();
            if(msg.contains("port"))port=msg["port"].toInt();
            if(msg["verified"].toBool())ready=true;
        }
    });
    seeder.start(worker+platform::worker,QStringList{});
    const QJsonObject seed{{"config",cfg(5)},{"path",stage(5)},{"offline",true},{"seed",true},{"report_port",true},{"selected",QJsonArray{0}}};
    seeder.write(QJsonDocument(seed).toJson(QJsonDocument::Compact)+"\n");
    CHECK(QTest::qWaitFor([&]{return ready&&port;},6000));
    for(int id:{1,2,3,4}){
        QJsonObject job{{"id",id},{"path",stage(id)},{"name","local"},{"offline",true},{"selected",QJsonArray{0}}};
        if(id==4){
            job["loopback_port"]=port;
            job["limit_loopback"]=measure;
            CHECK(writeFile(cfg(id)+"/meta.torrent","d4:info"+info+"e"));
        }else CHECK(writeFile(cfg(id)+"/magnet.txt","magnet:?xt=urn:btih:"+QByteArray::number(id).rightJustified(40,'0')));
        CHECK(writeFile(cfg(id)+"/job.json",QJsonDocument(job).toJson()));
    }
    QSettings prefs(temp.filePath("native.ini"),QSettings::IniFormat);
    prefs.setValue("bt/active",3);prefs.setValue("bt/resume",measure?QStringList{"1","2","4"}:QStringList{"1","2","3","4"});
    prefs.setValue("down",12*1024);prefs.sync();
    int peak=0;
    Library desk(temp.path(),worker);
    QObject::connect(&desk,&Library::downloadsChanged,[&]{peak=qMax(peak,desk.property("transferStatus").toMap()["active"].toInt());});
    desk.activate(true);
    if(measure){
        auto progress=[&]{
            for(auto row:desk.jobs())if(row.toMap()["ident"]==4)return row.toMap()["fraction"].toDouble()*192.;
            return 0.;
        };
        QTest::qWait(3000);
        const double early=progress();
        QTest::qWait(7000);
        const double initial=(progress()-early)/7.;
        QTest::qWait(7000);
        const double before=progress();
        QTest::qWait(6000);
        const double after=(progress()-before)/6.;
        qInfo()<<"12 MiB/s loopback, first and reclaimed windows MiB/s"<<initial<<after;
        CHECK(initial>2.5&&initial<5.5&&after>7&&after<13.5);
        CHECK(QTest::qWaitFor([&]{return progress()==192.;},24000));
        QFile copy(stage(4)+"/test.bin");CHECK(copy.open(QIODevice::ReadOnly));
        for(int i=0;i<pieces;++i)CHECK(copy.read(data.size())==data);
        CHECK(copy.atEnd());
        CHECK(desk.quiesce());
        seeder.write("{\"stop\":true}\n");CHECK(seeder.waitForFinished(5000));
        return 0;
    }
    CHECK(QTest::qWaitFor([&]{
        int waiting=0;
        for(auto row:desk.jobs())if(row.toMap()["sub"].toString().contains("已等待"))++waiting;
        return waiting==3;
    },7000));
    // Advance only the host's elapsed-time reference; all three real workers
    // report stalled on the next heartbeat. No production timeout override.
    QElapsedTimer elapsed;elapsed.start();
    for(auto *p:desk.findChildren<QProcess*>())if(p->property("priorWait").isValid())p->setProperty("priorWait",-150);
    CHECK(QTest::qWaitFor([&]{return download::readFile(stage(4)+"/test.bin")==data;},9000));
    qInfo()<<"Handoff to verified first block ms"<<elapsed.elapsed();
    CHECK(QTest::qWaitFor([&]{return desk.property("transferStatus").toMap()["active"]==2;},4000));
    QTest::qWait(650);
    int snapshots=0;
    for(int id:{1,2,3})if(QFile::exists(cfg(id)+"/resume.bin"))++snapshots;
    CHECK(peak==3&&snapshots==1&&desk.property("transferStatus").toMap()["queued"]==1);
    CHECK(desk.quiesce());
    seeder.write("{\"stop\":true}\n");CHECK(seeder.waitForFinished(5000));
    return 0;
}
