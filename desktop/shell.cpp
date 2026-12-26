#include "platform_paths.h"
#include "desktop.h"
#include "backdrop.h"
#include <QQuickWindow>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QSslSocket>
#include <QSqlDatabase>
#include <QFileDialog>
#include <QFile>
void updates(Desktop*,QSettings&,bool);
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QProgressBar>
#include <QSystemTrayIcon>
#include <QWindow>
#include <QScreen>
#include <QPointer>
#include <QMenu>
#include <QAbstractNativeEventFilter>
#include <QDataStream>
#include <QCoreApplication>
#include <QLibrary>
#include <QDateTime>
#include <QDesktopServices>
#include <cmath>
#include <QProxyStyle>

namespace {
// Widget dialogs (host and modules) order buttons like the QML dialogs: cancel on
// the left, the primary action on the right, no button icons. Margins and the
// primary button are set in dialogs.cpp; colours in dark.qss / light.qss.
class DialogStyle final:public QProxyStyle {
public:
    DialogStyle():QProxyStyle(QStringLiteral("Fusion")){}
    int styleHint(StyleHint hint,const QStyleOption *option,const QWidget *widget,QStyleHintReturn *data)const override{
        if(hint==SH_DialogButtonLayout)return QDialogButtonBox::MacLayout;
        if(hint==SH_DialogButtonBox_ButtonsHaveIcons||hint==SH_MessageBox_CenterButtons)return 0;
        return QProxyStyle::styleHint(hint,option,widget,data);
    }
};
}
#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#else
#include <QPointer>
#include <QShortcut>
#include <QAudioSink>
#include <QAudioFormat>
#include <QBuffer>
#endif

