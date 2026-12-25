#include "backdrop.h"
#include "ground.h"
#include <QClipboard>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QLibrary>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTextStream>
#include <vector>

// Stand-alone: shows the interface as a picture on four kinds of window background.
// It opens no file but its own result, uses no network and reads no other window.
class Probe final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* ground READ groundSource CONSTANT)
    Q_PROPERTY(QString failure MEMBER failure NOTIFY failed)
public:
    explicit Probe(QObject *parent=nullptr):QObject(parent),library(QCoreApplication::applicationDirPath()+"/backdrop.dll"){
        start=reinterpret_cast<decltype(&backdropStart)>(library.resolve("backdropStart"));
        show=reinterpret_cast<decltype(&backdropShow)>(library.resolve("backdropShow"));
        load=reinterpret_cast<decltype(&backdropLoad)>(library.resolve("backdropLoad"));
        about=reinterpret_cast<decltype(&backdropSystem)>(library.resolve("backdropSystem"));
        if(!start||!show||!load||!about)failure="找不到 backdrop.dll，请把压缩包里的文件全部解压出来";
        else if(start()<0)failure="Windows 没有提供合成接口";
        ground.refresh();
    }
    ~Probe()override{if(auto stop=reinterpret_cast<decltype(&backdropStop)>(library.resolve("backdropStop")))stop();}
    QObject *groundSource(){return &ground;}
    Q_INVOKABLE void apply(QQuickWindow *window,int kind,double blur,bool whole,double side,double top){
        if(!show||!window)return;
        const double ratio=window->effectiveDevicePixelRatio();
        const BackdropLook look{kind,float(blur*ratio),whole,qRound(side*ratio),qRound(top*ratio)};
        const long made=show(reinterpret_cast<HWND>(window->winId()),&look);
        failure=made<0?QString("这种背景在这台电脑上用不了（0x%1）").arg(quint32(made),8,16,QChar('0')):QString();
        emit failed();
    }
    Q_INVOKABLE void round(QQuickWindow *window,bool on){
        using Set=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);
        static const auto set=reinterpret_cast<Set>(QLibrary::resolve("dwmapi","DwmSetWindowAttribute"));
        const DWORD value=on?2:1,dark=1;if(set)set(reinterpret_cast<HWND>(window->winId()),20,&dark,sizeof(dark));
        if(set)set(reinterpret_cast<HWND>(window->winId()),33,&value,sizeof(value));
    }
    Q_INVOKABLE void under(QQuickWindow *window,QQuickWindow *above){
        SetWindowPos(reinterpret_cast<HWND>(window->winId()),reinterpret_cast<HWND>(above->winId()),0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
    Q_INVOKABLE QVariantMap usage(){
        BackdropLoad l{-1,-1,-1,-1,-1};if(load)load(&l);
        return {{"gpuAll",l.gpuAll},{"gpuDwm",l.gpuDwm},{"gpuSelf",l.gpuSelf},{"cpuDwm",l.cpuDwm},{"cpuSelf",l.cpuSelf}};
    }
    Q_INVOKABLE QString system(){wchar_t text[1024]={};if(about)about(text,1024);return QString::fromWCharArray(text);}
    Q_INVOKABLE void copy(const QString &text){QGuiApplication::clipboard()->setText(text);}
    Q_INVOKABLE bool keep(const QString &text){
        QFile file(QCoreApplication::applicationDirPath()+"/测试结果.txt");
        return file.open(QIODevice::WriteOnly)&&file.write(text.toUtf8())>0;
    }
    // Only for the check on the build machine: one picture of the place where the window stands.
    Q_INVOKABLE QString picture(QQuickWindow *window,const QString &name,bool keep=true){
        RECT r;GetWindowRect(reinterpret_cast<HWND>(window->winId()),&r);
        const int w=r.right-r.left,h=r.bottom-r.top;
        HDC screen=GetDC(nullptr),memory=CreateCompatibleDC(screen);HBITMAP map=CreateCompatibleBitmap(screen,w,h);
        const auto old=SelectObject(memory,map);BitBlt(memory,0,0,w,h,screen,r.left,r.top,SRCCOPY|CAPTUREBLT);SelectObject(memory,old);
        QImage image(w,h,QImage::Format_RGB32);BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB,0,0,0,0,0};
        GetDIBits(memory,map,0,h,image.bits(),&info,DIB_RGB_COLORS);
        DeleteObject(map);DeleteDC(memory);ReleaseDC(nullptr,screen);
        if(keep)image.save(out.filePath(name+".png"));
        // The side bar between its two cards, the title bar, the main part between film and controls.
        const double k=window->effectiveDevicePixelRatio();QStringList said;
        for(const QPoint p:{QPoint(40,560),QPoint(500,18),QPoint(700,730)}){const QColor c(image.rect().contains(p*k)?image.pixel(p*k):0);said<<c.name();}
        // How sharp the stripes behind still are, in the gap below the film.
        int low=255,high=0;const int y=int(730*k);
        for(int x=int(440*k);x<qMin(w,int(1000*k));++x){const int v=qGray(image.pixel(x,y));low=qMin(low,v);high=qMax(high,v);}
        said<<QString("%1..%2").arg(low).arg(high);
        return said.join(' ');
    }
    Q_INVOKABLE void say(const QString &line){QFile f(out.filePath("check.txt"));if(f.open(QIODevice::Append)){f.write(line.toUtf8()+"\n");}}
    QDir out;
signals:
    void failed();
private:
    QLibrary library;QString failure;GroundSource ground;
    decltype(&backdropStart) start=nullptr;decltype(&backdropShow) show=nullptr;
    decltype(&backdropLoad) load=nullptr;decltype(&backdropSystem) about=nullptr;
};

static Probe *witness=nullptr;
int main(int argc,char **argv){
    qputenv("QT_QPA_DISABLE_REDIRECTION_SURFACE","1");
    qputenv("QSG_RHI_DISABLE_DISK_CACHE","1");      // leaves nothing behind
    QQuickWindow::setDefaultAlphaBuffer(true);
    QQuickStyle::setStyle("Basic");
    QGuiApplication app(argc,argv);
    app.setApplicationName("M&C 背景测试");
    Probe probe;
    const auto arguments=app.arguments();const int at=arguments.indexOf("--check");
    const bool check=at>0&&at+1<arguments.size();
    if(check){
        probe.out=QDir(arguments[at+1]);probe.out.mkpath(".");witness=&probe;
        qInstallMessageHandler([](QtMsgType,const QMessageLogContext &,const QString &text){witness->say("QT "+text);});
    }
    QQmlApplicationEngine engine;
    QObject::connect(&engine,&QQmlApplicationEngine::warnings,&probe,[&](const QList<QQmlError> &list){if(check)for(const auto &e:list)probe.say("QML "+e.toString());});
    engine.rootContext()->setContextProperty("probe",&probe);
    engine.rootContext()->setContextProperty("checking",check);
    if(check)qputenv("QSG_INFO","1");
    engine.load(QUrl("qrc:/Main.qml"));
    return engine.rootObjects().isEmpty()?1:app.exec();
}
#include "main.moc"
