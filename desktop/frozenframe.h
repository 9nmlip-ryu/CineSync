#pragma once
#include <QQuickItem>
#include <QQuickWindow>
#include <QSGImageNode>

// Capture only the content area before changing the live page. Release the
// image on completion so old messages cannot reappear after disconnect.
class FrozenFrame : public QQuickItem {
    Q_OBJECT
    QImage frame;
    bool fresh=false,held=false;
public:
    explicit FrozenFrame(QQuickItem *parent=nullptr):QQuickItem(parent){setFlag(ItemHasContents);}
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
        fresh=held=true;
        update();return true;
    }
    Q_INVOKABLE void clear(){
        if(!held)return;
        frame={};held=false;update();
    }
protected:
    // The picture goes to the texture as it is and is not kept a second time.
    // Clearing gives the texture back as well.
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *)override{
        auto node=static_cast<QSGImageNode*>(old);
        if(!held||(!node&&!fresh)){delete node;return nullptr;}
        if(!node){
            node=window()->createImageNode();
            node->setOwnsTexture(true);
            node->setFiltering(QSGTexture::Linear);
        }
        if(fresh){
            node->setTexture(window()->createTextureFromImage(frame));
            frame={};fresh=false;
        }
        node->setRect(boundingRect());
        return node;
    }
    void geometryChange(const QRectF &now,const QRectF &before)override{
        QQuickItem::geometryChange(now,before);
        if(held&&now.size()!=before.size())update();
    }
};