namespace {
void sound(int style,int volume,bool up,bool stereo=false){
    if(!style||!volume)return;
    static QByteArray wave;
#ifdef Q_OS_WIN
    PlaySoundW(nullptr,nullptr,0);
#else
    static QPointer<QAudioSink> sink;
    delete sink.data();
#endif
    wave.clear();
    int samples=stereo?62000:12600,bytes=samples*4;
    QDataStream out(&wave,QIODevice::WriteOnly);out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF",4);out<<quint32(bytes+36);out.writeRawData("WAVEfmt ",8);
    out<<quint32(16)<<quint16(1)<<quint16(2)<<quint32(48000)<<quint32(192000)<<quint16(4)<<quint16(16);
    out.writeRawData("data",4);out<<quint32(bytes);
    for(int i=0;i<samples;++i){
        bool second=i>=samples/2;
        double t=(i%(samples/2))/48000.,f=(style==1?430:660)*(second==up?1.5:1.);
        if(!stereo&&style==3)f=510+1200*t+(second==up?180:0);
        double tone=std::sin(6.2831853*t*f);
        if(!stereo&&style==2)tone=.8*tone+.2*std::sin(6.2831853*t*f*2.98);
        auto x=qint16(110*volume*tone*std::min(t*150.,1.)*std::exp(-t*(stereo?5:33)));
        out<<qint16(stereo&&second?0:x)<<qint16(stereo&&!second?0:x);
    }
#ifdef Q_OS_WIN
    PlaySoundW(reinterpret_cast<const wchar_t*>(wave.constData()),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT);
#else
    QAudioFormat f;f.setSampleRate(48000);f.setChannelCount(2);f.setSampleFormat(QAudioFormat::Int16);
    sink=new QAudioSink(f,qApp);
    auto data=new QBuffer(sink);data->setData(wave.mid(44));data->open(QIODevice::ReadOnly);sink->start(data);
#endif
}
#ifdef Q_OS_WIN
class Keys final:public QObject,public QAbstractNativeEventFilter{
public:
    explicit Keys(Desktop &owner):QObject(&owner),desk(owner){qApp->installNativeEventFilter(this);}
    ~Keys()override{qApp->removeNativeEventFilter(this);clear();}
    void clear(){for(auto k:ids)UnregisterHotKey(nullptr,k);ids.clear();}
    bool bind(int n,QKeySequence seq){
        if(seq.isEmpty())return true;
        auto c=seq[0];int key=c.key();auto mods=c.keyboardModifiers();
        int flags=MOD_NOREPEAT|(mods&Qt::AltModifier?MOD_ALT:0)|(mods&Qt::ControlModifier?MOD_CONTROL:0)|
                    (mods&Qt::ShiftModifier?MOD_SHIFT:0)|(mods&Qt::MetaModifier?MOD_WIN:0);
        if(key>=Qt::Key_F1&&key<=Qt::Key_F24)key=VK_F1+key-Qt::Key_F1;
        else if(flags==MOD_NOREPEAT)return false;
        else if(key==Qt::Key_Up)key=VK_UP;
        else if(key==Qt::Key_Down)key=VK_DOWN;
        else if(key==Qt::Key_Left)key=VK_LEFT;
        else if(key==Qt::Key_Right)key=VK_RIGHT;
        else if((key<Qt::Key_0||key>Qt::Key_Z)&&key!=Qt::Key_Space)return false;
        if(!RegisterHotKey(nullptr,200+n,flags,key))return false;
        ids<<200+n;return true;
    }
    bool nativeEventFilter(const QByteArray &,void *raw,qintptr *)override{
        auto m=static_cast<MSG*>(raw);if(m->message!=WM_HOTKEY||!ids.contains(m->wParam))return false;
        auto &room=desk.room;auto &voice=desk.voice;
        int code=int(m->wParam)-200;
        if(code<=2)desk.playbackKey(code);
        if(code==3)room.resync(false);
        if(code==4)voice.setMic(!voice.info()["mic"].toBool());
        if(code==5)voice.setDeaf(!voice.info()["deaf"].toBool());
        if(code==6)voice.action("normal");
        if(code==7)voice.volume(false,voice.audioPreferences().value("volume",100).toInt()-5);
        if(code==8)voice.volume(false,voice.audioPreferences().value("volume",100).toInt()+5);
        return true;
    }
private:
    Desktop &desk;QSet<int> ids;
};
// The task bar has its own light or dark setting, apart from that of the programs.
// Of the two rings the one that is connected is lit: green the voice, blue the film.
class TaskbarColours final:public QObject,public QAbstractNativeEventFilter{
public:
    explicit TaskbarColours(QSystemTrayIcon *tray):QObject(tray),tray(tray){
        qApp->installNativeEventFilter(this);follow();
    }
    void lit(bool voice,bool film){
        const int next=(voice?1:0)|(film?2:0);
        if(next==state)return;
        state=next;show();
    }
    ~TaskbarColours()override{if(qApp)qApp->removeNativeEventFilter(this);}
    bool nativeEventFilter(const QByteArray &,void *raw,qintptr *)override{
        const auto m=static_cast<MSG*>(raw);
        if(m->message==WM_SETTINGCHANGE&&m->lParam&&!wcscmp(reinterpret_cast<const wchar_t*>(m->lParam),L"ImmersiveColorSet"))
            QTimer::singleShot(0,this,[this]{follow();});
        return false;
    }
private:
    void follow(){
        DWORD light=0,size=sizeof light;
        RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"SystemUsesLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&size);
        if(int(light!=0)==shown)return;
        shown=light!=0;
        show();
    }
    void show(){
        static const char *const parts[]{"-idle","-voice","-film",""};
        tray->setIcon(QIcon(QString(":/brand/tray-%1%2.ico").arg(QString(shown==1?"light":"dark")).arg(QString(parts[state]))));
    }
    QSystemTrayIcon *tray;int shown=-1,state=0;
};
#else
class Keys final:public QObject{
    Desktop &desk;
    QList<QShortcut*> keys;
public:
    explicit Keys(Desktop &owner):QObject(&owner),desk(owner){}
    ~Keys()override{clear();}
    void clear(){while(!keys.isEmpty())delete keys.takeLast();}
    bool bind(int code,QKeySequence seq){
        if(seq.isEmpty())return true;
        auto window=qApp->focusWindow();
        // Never the window of the start, which is gone in a moment.
        if(window&&window->type()==Qt::Tool)window=nullptr;
        if(!window)for(auto w:qApp->topLevelWindows())if(w->inherits("QQuickWindow")&&w->type()!=Qt::Tool){window=w;break;}
        if(!window)return false;
        auto key=new QShortcut(seq,window);
        key->setContext(Qt::ApplicationShortcut);key->setAutoRepeat(false);
        keys<<key;
        connect(key,&QObject::destroyed,this,[this,key]{keys.removeOne(key);});
        connect(key,&QShortcut::activated,this,[this,code]{
            auto &room=desk.room;auto &voice=desk.voice;
            if(code<=2)desk.playbackKey(code);
            if(code==3)room.resync(false);
            if(code==4)voice.setMic(!voice.info()["mic"].toBool());
            if(code==5)voice.setDeaf(!voice.info()["deaf"].toBool());
            if(code==6)voice.action("normal");
            if(code==7)voice.volume(false,voice.audioPreferences().value("volume",100).toInt()-5);
            if(code==8)voice.volume(false,voice.audioPreferences().value("volume",100).toInt()+5);
        });
        return true;
    }
};
#endif
const QStringList commands{"播放与暂停","快退十秒","快进十秒","重新同步","切换麦克风","切换耳机静音","停止定向并闭麦","耳机音量降低","耳机音量提高"};
void accept(QDialog &box,QFormLayout &form){
    auto b=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);form.addRow(b);
    QObject::connect(b,&QDialogButtonBox::accepted,&box,&QDialog::accept);QObject::connect(b,&QDialogButtonBox::rejected,&box,&QDialog::reject);
}
}
void Desktop::uiValue(const QString &key,int value){
    if(key=="hall/shape"||key=="hall/style")prefs.setValue(key,qBound(0,value,3));
    else if(key=="hall/radius"||key=="hall/glow"||key=="hall/curve")prefs.setValue(key,qBound(0,value,100));
    else if(key=="hall/screen"&&value==-1)prefs.remove(key);
    else if(key=="hall/screen"||key=="hall/seat")prefs.setValue(key,qBound(0,value,0xffffff));
    else if(key=="bubbleMin"||key=="bubbleMax")prefs.setValue(key,qBound(1,value,60));
    else if(key=="ui/ground"||key=="ui/railNames"||key=="ui/opening"||key=="hall/banner")prefs.setValue(key,qBound(0,value,1));
    else if(key=="ui/groundSoft"||key=="hall/bannerSoft")prefs.setValue(key,qBound(0,value,2));
    else if(key=="ui/groundShow")prefs.setValue(key,qBound(10,value,50));
    else if(key=="cards/cardPart"||key=="cards/miniCardPart")prefs.setValue(key,qBound(100,value,900));
    else if(key=="hall/dusk")prefs.setValue(key,qBound(10,value,90));
    else if(key=="ui/scale"){if(value!=100&&value!=110&&value!=125)return;prefs.setValue(key,value);}
    else if(key=="notify/volume")prefs.setValue(key,qBound(0,value,100));
    else if(key=="notify/in"||key=="notify/out")prefs.setValue(key,qBound(0,value,3));
    else return;
    emit updated();
}
Desktop::StartPlace Desktop::startPlace()const{
    const bool narrow=prefs.value("layout/view-00",0).toInt()==1;
    int full=qBound(790,prefs.value("layout/full",1240).toInt(),8192);
    int side=qBound(260,prefs.value("layout/side",315).toInt(),1920);
    auto saved=prefs.value("layout/normal").toRect();
    // Another interface scale keeps the window as large as it was on the
    // screen; its content gets more or less room instead.
    const int scale=qMax(100,qApp->property("uiScale").toInt());
    const double resized=double(qMax(100,prefs.value("layout/scale",100).toInt()))/scale;
    if(resized!=1){
        full=qBound(790,qRound(full*resized),8192);side=qBound(260,qRound(side*resized),1920);
        if(saved.isValid())saved=QRect((QPointF(saved.topLeft())*resized).toPoint(),(QSizeF(saved.size())*resized).toSize());
    }
    const bool expand=full==1080&&(!saved.isValid()||saved.height()==760)&&!prefs.value("layout/sizeV2").toBool();
    if(expand)full=1240;
    // The opening and the main window both ask here, so they are on the same display.
    auto screen=saved.isValid()?QGuiApplication::screenAt(saved.center()):nullptr;
    if(!screen)screen=QGuiApplication::primaryScreen();
    const auto area=screen->availableGeometry();
    QRect rect(QPoint{},QSize(qMin(area.width(),narrow?side:full),
        qBound(520,saved.isValid()&&!expand?saved.height():810,qMax(520,area.height()))));
    rect.moveCenter(area.center());
    if(saved.isValid()){
        int x=saved.left(),y=saved.top();
        if(expand){
            if(saved.width()==1080)x-=(rect.width()-saved.width())/2;
            y-=(rect.height()-saved.height())/2;
        }
        rect.moveTopLeft({qBound(area.left(),x,qMax(area.left(),area.right()-rect.width()+1)),
            qBound(area.top(),y,qMax(area.top(),area.bottom()-rect.height()+1))});
    }
    return {rect,full,side,narrow,!narrow&&prefs.value("layout/maximized").toBool(),!saved.isValid()};
}
void Desktop::shell(QWindow *window){
    backdrop->adopt(qobject_cast<QQuickWindow*>(window));
    qApp->setStyle(new DialogStyle);
    auto refresh=[this]{
        const auto colors=themeColors();
        const bool personal=colors["scheme"].toInt()==2;
        QFile css(!personal&&light()?":/ui/light.qss":":/ui/dark.qss");
        if(!css.open(QFile::ReadOnly))return;
        auto style=QString::fromUtf8(css.readAll());
        if(personal){
            // Map the dark stylesheet's neutral roles before resolving accent tokens.
            const QMap<QString,QString> roles{
                {"#eef1f6","text"},{"#eef5ff","text"},{"#0c1016","bg"},{"#151a24","card"},
                {"#2a2f3a","stroke"},{"#0b0d11","field"},{"#343a46","border"},{"#1f232c","button"},
                {"#232833","line"},{"#6b7383","dim"},{"#272c36","buttonHover"},{"#2f3542","checked"},
                {"#9aa3b2","dim"},{"#262b35","checked"},{"#1b1f27","side"},{"#444a55","border"},{"#757c89","dim"}
            };
            for(auto it=roles.cbegin();it!=roles.cend();++it)style.replace(it.key(),"@"+it.value()+"@");
        }
        for(auto it=colors.cbegin();it!=colors.cend();++it)
            style.replace("@"+it.key()+"@",it.value().toString());
        qApp->setStyleSheet(style);
    };
    refresh();connect(this,&Desktop::themeChanged,this,refresh);
    if(!qApp->property("offlineArtwork").toBool()&&!qApp->property("localLab").toBool())
        {
            auto check=new QTimer(this);
            connect(check,&QTimer::timeout,this,[this]{updates(this,prefs,true);});
            check->start(300000);
            QTimer::singleShot(4500,this,[this]{updates(this,prefs,true);});
        }
    primary=window;hotkeys=new Keys(*this);
#ifdef Q_OS_WIN
    extern void restoreDetachedPlayer(const QString &);
    restoreDetachedPlayer(home);
    // The QML placement timer itself waits on embedding.available. Observe
    // player changes before the first embed request, including late binding.
    auto syncTarget=[this] {
        const auto handle=embedTarget().window;
        if(handle==lastEmbedTarget)return;
        lastEmbedTarget=handle;
        if(snap.held)placePlayer();
        emit embeddingChanged();
    };
    connect(&room,&Room::changed,this,syncTarget);
    connect(&room,&Room::timeChanged,this,syncTarget);
    // Without a room: this app opened or lost its own player window.
    connect(this,&Desktop::serviceEvent,this,syncTarget);
    syncTarget();
#endif
#ifdef Q_OS_WIN
    if(qApp->platformName()=="windows"){
        auto round=[](QWindow *w){
            if(!w||!w->flags().testFlag(Qt::FramelessWindowHint))return;
            using SetAttribute=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
            static auto set=reinterpret_cast<SetAttribute>(QLibrary::resolve("dwmapi","DwmSetWindowAttribute"));
            if(set){DWORD value=w->windowState()==Qt::WindowMaximized?1:2;
                set(reinterpret_cast<HWND>(w->winId()),33,&value,sizeof(value));}
        };
        connect(qApp,&QGuiApplication::focusWindowChanged,this,round);
        connect(window,&QWindow::windowStateChanged,this,[round,window]{round(window);});
    }
#endif
    if(qApp->platformName()!="offscreen"&&!qApp->arguments().contains("--demo")){
        const auto place=startPlace();
        window->setProperty("fullWidth",place.full);window->setProperty("sideWidth",place.side);
        window->setProperty("compact",place.compact);
        window->setGeometry(place.rect);
        // First run on a smaller display: keep the rail if both panes fit.
        if(place.first&&!place.compact&&!prefs.contains("layout/channels")&&place.rect.width()>=1050&&place.rect.width()<1200)
            window->setProperty("narrowChoice",0);
        window->setProperty("startMaximized",place.maximised);
        const int scale=qMax(100,qApp->property("uiScale").toInt());
        auto save=[this,scale]{
            if(primary&&!primary->property("compact").toBool()&&!primary->property("viewChanging").toBool()){
                if(primary->visibility()==QWindow::Maximized)prefs.setValue("layout/maximized",true);
                else if(primary->visibility()==QWindow::Windowed)prefs.setValue("layout/maximized",false);
            }
            if(!primary||primary->visibility()!=QWindow::Windowed||primary->height()<520||
               primary->property("viewChanging").toBool())return;
            bool compact=primary->property("compact").toBool();
            prefs.setValue("layout/sizeV2",true);
            prefs.setValue("layout/scale",scale);
            prefs.setValue("layout/normal",primary->geometry());
            prefs.setValue("layout/full",compact?primary->property("fullWidth").toInt():primary->width());
            prefs.setValue("layout/side",compact?primary->width():primary->property("sideWidth").toInt());
        };
        auto debounce=new QTimer(this);debounce->setSingleShot(true);debounce->setInterval(260);
        auto saveSoon=[debounce]{debounce->start();};
        connect(window,&QWindow::xChanged,this,saveSoon);connect(window,&QWindow::yChanged,this,saveSoon);
        connect(window,&QWindow::heightChanged,this,saveSoon);connect(window,&QWindow::widthChanged,this,saveSoon);
        connect(window,&QWindow::visibilityChanged,this,saveSoon);
        connect(debounce,&QTimer::timeout,this,save);
        connect(qApp,&QCoreApplication::aboutToQuit,this,save);
    }
    applyKeys();
#ifdef Q_OS_WIN
    // Without the tile, in the colours that show on the task bar.
    auto tray=new QSystemTrayIcon(this);auto lamps=new TaskbarColours(tray);
    const auto lamp=[this,lamps]{lamps->lit(voice.online()&&!voice.syncOnly(),room.online());};
    connect(&voice,&Voice::changed,lamps,lamp);connect(&room,&Room::changed,lamps,lamp);lamp();
#else
    auto tray=new QSystemTrayIcon(QApplication::windowIcon(),this);
#endif
    tray->setToolTip("M&C · 个人版");
    auto menu=new QMenu;
    connect(tray,&QObject::destroyed,menu,&QMenu::deleteLater);
    auto show=[window]{window->showNormal();window->raise();window->requestActivate();};
    menu->addAction("显示 M&&C",this,show);
    menu->addAction("切换闭麦",this,[this]{voice.setMic(!voice.info()["mic"].toBool());});
    menu->addAction("退出",this,[this]{
        if((room.online()||voice.online())&&QMessageBox::question(nullptr,"退出","断开当前语音和观影连接并退出？")!=QMessageBox::Yes)return;
        endNow();
    });
    connect(tray,&QSystemTrayIcon::activated,this,[show](auto r){if(r==QSystemTrayIcon::Trigger||r==QSystemTrayIcon::DoubleClick)show();});
    tray->setContextMenu(menu);
    auto apply=[this,tray]{tray->setVisible((prefs.value("tray",false).toBool()||primary->property("inTray").toBool()||tray->property("moduleTray").toBool())&&QSystemTrayIcon::isSystemTrayAvailable());};
    apply();connect(this,&Desktop::updated,tray,apply);
    connect(window,&QWindow::visibleChanged,this,[this](bool shown){
        if(shown&&primary->property("inTray").toBool()){primary->setProperty("inTray",false);emit updated();}
    });
    connect(&voice,&Voice::changed,this,[this]{alerts(true,voice.info());});
    connect(&room,&Room::changed,this,[this]{alerts(false,room.info());});
}
void Desktop::alerts(bool isVoice,QVariantMap state){
    auto &last=isVoice?lastVoice:lastRoom;
    auto current=state["members"].toList();
    auto channel=state["channel"].toInt();
    auto &connected=isVoice?wasVoiceOnline:wasRoomOnline;
    const bool online=state["online"].toBool();
    const bool alerts=prefs.value(isVoice?"notify/voice":"notify/movie",true).toBool();
    auto cue=[&](bool joined){
        if(!alerts||state["demo"].toBool())return;
        const auto audio=voice.info();
        if(audio["online"].toBool()&&audio["deaf"].toBool())return;
        int style=qBound(0,prefs.value(joined?"notify/in":"notify/out",1).toInt(),3);
        int volume=qBound(0,prefs.value("notify/volume",30).toInt(),100);
        if(!style||!volume)return;
        emit cuePlayed(joined,style,volume);
        if(qApp->platformName()!="offscreen")sound(style,volume,joined);
    };
    // Snapshot the roster on entry. A channel move plays just the arrival cue.
    if(connected!=online||!online||(isVoice&&channel!=lastChannel)){
        if(connected!=online||online)cue(online);
        connected=online;
        if(isVoice)lastChannel=channel;
        last=current;
        return;
    }
    if(current==last)return;
    auto prior=last;last=current;
    auto names=[isVoice](QVariantList rows){
        QMap<QString,QString> out;
        for(auto r:rows){auto m=r.toMap();out[m[isVoice?"id":"uid"].toString()]=m["name"].toString();}
        return out;
    };
    auto a=names(prior),b=names(current);
    for(bool joined:{true,false}){
        auto &before=joined?a:b;auto &after=joined?b:a;
        QStringList changes;
        for(auto i=after.cbegin();i!=after.cend();++i)if(!before.contains(i.key()))changes<<i.value();
        if(changes.isEmpty())continue;
        if(!alerts||!prefs.value("notify/popup",true).toBool())
            emit room.event(QString(isVoice?"语音频道":"影厅")+(joined?"加入 ":"离开 ")+changes.join("、"));
        if(!alerts)continue;
        if(prefs.value("notify/popup",true).toBool())
            emit memberAlert(joined,changes.first()+(changes.size()>1?QString(" 等 %1 人").arg(changes.size()):QString()),
                             isVoice?"语音频道":"影厅");
        cue(joined);
    }
}
bool Desktop::betaBuild()const{return qApp->property("betaBuild").toBool();}
void Desktop::launchDemo(int guests){
    if(!betaBuild())return;
    if(!QProcess::startDetached(QCoreApplication::applicationFilePath(),{"--demo",QString::number(qBound(1,guests,7))}))
        emit toast("无法启动演示窗口",false);
}
void Desktop::threshold(double value){
    if(!std::isfinite(value))return;
    value=qBound(.05,value,3.);prefs.setValue("sync/threshold",value);room.setThreshold(value);
}
bool Desktop::shortcutAvailable(int index)const{
    return index>=0&&index<commands.size()&&installed(index<4?"sync":"voice");
}
bool Desktop::setKey(int index,int key,int modifiers){
    if(!shortcutAvailable(index))return false;
    if(key&&!(key>=Qt::Key_F1&&key<=Qt::Key_F24)&&
        !(modifiers&(Qt::AltModifier|Qt::ControlModifier|Qt::ShiftModifier|Qt::MetaModifier)))return false;
    if(key&&!((key>=Qt::Key_0&&key<=Qt::Key_9)||(key>=Qt::Key_A&&key<=Qt::Key_Z)||
            (key>=Qt::Key_F1&&key<=Qt::Key_F24)||key==Qt::Key_Space||key==Qt::Key_Up||key==Qt::Key_Down||key==Qt::Key_Left||key==Qt::Key_Right))return false;
    auto seq=key?QKeySequence(QKeyCombination(Qt::KeyboardModifiers(modifiers),Qt::Key(key))):QKeySequence();
    for(int i=0;key&&i<commands.size();++i)
        if(i!=index&&seq==QKeySequence(prefs.value("keys/"+QString::number(i)).toString()))return false;
    if(auto k=static_cast<Keys*>(hotkeys)){
        k->clear();bool available=k->bind(index,seq);
        if(!available){applyKeys();return false;}
    }
    prefs.setValue("keys/"+QString::number(index),seq.toString());applyKeys();return true;
}
void Desktop::applyKeys(){
    if(!hotkeys)return;
    auto k=static_cast<Keys*>(hotkeys);k->clear();
    for(int i=0;i<commands.size();i++)
        if(shortcutAvailable(i)&&!k->bind(i,QKeySequence(prefs.value("keys/"+QString::number(i)).toString())))emit toast(commands[i]+" 快捷键不可用",false);
}
QString Desktop::closingWay()const{
    if(!trayReady())return "quit";
    if(prefs.value("tray").toBool()||(primary&&primary->property("moduleCloseToTray").toBool()))return "tray";
    return prefs.value("layout/closing")=="quit"?"quit":"ask";
}
void Desktop::setClosing(QString way){
    if(way!="ask"&&way!="tray"&&way!="quit")return;
    prefs.setValue("tray",way=="tray");prefs.setValue("layout/closing",way);emit updated();
}
bool Desktop::toTray(){
    if(!primary||!trayReady())return false;
    // The sign has to be there before the window goes, or nothing brings it back.
    primary->setProperty("inTray",true);emit updated();
    primary->hide();return true;
}
void Desktop::endNow(){
    if(primary)primary->setProperty("closingConfirmed",true);
    qApp->quit();
}
void Desktop::shellOptions(QString op){
    if(op=="addServer"){
        dialog.open(this,[this]{
            if(installed("voice"))voice.connectionDialog("",64738,-1,prefs.value("nickname").toString());
        });
        return;
    }
    if(op=="listen-in"||op=="listen-out"){
        bool joined=op=="listen-in";
        sound(prefs.value(joined?"notify/in":"notify/out",1).toInt(),prefs.value("notify/volume",30).toInt(),joined);return;
    }
    if(op=="stereo"){sound(1,35,true,true);return;}
    if(op=="legacy"){importBeta();return;}
    if(op=="update"){updates(this,prefs,false);return;}
    if(op=="check"){
        QDialog d;d.setWindowTitle("系统自检");d.setMinimumWidth(430);QFormLayout form(&d);
        form.setContentsMargins(20,20,20,20);form.setVerticalSpacing(11);
        VoiceAudio test(true);test.start();test.receive(1,VoiceAudio::testTone());
        form.addRow("Qt",new QLabel(qVersion()));
        form.addRow("TLS 加密连接",new QLabel(QSslSocket::supportsSsl()?QSslSocket::activeBackend():"不可用"));
        form.addRow("影视库数据库",new QLabel(QSqlDatabase::isDriverAvailable("QSQLITE")?"可用":"驱动缺失"));
        if(auto p=workspace())form.addRow(p->property("label").toString(),new QLabel(p->property("diagnostics").toString()));
        form.addRow(QString("%1").arg(platform::player),new QLabel(locatePlayer(prefs.value("player").toString()).isEmpty()?"未找到，请在播放设置指定":"已找到"));
        QTemporaryFile probe(home+"/.check-XXXXXX");
        form.addRow("配置目录",new QLabel(probe.open()?"可写":"不可写"));
        form.addRow("Opus 编解码",new QLabel(test.decoded()?"正常":"不可用"));
        form.addRow("RNNoise",new QLabel(VoiceAudio::noiseAvailable()?"可用":"不可用"));
        form.addRow("音轨读取",new QLabel(QFileInfo::exists(QCoreApplication::applicationDirPath()+platform::ffmpeg)?"可用":"未找到"));
        form.addRow("设备数量",new QLabel(QString("输入 %1   输出 %2").arg(VoiceAudio::devices(true).size()).arg(VoiceAudio::devices(false).size())));
        VoiceAudio local(false);
        if(betaBuild()){
            d.setWindowTitle("单人测试与自检");
        auto tone=new QPushButton("试听左右声道");form.addRow(tone);
        connect(tone,&QPushButton::clicked,&d,[]{sound(1,35,true,true);});
        auto testMic=new QPushButton("测试麦克风电平（不录音）");form.addRow(testMic);
        auto bar=new QProgressBar;bar->setRange(0,100);bar->setValue(0);form.addRow(bar);
        testMic->setEnabled(!voice.online());
        connect(testMic,&QPushButton::clicked,&d,[&,testMic]{
            local.configure(voice.audioPreferences());local.start();
            if(!local.microphone(true)){local.close();testMic->setText("设备不可用");return;}
            testMic->setEnabled(false);QTimer::singleShot(4000,&d,[&,testMic]{local.close();testMic->setEnabled(true);});
        });
        connect(&local,&VoiceAudio::level,bar,&QProgressBar::setValue);
        }
        auto row=new QHBoxLayout;auto save=new QPushButton("保存报告");auto finish=new QPushButton("完成");
        finish->setObjectName("brand");row->addStretch();row->addWidget(save);row->addWidget(finish);form.addRow(row);
        connect(finish,&QPushButton::clicked,&d,&QDialog::accept);
        connect(save,&QPushButton::clicked,&d,[&]{
            auto file=QFileDialog::getSaveFileName(&d,"保存自检报告","MnC-自检.txt","文本 (*.txt)");
            if(file.isEmpty())return;
            QStringList lines{"M&C   "+QDateTime::currentDateTime().toString(Qt::ISODate)};
            for(int i=0;i<form.rowCount();++i){
                auto label=form.itemAt(i,QFormLayout::LabelRole),value=form.itemAt(i,QFormLayout::FieldRole);
                if(!label||!value)continue;
                auto a=qobject_cast<QLabel*>(label->widget()),b=qobject_cast<QLabel*>(value->widget());
                if(a&&b)lines<<a->text()+"    "+b->text();
            }
            auto bytes=lines.join("\r\n").toUtf8();QSaveFile out(file);
            if(!out.open(QFile::WriteOnly)||out.write(bytes)!=bytes.size()||!out.commit())
                QMessageBox::warning(&d,"保存失败","请更换目标位置");
            else save->setText("已保存");
        });
        d.exec();local.close();return;
    }
    QDialog box;box.setMinimumWidth(375);QFormLayout form(&box);
    if(op=="keys"){
        box.setWindowTitle("全局快捷键");QList<QKeySequenceEdit*> edits;
        form.addRow(new QLabel("支持功能键，以及带修饰键的字母、数字、方向键和空格"));
        for(int i=0;i<commands.size();i++){
            auto edit=new QKeySequenceEdit(QKeySequence(prefs.value("keys/"+QString::number(i)).toString()));
            edit->setMaximumSequenceLength(1);edit->setClearButtonEnabled(true);edits<<edit;form.addRow(commands[i],edit);
        }
        accept(box,form);if(!box.exec())return;
        for(int i=0;i<edits.size();i++)prefs.setValue("keys/"+QString::number(i),edits[i]->keySequence().toString());
        applyKeys();return;
    }
    box.setWindowTitle("成员进出通知");
    QMap<QString,QCheckBox*> flags;
    for(auto key:QStringList{"voice","movie","popup"}){
        auto cb=new QCheckBox(key=="voice"?"语音频道":key=="movie"?"影厅":"显示右下角通知");
        cb->setChecked(prefs.value("notify/"+key,true).toBool());form.addRow(cb);flags[key]=cb;
    }
    auto volume=new QSpinBox;volume->setRange(0,100);volume->setValue(prefs.value("notify/volume",30).toInt());volume->setSuffix("%");form.addRow("音量",volume);
    for(auto key:QStringList{"in","out"}){
        auto effect=new QComboBox;effect->setObjectName(key);effect->addItems({"关闭","轻铃","木琴","水滴"});effect->setCurrentIndex(prefs.value("notify/"+key,1).toInt());
        auto preview=new QPushButton("试听");auto row=new QHBoxLayout;row->addWidget(effect);row->addWidget(preview);form.addRow(key=="in"?"加入":"退出",row);
        connect(preview,&QPushButton::clicked,&box,[=]{sound(effect->currentIndex(),volume->value(),key=="in");});
    }
    auto bubbles=new QCheckBox("在座位上显示观影消息");bubbles->setChecked(!setting("noBubbles"));form.addRow(bubbles);
    auto lo=new QSpinBox,hi=new QSpinBox;lo->setRange(1,30);hi->setRange(1,60);
    lo->setValue(prefs.value("bubbleMin",4).toInt());hi->setValue(prefs.value("bubbleMax",12).toInt());
    form.addRow("气泡最短秒数",lo);form.addRow("气泡最长秒数",hi);
    accept(box,form);if(!box.exec())return;
    prefs.setValue("noBubbles",!bubbles->isChecked());prefs.setValue("bubbleMin",lo->value());prefs.setValue("bubbleMax",qMax(lo->value(),hi->value()));
    for(auto it=flags.cbegin();it!=flags.cend();++it)prefs.setValue("notify/"+it.key(),it.value()->isChecked());
    for(auto f:box.findChildren<QComboBox*>())prefs.setValue("notify/"+f->objectName(),f->currentIndex());
    prefs.setValue("notify/volume",volume->value());
}
