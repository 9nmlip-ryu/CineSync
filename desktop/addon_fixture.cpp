// Test-only native provider. Each instance has an independent profile, panel and enable flag.
#include <QQuickItem>
#include <QSettings>
#include <QDir>
#include <QWindow>
#include <QApplication>
#include <QSystemTrayIcon>
#include <QQmlApplicationEngine>

class TabPanel final : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QStringList names READ names CONSTANT)
public:
    using QQuickItem::QQuickItem;
    QStringList names() const {return {"概览","设置","日志"};}
    Q_INVOKABLE void navigate(int index){setProperty("openedTab",index);}
};

class Fixture : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString label MEMBER label CONSTANT)
    Q_PROPERTY(QString version MEMBER version CONSTANT)
    Q_PROPERTY(QUrl sidebar MEMBER sidebar CONSTANT)
    Q_PROPERTY(bool installed MEMBER installed NOTIFY changed)
    Q_PROPERTY(QQuickItem* panel MEMBER panel NOTIFY changed)
    Q_PROPERTY(bool runtimePresent MEMBER ready CONSTANT)
    Q_PROPERTY(bool deploying MEMBER busy CONSTANT)
    Q_PROPERTY(bool failed MEMBER busy CONSTANT)
    Q_PROPERTY(QString runtimeStatus MEMBER blank CONSTANT)
    Q_PROPERTY(QString notice MEMBER blank CONSTANT)
    Q_PROPERTY(bool updateReady MEMBER busy CONSTANT)
    Q_PROPERTY(bool canRollback MEMBER busy CONSTANT)
    Q_PROPERTY(bool foreground MEMBER foreground NOTIFY foregroundChanged)
    Q_PROPERTY(QVariantMap railActivity MEMBER railActivity NOTIFY railActivityChanged)
    Q_PROPERTY(QVariantMap colors MEMBER colors NOTIFY colorsChanged)
    QVariantMap colors;
    QVariantMap railActivity;
    bool foreground=false;
    QSettings prefs;
    QQuickItem *container=nullptr,*panel=nullptr;
    QString label,version="1.0",blank;
    QUrl sidebar;
    bool installed=true,ready=true,busy=false;
public:
    explicit Fixture(const QString &dir):prefs(dir+"/state.ini",QSettings::IniFormat),label(QDir(dir).dirName()){
        QFile f(dir+"/sidebar.qml");
        if(f.open(QFile::WriteOnly))f.write("import QtQuick\nItem {required property var panel;required property bool selected;signal requested()}");
        sidebar=QUrl::fromLocalFile(f.fileName());
        installed=prefs.value("installed",true).toBool();
    }
    void attach(QWindow *window){
        container=window->findChild<QQuickItem*>("addonContainer");
        if(container&&installed)setEnabled(prefs.value("enabled",true).toBool());
    }
    ~Fixture()override{delete panel;}
    Q_INVOKABLE void palette(const QVariantMap &tokens){
        if(tokens==colors)return;
        colors=tokens;emit colorsChanged();
    }
    Q_INVOKABLE void popupMenu(){setProperty("quickInvoked",true);}
    Q_INVOKABLE void setForeground(bool value){foreground=value;emit foregroundChanged();}
    Q_INVOKABLE void setInstalled(bool value){
        installed=value;
        prefs.setValue("installed",value);
        setEnabled(value);
    }
    Q_INVOKABLE void setEnabled(bool on){
        if(on&&!panel)panel=label=="alpha"?new TabPanel(container):new QQuickItem(container);
        if(!on){delete panel;panel=nullptr;}
        prefs.setValue("enabled",on);prefs.sync();
        emit changed();
    }
signals:
    void changed();
    void foregroundChanged();
    void railActivityChanged();
    void colorsChanged();
    void openRequested();
};

// Keep the original provider without a homeCard property for legacy-panel tests.
class CardFixture final : public Fixture {
    Q_OBJECT
    Q_PROPERTY(QUrl homeCard READ homeCard CONSTANT)
    const QUrl source;
public:
    explicit CardFixture(const QString &dir)
        :Fixture(dir),source(QDir(dir).dirName()=="lazy1"?"qrc:/addons/alpha/HomeCard.qml":
                             "qrc:/addons/"+QDir(dir).dirName()+"/HomeCard.qml"){}
    QUrl homeCard() const {return source;}
};
extern "C" Q_DECL_EXPORT QObject *cineCreateV1(const QString *dir,const QString *,QQmlApplicationEngine *,bool){
    const auto id=QDir(*dir).dirName();
    // Only alpha's resource is in the signed DLL. lazy0 exercises a missing URL.
    if(id=="alpha"||id=="lazy0"||id=="lazy1")return new CardFixture(*dir);
    return new Fixture(*dir);
}
extern "C" Q_DECL_EXPORT void cineAttachV1(QObject *p,QWindow *w,QSystemTrayIcon *){
    static_cast<Fixture*>(p)->attach(w);
}
extern "C" Q_DECL_EXPORT int cineCheckV1(QObject *,QApplication *){return 0;}
#include "addon_fixture.moc"
