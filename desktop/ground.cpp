#include "ground.h"
#include <QCoreApplication>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImageReader>
#include <QPainter>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QRegion>
#include <QSGImageNode>
#include <QScreen>
#include <QTimer>
#include <QtConcurrentRun>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <vector>
#ifdef Q_OS_WIN
#include <QAbstractNativeEventFilter>
#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>
#endif

namespace {
constexpr double cell=20.75;            // one pixel of the blurred picture, in units of the window
constexpr int grainSide=256;

using Display=GroundDisplay;
struct Desk {QImage picture;QRectF area;};

double weight(const float *c){return .3*c[0]+.59*c[1]+.11*c[2];}
QRectF spot(const QImage &desktop,const QRectF &area,const QRectF &r){
    const double x=desktop.width()/area.width(),y=desktop.height()/area.height();
    return {(r.x()-area.x())*x,(r.y()-area.y())*y,r.width()*x,r.height()*y};
}
bool blank(const QImage &image,QRect part){
    int low=255,high=0;
    part&=image.rect();
    for(int y=part.top();y<=part.bottom();y+=2)for(int x=part.left();x<=part.right();x+=2){
        const int v=qGray(image.pixel(x,y));low=std::min(low,v);high=std::max(high,v);
    }
    return high<10||high-low<2;
}

#ifdef Q_OS_WIN
void cover(QPainter &p,const QRectF &seat,const QImage &image,int fit){
    if(image.isNull())return;
    const QSizeF size=image.size();
    QRectF part(QPointF(),size);
    if(fit==DWPOS_STRETCH){p.drawImage(seat,image,part);return;}
    const double a=seat.width()/size.width(),b=seat.height()/size.height();
    if(fit==DWPOS_FIT){
        const QSizeF s=size*std::min(a,b);
        p.drawImage(QRectF(seat.center()-QPointF(s.width(),s.height())/2,s),image,part);return;
    }
    const QSizeF s=seat.size()/std::max(a,b);
    p.drawImage(seat,image,QRectF(part.center()-QPointF(s.width(),s.height())/2,s));
}
QImage shrunk(const QString &file){
    QImageReader reader(file);reader.setDecideFormatFromContent(true);
    const auto size=reader.size();
    if(size.isValid())reader.setScaledSize(size.scaled(512,512,Qt::KeepAspectRatioByExpanding));
    return reader.read();
}
// A live wallpaper draws in windows of its own behind the icons, often one for each
// display. Their common parent gives all of them in one picture, also those that stay
// black when they are asked alone. Where the parent holds the icons too, it is left out.
QList<HWND> liveWallpaper(const QList<Display> &displays){
    QList<HWND> found;
    const auto look=[&](HWND host){
        QList<HWND> own;bool icons=false;
        for(HWND w=GetWindow(host,GW_CHILD);w;w=GetWindow(w,GW_HWNDNEXT)){
            wchar_t name[64]={};GetClassNameW(w,name,63);
            RECT r;
            if(!wcscmp(name,L"SHELLDLL_DefView")){icons=true;continue;}
            if(!wcscmp(name,L"WorkerW")||!IsWindowVisible(w)||!GetWindowRect(w,&r)||IsHungAppWindow(w))continue;
            const QSize size(r.right-r.left,r.bottom-r.top);
            if(std::any_of(displays.begin(),displays.end(),[&](const Display &d){return size.width()*2>=d.pixels.width()&&size.height()*2>=d.pixels.height();}))own<<w;
        }
        if(!own.isEmpty()&&!icons&&!IsHungAppWindow(host))found<<host;
        found<<own;
    };
    if(HWND shell=FindWindowW(L"Progman",nullptr)){
        look(shell);
        for(HWND w=nullptr;(w=FindWindowExW(shell,w,L"WorkerW",nullptr));)look(w);
    }
    for(HWND w=nullptr;(w=FindWindowExW(nullptr,w,L"WorkerW",nullptr));)look(w);
    return found;
}
QImage pictureOf(HWND window,RECT &seat){
    if(!GetWindowRect(window,&seat))return {};
    const int w=seat.right-seat.left,h=seat.bottom-seat.top;
    if(w<1||h<1||w>16384||h>16384)return {};
    const int sw=std::max(1,w/8),sh=std::max(1,h/8);
    QImage result;
    HDC screen=GetDC(nullptr),full=CreateCompatibleDC(screen),less=CreateCompatibleDC(screen);
    HBITMAP whole=CreateCompatibleBitmap(screen,w,h);
    BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),sw,-sh,1,32,BI_RGB,0,0,0,0,0};
    void *bits=nullptr;
    HBITMAP part=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(full&&less&&whole&&part&&bits){
        const auto a=SelectObject(full,whole),b=SelectObject(less,part);
        if(PrintWindow(window,full,2)){                     // 2: PW_RENDERFULLCONTENT
            SetStretchBltMode(less,HALFTONE);SetBrushOrgEx(less,0,0,nullptr);
            if(StretchBlt(less,0,0,sw,sh,full,0,0,w,h,SRCCOPY)){
                GdiFlush();
                result=QImage(static_cast<const uchar*>(bits),sw,sh,sw*4,QImage::Format_RGB32).copy();
            }
        }
        SelectObject(full,a);SelectObject(less,b);
    }
    if(part)DeleteObject(part);
    if(whole)DeleteObject(whole);
    if(less)DeleteDC(less);
    if(full)DeleteDC(full);
    ReleaseDC(nullptr,screen);
    return result;
}
// The wallpaper Windows itself shows on the displays that are still open.
void readStill(Desk &desk,const QList<Display> &displays,const QList<int> &open){
    QPainter p(&desk.picture);p.setRenderHint(QPainter::SmoothPixmapTransform);
    const auto place=[&](const Display &d){return spot(desk.picture,desk.area,d.seat);};
    QRegion clip;for(int i:open)clip+=place(displays[i]).toAlignedRect();
    if(open.size()<displays.size())p.setClipRegion(clip);
    const bool own=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
    int drawn=0;
    IDesktopWallpaper *wall=nullptr;
    if(SUCCEEDED(CoCreateInstance(__uuidof(DesktopWallpaper),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&wall)))){
        COLORREF colour=0;DESKTOP_WALLPAPER_POSITION fit=DWPOS_FILL;UINT count=0;
        if(SUCCEEDED(wall->GetBackgroundColor(&colour)))
            p.fillRect(desk.picture.rect(),QColor(GetRValue(colour),GetGValue(colour),GetBValue(colour)));
        wall->GetPosition(&fit);wall->GetMonitorDevicePathCount(&count);
        for(UINT i=0;i<count;++i){
            LPWSTR id=nullptr,file=nullptr;RECT r;
            if(FAILED(wall->GetMonitorDevicePathAt(i,&id)))continue;
            if(SUCCEEDED(wall->GetMonitorRECT(id,&r))&&SUCCEEDED(wall->GetWallpaper(id,&file))&&file){
                const auto image=shrunk(QString::fromWCharArray(file));
                if(fit==DWPOS_SPAN&&!image.isNull()){
                    cover(p,desk.picture.rect(),image,DWPOS_FILL);drawn=int(count);
                }else for(int k:open)if(displays[k].corner==QPoint(r.left,r.top)&&!image.isNull()){
                    cover(p,place(displays[k]),image,fit);++drawn;
                }
            }
            CoTaskMemFree(file);CoTaskMemFree(id);
            if(fit==DWPOS_SPAN&&drawn)break;
        }
        wall->Release();
    }
    if(own)CoUninitialize();
    if(!drawn){
        // The copy Windows keeps of the picture in use, whatever its own format is.
        const auto image=shrunk(qEnvironmentVariable("APPDATA")+"/Microsoft/Windows/Themes/TranscodedWallpaper");
        if(!image.isNull())for(int k:open)cover(p,place(displays[k]),image,DWPOS_FILL);
    }
}
Desk readDesktop(const QList<Display> &displays){
    Desk desk;
    for(const auto &d:displays)desk.area|=d.seat;
    if(desk.area.isEmpty())return {};
    const double k=1/8.;
    desk.picture=QImage((desk.area.size()*k).toSize().expandedTo(QSize(1,1)),QImage::Format_RGB32);
    const DWORD plain=GetSysColor(COLOR_DESKTOP);
    desk.picture.fill(QColor(GetRValue(plain),GetGValue(plain),GetBValue(plain)));
    // One window after the other, and no more of them than it takes.
    QList<int> open;for(int i=0;i<displays.size();++i)open<<i;
    for(HWND window:liveWallpaper(displays)){
        QList<Display> rest;for(int i:std::as_const(open))rest<<displays[i];
        RECT r{};
        const auto scene=pictureOf(window,r);
        const auto left=GroundSource::lay(desk.picture,desk.area,rest,{{scene,QRect(r.left,r.top,r.right-r.left,r.bottom-r.top)}});
        QList<int> next;for(int i:left)next<<open[i];
        open=next;
        if(open.isEmpty())break;
    }
    if(!open.isEmpty())readStill(desk,displays,open);
    GroundSource::spread(desk.picture,desk.area,displays);
    return desk;
}
class DesktopWatch final:public QObject,public QAbstractNativeEventFilter {
public:
    explicit DesktopWatch(GroundSource *source):QObject(source){
        // A slide show and a theme change send several messages.
        rest.setSingleShot(true);rest.setInterval(900);
        connect(&rest,&QTimer::timeout,source,&GroundSource::refresh);
        qApp->installNativeEventFilter(this);
    }
    ~DesktopWatch()override{if(qApp)qApp->removeNativeEventFilter(this);}
    bool nativeEventFilter(const QByteArray &,void *raw,qintptr *)override{
        const auto m=static_cast<MSG*>(raw);
        if((m->message==WM_SETTINGCHANGE&&m->wParam==SPI_SETDESKWALLPAPER)||m->message==WM_DISPLAYCHANGE)rest.start();
        return false;
    }
private:
    QTimer rest;
};
#endif

