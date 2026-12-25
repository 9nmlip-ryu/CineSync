#pragma once
#include <QQuickItem>
#include <QColor>
#include <QImage>
#include <QVariantMap>
#include <vector>

// The dotted globe of the network card. It draws the same dots as the QML canvas
// it replaces, without running a script and a painter for every one of them.
class DotGlobe:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(qreal longitude READ longitude WRITE setLongitude NOTIFY changed)    // degrees
    Q_PROPERTY(qreal latitude MEMBER leaning NOTIFY changed)        // degrees, of the middle of the view
    Q_PROPERTY(qreal tilt MEMBER rolled NOTIFY changed)             // radians, 0 has north at the top
    Q_PROPERTY(qreal zoom MEMBER closer NOTIFY changed)              // 1 is the whole globe
    Q_PROPERTY(qreal centred MEMBER moved NOTIFY changed)             // 0: where the globe rests, 1: middle of the free part of the card
    Q_PROPERTY(qreal grain MEMBER mesh NOTIFY changed)              // degrees between the dots of the zoomed map
    Q_PROPERTY(qreal blend MEMBER mixed NOTIFY changed)             // 0: dots of the globe, 1: dots of the zoomed map
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)
    Q_PROPERTY(qreal textEnd READ textEnd WRITE setTextEnd NOTIFY changed)          // dots fade in from here
    Q_PROPERTY(QList<qreal> land READ land WRITE setLand NOTIFY changed)            // longitude, latitude pairs in radians
public:
    explicit DotGlobe(QQuickItem *parent=nullptr);
    qreal longitude()const{return turned;}
    QColor color()const{return ink;}
    qreal textEnd()const{return reach;}
    QList<qreal> land()const{return cells;}
    void setLongitude(qreal value);
    void setColor(const QColor &value);
    void setTextEnd(qreal value);
    void setLand(const QList<qreal> &value);
    // The view that has both places and their names in it: {longitude, latitude, tilt, zoom, centred, grain, blend}.
    Q_INVOKABLE static QVariantMap frame(QSizeF size,qreal textEnd,QPointF place,QPointF other);
    // Where a place is on the item in such a view. Places are longitude and latitude.
    Q_INVOKABLE static QPointF spot(QSizeF size,qreal textEnd,QPointF place,const QVariantMap &view);
    // The visible part at this size. "left" receives where it starts.
    QImage picture(QSizeF size,qreal ratio,qreal *left)const;
signals:
    void changed();
protected:
    QSGNode *updatePaintNode(QSGNode *node,UpdatePaintNodeData *)override;
    void geometryChange(const QRectF &now,const QRectF &before)override;
    void itemChange(ItemChange change,const ItemChangeData &data)override;
private:
    void renew();
    struct Room{double r,cx,cy,fadeStart,tall,top,bottom;};
    static Room room(QSizeF size,double textEnd);
    struct View{double r,cx,cy,fadeStart,fadeEnd,ca,sa,cb,sb,ct,st;};
    static View view(QSizeF size,double textEnd,double longitude,double latitude,double tilt,double zoom,double centred);
    struct Dot{float x,y,z;bool ground;};
    std::vector<Dot> dots;
    QList<qreal> cells;
    qreal turned=0,reach=0,leaning=17,rolled=-.19,closer=1,moved=0,mesh=0,mixed=0;
    QByteArray coast;       // land.mask, only while the zoomed map is shown
    QColor ink=Qt::white;
    bool fresh=true;
};
