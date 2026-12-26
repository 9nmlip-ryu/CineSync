#include "voice.h"
#include "mumble_wire.h"
#include "voice_quality.h"
#include <QApplication>
#include <QDialog>
#include <QListWidget>
#include <QBuffer>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <bit>
using namespace mumble;
#define CHECK(expr) do{if(!(expr)){qCritical()<<"check failed"<<__LINE__<<#expr;return 1;}}while(false)
struct VoiceChecks {
    static int run(){
        using namespace cinema;
        auto tone=VoiceAudio::testTone();
        Profile profile;
        CHECK(profile.bitrate(40000,false)<40000);
        CHECK(profile.bitrate(0,true)==40000);
        CHECK(Profile::select({{"quality",2}}).frameMs==10);
        Gate gate;CHECK(!gate.open(3000,.1,150,true,20));
        CHECK(gate.open(500,.95,150,true,20));
        for(int i=0;i<19;i++)CHECK(gate.open(0,0,150,true,20));
        CHECK(!gate.open(0,0,150,true,20)&&gate.trigger>=150);
        Stream stream;
        std::array<short,5760> out{};
        CHECK(stream.put(0,tone,false,0,profile));CHECK(stream.put(4,tone,false,5,profile));
        CHECK(stream.jitterMs(5)==3&&stream.jitterMs(2006)==-1);
        CHECK(stream.put(2,tone,false,10,profile));CHECK(!stream.put(4,tone,false,11,profile));
        CHECK(!stream.take(12,out.data()));CHECK(stream.put(8,tone,true,14,profile));
        for(int i=0;i<5;++i)CHECK(stream.take(20+i*20,out.data())==960);
        CHECK(stream.stats.decoded==4&&stream.stats.discarded==1&&stream.stats.concealed==1);
        CHECK(!stream.put(2,tone,false,110,profile));CHECK(!stream.take(120,out.data()));
        CHECK(stream.put(200,tone,false,1600,profile));
        CHECK(stream.take(1710,out.data())==960);
        CHECK(stream.take(1730,out.data())==960);CHECK(stream.take(1750,out.data())==960);
        CHECK(!stream.take(1770,out.data()));
        CHECK(stream.stats.concealed==3);
        Stream steady;
        for(int i=0;i<500;++i){
            CHECK(steady.put(2*i,tone,i==499,i*20,profile));
            if(i>0)CHECK(steady.take(i*20,out.data())>0);
        }
        auto finalSamples=steady.take(10000,out.data());
        qInfo()<<"Steady playout"<<steady.stats.decoded<<"real frames"<<steady.stats.concealed<<"concealed"<<steady.stats.discarded<<"discarded";
        CHECK(finalSamples==960);
        CHECK(steady.stats.decoded==500&&steady.stats.concealed==0);
        CHECK(steady.take(10020,out.data())==0&&!steady.put(998,tone,true,10021,profile));
        QTemporaryDir tmp;CHECK(tmp.isValid());
        {
            Voice log(tmp.filePath("history.ini"),true);
            log.host="localhost";log.nick="Test";log.session=1;log.html=true;
            log.users[1].hash="self";log.users[2].hash="friend";log.users[2].name="Guest";log.channels[0]="Root";
            log.setHideWelcome(true);
            log.dispatch(11,num(3,0)+str(5,"Welcome to the server"));CHECK(log.messages().isEmpty());
            log.dispatch(11,num(1,2)+num(3,0)+str(5,"欢迎来到频道"));CHECK(log.messages().size()==1);
            log.dispatch(11,num(1,2)+num(3,0)+str(5,"<!--cs1:0123456789abcdef0123456789abcdef:-->Hello"));
            auto line=log.messages().last().toMap()["lineId"].toString();
            CHECK(log.react(line,"❤️",true)&&log.searchMessages("HELLO").size()==1);
            log.post("Guest","private message",2);
            log.chat.clear();log.restoredChats.clear();log.privateChat(-1);
            CHECK(log.messages().size()==2&&log.messages().last().toMap()["historic"].toBool());
            CHECK(log.searchMessages("private").isEmpty()&&log.react(line,"❤️",false));
            log.privateChat(2);CHECK(log.messages().size()==1&&log.searchMessages("private").size()==1);
            log.users[2].hash="another";log.privateChat(2);CHECK(log.messages().isEmpty());
            log.users[1].channel=9;log.privateChat(-1);CHECK(log.messages().isEmpty());
            log.host="other";log.users[1].channel=0;log.privateChat(-1);CHECK(log.messages().isEmpty());
            log.session=-1;
        }
        {
            Voice log(tmp.filePath("activity.ini"),true);
            auto connectLocal=[&]{
                log.host="localhost";log.nick="Test";
                log.dispatch(7,num(1,0)+str(3,"Root"));
                log.dispatch(7,num(1,3)+num(2,0)+str(3,"Cinema"));
                log.dispatch(9,num(1,1)+str(3,"Test")+num(5,0)+str(15,"my-key"));
                log.dispatch(9,num(1,2)+str(3,"Existing")+num(5,0)+str(15,"friend")+num(9,1));
                log.dispatch(5,num(1,1));
            };
            auto last=[&]{return log.conversationFeed().last().toMap()["icon"].toString();};
            connectLocal();
            CHECK(log.conversationFeed().size()==1&&last()=="enter"&&log.messages().isEmpty());
            log.dispatch(9,num(1,2)+num(9,1)); // repeated roster update
            log.dispatch(9,num(1,3)+str(3,"Outside")+num(5,3));
            log.dispatch(9,num(1,3)+num(9,1));
            CHECK(log.conversationFeed().size()==1);
            log.dispatch(9,num(1,3)+num(5,0));
            CHECK(log.conversationFeed().size()==2&&last()=="enter");
            log.dispatch(9,num(1,2)+num(9,0));CHECK(last()=="mic");
            log.dispatch(9,num(1,2)+num(9,1)+num(10,1));CHECK(last()=="speakerOff");
            log.dispatch(9,num(1,2)+num(10,0));CHECK(last()=="speaker");
            log.dispatch(9,num(1,2)+num(9,0));CHECK(last()=="mic");
            log.dispatch(9,num(1,2)+num(9,1));CHECK(last()=="mute");
            log.dispatch(9,num(1,3)+num(5,3));CHECK(last()=="leave");
            log.dispatch(8,num(1,3));CHECK(log.conversationFeed().size()==8);
            CHECK(log.unread.isEmpty()&&log.messages().isEmpty()&&log.searchMessages("Existing").isEmpty());
            log.post("Existing","Keep this line",-1);
            const auto path=log.chatPath(-1);
            CHECK(QFileInfo(path).size()>0);
            auto stored=QFileInfo(path).size();
            log.dispatch(8,num(1,2));CHECK(last()=="leave");
            CHECK(log.conversationFeed().at(8).toMap()["body"]=="Keep this line");
            auto count=log.conversationFeed().size();
            log.setMic(true);CHECK(last()=="mic");
            log.dispatch(9,num(1,1)+num(9,0));CHECK(log.conversationFeed().size()==count+1);
            log.setDeaf(true);CHECK(last()=="speakerOff"&&log.conversationFeed().size()==count+2);
            log.setDeaf(false);CHECK(last()=="speaker");
            log.privateChat(-2);CHECK(log.conversationFeed().isEmpty());
            log.privateChat(-1);
            log.dispatch(9,num(1,1)+num(5,3));
            CHECK(log.conversationFeed().size()==1&&last()=="enter");
            log.dispatch(9,num(1,1)+num(5,0));
            CHECK(log.conversationFeed().size()>count&&last()=="enter");
            CHECK(QFileInfo(path).size()==stored);
            log.leave();CHECK(log.channelActivity.isEmpty()&&log.conversationFeed().isEmpty());
            connectLocal();
            CHECK(log.messages().size()==1&&log.messages().first().toMap()["body"]=="Keep this line");
            CHECK(log.conversationFeed().size()==2&&last()=="enter");
            log.setAudioEnabled(false);CHECK(log.channelActivity.isEmpty());
            log.dispatch(9,num(1,2)+num(9,0));CHECK(log.channelActivity.isEmpty());
            log.leave();
            qInfo()<<"PASS connection-only channel activity, roster, self echo, deafen, switching and reconnect";
        }
        {
            Voice offline(tmp.filePath("offline.ini"),true);
            offline.fromRetry=true;offline.failures=6;offline.lost("offline");
            CHECK(offline.info()["exhausted"].toBool()&&!offline.retry.isActive());
            offline.retryNow();
            CHECK(!offline.exhausted&&offline.retry.isActive());
            offline.leave();
            CHECK(!offline.retry.isActive()&&!offline.exhausted);
        }
        Voice v(tmp.filePath("voice.ini"),true);
        v.endpoint="test";v.host="127.0.0.1";v.nick="Test";
        v.dispatch(0,num(1,0x010500));
        v.dispatch(7,num(1,0)+str(3,"Root"));
        v.dispatch(7,num(1,3)+num(2,0)+str(3,"Room 3")+num(8,1)+num(11,4));
        v.dispatch(7,num(1,4)+num(2,3)+str(3,"星/月"));
        CHECK(v.channelPath(4)=="/Room%203/%E6%98%9F%2F%E6%9C%88");
        v.dispatch(9,num(1,1)+str(3,"Test")+num(5,0));
        v.dispatch(9,num(1,2)+str(3,"Guest")+num(5,3)+str(15,"hash2")+num(21,0)+num(21,4)+num(18,1));
        v.dispatch(5,num(1,1)+num(2,64000)+num(4,0x100));
        CHECK(v.online()&&!v.mic);
        v.action("hide",0);
        CHECK(!v.metadata[0].hidden);
        v.action("hide",3);
        CHECK(v.metadata[3].hidden&&!v.config.contains("hiddenChannels/test/3"));
        v.action("hide",4);
        CHECK(v.config.value("hiddenChannels/test/4")==v.channelPath(4));
        v.metadata[4].hidden=false;v.cacheChannels();
        CHECK(v.metadata[4].hidden);
        v.action("hide",4);
        CHECK(!v.config.contains("hiddenChannels/test/4"));
        v.dispatch(7,num(1,50)+num(2,0)+str(3,"Old"));
        v.action("hide",50);
        v.dispatch(7,num(1,50)+str(3,"Replacement"));
        v.cacheChannels();
        CHECK(!v.metadata[50].hidden&&!v.config.contains("hiddenChannels/test/50"));
        v.action("hide",50);v.dispatch(6,num(1,50));
        CHECK(!v.config.contains("hiddenChannels/test/50"));
        using Effects=VoiceAudio::Effects;
        auto effects=[&]{
            Effects current{};
            QMetaObject::invokeMethod(&v.sound,[&]{current=v.sound.effects();},Qt::BlockingQueuedConnection);
            return current;
        };
        // Saved cinema preferences must never spatialize a voice-only session.
        v.option("reverb",true);
        v.dispatch(9,num(1,7)+str(3,"Guest")+num(5,0)+str(15,"hash7"));
        v.seats({},{});
        CHECK(v.assignedSeats.isEmpty()&&v.assignedPositions.isEmpty()&&effects()==Effects::Dry);
        v.dispatch(9,num(1,8)+str(3,"Guest")+num(5,0)+str(15,"hash8"));
        for(auto p:v.info()["members"].toList())if(p.toMap()["id"]==7)CHECK(p.toMap()["avatarText"]=="G");
        v.dispatch(9,num(1,8)+str(3,"Grete")+num(5,0)+str(15,"hash8"));
        for(auto p:v.info()["members"].toList()){
            const int id=p.toMap()["id"].toInt();
            if(id==7||id==8)CHECK(p.toMap()["avatarText"]==(id==7?"U":"R"));
        }
        v.dispatch(9,num(1,8)+str(3,"Guest")+num(5,0)+str(15,"hash8"));
        CHECK(!v.sortedChannels.isEmpty());
        v.action("pin",3);
        CHECK(v.info()["channels"].toList().first().toMap()["id"]==3);
        v.action("pin",3);
        v.seats({},{});
        CHECK(v.assignedSeats.isEmpty()&&effects()==Effects::Dry);
        auto seat=[](QString uid,QString pos){return QVariantMap{{"uid",uid},{"seat",pos},{"name","Guest"}};};
        const QVariantList roomSeats{seat("s1","C3"),seat("s7","C2"),seat("s8","C4")};
        v.seats(roomSeats,"s1",true);
        CHECK(v.assignedSeats[7].x()>0&&v.assignedSeats[8].x()<0);
        CHECK(effects()==Effects::Hall);
        v.seats({},{});
        CHECK(v.online()&&v.assignedSeats.isEmpty()&&v.assignedPositions.isEmpty()&&effects()==Effects::Dry);
        CHECK(v.config.value("audio/spatial").toBool()&&v.config.value("audio/reverb").toBool());
        // Entering/leaving with no matching seats still changes the audio mode.
        v.seats({roomSeats.first()},"s1",true);
        CHECK(v.assignedSeats.isEmpty()&&effects()==Effects::Hall);
        v.seats({},{});
        CHECK(effects()==Effects::Dry);
        v.option("reverb",false);
        CHECK(effects()==Effects::Dry);
        v.seats(roomSeats,"s1",true);
        CHECK(effects()==Effects::Spatial);
        v.setAudioEnabled(false);v.seats(roomSeats,"s1",true);
        CHECK(v.inRoom&&v.assignedSeats.isEmpty()&&effects()==Effects::Dry);
        v.setAudioEnabled(true);v.seats(roomSeats,"s1",true);
        CHECK(effects()==Effects::Spatial);
        v.option("spatial",false);
        CHECK(effects()==Effects::Dry);
        v.dispatch(8,num(1,8));v.seats({},{});
        CHECK(v.assignedSeats.isEmpty()&&effects()==Effects::Dry);
        v.dispatch(8,num(1,7));v.seats({},{});
        CHECK(v.info()["listeners"].toList().size()==1&&v.info()["members"].toList().size()==1);
        CHECK(v.users[2].listening.size()==2&&v.users[2].priority);
        v.action("listen",3);CHECK(!v.users[1].listening.contains(3)&&v.current()==0);
        QByteArray factor(4,0);qToLittleEndian(std::bit_cast<quint32>(.5f),factor.data());
        v.dispatch(9,num(1,1)+num(21,3)+bytes(23,num(1,3)+varint(21)+factor));
        CHECK(v.current()==0&&v.users[2].percent==50);
        v.dispatch(9,num(1,1)+num(22,3));
        CHECK(v.users[1].listening.isEmpty()&&v.users[2].percent==100);
        v.dispatch(12,num(5,12));CHECK(v.notice.contains("听众"));
        v.changeChannel(3);v.dispatch(12,num(5,9));CHECK(v.guard&&!v.mic&&v.pendingChannel==-1&&v.notice.contains("满"));
        v.action("confirm");CHECK(!v.guard&&!v.mic);
        const auto oldTarget=v.channelTarget();
        v.dispatch(9,num(1,1)+num(5,3));
        CHECK(v.guard&&v.syncBus().unconfirmedMove&&!v.submit("blocked",true));
        v.changeChannel(0);CHECK(v.pendingChannel<0&&!v.canReturnChannel());
        v.dispatch(20,num(1,0)+num(2,4));CHECK(v.canReturnChannel());
        v.dispatch(20,num(1,0)+num(2,0));CHECK(!v.canReturnChannel());
        v.setMic(true);CHECK(!v.mic&&v.guard);
        const auto intermediateTarget=v.channelTarget();
        v.dispatch(9,num(1,1)+num(5,0));
        v.action("confirm",-1,intermediateTarget);CHECK(v.guard);
        v.action("confirm",-1,oldTarget);CHECK(v.guard);
        v.action("confirm",-1,v.channelTarget());CHECK(!v.guard&&!v.mic&&!v.syncBus().unconfirmedMove);
        v.pending="awaiting-cert";v.heardAt=v.elapsed.elapsed()-31000;
        QMetaObject::invokeMethod(&v.clock,"timeout",Qt::DirectConnection);
        CHECK(v.online()&&!v.pending.isEmpty());
        v.pending.clear();v.heardAt=v.elapsed.elapsed();
        v.dispatch(24,num(3,1)+num(4,0)+num(5,0));
        CHECK(v.imageLimit()>0&&v.submit("第一行\n第二行"));
        int base=v.messages().size();v.dispatch(11,num(1,99)+num(2,1)+str(5,"private"));
        CHECK(v.messages().size()==base);
        v.privateChat(-2);CHECK(v.messages().size()==1&&!v.submit("should not send"));
        v.privateChat(-1);
        QImage img(8,8,QImage::Format_RGB32);img.fill(Qt::red);QByteArray raw;
        QBuffer buf(&raw);buf.open(QIODevice::WriteOnly);CHECK(img.save(&buf,"PNG"));
        QString tag="<img src=\"data:image/png;base64,"+QString::fromLatin1(raw.toBase64())+"\" />";
        v.dispatch(11,num(1,2)+num(3,3)+str(5,"before"+tag+"middle<br/>end"+tag+"after"));
        CHECK(v.messages().size()==base+5);
        CHECK(v.messages()[base].toMap()["name"].toString().contains("Room 3"));
        CHECK(v.messages()[base+2].toMap()["body"].toString()=="middle\nend");
        CHECK(!v.messages()[base+3].toMap()["image"].toString().isEmpty());
        v.action("ignore",2);v.dispatch(11,num(1,2)+num(2,1)+str(5,"ignore"));CHECK(!v.unread.contains(2));
        v.action("ignore",2);v.dispatch(11,num(1,2)+num(2,1)+str(5,"dm"));CHECK(v.unread.value(2)==1);
        v.privateChat(2);const auto first=v.destination();CHECK(v.messages().size()==1);
        const auto channel=v.channelMessages();
        CHECK(!channel.isEmpty()&&first!=v.channelTarget());
        for(const auto &line:channel)CHECK(line.toMap()["peer"].toInt()==-1);
        v.readingChannel(true);CHECK(v.destination()==first);v.readingChannel(false);
        const auto key=v.userKey(2);v.action("mute",2);
        v.dispatch(9,num(1,2)+str(3,"Renamed"));CHECK(v.userKey(2)==key&&v.users[2].muted);
        int silent=0;
        QObject::connect(&v,&Voice::mutedActivity,&v,[&](int who){if(who==2)++silent;});
        QList<int> amplitudes;
        QObject::connect(&v,&Voice::speakerLevel,&v,[&](int who,int strength){
            if(who==2)amplitudes.append(strength);
        });
        QByteArray packet=QByteArray::fromHex("800200");
        if(tone.size()>127)packet+=char(128|(tone.size()>>8));
        packet+=char(tone.size());packet+=tone;
        v.dispatch(1,packet);QTest::qWait(50);CHECK(v.hearing<0&&v.decoded()==0);
        v.action("mute",2);v.dispatch(1,packet);
        QTest::qWait(50);CHECK(v.hearing<0&&v.decoded()==0); // Late delivery after stop
        v.dispatch(9,num(1,1)+num(21,3));
        v.action("mute",2);v.dispatch(1,packet);
        QTest::qWait(50);CHECK(v.hearing<0&&v.decoded()==0&&silent==1&&amplitudes.isEmpty());
        v.action("mute",2);v.dispatch(1,packet);
        CHECK(QTest::qWaitFor([&]{return v.decoded()==1&&v.activity.contains(2);},1000));
        CHECK(amplitudes.size()==1&&amplitudes.first()>0&&amplitudes.first()<=100);
        CHECK(v.hearing<0);
        QTest::qWait(115);packet[2]=char(2);v.dispatch(1,packet);
        CHECK(QTest::qWaitFor([&]{return v.hearing>=0&&v.decoded()==2;},1000));
        CHECK(amplitudes.size()==2);
        v.action("mute",2);CHECK(v.hearing<0);v.action("mute",2);
        v.action("whisper",2);v.setMic(true);CHECK(v.voiceTarget==1&&v.mic);
        v.dispatch(8,num(1,2));CHECK(!v.voiceTarget&&!v.mic&&v.peerId<0&&!v.unread.contains(2));
        // Only the user's own key counts as the state to come back to.
        auto kept=[&]{return v.config.value("lastMic",false).toBool();};
        CHECK(kept());v.setMic(true);v.setMic(false);CHECK(!kept());
        v.setMic(true);v.switchMic(false);CHECK(kept()&&!v.mic);
        v.setMic(true);v.setDeaf(true);CHECK(!kept());v.setDeaf(false);
        v.dispatch(9,num(1,2)+str(3,"Guest")+str(15,"hash3"));v.privateChat(2);
        CHECK(v.destination()!=first&&v.messages().isEmpty()&&v.userKey(2)!=key);
        v.action("loop");CHECK(v.voiceTarget==31);v.action("normal");CHECK(!v.voiceTarget&&!v.mic);
        v.dispatch(7,num(1,5)+str(3,"Latest"));QTest::qWait(300);
        CHECK(v.config.value("profiles/test/channels").toList().size()==4);
        v.dispatch(20,num(1,0)+num(2,0xf0001));
        for(int kind:{13,18,10}){
            int rows=0;
            QTimer::singleShot(20,&v,[&]{
                if(kind==13)v.dispatch(13,num(1,0)+bytes(3,str(1,"admin"))+bytes(4,str(5,"all")+num(3,0)+num(6,4)));
                if(kind==18)v.dispatch(18,bytes(1,num(1,22)+str(2,"local")));
                if(kind==10)v.dispatch(10,bytes(1,bytes(1,QByteArray(16,0))+num(2,128)+str(3,"blocked")));
                if(auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget())){
                    if(auto list=dialog->findChild<QListWidget*>())rows=list->count();
                    dialog->reject();
                }
            });
            if(kind==13)v.accessEditor(0);else v.registry(kind);
            CHECK(rows==(kind==13?2:1));
        }
        v.setAudioEnabled(false);v.action("whisper",2);v.action("listen",3);v.setMic(true);CHECK(!v.voiceTarget&&!v.mic);
        v.leave();CHECK(v.users.isEmpty()&&v.metadata.isEmpty()&&v.permissions.isEmpty());
        qInfo()<<"Voice protocol, privacy and playout checks passed";return 0;
    }
};
int main(int argc,char **argv){QApplication app(argc,argv);return VoiceChecks::run();}
