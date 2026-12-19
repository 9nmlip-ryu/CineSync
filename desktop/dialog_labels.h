#pragma once
#include <QTranslator>
#include <QHash>

// The portable build omits the full Qt language packs. Keep native dialog
// actions consistent with the QML buttons even on non-Chinese Windows.
class DialogLabels final:public QTranslator {
public:
    bool isEmpty()const override{return false;}
    QString translate(const char *context,const char *source,const char *,int)const override{
        if(!context||!source)return {};
        QByteArray ctx(context);
        if(ctx!="QPlatformTheme"&&ctx!="QMessageBox"&&ctx!="QDialogButtonBox")return {};
        static const QHash<QString,QString> labels{
            {"OK","确定"},{"Cancel","取消"},{"Yes","是"},{"No","否"},{"Save","保存"},
            {"Open","打开"},{"Close","关闭"},{"Reset","重置"},{"Apply","应用"},
            {"Retry","重试"},{"Discard","放弃"},{"Remove","移除"},{"Abort","中止"}};
        return labels.value(QString::fromUtf8(source).remove('&'));
    }
};