// White specks of one level hide the steps between two dark shades.
QImage grain(int levels,bool day){
    QImage tile(grainSide,grainSide,QImage::Format_ARGB32_Premultiplied);
    QRandomGenerator dice(20251225);
    for(int y=0;y<grainSide;++y){
        auto line=reinterpret_cast<QRgb*>(tile.scanLine(y));
        for(int x=0;x<grainSide;++x){const int a=dice.bounded(levels+1);line[x]=day?qRgba(0,0,0,a):qRgba(a,a,a,a);}
    }
    return tile;
}
}

GroundSource::GroundSource(QObject *parent):QObject(parent){}
GroundSource::~GroundSource()=default;

QImage GroundSource::frost(const QImage &desktop,QSizeF area){
    if(desktop.isNull()||area.isEmpty())return {};
    const int w=std::clamp(qRound(area.width()/cell),16,640),h=std::clamp(qRound(area.height()/cell),9,640);
    const auto image=desktop.scaled(w,h,Qt::IgnoreAspectRatio,Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    std::vector<float> now(size_t(w)*h*3),next(now.size());
    for(int y=0;y<h;++y){
        auto line=reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for(int x=0;x<w;++x){
            float *c=&now[size_t(y*w+x)*3];
            c[0]=qRed(line[x]);c[1]=qGreen(line[x]);c[2]=qBlue(line[x]);
        }
    }
    constexpr int reach=5;
    for(int pass=0;pass<6;++pass){
        const bool across=pass%2==0;
        for(int y=0;y<h;++y)for(int x=0;x<w;++x)for(int c=0;c<3;++c){
            float sum=0;
            for(int k=-reach;k<=reach;++k){
                const int X=across?std::clamp(x+k,0,w-1):x,Y=across?y:std::clamp(y+k,0,h-1);
                sum+=now[size_t(Y*w+X)*3+c];
            }
            next[size_t(y*w+x)*3+c]=sum/(2*reach+1);
        }
        now.swap(next);
    }
    QImage result(w,h,QImage::Format_RGB32);
    for(int y=0;y<h;++y){
        auto line=reinterpret_cast<QRgb*>(result.scanLine(y));
        for(int x=0;x<w;++x){const float *c=&now[size_t(y*w+x)*3];line[x]=qRgb(qRound(c[0]),qRound(c[1]),qRound(c[2]));}
    }
    return result;
}
QList<int> GroundSource::lay(QImage &desktop,const QRectF &area,const QList<GroundDisplay> &displays,const QList<GroundLayer> &layers){
    QList<int> open;
    QPainter p(&desktop);p.setRenderHint(QPainter::SmoothPixmapTransform);
    for(int i=0;i<displays.size();++i){
        const auto &d=displays[i];
        const QRect whole(d.corner,d.pixels);
        const bool drawn=std::any_of(layers.begin(),layers.end(),[&](const GroundLayer &layer){
            const QRect shared=whole&layer.seat;
            if(layer.picture.isNull()||whole.isEmpty()||double(shared.width())*shared.height()<.9*whole.width()*whole.height())return false;
            const double x=double(layer.picture.width())/layer.seat.width(),y=double(layer.picture.height())/layer.seat.height();
            const QRectF part((whole.x()-layer.seat.x())*x,(whole.y()-layer.seat.y())*y,whole.width()*x,whole.height()*y);
            // A window can answer with black for one display and with its picture for another.
            if(blank(layer.picture,part.toRect()))return false;
            p.drawImage(spot(desktop,area,d.seat),layer.picture,part);return true;
        });
        if(!drawn)open<<i;
    }
    return open;
}
void GroundSource::spread(QImage &desktop,const QRectF &area,const QList<GroundDisplay> &displays){
    QList<QRect> seats;QRegion bare(desktop.rect());
    for(const auto &d:displays){
        const auto r=spot(desktop,area,d.seat);
        // Only what a display covers entirely.
        const QRect seat=QRect(QPoint(qCeil(r.left()-.01),qCeil(r.top()-.01)),QPoint(qFloor(r.right()+.01)-1,qFloor(r.bottom()+.01)-1))&desktop.rect();
        if(!seat.isEmpty()){seats<<seat;bare-=seat;}
    }
    if(seats.isEmpty())return;
    for(const auto &gap:bare)for(int y=gap.top();y<=gap.bottom();++y)for(int x=gap.left();x<=gap.right();++x){
        QPoint best;int least=-1;
        for(const auto &r:std::as_const(seats)){
            const QPoint edge(std::clamp(x,r.left(),r.right()),std::clamp(y,r.top(),r.bottom()));
            const int way=(edge-QPoint(x,y)).manhattanLength();
            if(least<0||way<least){least=way;best=edge;}
        }
        desktop.setPixel(x,y,desktop.pixel(best));
    }
}
void GroundSource::use(const QImage &desktop,const QRectF &area){
    const auto next=frost(desktop,area.size());
    if(next.isNull()||(next==blurred&&area==covers))return;
    blurred=next;covers=area;emit changed();
}
void GroundSource::clear(){if(!ready())return;blurred={};covers={};emit changed();}
void GroundSource::refresh(){
#ifdef Q_OS_WIN
    if(qApp->platformName()!="windows")return;
    if(reading){again=true;return;}
    if(!watch)watch=new DesktopWatch(this);
    QList<Display> displays;
    for(auto screen:QGuiApplication::screens()){
        // Qt keeps the native corner of a display and scales only its size.
        const auto seat=screen->geometry();
        displays<<Display{QRectF(seat),seat.topLeft(),(QSizeF(seat.size())*screen->devicePixelRatio()).toSize()};
    }
    if(displays.isEmpty())return;
    reading=true;
    auto job=new QFutureWatcher<Desk>(this);
    connect(job,&QFutureWatcherBase::finished,this,[this,job]{
        reading=false;
        const auto desk=job->result();job->deleteLater();
        use(desk.picture,desk.area);
        if(std::exchange(again,false))refresh();
    });
    job->setFuture(QtConcurrent::run([displays]{return readDesktop(displays);}));
#endif
}

GroundItem::GroundItem(QQuickItem *parent):QQuickItem(parent){
    setFlag(ItemHasContents);
    connect(this,&GroundItem::changed,this,&GroundItem::mix);
    connect(this,&GroundItem::placeChanged,this,&QQuickItem::update);
    mix();
}
void GroundItem::setSource(QObject *object){
    auto next=qobject_cast<GroundSource*>(object);
    if(next==from)return;
    if(from)disconnect(from,nullptr,this,nullptr);
    from=next;
    if(from)connect(from,&GroundSource::changed,this,&GroundItem::changed);
    emit changed();
}
void GroundItem::geometryChange(const QRectF &now,const QRectF &before){
    QQuickItem::geometryChange(now,before);
    if(now.size()!=before.size())update();
}
void GroundItem::itemChange(ItemChange change,const ItemChangeData &data){
    if(change==ItemDevicePixelRatioHasChanged||change==ItemSceneChange)update();
    QQuickItem::itemChange(change,data);
}
// Both grounds are small, very soft pictures. The graphics card stretches them.
void GroundItem::mix(){
    const double b[3]={base.redF()*255,base.greenF()*255,base.blueF()*255};
    const auto level=[](double v){return std::clamp(qRound(v),0,255);};
    double worse=-1;QColor spot=base;
    const auto judge=[&](QRgb c){
        const double v=.21*qRed(c)+.72*qGreen(c)+.07*qBlue(c),d=day?255-v:v;
        if(d>worse){worse=d;spot=QColor(c);}
    };
    if(glass&&from&&from->ready()){
        picture=from->colours();
        for(int y=0;y<picture.height();++y){
            auto line=reinterpret_cast<QRgb*>(picture.scanLine(y));
            for(int x=0;x<picture.width();++x){
                float c[3]={float(qRed(line[x])),float(qGreen(line[x])),float(qBlue(line[x]))};
                if(day)for(auto &v:c)v=255-v;
                // A little more colour, but never brighter than text can stand.
                const double grey=weight(c),hold=std::min(1.,150./std::max({c[0],c[1],c[2],1.f}));
                double out[3];
                for(int i=0;i<3;++i)out[i]=b[i]+(day?-1:1)*show*std::max(0.,(grey+(c[i]-grey)*1.35)*hold);
                line[x]=qRgb(level(out[0]),level(out[1]),level(out[2]));
                judge(line[x]);
            }
        }
    }else{
        constexpr int side=96;
        picture=QImage(side,side,QImage::Format_RGB32);
        for(int y=0;y<side;++y){
            auto line=reinterpret_cast<QRgb*>(picture.scanLine(y));
            const double v=(y+.5)/side,a=1.3*std::exp(-v*v/.2),low=1.3*v*v*(3-2*v);
            for(int x=0;x<side;++x){
                const double u=(x+.5)/side-.5,o=std::exp(-u*u/.32)*a;
                line[x]=qRgb(level(b[0]+7*o-3.2*low),level(b[1]+9*o-3.6*low),level(b[2]+13*o-4.4*low));
                judge(line[x]);
            }
        }
    }
    fresh=true;update();
    if(spot!=worst){worst=spot;emit extremeChanged();}
}
QSGNode *GroundItem::updatePaintNode(QSGNode *old,UpdatePaintNodeData *){
    if(width()<=0||height()<=0||!window()){delete old;fresh=true;return nullptr;}
    struct Root final:QSGNode {
        QSGImageNode *picture=nullptr;QSGNode *specks=nullptr;QSGTexture *tile=nullptr;QSize count;double ratio=0;bool day=false,glass=false;
        ~Root()override{delete tile;}
    };
    auto root=static_cast<Root*>(old);
    if(!root){
        root=new Root;
        root->picture=window()->createImageNode();root->picture->setOwnsTexture(true);root->picture->setFiltering(QSGTexture::Linear);
        root->specks=new QSGNode;
        root->appendChildNode(root->picture);root->appendChildNode(root->specks);
        fresh=true;
    }
    if(fresh){
        root->picture->setTexture(window()->createTextureFromImage(picture,QQuickWindow::TextureIsOpaque));
        fresh=false;
    }
    root->picture->setRect(boundingRect());
    QRectF part(0,0,picture.width(),picture.height());
    if(glass&&from&&from->ready()){
        const auto &area=from->area();
        const double sx=picture.width()/area.width(),sy=picture.height()/area.height();
        const double w=std::min(width(),area.width()),h=std::min(height(),area.height());
        const double x=std::clamp(place.x()-area.x(),0.,area.width()-w),y=std::clamp(place.y()-area.y(),0.,area.height()-h);
        part=QRectF(x*sx,y*sy,w*sx,h*sy);
    }
    root->picture->setSourceRect(part);
    const double ratio=window()->effectiveDevicePixelRatio(),step=grainSide/ratio;
    const QSize count(int(std::ceil(width()/step)),int(std::ceil(height()/step)));
    if(!root->tile||root->day!=day||root->glass!=glass){
        while(auto child=root->specks->firstChild()){root->specks->removeChildNode(child);delete child;}
        delete root->tile;
        root->tile=window()->createTextureFromImage(grain(glass?2:1,day),QQuickWindow::TextureHasAlphaChannel);
        root->day=day;root->glass=glass;root->count={};
    }
    if(root->count!=count||root->ratio!=ratio){
        while(auto child=root->specks->firstChild()){root->specks->removeChildNode(child);delete child;}
        for(int y=0;y<count.height();++y)for(int x=0;x<count.width();++x){
            auto node=window()->createImageNode();
            node->setTexture(root->tile);node->setOwnsTexture(false);node->setFiltering(QSGTexture::Nearest);
            node->setRect(x*step,y*step,step,step);node->setSourceRect(0,0,grainSide,grainSide);
            root->specks->appendChildNode(node);
        }
        root->count=count;root->ratio=ratio;
    }
    return root;
}
static void registerGround(){qmlRegisterType<GroundItem>("CineSync.Frames",1,0,"WindowGround");}
Q_COREAPP_STARTUP_FUNCTION(registerGround)
