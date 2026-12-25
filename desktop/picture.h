#pragma once
#include <QImage>
#include <QQuickItem>
#include <QUrl>

// A picture that fills its box and has round corners: posters and stills. It is read
// away from the window's thread, once in the size it is shown in, and drawn once. The
// drawing goes to the graphics card and is not kept; an item without a picture costs nothing.
class RoundPicture:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QUrl source MEMBER address WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(qreal radius MEMBER round NOTIFY lookChanged)
    // Which part is kept when the shapes differ: 0 the upper or left end, 1 the other.
    Q_PROPERTY(qreal keep MEMBER part NOTIFY lookChanged)
    Q_PROPERTY(qreal zoom MEMBER larger NOTIFY lookChanged)
    // Fades out to the left and to the foot, for a picture behind words.
    Q_PROPERTY(bool melt MEMBER melting NOTIFY lookChanged)
    Q_PROPERTY(bool grey MEMBER colourless NOTIFY lookChanged)
    // As in Image: 0 none, 1 there, 2 on its way, 3 not readable.
    Q_PROPERTY(int status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY statusChanged)
public:
    explicit RoundPicture(QQuickItem *parent=nullptr);
    ~RoundPicture()override;
    void setSource(const QUrl &url);
    int status()const{return told;}
    bool ready()const{return told==1;}
    // Kilobytes of pictures that are kept for the next look at them.
    static int kept();
signals:
    void sourceChanged();
    void lookChanged();
    void statusChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *)override;
    void geometryChange(const QRectF &now,const QRectF &old)override;
    void itemChange(ItemChange change,const ItemChangeData &value)override;
private:
    void read();
    void enter(int value);
    void renew(){fresh=true;update();}
    void see(bool on);
    QImage drawn(QSize pixels,qreal ratio)const;
    QUrl address;
    QImage picture;
    QSizeF asked;
    qreal round=0,part=.5,larger=1;
    bool colourless=false,melting=false,fresh=true,seen=false;
    int state=0,told=0,ticket=0;
};
