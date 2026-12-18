#pragma once
#include <QObject>
#include <QVariant>
class TestShell final:public QObject{
    Q_OBJECT
    Q_PROPERTY(QObject *workspace MEMBER workspace CONSTANT)
    Q_PROPERTY(bool light MEMBER light CONSTANT)
    Q_PROPERTY(QVariantMap themeColors MEMBER colors CONSTANT)
public:
    QObject *workspace=nullptr;
    bool light=false;
    bool busy=false;
    mutable QVariantList catalogue;
    mutable QVariantMap played;
    Q_INVOKABLE QVariant invokeService(QString op,QVariantMap args)const{
        if(op=="media.catalogue"){catalogue=args["rows"].toList();return true;}
        if(op=="media.play"){played=args["record"].toMap();return true;}
        if(op=="state")return QVariantMap{{"busy",busy}};
        return {};
    }
    QVariantMap colors;
    TestShell(QObject *p):workspace(p){
        for(auto key:{"screen","glow","hover","ink","deep","brand","selected","accent","outline"})colors[key]="#5aa7ff";
        colors["selected"]="#1e344f";colors["ink"]="#edf0f5";
    }
    Q_INVOKABLE QString preferenceText(QString)const{return {};}
signals:
    void updated();
};
