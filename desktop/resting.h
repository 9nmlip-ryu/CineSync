#pragma once
#include <QPointer>
#include <QUrl>
#include <QVariant>
#include <functional>

// Stands in for the library while it is not loaded (设置里关掉“跟随启动加载”). The home
// page shows the works and covers of the last time. Whatever needs the library itself
// loads it first and is then passed on to it.
class RestingLibrary final:public QObject {
    Q_OBJECT
    Q_PROPERTY(bool resting READ resting CONSTANT)
    Q_PROPERTY(QString label READ label CONSTANT)
    Q_PROPERTY(QUrl homeCard READ homeCard CONSTANT)
    Q_PROPERTY(QVariantList homeRows READ homeRows CONSTANT)
    Q_PROPERTY(QVariantList movies READ homeRows CONSTANT)
    Q_PROPERTY(QVariantMap artwork READ artwork CONSTANT)
    Q_PROPERTY(bool hasDirectories READ hasDirectories CONSTANT)
    Q_PROPERTY(QObject *diary READ diary CONSTANT)
    Q_PROPERTY(int revision READ revision CONSTANT)
    Q_PROPERTY(QString diagnostics READ diagnostics CONSTANT)
public:
    // `load` puts the library in the place of this object and returns it, or nullptr.
    RestingLibrary(const QString &label,const QString &file,std::function<QObject*()> load,QObject *parent=nullptr);
    // Keeps what the home page shows. False: something is still running, so the
    // library has to be loaded with the next start all the same.
    static bool remember(QObject *library,const QString &file);
    static bool unfinished(const QString &file);
    bool resting()const{return true;}
    QString label()const{return name;}
    QUrl homeCard()const{return QUrl("qrc:/addons/library/rest/LibraryCard.qml");}
    QVariantList homeRows()const{return rows;}
    QVariantMap artwork()const{return art;}
    bool hasDirectories()const{return folders;}
    QObject *diary(){return this;}
    int revision()const{return 0;}
    QString diagnostics()const{return QStringLiteral("未加载");}
    Q_INVOKABLE QVariantList recent(int count)const{return last.mid(0,count);}
    Q_INVOKABLE bool wake();
    Q_INVOKABLE void action(const QString &key,int id=0);
    Q_INVOKABLE void webPart(int id,QString url,QString action);
    Q_INVOKABLE void popupMenu();
    Q_INVOKABLE void eventFromHost(QString topic,QVariantMap data);
    Q_INVOKABLE QByteArray sanitizeShare(QString path);
signals:
    void toast(QString text,bool good);
    void openDownloads();
    void showRoom();
private:
    QObject *real();
    QString name;
    QVariantList rows,last;QVariantMap art;bool folders=false,loading=false;
    std::function<QObject*()> load;
    QPointer<QObject> loaded;
};
