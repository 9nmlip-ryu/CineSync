#pragma once
#include <QQuickPaintedItem>
#include <QQuickWindow>
#include <QPainter>

// Capture only the content area before changing the live page. Release the
// image on completion so old messages cannot reappear after disconnect.
class FrozenFrame : public QQuickPaintedItem {
    Q_OBJECT
    QImage frame;
public:
    using QQuickPaintedItem::QQuickPaintedItem;
    Q_INVOKABLE bool capture(QQuickItem *source){
        clear();
        if(!source||!window()||!window()->isExposed()||!source->isVisible()||source->window()!=window())return false;
        auto area=source->mapRectToScene(source->boundingRect());
        auto image=window()->grabWindow();
        if(image.isNull()||area.isEmpty())return false;
        auto ratio=image.devicePixelRatio();
        auto pixels=QRectF(area.topLeft()*ratio,area.size()*ratio).toAlignedRect().intersected(image.rect());
        if(pixels.isEmpty())return false;
        frame=image.copy(pixels);
        update();return true;
    }
    Q_INVOKABLE void clear(){frame={};update();}
    void paint(QPainter *p)override{if(!frame.isNull())p->drawImage(boundingRect(),frame);}
};
