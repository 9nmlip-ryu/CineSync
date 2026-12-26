#pragma once
#include "brand.h"
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <atomic>
#include <functional>
#include <memory>
class QQuickWindow;

struct OpeningLook {
    Brand::Colors colours;QColor ground;bool day=false;
    bool first=false;           // icon, M and C open around the & at the end
    bool still=false;           // the animations of the system are off
};
// Pictures from this computer that the window still reads.
bool picturesLoading(QQuickWindow *window);

// The start of the program: a light window with the sign stands where the main window
// will open, from the first moment on. Its picture is drawn on the render thread, so
// it keeps moving while the modules and the main window are loaded. It ends with a
// whole round, and the main window takes over from the very same picture (Opening.qml).
class Opening final:public QObject {
    Q_OBJECT
public:
    using Look=OpeningLook;
    Opening(const QRect &place,const Look &look);
    ~Opening()override;
    // The main window is built but not shown yet.
    void adopt(QQuickWindow *window);
    // Everything of the start has been called; `busy` tells what still runs by itself.
    void loaded(std::function<bool()> busy);
    // Height of the letters for a window of this size, here and in the main window.
    static double letters(QSizeF area);
    struct Clock {
        std::atomic<qint64> since{0};
        std::atomic<double> end{-1};        // when the last round ends, once that is known
        std::atomic<bool> running{true};
        double now()const;
    };
signals:
    void finished();
private:
    void watch();
    void leave();
    Look look;
    std::shared_ptr<Clock> clock;
    std::unique_ptr<QQuickWindow> front;
    QPointer<QQuickWindow> main;
    std::function<bool()> busy;
    QTimer poll;
    QElapsedTimer waited,beat;
    int calm=0;
};
