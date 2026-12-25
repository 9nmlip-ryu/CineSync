#pragma once
#include <QColor>
#include <QImage>
#include <QQuickItem>

// The ground of the main window: soft light from above, or a thin tint through which
// the picture behind the window shines (backdrop.h draws that one).
class GroundItem:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool glass MEMBER glass NOTIFY changed)      // the tint, otherwise soft light
    Q_PROPERTY(double show MEMBER show NOTIFY changed)      // how much shines through, 0..1
    Q_PROPERTY(bool day MEMBER day NOTIFY changed)
    Q_PROPERTY(QColor base MEMBER base NOTIFY changed)
    // The spot text is hardest to read on: the brightest one, by day the darkest.
    Q_PROPERTY(QColor extreme READ extreme NOTIFY extremeChanged)
public:
    explicit GroundItem(QQuickItem *parent=nullptr);
    QColor extreme()const{return worst;}
protected:
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *)override;
    void geometryChange(const QRectF &now,const QRectF &before)override;
    void itemChange(ItemChange change,const ItemChangeData &data)override;
signals:
    void changed();
    void extremeChanged();
private:
    void mix();
    bool glass=false,day=false,fresh=true;
    double show=.3;
    QColor base="#0c1016",worst="#0c1016";
    QImage picture;
};
