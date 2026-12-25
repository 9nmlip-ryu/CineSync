#pragma once
#include <QImage>
#include <QQuickPaintedItem>
#include <QUrl>

// A picture that fills its box and has round corners: posters and stills. It is read
// away from the window's thread, once in the size it is shown in, and drawn once.
class RoundPicture:public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QUrl source MEMBER address WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(qreal radius MEMBER round NOTIFY lookChanged)
    // Which part is kept when the shapes differ: 0 the upper or left end, 1 the other.
    Q_PROPERTY(qreal keep MEMBER kept NOTIFY lookChanged)
    Q_PROPERTY(qreal zoom MEMBER larger NOTIFY lookChanged)
    // Fades out to the left and to the foot, for a picture behind words.
    Q_PROPERTY(bool melt MEMBER melting NOTIFY lookChanged)
    Q_PROPERTY(bool grey MEMBER colourless NOTIFY lookChanged)
    // As in Image: 0 none, 1 there, 2 on its way, 3 not readable.
    Q_PROPERTY(int status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY statusChanged)
public:
    explicit RoundPicture(QQuickItem *parent=nullptr);
    void setSource(const QUrl &url);
    int status()const{return state;}
    bool ready()const{return state==1;}
    void paint(QPainter *p)override;
signals:
    void sourceChanged();
    void lookChanged();
    void statusChanged();
protected:
    void geometryChange(const QRectF &now,const QRectF &old)override;
    void itemChange(ItemChange change,const ItemChangeData &value)override;
private:
    void read();
    void enter(int value);
    QUrl address;
    QImage picture;
    QSizeF asked;
    qreal round=0,kept=.5,larger=1;
    bool colourless=false,melting=false;
    int state=0,ticket=0;
};
