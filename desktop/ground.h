#pragma once
#include <QColor>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QPointer>
#include <QQuickItem>
#include <QRectF>
#include <QSize>

// The ground of the main window: soft light from above, or dark frosted glass.
// The glass is one finished picture of the whole desktop, blurred once by the app.
// The window shows the piece it stands on, so moving it computes nothing, and the
// desktop is never recorded: its colours are read at the start, when the wallpaper
// changes and when the window returns from the tray.
struct GroundDisplay {QRectF seat;QPoint corner;QSize pixels;};   // logical place, native place
struct GroundLayer {QImage picture;QRect seat;};                  // any size, native place
class GroundSource final:public QObject {
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY changed)        // the colours of a desktop are known
public:
    explicit GroundSource(QObject *parent=nullptr);
    ~GroundSource()override;
    bool ready()const{return !blurred.isNull();}
    const QImage &colours()const{return blurred;}
    const QRectF &area()const{return covers;}
    // Reads the desktop in the background. A failure keeps what is there.
    void refresh();
    // `desktop`: any size, stands for `area` in the coordinates of the windows.
    void use(const QImage &desktop,const QRectF &area);
    void clear();
    static QImage frost(const QImage &desktop,QSizeF area);
    // Puts the live wallpaper on the picture of the desktop, each display by itself.
    // Answers with the displays for which no layer has anything but black.
    static QList<int> lay(QImage &desktop,const QRectF &area,const QList<GroundDisplay> &displays,const QList<GroundLayer> &layers);
    // Between displays there may be room that none of them shows. It takes the colours
    // of the nearest one, so that no black runs into their edges with the blur.
    static void spread(QImage &desktop,const QRectF &area,const QList<GroundDisplay> &displays);
signals:
    void changed();
private:
    QImage blurred;
    QRectF covers;
    QObject *watch=nullptr;
    bool reading=false,again=false;
};

class GroundItem:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QObject* source READ source WRITE setSource NOTIFY changed)
    Q_PROPERTY(bool glass MEMBER glass NOTIFY changed)      // otherwise soft light
    Q_PROPERTY(double show MEMBER show NOTIFY changed)      // how much of the desktop, 0..1
    Q_PROPERTY(bool day MEMBER day NOTIFY changed)
    Q_PROPERTY(QColor base MEMBER base NOTIFY changed)
    Q_PROPERTY(QPointF place MEMBER place NOTIFY placeChanged) // of this item on the desktop
    // The spot text is hardest to read on: the brightest one, by day the darkest.
    Q_PROPERTY(QColor extreme READ extreme NOTIFY extremeChanged)
public:
    explicit GroundItem(QQuickItem *parent=nullptr);
    QObject *source()const{return from;}
    void setSource(QObject *object);
    QColor extreme()const{return worst;}
protected:
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *)override;
    void geometryChange(const QRectF &now,const QRectF &before)override;
    void itemChange(ItemChange change,const ItemChangeData &data)override;
signals:
    void changed();
    void placeChanged();
    void extremeChanged();
private:
    void mix();
    QPointer<GroundSource> from;
    bool glass=false,day=false,fresh=true;
    double show=.3;
    QColor base="#0c1016",worst="#0c1016";
    QPointF place;
    QImage picture;
};
