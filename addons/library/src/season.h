#pragma once
#include <QObject>
#include <QVariant>
#include <QHash>
#include <QStringList>

class Library;

// The new shows of one season. Names, pictures and what a show was made from come from
// Bangumi, the hour it goes out from AniList. Either one alone is enough.
class Season final:public QObject {
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY changed)
public:
    Season(Library *,QObject *parent);
    int revision()const{return serial;}
    // {rows, loading, failed}. quarter: 0 winter to 3 autumn. A row: {id, title, native,
    // names, cover, date, day (1 Monday to 7, 0 all at once), time, first, episodes, source}.
    Q_INVOKABLE QVariantMap list(int year,int quarter);
    Q_INVOKABLE void retry(int year,int quarter);
    // Parsers, public for tests.
    static QVariantList bangumi(const QByteArray &json);
    static QVariantList anilist(const QByteArray &json,bool *more=nullptr);
    static QVariantList merge(const QVariantList &named,const QVariantList &timed);
signals:
    void changed();
private:
    struct Shelf {QVariantList named,timed,rows;int open=0;bool asked=false,failed=false;qint64 at=0;};
    Library *lib;
    QHash<QString,Shelf> shelves;
    int serial=0;
    void ask(int year,int quarter);
    void hours(int year,int quarter,int page);
    void arrived(const QString &key,bool ok);
    QString file(const QString &key)const;
};
