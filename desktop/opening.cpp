#include "opening.h"
#include "ground.h"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QPainter>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <chrono>
#ifdef Q_OS_WIN
#include <QLibrary>
#include <windows.h>
#endif

namespace {
qint64 ticks(){return std::chrono::steady_clock::now().time_since_epoch()/std::chrono::microseconds(1);}
constexpr double rest=.35;              // the finished logo of the first start is looked at
constexpr int patience=8000;            // after that the program opens, whatever still runs

// Draws the picture of this moment each time the scene is rendered. That happens on the
// render thread and needs nothing from the main one.
class Picture final:public QSGSimpleTextureNode {
public:
    Picture(QQuickWindow *window,std::shared_ptr<Opening::Clock> clock,Opening::Look look,double height=0):
        window(window),clock(std::move(clock)),look(std::move(look)),height(height){
        setFlag(UsePreprocess);setOwnsTexture(true);setFiltering(QSGTexture::Linear);
    }
    void place(QSizeF whole,double scale){area=whole;ratio=scale;shown=-1;draw();}
    void preprocess()override{draw();}
private:
    void draw(){
        const double end=clock->end,now=clock->now(),t=end>=0?std::min(now,end+(look.first?Brand::introTime:0)):now;
        const bool ended=end>=0&&now>=end;
        const double state=look.still?0:ended&&!look.first?1e9:t;
        if(state==shown||area.isEmpty())return;
        shown=state;
        const double letters=height>0?height:Opening::letters(area);
        // Whole device pixels, in the middle of the window.
        const QSizeF wish(letters*(look.first?5.6:1.6),letters*1.9);
        const QSize pixels((wish*ratio).toSize()+QSize(2,2));
        const QSizeF size=QSizeF(pixels)/ratio;
        QImage image(pixels,QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(ratio);image.fill(Qt::transparent);
        {
            QPainter p(&image);
            if(look.still||(ended&&!look.first))Brand::sign(p,size,letters,look.colours,-1);
            else if(ended)Brand::intro(p,size,letters,look.colours,Brand::firstRound+(now-end));
            else Brand::sign(p,size,letters,look.colours,t);
        }
        setTexture(window->createTextureFromImage(image,QQuickWindow::TextureHasAlphaChannel));
        const auto corner=[&](double v){return qRound(v*ratio)/ratio;};
        setRect(corner((area.width()-size.width())/2),corner((area.height()-size.height())/2),size.width(),size.height());
        markDirty(DirtyMaterial|DirtyGeometry);
    }
    QQuickWindow *window;std::shared_ptr<Opening::Clock> clock;Opening::Look look;
    QSizeF area;double height,ratio=1,shown=-1;
};
// The same drawing for a wait inside the main window while the main thread is busy.
class SteadySign:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QColor ink MEMBER ink)
    Q_PROPERTY(bool still MEMBER still)
    Q_PROPERTY(QVariantMap paint MEMBER paint)     // the colours of the logo instead of the ink
public:
    explicit SteadySign(QQuickItem *parent=nullptr):QQuickItem(parent),clock(std::make_shared<Opening::Clock>()){
        setFlag(ItemHasContents);clock->since=ticks();
    }
    ~SteadySign()override{clock->running=false;}
protected:
    void itemChange(ItemChange change,const ItemChangeData &data)override{
        if(change==ItemSceneChange){
            disconnect(link);
            if(data.window)link=connect(data.window,&QQuickWindow::frameSwapped,data.window,
                [window=data.window,clock=clock]{if(clock->running)window->update();},Qt::DirectConnection);
        }
        if(change==ItemVisibleHasChanged)clock->running=data.boolValue&&!still;
        QQuickItem::itemChange(change,data);
    }
    // Made in a hidden place, or without animations: it asks for no pictures.
    void componentComplete()override{QQuickItem::componentComplete();clock->running=isVisible()&&!still;}
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *)override{
        auto node=static_cast<Picture*>(old);
        if(!node){
            const auto tone=[this](const char *name){const auto c=paint.value(name).value<QColor>();return c.isValid()?c:ink;};
            node=new Picture(window(),clock,{{tone("green"),tone("blue"),tone("blend"),tone("ink")},{},false,false,still},height()*.84);
        }
        node->place(size(),window()->effectiveDevicePixelRatio());
        return node;
    }
