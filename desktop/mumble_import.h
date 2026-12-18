#pragma once
#include <QMap>
#include <QVariant>
#include <QList>
#include <QStringList>
#include <QSet>

class Voice;
QString mumbleIdentityFingerprint(const QByteArray &,const QByteArray &,QByteArray *normalized=nullptr);

struct MumbleSource {
    QString database,settings,certificate;
    static QList<MumbleSource> discover(const QStringList &roots,bool legacyRegistry=false);
    static MumbleSource folder(const QString &dir);
    static QStringList windowsRoots();
    QString description() const;
};

class MumbleImport {
public:
    struct Server {
        QString title,host,nick,id;
        int port=64738;
        qint64 row=0;
        bool existing=false,hasPassword=false,duplicate=false,localOnly=false;
        QString currentNick,currentTitle,existingFingerprint,pin;
        bool hasIdentity=false;
    };
    struct Selection {
        int index=-1;
        QString nick;
        bool replaceProfile=false,replaceIdentity=false;
    };
    struct Options {
        QList<Selection> selected;
        bool identity=true,audio=false,members=false,passwords=false,tokens=false,trust=false;
    };
    explicit MumbleImport(Voice &voice):v(voice){}
    bool preview(const MumbleSource &source,const QByteArray &password={});
    bool apply(const Options &options);
    bool undo();
    bool canUndo() const;
    bool busy() const;
    void show(QList<MumbleSource> sources);
    QList<Server> servers;
    QString fingerprint,error,result;
    QStringList warnings,audioSummary;
    int invalid=0,memberCount=0,tokenCount=0,trustCount=0;
    bool needsPassword=false;
private:
    Voice &v;
    MumbleSource source;
    QByteArray snapshot,identity,target;
    quint64 generation=0;
    QVariantMap audio;
    QMap<QString,QVariantMap> members;
    QMap<qint64,QByteArray> passwords;
    QMap<QString,QStringList> tokens;
    QString fallback;
    bool readSettings(const QByteArray &password);
    bool readDatabase(const QSet<qint64> *passwordRows=nullptr,bool includeTokens=false);
    QByteArray sourceStamp() const;
    QByteArray targetStamp() const;
    bool fail(QString why){error=why;return false;}
    bool commit(QVariantMap changes,bool restoring=false);
    void refresh();
};
