#pragma once
#include "caption_sources.h"
#include "deferred_dialog.h"
#include <QObject>
#include <QFileSystemWatcher>
#include <QTimer>

class Library;
class Captions final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY indexed)
public:
    explicit Captions(Library *owner);
    ~Captions() override;
    void index();
    void prepare(QVariantMap &video) const;
    int revision() const {return version;}
    QVariantMap state() const;
    bool processing()const{return working||scanning||writing;}
    Q_INVOKABLE QVariantMap status(int id) const;
    Q_INVOKABLE void open(int id,QString title,QVariantList ids);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void settings();
    Q_INVOKABLE void search(QString title,bool batch);
    Q_INVOKABLE void fetch(int i,bool batch);
    Q_INVOKABLE void importFile(bool batch);
    Q_INVOKABLE void choose(QString key);
    Q_INVOKABLE void offset(int delta);
    Q_INVOKABLE void remove(QString key);
    Q_INVOKABLE void option(int row,int index,bool enabled);
    Q_INVOKABLE void confirm();
    Q_INVOKABLE void back();
    void preview(CaptionIO::Bundle bundle,bool batch,QString fallback={});
signals:
    void changed();
    void indexed();
private:
    DeferredDialog dialog;
    void selectFile(bool batch);
    void confirmRemoval(const QVariantMap &video,const QVariantMap &track);
    Library *desk;
    QFileSystemWatcher watcher;
    QTimer refresh;
    QHash<int,QVariantMap> videos;
    QHash<int,QVariantList> external;
    int version=0,generation=0,current=0,playTicket=0;
    bool scanning=false,working=false,querying=false,seasonSearch=false,writing=false;
    QString query,note;
    QList<int> members;
    QVariantList results,plan;
    CaptionIO::Bundle pack;
    CaptionIO::Cancel stop;
    QStringList languages() const;
    QList<CaptionIO::Source> sources() const;
    QString pref(const QVariantMap &v) const;
    void attach();
    void buildPlan();
    void findEpisodes();
    void reset();
};