private:
    std::shared_ptr<Opening::Clock> clock;QMetaObject::Connection link;QColor ink=Qt::white;QVariantMap paint;bool still=false;
};
class Sign final:public QQuickItem {
public:
    Sign(QQuickItem *parent,std::shared_ptr<Opening::Clock> clock,Opening::Look look):QQuickItem(parent),clock(std::move(clock)),look(std::move(look)){
        setFlag(ItemHasContents);
    }
protected:
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *)override{
        auto node=static_cast<Picture*>(old);
        if(!node)node=new Picture(window(),clock,look);
        node->place(size(),window()->effectiveDevicePixelRatio());
        return node;
    }
    void geometryChange(const QRectF &now,const QRectF &before)override{QQuickItem::geometryChange(now,before);update();}
private:
    std::shared_ptr<Opening::Clock> clock;Opening::Look look;
};
// The start that runs just now, for the main window: whichever of the two windows is in front,
// the same round is seen and goes on to its end.
std::weak_ptr<Opening::Clock> current;
Opening::Look currentLook;
class RunningSign:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool live READ live CONSTANT)
public:
    explicit RunningSign(QQuickItem *parent=nullptr):QQuickItem(parent),clock(current.lock()),look(currentLook){setFlag(ItemHasContents,bool(clock));}
    bool live()const{return bool(clock);}
protected:
    void itemChange(ItemChange change,const ItemChangeData &data)override{
        if(change==ItemSceneChange){
            disconnect(link);
            if(data.window&&clock)link=connect(data.window,&QQuickWindow::frameSwapped,data.window,
                [window=data.window,clock=clock]{if(clock->running)window->update();},Qt::DirectConnection);
        }
        QQuickItem::itemChange(change,data);
    }
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *)override{
        auto node=static_cast<Picture*>(old);
        if(!node)node=new Picture(window(),clock,look);
        node->place(size(),window()->effectiveDevicePixelRatio());
        return node;
    }
    void geometryChange(const QRectF &now,const QRectF &before)override{QQuickItem::geometryChange(now,before);update();}
private:
    std::shared_ptr<Opening::Clock> clock;Opening::Look look;QMetaObject::Connection link;
};
}

bool picturesLoading(QQuickWindow *window){
    QList<QQuickItem*> open;
    if(window)open<<window->contentItem();
    while(!open.isEmpty()){
        const auto item=open.takeLast();
        if(!item->isVisible())continue;
        if(item->inherits("QQuickImageBase")&&item->property("status").toInt()==2&&!item->property("source").toUrl().scheme().startsWith("http"))return true;
        open<<item->childItems();
    }
    return false;
}
double Opening::Clock::now()const{return (ticks()-since)/1e6;}
double Opening::letters(QSizeF area){return std::clamp(std::min(area.width()/7.5,area.height()/8),36.,92.);}

