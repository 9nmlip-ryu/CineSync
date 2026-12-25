#pragma once
#include <QColor>
#include <QElapsedTimer>
#include <QLabel>
#include <QQuickPaintedItem>
#include <QTimer>

// The M&C logo: icon, name and motion. Everything is drawn from the same outlines,
// so the last picture of a motion is the logo itself.
namespace Brand {
struct Colors {QColor green,blue,blend,ink;};
// `size`: side of the square in the units of the painter.
void icon(QPainter &p,QPointF centre,double size,const Colors &c);
void name(QPainter &p,QPointF topLeft,double letters,const Colors &c);
// The & alone, written again and again; `seconds` below 0: the whole sign.
void writing(QPainter &p,QPointF centre,double letters,const QColor &ink,double seconds);
// First the & alone, then icon, M and C appear around it. From `introTime` on, or below 0, it rests.
inline constexpr double introTime=2.25;
enum Side {Round=1,Sign=2,All=3};       // icon, M and C around the &; the & itself
void intro(QPainter &p,QSizeF area,double letters,const Colors &c,double seconds,int sides=All);
// The coloured & in the middle of `area`, written like writing().
void sign(QPainter &p,QSizeF area,double letters,const Colors &c,double seconds);
// How far the & stands from the middle of the whole logo, and how long its rounds are.
inline constexpr double signShift=1.02,firstRound=1.1,laterRound=1.65;
// The first end of a round at or after `seconds`.
double roundEnd(double seconds);

// When the & of a wait may be seen. Short waits show nothing, and whatever has
// appeared stays long enough to be recognised.
class Waiting {
public:
    void set(bool on){if(on==wanted)return;wanted=on;if(on){clock=0;begun=ended=-1;}}
    bool on()const{return wanted;}
    bool active()const{return wanted||begun>=0;}
    void step(double dt);
    void settle();                      // nobody looks: go straight to where it would end
    double strength()const;             // 0..1
    double seconds()const{return begun<0?0:clock-begun;}
private:
    bool wanted=false;
    double clock=0,begun=-1,ended=-1;
};
}

class LogoItem:public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString part MEMBER part NOTIFY changed)         // icon, both, intro, sign, round
    Q_PROPERTY(double letters MEMBER letters NOTIFY lettersChanged) // height of the letters
    Q_PROPERTY(double icon MEMBER icon NOTIFY changed)          // side of the icon
    Q_PROPERTY(double gap MEMBER gap NOTIFY changed)
    Q_PROPERTY(double seconds MEMBER seconds NOTIFY changed)
    Q_PROPERTY(bool mipmap READ mipmap WRITE setMipmap)         // for a picture that is moved smaller
    Q_PROPERTY(QColor green MEMBER green NOTIFY changed)
    Q_PROPERTY(QColor blue MEMBER blue NOTIFY changed)
    Q_PROPERTY(QColor blend MEMBER blend NOTIFY changed)
    Q_PROPERTY(QColor ink MEMBER ink NOTIFY changed)
public:
    explicit LogoItem(QQuickItem *parent=nullptr);
    void paint(QPainter *p)override;
signals:
    void changed();
    void lettersChanged();
private:
    QString part="both";
    double letters=18,icon=30,gap=9,seconds=-1;
    QColor green,blue,blend,ink;
};

class WritingItem:public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(bool running READ running WRITE run NOTIFY moved)
    Q_PROPERTY(bool active READ active NOTIFY moved)
    Q_PROPERTY(double strength READ strength NOTIFY moved)
    Q_PROPERTY(bool still MEMBER still NOTIFY moved)
    Q_PROPERTY(QColor ink MEMBER ink NOTIFY moved)
public:
    explicit WritingItem(QQuickItem *parent=nullptr);
    void paint(QPainter *p)override;
    bool running()const{return wait.on();}
    bool active()const{return wait.active();}
    double strength()const{return wait.strength();}
    void run(bool on);
    Q_INVOKABLE void advance(double dt);
    Q_INVOKABLE void settle();
signals:
    void moved();
private:
    Brand::Waiting wait;
    bool still=false;
    QColor ink=Qt::black;
};

// Icon and name at the top of a widget dialog.
class LogoLine final:public QWidget {
public:
    explicit LogoLine(QWidget *parent=nullptr);
    void paintEvent(QPaintEvent *)override;
};

// The same sign in front of a line of text in a widget dialog.
class WaitingLine final:public QWidget {
    Q_OBJECT
public:
    // Modules make one through its meta object, see addons/library/src/pending.h.
    Q_INVOKABLE explicit WaitingLine(const QString &text,QWidget *parent=nullptr);
    Q_INVOKABLE void setText(const QString &text,bool waiting=false);
    // After ten seconds this line is added to the text.
    void setPatience(const QString &text){patience=text;}
    QLabel *words()const{return label;}
signals:
    void slow();
private:
    class Sign;
    void tick();
    Brand::Waiting wait;
    Sign *sign;
    QLabel *label;
    QTimer timer,late;
    QElapsedTimer clock;
    QString patience;
    bool still=false;
};
