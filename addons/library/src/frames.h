#pragma once
#include <QFutureWatcher>
#include <QImage>
#include <QObject>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <functional>

class Library;

// A picture out of its own film for every episode that is on the screen. One film is opened
// at a time, by a thread that gives way to everything else, and none while a film plays.
// What was found is kept as a small file.
class Frames final:public QObject {
    Q_OBJECT
public:
    explicit Frames(Library *);
    ~Frames() override;
    // The picture that is here already, or nothing.
    Q_INVOKABLE QString look(int ident);
    // The card of this film is on the screen, or no longer.
    Q_INVOKABLE void want(int ident);
    Q_INVOKABLE void drop(int ident);
    // A film was opened or closed.
    void resume();
    // Ends the work, waits for the film that is open.
    void stop();
    std::function<QImage(QString)> take;
    int opened=0;                    // films opened so far
    static constexpr int side=480;
    static constexpr qint64 limit=100*1024*1024;
signals:
    void ready(int ident,QString url);
private:
    struct Film {QString path,file;};
    Library *lib;
    QStringList none;                // files of films without a picture
    QList<int> queue;
    QThreadPool pool;
    QTimer rest;
    QFutureWatcher<bool> work;
    int current=0;
    QString file;                    // of the current film
    bool ended=false,pruned=false;
    Film film(int ident)const;
    QString fileOf(const QVariantMap &row)const;
    void next();
};
