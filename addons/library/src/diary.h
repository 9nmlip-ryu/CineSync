#pragma once
#include <QObject>
#include <QVariant>
#include <QTimer>
#include <QSet>
#include <QDateTime>

class Library;

// 追番日历: a dated log of what was watched, plus episode air dates from online
// metadata (Bangumi / AniList for anime, Cinemeta or TMDB for other series).
// Without online data a work simply shows no update marks.
class Diary final:public QObject {
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(QVariantMap status READ status NOTIFY changed)
    Q_PROPERTY(QObject *season READ season CONSTANT)
public:
    explicit Diary(Library *);
    int revision()const{return serial;}
    QVariantMap status()const;
    QObject *season()const;
    void start();
    void stop();
    // Called from media.position with a decorated library row.
    void record(const QVariantMap &row,double position,double duration,bool done);
    void clearLog();
    // Every work with something seen to its end, one row for each film or episode.
    QHash<QString,QVariantList> finishedWorks()const;
    // Opening episode N marks N-1 as watched when 70% of it was seen (skipped credits).
    void invalidateIndex(){indexValid=false;}
    bool opened(const QVariantMap &row);
    // Web events record a viewing, never automatic completion.
    bool webDone(int id,int order,QString source={})const;
    void recordWeb(int id,int season,int episode,bool manual=true,QString source={});
    // Episode length from online metadata in seconds, 0 when unknown.
    int runtime(const QString &key,int episode)const;
    // Watched rule shared by local files and, mirrored in extension/watch.js, web pages.
    static bool finished(double position,double duration,double runtime,bool web);
    Q_INVOKABLE QVariantMap month(int year,int month)const;
    // The days of a stretch of time, "yyyy-MM-dd" to {watched, updates} as in month().
    Q_INVOKABLE QVariantMap span(QString from,int count)const;
    // What was watched in every month of a year: month to [{group, title}], newest first.
    Q_INVOKABLE QVariantMap year(int year)const;
    // Everything followed now, with its episodes: {key, group, title, cover, seen,
    // eps:[{n, date, time, out, seen}], next, wanted}.
    Q_INVOKABLE QVariantList followed()const;
    // Follow a work that is not in the library yet, by its number in a catalogue.
    Q_INVOKABLE void want(QVariantMap work);
    Q_INVOKABLE void unwant(QString id);
    // Seen on the day it came out, today included.
    Q_INVOKABLE QString markAired(QString date,int id,QString episode);
    Q_INVOKABLE QString backdate(QString date,int id,QString episode,QString source={});
    Q_INVOKABLE bool setWatchDone(QString date,int id,QString episode,bool done,QString source={});
    Q_INVOKABLE bool removeWatch(QString date,int id,QString episode,QString source={});
    Q_INVOKABLE void deferRemoval(QString date,int id,QString episode,QString source={});
    Q_INVOKABLE void undoWatch(int ticket);
    Q_INVOKABLE QVariantMap progress()const;
    // Empty result means success. The plan snapshot is checked again before writing.
    Q_INVOKABLE QString editPlan(QVariantMap original,QVariantMap fields,bool restore);
    // 追番更新 above the wall: what came out this week and is not seen yet, newest first.
    // how: play (there), load (coming), wait (later today), find (nowhere yet).
    Q_INVOKABLE QVariantMap news()const;
    // 继续观看 on the host's home page: one card per work, newest first.
    Q_INVOKABLE QVariantList recent(int count)const;
    // force=false skips works fetched in the last few hours.
    Q_INVOKABLE void refresh(bool force=true);
    Q_INVOKABLE void rematch(QString key);
    Q_INVOKABLE void hide(QString key);
    // The first episode that is waited for, 1 unless the owner chose a later one.
    Q_INVOKABLE int startOf(QString key)const;
    Q_INVOKABLE void startAt(QString key,int episode);
    // The catalogue number found for a work by its name, "" when none was.
    QString catalogueOf(const QString &group)const;
    // Parsers, public for tests. Each returns [{n, date:"yyyy-MM-dd", at:secs or 0}].
    static QVariantList episodes(const QString &provider,const QByteArray &json,int season);
    // Picks the single search hit whose name equals one of the names, or returns "".
    static QString catalogQuery(const QString &title,const QStringList &names);
    static QString pick(const QString &provider,const QByteArray &json,const QStringList &names,bool series);
signals:
    void changed();
private:
    Library *lib;
    class Season *shows=nullptr;
    QString addViewing(QDate day,int id,QString episode,QString source);
    QMap<int,QVariantMap> schedule(const QVariantMap &subject)const;
    QTimer timer,step,settle;
    QStringList queue;
    QSet<QString> failed,unmatched;
    QVariantMap pending;
    QHash<QString,int> removals;
    mutable QVariantMap progressCache;
    mutable bool progressReady=false;
    int ticketId=0;
    bool changeWatch(QString date,int id,QString episode,bool done,bool remove,QString source);
    int serial=0,running=0;
    qint64 lastBump=0;
    bool online=false;
    // What is followed. With `watched` also what was only watched lately: its episode lengths
    // are looked up, but it is never shown as followed.
    QList<QVariantMap> subjects(bool watched=false)const;
    QStringList companions()const;
    QVariantMap subject(const QString &key)const;
    static QString hash(const QString &key);
    QVariantMap air(const QString &key)const;
    void next();
    void lookup(const QVariantMap &s,QString source);
    void resolve(const QVariantMap &s,QStringList order,bool hadError=false);
    void finish(const QVariantMap &s,bool ok,bool network);
    mutable QHash<QString,QVariantMap> cachedIndex;
    mutable bool indexValid=false;
    QHash<QString,QVariantMap> episodeIndex()const;
    void bump(){invalidateIndex();++serial;lastBump=QDateTime::currentSecsSinceEpoch();emit changed();}
};
