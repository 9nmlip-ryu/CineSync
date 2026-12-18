#include "desktop.h"
#include "vault.h"
#include <QCryptographicHash>
#include <QRegularExpression>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QJsonDocument>
#include <QKeySequence>
#include <QMessageBox>

// Only fill unset keys. Keep the two editions independent and never run a
// program, open a network connection or start scanning based on imported data.
QString Desktop::migrateBeta(const QString &source,bool identities,bool trust){
    if(voice.info()["busy"].toBool()||room.connected())return "请先断开语音与观影连接";
    QFile in(source);
    if(QFileInfo(in).isSymLink()||!in.open(QIODevice::ReadOnly)||in.size()>8*1024*1024)return "无法读取配置文件";
    auto obj=QJsonDocument::fromJson(in.readAll()).object();
    if(!obj["servers"].isArray()||!obj["name"].isString()||!obj.contains("threshold"))return "请选择 Beta 2.6 的 config.json";
    QSettings audio(home+"/voice.ini",QSettings::IniFormat);
    int changes=0;
    auto put=[&](QSettings &cfg,QString key,QVariant v){
        if(cfg.contains(key))return;
        cfg.setValue(key,v);++changes;
    };
    auto flag=[&](QString from,QString to,bool sound=false){
        if(obj[from].isBool())put(sound?audio:prefs,(sound?"audio/":"")+to,obj[from].toBool());
    };
    auto number=[&](QString from,QString to,int lo,int hi,bool sound=false,double scale=1.){
        double x=obj[from].toDouble(-1e10)*scale;
        if(x>=lo&&x<=hi)put(sound?audio:prefs,(sound?"audio/":"")+to,qRound(x));
    };
    auto name=obj["name"].toString().simplified().left(20);
    if(!name.isEmpty())put(prefs,"nickname",name);
    flag("mini","miniFloat");
    number("section_ratio","layout/split",12,88,false,100.);
    const auto modes=obj["window_modes"].toObject();
    const QMap<QString,QString> contexts{{"idle","00"},{"voice","10"},{"movie","01"},{"both","11"}};
    for(auto it=contexts.cbegin();it!=contexts.cend();++it){
        const int mode=modes[it.key()].toInt(-1);
        if(mode>=0&&mode<=(it.value().endsWith('1')?2:1))put(prefs,"layout/view-"+it.value(),mode);
    }
    auto theme=obj["hall_theme"].toObject();
    for(QString k:{"screen","seat"}){
        auto color=theme[k].toString();
        bool ok=false;auto rgb=color.mid(1).toInt(&ok,16);
        if(ok&&color.size()==7&&color.startsWith('#'))put(prefs,"hall/"+k,rgb);
    }
    for(QString k:{"glow","curve","radius"}){
        int n=theme[k].toInt(-1);
        if(n>=0&&n<=100)put(prefs,"hall/"+k,n);
    }
    if(theme["style"].isString())put(prefs,"hall/style",int(theme["style"]=="real"));
    int shape=QStringList{"cut","round","circle"}.indexOf(theme["shape"].toString());
    if(shape>=0)put(prefs,"hall/shape",shape);
    auto board=obj["qt_layout"].toObject();
    auto order=board["order"].toArray();
    QStringList cards{"hall","members","schedule","align"};
    if(order.size()==2&&order[0].isArray()&&order[1].isArray()){
        QString encoded;
        for(int i=0;i<2;i++){
            if(i)encoded+="9";
            for(auto k:order[i].toArray()){
                int n=cards.indexOf(k.toString())+1;
                if(n&&!encoded.contains(QString::number(n)))encoded+=QString::number(n);
            }
        }
        const QStringList keys{"","Members","Timer","Align"};
        for(int i=1;i<=4;i++)if(!encoded.contains(QString::number(i))){
            if(i>1)put(prefs,"hallNo"+keys[i-1],true);
            encoded+=QString::number(i);
        }
        put(prefs,"layout/hall-order",encoded.toInt());
        auto folded=board["folded"].toArray();
        for(int i=0;i<4;i++){
            int h=board["sizes"].toObject()[cards[i]].toInt();
            if(h>=50&&h<=1600)put(prefs,"layout/hall-size-"+QString::number(i+1),h);
            if(!board["folded"].isArray())continue;
            auto key=QStringList{"hallMessagesFold","hallMembersFold","hallTimerFold","hallAlign"}[i];
            put(prefs,key,folded.contains(cards[i])!=(i==3));
        }
    }
    flag("day","light");flag("tray","tray");flag("auto_correct","sync/correct");flag("buffer_wait","sync/wait");
    number("bubble_min","bubbleMin",1,30);number("bubble_max","bubbleMax",1,60);
    if(obj["remember_progress"].isBool())put(prefs,"skipHistory",!obj["remember_progress"].toBool());
    if(obj["movie_tab_solo"].isString())put(prefs,"movieSoloChat",obj["movie_tab_solo"]=="chat");
    if(obj["movie_tab_voice"].isString())put(prefs,"movieBothChat",obj["movie_tab_voice"]=="chat");
    flag("notify_voice","notify/voice");flag("notify_movie","notify/movie");flag("notify_popup","notify/popup");
    number("notify_join","notify/in",0,3);number("notify_leave","notify/out",0,3);
    number("notify_volume","notify/volume",0,100);
    auto seconds=obj["threshold"].toDouble();
    if(seconds>=.05&&seconds<=3.)put(prefs,"sync/threshold",seconds);
    QStringList keys{"play","back","next","sync","mute","deaf"};
    for(int n=0;n<keys.size();n++){
        auto key=QKeySequence::fromString(obj["key_"+keys[n]].toString().left(60));
        if(key.count()==1)put(prefs,"keys/"+QString::number(n),key.toString());
    }
    for(QString k:{"spatial","reverb","agc","duck"})flag(k,k,true);
    flag("denoise","noise",true);flag("aec","echo",true);
    if(obj["spatial_mode"].isString())put(audio,"audio/hrtf",obj["spatial_mode"]=="hrtf");
    if(obj["mic_mode"].isString())put(audio,"audio/ptt",obj["mic_mode"]=="ptt");
    int vk=obj["ptt_vk"].toInt();
    if((vk>=112&&vk<=123)||vk==5||vk==6||vk==163)put(audio,"audio/pttKey",vk);
    number("receive_filter","receiveFilter",0,2,true);
    number("mic_gain","gain",0,200,true,100);number("output_gain","volume",0,200,true,100);
    number("gate_db","gateDb",-80,-10,true);number("reverb_amount","wet",0,100,true,100);
    number("duck_level","level",0,100,true);number("duck_target","target",0,2,true);
    for(QString k:{"down","wait","up"})number("duck_"+k,k,0,5000,true);
    flag("duck_self","self",true);flag("duck_others","others",true);flag("duck_auto","autoDuck",true);
    if(obj["apps"].isString())put(audio,"audio/apps",obj["apps"].toString().left(512));
    for(QString k:{"input","output"}){
        auto device=obj[k+"_device"].toString();
        if(!device.isEmpty()&&device.size()<256)put(audio,"audio/"+k,device);
    }
    flag("align_auto_file","sync/autoFile");
    const QRegularExpression hash("^[0-9a-fA-F]{64}$");
    auto progress=obj.value("progress").toObject();
    int count=0;
    for(auto it=progress.constBegin();it!=progress.constEnd()&&count<100;++it){
        auto v=it.value().toArray();
        if(!hash.match(it.key()).hasMatch()||v.size()!=2||!v[0].isDouble()||!v[1].isDouble()||
           v[0].toDouble()<0||v[0].toDouble()>1e7||qAbs(v[1].toDouble())>86400)continue;
        put(prefs,"legacyPlayback/"+it.key().toLower(),v.toVariantList());++count;
    }
    if(count)put(prefs,"legacyPlayback/imported",true);
    auto profile=[](QString s,int port){
        return QString::fromLatin1(QCryptographicHash::hash((s.toLower()+":"+QString::number(port)).toUtf8(),QCryptographicHash::Sha256).toHex());
    };
    QMap<QString,QString> byId;
    for(auto entry:obj["servers"].toArray()){
        if(byId.size()>=256)break;
        const auto server=entry.toObject();
        const auto old=server.value("id").toString(),host=server.value("host").toString().trimmed();
        int port=server.value("port").toInt(64738);
        if(old.isEmpty()||old.size()>256||host.isEmpty()||host.size()>253||port<1||port>65535||
           server.value("nick").toString().simplified().isEmpty()||host.contains(QRegularExpression(R"([\s/\\?#@])")))continue;
        auto id=profile(host,port);
        byId[old]=id;
        const auto pin=server["pin"].toString();
        if(trust&&hash.match(pin).hasMatch())
            put(audio,"pin/"+id,QString::fromLatin1(QByteArray::fromHex(pin.toLatin1()).toHex(':').toUpper()));
        auto cache=obj["channel_cache"].toObject().value(old).toObject();
        if(cache["endpoint"].toArray()!=QJsonArray{host.toLower().remove('[').remove(']'),port})continue;
        QVariantList channels;
        int wanted=obj["joint_channel"].toInt(-1);
        QString title;
        for(auto ch:cache["list"].toArray()){
            auto pair=ch.toArray();
            if(pair.size()!=2||pair[0].toInt(-1)<0||pair[1].toString().isEmpty()||pair[1].toString().size()>100)continue;
            channels<<QVariantMap{{"id",pair[0].toInt()},{"name",pair[1].toString()}};
            if(pair[0].toInt()==wanted)title=pair[1].toString();
            if(channels.size()>=256)break;
        }
        if(!channels.isEmpty())put(audio,"profiles/"+id+"/channels",channels);
        if(obj["joint_voice"].toBool()&&obj["joint_server"]==old&&(wanted<0||!title.isEmpty()))
            put(audio,"joint",QVariantMap{{"server",id},{"channel",wanted},{"title",title}});
    }
    for(QString type:{"voice_vol","reduce","seat_map"}){
        auto options=obj[type].toObject();int total=0;
        for(auto it=options.constBegin();it!=options.constEnd()&&total++<4096;++it){
            QString name=it.key();
            if(name.size()>400)continue;
            int dash=name.lastIndexOf('-');
            while(dash>0&&!byId.contains(name.left(dash)))dash=name.lastIndexOf('-',dash-1);
            if(dash<=0||dash+1>=name.size())continue;
            QString suffix=byId[name.left(dash)]+"/"+profile(name.mid(dash+1),0);
            auto v=it.value();
            if(type=="voice_vol"&&v.toDouble(-1)>=0&&v.toDouble()<=2)put(audio,"people/"+suffix,qRound(v.toDouble()*100));
            if(type=="reduce"&&v.toInt(-1)>=0&&v.toInt()<=2)put(audio,"reduce/"+suffix,v.toInt());
            if(type=="seat_map"&&!v.toString().isEmpty()&&v.toString().size()<=20)put(audio,"seatMap/"+suffix,v.toString());
        }
    }
    if(trust){
        QStringList known=prefs.value("sync/trust").toStringList();
        for(auto row:obj["sync_servers"].toArray()){
            auto raw=row.toObject()["origin"].toString();
            if(known.size()>=128)break;
            if(raw.startsWith("https://")&&Room::origin(raw)==raw&&!known.contains(raw))known<<raw;
        }
        prefs.setValue("sync/trust",known);
        QFile codes(QFileInfo(in).dir().filePath("sync-codes.bin"));
        if(!QFileInfo(codes).isSymLink()&&codes.open(QIODevice::ReadOnly)&&codes.size()<=1024*1024){
            const auto decoded=QJsonDocument::fromJson(vault(codes.readAll(),true)).object();
            for(const auto &origin:syncServers()){
                auto code=decoded.value(origin).toString();
                if(code.isEmpty()||code.size()>256)continue;
                auto encrypted=vault(code.toUtf8());
                if(!encrypted.isEmpty())put(prefs,"codes/"+sessionKey(origin),encrypted);
            }
        }
    }
    audio.sync();prefs.sync();
    int certs=0,skipped=0;
    int added=voice.importProfiles(obj["servers"].toArray(),QFileInfo(in).absolutePath(),identities,certs,skipped);
    if(added<0||audio.status()!=QSettings::NoError||prefs.status()!=QSettings::NoError)return "部分设置无法写入，请检查原生版配置目录。";
    return QString("已补充 %1 项设置、%2 个语音入口、%3 份身份。跳过 %4 个重复或无效入口。请重启生效。首次连接时请重新核对服务器指纹和设备。").arg(changes).arg(added).arg(certs).arg(skipped);
}
void Desktop::importBeta(){
    QString source=QFileDialog::getOpenFileName(nullptr,"选择 Beta 2.6 配置",
        qEnvironmentVariable("APPDATA")+"/CineSync 3/config.json","CineSync (config.json)");
    if(source.isEmpty())return;
    QMessageBox box(QMessageBox::Question,"导入 Beta 2.6",
        "从旧版补充未设置的昵称、快捷键、通知、播放进度、成员参数和语音服务器。已有设置和身份不会被覆盖。\n语音密码需重新输入。不会导入自动开麦和程序路径。重启后生效。",
        QMessageBox::Ok|QMessageBox::Cancel);
    auto include=new QCheckBox("同时导入此 Windows 账户的加密 Mumble 身份");
    box.setCheckBox(include);box.setDefaultButton(QMessageBox::Cancel);
    if(box.exec()!=QMessageBox::Ok)return;
    bool trust=QMessageBox::question(nullptr,"导入信任记录","是否一并信任所选配置里的 HTTPS 同步服务器和语音证书指纹，并导入此 Windows 账户加密保存的建房码？只对自己的可信备份选择是。",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes;
    QMessageBox::information(nullptr,"导入 Beta 2.6",migrateBeta(source,include->isChecked(),trust));
}
