#pragma once
#include <QVariant>
class QListWidget;
class QWidget;
class QDialogButtonBox;
QString extraVideoKind(const QString &path);
int downloadRule(const QListWidget *list);
QListWidget *downloadChoices(QWidget *parent,const QVariantList &files,QDialogButtonBox *buttons);
