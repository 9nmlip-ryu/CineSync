#pragma once
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <atomic>
#include <functional>
#include <memory>

class QQuickWindow;

// What stands behind the main window shines through it. Windows 11 blurs the picture
// itself ("host backdrop"), so nothing is recorded or copied here. Anywhere else the
// window stays opaque and shows soft light (ground.h).
class Backdrop final:public QObject {
    Q_OBJECT
    Q_PROPERTY(bool layered READ layered NOTIFY changed)    // the window was made with a transparent surface
    Q_PROPERTY(bool able READ able NOTIFY changed)          // it can be shown right now
    Q_PROPERTY(QString reason READ reason NOTIFY changed)   // why not, one sentence for the settings
    Q_PROPERTY(bool eclipsed READ eclipsed NOTIFY changed)  // the window in use is another program's full screen
    Q_PROPERTY(bool chosen MEMBER chosen WRITE setChosen NOTIFY asked)
    Q_PROPERTY(bool wanted MEMBER wanted WRITE setWanted NOTIFY asked)    // false: covered, nothing of it runs
    Q_PROPERTY(int softness MEMBER softness WRITE setSoftness NOTIFY asked) // 0, 1 or 2
    Q_PROPERTY(bool running READ running NOTIFY runs)
public:
    explicit Backdrop(QObject *parent=nullptr);
    ~Backdrop()override;
    // Before the window has a handle: the surface cannot be changed afterwards.
    void adopt(QQuickWindow *window);
    // The film window that is embedded belongs to this window, not to another program.
    std::function<quintptr()> companion;
    bool layered()const{return clear||pretended;}
    bool able()const{return pretended||(clear&&seated&&!broken&&effects&&!saving);}
    QString reason()const;
    bool eclipsed()const{return covered;}
    bool running()const{return shown;}
    void setChosen(bool on);
    void setWanted(bool on);
    void setSoftness(int level);
    // Tests: as if this were a computer that can or cannot do it.
    void pretend(bool can,bool fullScreen=false);
signals:
    // The window decides from what is possible what it asks for. Were it all one signal, its
    // own request would make it decide again in the middle of deciding.
    void changed();
    void asked();
    void runs();
private:
    struct System;
    void follow();                      // start or stop, whatever is right now
    void look();                        // which window is in use
    void surroundings();                // settings of Windows
    std::unique_ptr<System> system;
    QPointer<QQuickWindow> window;
    QTimer glance;
    bool clear=false,seated=false,broken=false,effects=true,saving=false,pretended=false,cloaked=false;
    bool chosen=true,wanted=false,covered=false,shown=false;
    int softness=1;
};
