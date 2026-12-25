#pragma once
#include <QObject>
#include <QHash>
#include <QStringList>
#include <QVariant>

class Library;

// Posters and words for works that are not in the library: results of a search and the
// shows of a season. A picture that takes too long is given up, the name stands there then.
class Covers final:public QObject {
    Q_OBJECT
public:
    explicit Covers(Library *);
    // {state: wait|ready|none, cover, id, year, kind, name}. `url` when the picture is known already.
    Q_INVOKABLE QVariantMap get(QString title,QString url=QString(),bool series=false);
    // Words of a work found by get(), as in Library::aboutOf. Empty until told() says so.
    Q_INVOKABLE QVariantMap about(QString title);
    // Nobody looks at the page any more: what was not started yet is dropped.
    Q_INVOKABLE void forget();
    // {id, cover, year, kind, name} of the one hit whose name is the asked one.
    static QVariantMap pick(const QString &provider,const QByteArray &json,const QStringList &names);
signals:
    void told(QString title);
private:
    struct Work {QString title,url,state="wait",cover,id,year,kind,name;bool series=false;QVariantMap words;bool asked=false;};
    Library *lib;
    QHash<QString,Work> works;
    QStringList queue;
    int running=0;
    void next();
    void search(const QString &key,QStringList order);
    void load(const QString &key,QString url);
    void done(const QString &key,const QString &state);
    QString file(const QString &url)const;
};
