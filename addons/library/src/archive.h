#pragma once
#include <QHash>
#include <QObject>
#include <QSet>
#include <QThreadPool>
#include <QVariant>
#include <functional>

class Library;

// 归档: works that stay in the library when their files are gone. While the files are there
// nothing looks different. A work gets in by being seen to its end, or by hand. Kept are its
// names, numbers and episodes; the pictures and the words lie beside those of every other work.
class Archive final:public QObject {
    Q_OBJECT
    // Work to {at, by: "seen" or "hand", gone}.
    Q_PROPERTY(QVariantMap works READ works NOTIFY changed)
public:
    explicit Archive(Library *);
    ~Archive()override;
    void stop();
    QVariantMap works()const;
    // Off means: forget it once the files are gone. For a work without files that is now,
    // with a few seconds to take it back.
    Q_INVOKABLE void set(const QString &key,bool on);
    // Looks at the works there are. `lost` are the rows of files that were here before.
    void review(const QList<QVariantMap> &lost={});
    // The rows of the works without files, as the pages want them.
    QVariantList rows();
    void addPictures();
    // "seen" of every episode that is remembered; false when the work has its files.
    bool mark(const QString &key,bool seen);
    // The owner takes the work out of the library, with the record. Gives a way back.
    std::function<void()> drop(const QString &key);
    QStringList catalogue(const QString &key)const;
    QString title(const QString &key)const;
    // What is remembered of one file that is gone.
    QVariantMap row(int ident)const{return shown.value(ident).first;}
    // Once, after the first complete scan: what the calendar says was seen and is not here.
    void readLog();
signals:
    void changed();
private:
    struct Record {
        QString by;                  // "seen", "hand" or "no": not wanted, although it is seen
        qint64 at=0;
        QVariantMap art;             // kind to the name of a file in the folder of the pictures
        QVariantList rows;
        bool operator==(const Record &)const=default;
    };
    struct Work;
    Library *lib;
    QMap<QString,Record> records;
    QStringList gone;                // records whose work has no files, in this order
    QHash<QString,bool> elsewhere;   // the files are there, in a directory that was taken out
    QStringList knownRoots;
    QHash<int,QPair<QVariantMap,quint64>> shown;
    QSet<QString> waiting;           // works of the log whose number of episodes is asked for
    QHash<QString,QVariantList> logged; // what the log says of them, while they wait
    bool logRead=false,reading=false,ended=false;
    QThreadPool pool;
    QString file()const;
    QString folder(const QString &key)const;
    void load();
    void save();
    bool seen(const QVariantMap &row)const;
    bool finished(const QString &key,const QVariantList &rows)const;
    bool ruled(const QString &key)const;
    void join(const QHash<QString,Work> &here);
    bool keepPictures(const QString &key,Record &record);
    void locate();
    void offer(const QMap<QString,QVariantList> &lost);
    bool tryLog(const QString &key);
    void publish();
};
