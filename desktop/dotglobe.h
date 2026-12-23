#pragma once
#include <QQuickItem>
#include <QColor>
#include <QImage>
#include <vector>

// The dotted globe of the network card. It draws the same dots as the QML canvas
// it replaces, without running a script and a painter for every one of them.
class DotGlobe:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(qreal longitude READ longitude WRITE setLongitude NOTIFY changed)    // degrees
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
    struct Dot{float x,y,z;bool ground;};
    std::vector<Dot> dots;
    QList<qreal> cells;
    qreal turned=0,reach=0;
    QColor ink=Qt::white;
    bool fresh=true;
};
