#pragma once
#include "stage.h"
#include <QQuickItem>
#include <QFutureWatcher>
#include <QImage>

// 🍅 and 🍿 over the film. All pieces leave as one batch; the two pictures they
// are cut from are loaded with the first reaction and go with the window.
class FxLayer:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool still MEMBER still NOTIFY optionsChanged)
    Q_PROPERTY(bool subtitles MEMBER subtitles NOTIFY optionsChanged)
    Q_PROPERTY(bool named MEMBER named NOTIFY optionsChanged)
    Q_PROPERTY(QStringList names READ names NOTIFY wordsChanged)
    Q_PROPERTY(QString crowd READ crowd NOTIFY wordsChanged)
public:
    explicit FxLayer(QQuickItem *parent=nullptr);
    ~FxLayer() override;
    // False with the software renderer, on macOS and after pictures failed to load:
    // then the ordinary floating emoji is used.
    bool ready()const;
    bool busy()const{return active;}
    QStringList names()const{return namesNow;}
    QString crowd()const{return crowdNow;}
    Q_INVOKABLE bool play(const QString &mark,const QString &actor,const QString &name,bool mine);
    Q_INVOKABLE void advance(double seconds);
    Q_INVOKABLE void clear();
    void refresh();                     // after a change to the stage
    fx::Stage stage;
    bool rehearsal=false;               // for tests: play without a graphics card
    struct Pictures;
    bool holdsPictures()const{return !!pictures;}
    void loaded(const QList<QImage> &result);
signals:
    // Accepted, but the pictures for it never came: show it some other way.
    void missed(QString mark,QString actor,QString name,bool mine);
    void readyChanged();
    void busyChanged();
    void optionsChanged();
    void wordsChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *old,UpdatePaintNodeData *) override;
    void itemChange(ItemChange change,const ItemChangeData &value) override;
    void releaseResources() override;
private:
    void load();
    struct Throw {QString mark,actor,name;bool mine;};
    QList<Throw> unseen;                // thrown while the pictures are still on their way
    bool still=false,subtitles=true,named=true,active=false,failed=false;
    bool painted=false;                 // the window has asked for the first frame
    double waited=0;
    QStringList namesNow;
    QString crowdNow;
    QFutureWatcher<QList<QImage>> loader;
    QList<QImage> images;               // only on their way to the graphics card
    std::shared_ptr<Pictures> pictures; // touched while the scene graph synchronises
    QMetaObject::Connection farewell;
};