Opening::Opening(const QRect &place,const Look &wanted):look(wanted),clock(std::make_shared<Clock>()),front(new QQuickWindow){
    // Not on the task bar: the button there belongs to the main window.
    front->setFlags(Qt::Tool|Qt::FramelessWindowHint);
    front->setTitle("M&C");front->setColor(look.ground);front->setGeometry(place);
    auto ground=new GroundItem(front->contentItem());
    ground->setProperty("base",look.ground);ground->setProperty("day",look.day);
    auto sign=new Sign(front->contentItem(),clock,look);
    const auto fit=[this,ground,sign]{for(QQuickItem *item:{static_cast<QQuickItem*>(ground),static_cast<QQuickItem*>(sign)})item->setSize(front->size());};
    connect(front.get(),&QWindow::widthChanged,this,fit);connect(front.get(),&QWindow::heightChanged,this,fit);fit();
    // One picture asks for the next, without the main thread.
    connect(front.get(),&QQuickWindow::frameSwapped,front.get(),[window=front.get(),clock=clock]{if(clock->running)window->update();},Qt::DirectConnection);
    if(look.still)clock->running=false;
    current=clock;currentLook=look;
#ifdef Q_OS_WIN
    std::function<void(DWORD,DWORD)> attribute=[](DWORD,DWORD){};
    if(qApp->platformName()=="windows"){
        using Set=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
        if(const auto set=reinterpret_cast<Set>(QLibrary::resolve("dwmapi","DwmSetWindowAttribute")))
            attribute=[set,handle=reinterpret_cast<HWND>(front->winId())](DWORD which,DWORD value){set(handle,which,&value,sizeof(value));};
        attribute(33,2);
        attribute(13,1);                // not seen before it has a picture: only its shadow would be there
    }
#endif
    clock->since=ticks();
    front->show();
    // The first picture has to be on the screen before the main thread gets busy.
    QElapsedTimer limit;limit.start();
    bool drawn=false;
    const auto seen=connect(front.get(),&QQuickWindow::frameSwapped,this,[&drawn]{drawn=true;});
    while(!drawn&&limit.elapsed()<400)QCoreApplication::processEvents(QEventLoop::AllEvents|QEventLoop::WaitForMoreEvents,20);
    disconnect(seen);
#ifdef Q_OS_WIN
    attribute(13,0);
#endif
    // The rounds count from what was seen first.
    if(!look.still)clock->since=ticks();
}
Opening::~Opening()=default;

void Opening::adopt(QQuickWindow *window){
    main=window;
    if(!window||!front)return;
    const auto &c=look.colours;
    const QVariantMap known{{"first",look.first},{"still",look.still},{"green",c.green},{"blue",c.blue},{"blend",c.blend},{"ink",c.ink}};
    QMetaObject::invokeMethod(window,"greet",Q_ARG(QVariant,QVariant(known)));
    // Above the main window until it takes over, wherever that opens in the end.
    front->setTransientParent(window);
    const auto follow=[this]{if(front&&main)front->setGeometry(main->geometry());};
    // It was there before the main window had one of its own, so the system does not know yet
    // that it belongs above it.
    const auto above=[this]{if(front&&main&&main->isVisible())front->raise();};
    connect(window,&QWindow::visibleChanged,this,above,Qt::QueuedConnection);
    connect(window,&QWindow::activeChanged,this,above,Qt::QueuedConnection);
    connect(window,&QWindow::xChanged,this,follow);connect(window,&QWindow::yChanged,this,follow);
    connect(window,&QWindow::widthChanged,this,follow);connect(window,&QWindow::heightChanged,this,follow);
}
void Opening::loaded(std::function<bool()> still){
    busy=std::move(still);waited.start();beat.start();
    poll.setTimerType(Qt::PreciseTimer);
    connect(&poll,&QTimer::timeout,this,&Opening::watch);
    poll.start(40);
}
// Done when nothing runs any more and the main thread has answered in time for a moment.
void Opening::watch(){
    const auto late=beat.restart();
    if(late>75||(busy&&busy()))calm=0;else ++calm;
    if(calm<4&&waited.elapsed()<patience)return;
    poll.stop();
    const double end=look.still?clock->now():Brand::roundEnd(clock->now());
    clock->end=end;
    const double last=look.still?0:end-clock->now()+(look.first?Brand::introTime-Brand::firstRound+rest:0);
    QTimer::singleShot(std::max(0,qCeil(last*1000)),Qt::PreciseTimer,this,&Opening::leave);
}
void Opening::leave(){
    clock->running=false;
    if(main){
        // The main window shows the same picture by now; from here on it moves.
        QMetaObject::invokeMethod(main,"welcome");
    }
    front->hide();
    QTimer::singleShot(0,this,[this]{front.reset();emit finished();});
}

static void registerSign(){qmlRegisterType<RunningSign>("CineSync.Frames",1,0,"RunningSign");qmlRegisterType<SteadySign>("CineSync.Frames",1,0,"SteadySign");}
Q_COREAPP_STARTUP_FUNCTION(registerSign)
#include "opening.moc"
