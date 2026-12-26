import QtQuick
import QtQuick.Controls.Basic as Controls
import "qrc:/ui" as B

B.ActionMenu {
    id:menu
    required property var provider
    Controls.MenuItem {text:"添加影片文件…";onTriggered:Qt.callLater(()=>menu.provider.action("add-file",0))}
    Controls.MenuItem {text:"添加目录…";onTriggered:Qt.callLater(()=>menu.provider.action("add",0))}
    Controls.MenuItem {text:"添加磁力链接…";visible:!!menu.provider?.enabled;height:visible?implicitHeight:0;onTriggered:Qt.callLater(()=>menu.provider.action("bt-magnet",0))}
    Controls.MenuItem {text:"添加种子文件…";visible:!!menu.provider?.enabled;height:visible?implicitHeight:0;onTriggered:Qt.callLater(()=>menu.provider.action("bt-add",0))}
    Controls.MenuSeparator {}
    Controls.MenuItem {text:"管理目录…";onTriggered:Qt.callLater(()=>menu.provider.action("manage",0))}
}
