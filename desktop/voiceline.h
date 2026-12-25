#pragma once
#include <QQuickItem>
#include <QColor>
#include <QImage>
#include <QVariantList>
#include <vector>

// The voice line whenever it is not changing over: the strands that wait for a
// channel, and the connected line at rest and while people speak. The animations
// between them stay on the canvas of VoiceWave.qml, which draws the same line
// while it is part of them. The curves in both files belong together.
class VoiceLine:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QSizeF area MEMBER area NOTIFY changed)        // the wave this item covers, the item itself lies on whole pixels
    Q_PROPERTY(bool large MEMBER large NOTIFY changed)
    Q_PROPERTY(qreal taper MEMBER taper NOTIFY changed)       // the line fades out over this length at its right end
    Q_PROPERTY(qreal focusX MEMBER focusX NOTIFY changed)
    Q_PROPERTY(qreal gain MEMBER gain NOTIFY changed)
    Q_PROPERTY(QColor calm MEMBER calm NOTIFY changed)        // colour of the connected line at rest
    Q_PROPERTY(QColor cool MEMBER cool NOTIFY changed)        // colour of the right strands
    Q_PROPERTY(QColor warm MEMBER warm NOTIFY changed)        // colour of the left strands
public:
    explicit VoiceLine(QQuickItem *parent=nullptr);
    // "rest" is the strength of the quiet line, "breath" how much it moves. Each
    // voice is {id, at, level, share, color}, the last one lies on top.
    Q_INVOKABLE void show(qreal time,qreal rest,qreal breath,const QVariantList &voices);
    // Nobody is connected: thirteen strands from either side.
    Q_INVOKABLE void wait(qreal time);
    // Only the rows with ink. "top" receives where they start.
    QImage picture(QSizeF size,qreal ratio,qreal *top)const;
signals:
    void changed();
protected:
    QSGNode *updatePaintNode(QSGNode *node,UpdatePaintNodeData *)override;
    void geometryChange(const QRectF &now,const QRectF &before)override;
    void itemChange(ItemChange change,const ItemChangeData &data)override;
private:
    void renew();
    struct Voice{int id=0;double at=0,level=0,share=0;QColor color;};
    std::vector<Voice> voices;
    QSizeF area;
    bool large=false;
    qreal taper=0,focusX=.5,gain=1,time=0,rest=0,breath=0;
    QColor calm=Qt::white,cool=Qt::white,warm=Qt::white;
    bool waiting=false;
    bool fresh=true;
};
