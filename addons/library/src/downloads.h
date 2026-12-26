#pragma once
#include <QDateTime>
#include <QObject>
#include <QHash>
#include <QTimer>
#include <QVariant>

class Library;

// What the page of the downloads shows: the tasks sorted by what happens to them, the speed
// of the last minute, the records of what has ended and the settings. The transfers
// themselves are in transfer.cpp.
class Downloads final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(QVariantMap totals READ totals NOTIFY changed)
    // Bytes in each of the last sixty seconds, the newest one last.
    Q_PROPERTY(QVariantList curve READ curve NOTIFY ticked)
public:
    explicit Downloads(Library *);
    // {id, name, state: run|queue|pause|done|gone|fail|stop, note, warn, speed, up, left, size, received,
    //  fraction, peers, identity, site, seeding, at, place, movable}
    QVariantList rows()const;
    QVariantMap totals()const;
    QVariantList curve()const;
    // The page is in sight. Out of sight nothing is measured but the averages.
    Q_INVOKABLE void watch(bool on);
    Q_INVOKABLE void pause(int id);
    Q_INVOKABLE void resume(int id);
    Q_INVOKABLE void pauseAll(bool on);
    Q_INVOKABLE void move(int id,int direction);    // -2 to the front, -1, 1, 2 to the end
    Q_INVOKABLE void cancel(int id,bool keep=false); // what is there so far goes to the recycle bin, or stays
    Q_INVOKABLE void again(int id);                 // an ended one from the start
    Q_INVOKABLE void run(int id,QString what);      // open folder verify announce torrent limits erase magnet
    // The records of what has ended, never the films. Undone within six seconds.
    Q_INVOKABLE void forget(int id);
    Q_INVOKABLE void forgetAll();
    Q_INVOKABLE void undo();
    Q_INVOKABLE QVariantMap settings()const;
    Q_INVOKABLE QString save(QVariantMap changed);  // what is wrong, or nothing
    Q_INVOKABLE void pickFolder(QString from);      // answers with folderPicked()
    // Records whose time is over. Called at the start and once an hour.
    void expire(const QDateTime &now=QDateTime::currentDateTime());
    void note();                                    // a worker reported
    static int keptDays(const QVariant &value);
signals:
    void changed();
    void ticked();
    void undone(bool open);
    void folderPicked(QString path);
private:
    Library *lib;
    QTimer second,hour,grace;
    QList<qint64> speeds;
    QHash<int,QList<qint64>> recent;
    qint64 peak=0;
    bool watched=false;
    QList<int> leaving;                             // hidden records inside the six seconds
    QVariantList stopped()const;
    void tick();
    void drop(QList<int> ids);
    void settle();
    qint64 mean(int id)const;
};
