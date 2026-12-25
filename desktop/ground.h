#pragma once
#include <QColor>
#include <QFutureWatcher>
#include <QUrl>
#include <QImage>
#include <QQuickItem>
#include <QQuickPaintedItem>

// The ground of the main window: soft light from above, or a thin tint through which
// the picture behind the window shines (backdrop.h draws that one). With `art` it is a
// picture of its own, the banner of the film: read once, tiny, blurred and darkened.
class GroundItem:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool glass MEMBER glass NOTIFY changed)      // the tint, otherwise soft light
    Q_PROPERTY(double show MEMBER show NOTIFY changed)      // how much shines through, 0..1
    Q_PROPERTY(bool day MEMBER day NOTIFY changed)
    Q_PROPERTY(QColor base MEMBER base NOTIFY changed)
    Q_PROPERTY(QUrl art MEMBER art WRITE setArt NOTIFY artChanged)
    Q_PROPERTY(int softness MEMBER softness WRITE setSoftness NOTIFY artChanged)
    Q_PROPERTY(QColor ink MEMBER ink NOTIFY changed)        // grey text that has to stay legible
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    // The spot text is hardest to read on: the brightest one, by day the darkest.
    Q_PROPERTY(QColor extreme READ extreme NOTIFY extremeChanged)
public:
    explicit GroundItem(QQuickItem *parent=nullptr);
    QColor extreme()const{return worst;}
    bool ready()const{return !blurred.isNull();}
    void setArt(const QUrl &url);
    void setSoftness(int level);
    // The picture at a glance, `wide` pixels wide. Null when it cannot be read.
    static QImage blur(const QString &file,int softness);
protected:
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *)override;
    void geometryChange(const QRectF &now,const QRectF &before)override;
    void itemChange(ItemChange change,const ItemChangeData &data)override;
signals:
    void changed();
    void extremeChanged();
    void artChanged();
    void readyChanged();
private:
    void mix();
    void read();
    bool glass=false,day=false,fresh=true;
    double show=.3;
    QColor base="#0c1016",worst="#0c1016";
    QImage picture,blurred;
    QUrl art;
    int softness=1;
    QColor ink="#9aa3b2";
    QFutureWatcher<QImage> reading;
};

// For the preview in the settings: a small made up desktop with a white and a black
// window on it, sharp or as blurred as it is behind the main window.
class DeskSample:public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(int softness MEMBER softness NOTIFY changed)     // -1: sharp
    Q_PROPERTY(double radius MEMBER radius NOTIFY changed)
    Q_PROPERTY(QRectF part MEMBER part NOTIFY changed)          // of the desktop, 0..1
public:
    explicit DeskSample(QQuickItem *parent=nullptr);
    void paint(QPainter *painter)override;
signals:
    void changed();
private:
    int softness=-1;double radius=0;QRectF part{0,0,1,1};
};
