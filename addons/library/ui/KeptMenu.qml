import QtQuick
import QtQuick.Controls.Basic as Controls
import "qrc:/ui" as B

// What can be done with a work whose files are gone, wherever it is shown.
B.ActionMenu {
    id:menu
    property var provider:null
    property var work:null
    property bool finds:false        // there is a search to go to
    signal open(string id)
    signal find(string id)
    function present(w){work=w;popup()}
    Controls.MenuItem {text:"打开";onTriggered:menu.open(menu.work.id)}
    Controls.MenuItem {visible:menu.finds;height:visible?implicitHeight:0;text:"搜索资源";onTriggered:menu.find(menu.work.id)}
    Controls.MenuSeparator {}
    Controls.MenuItem {objectName:"dropKept";text:"删除归档记录";onTriggered:{const id=menu.work.id,p=menu.provider;Qt.callLater(()=>p.archive.set(id,false))}}
}
