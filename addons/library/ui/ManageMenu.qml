import QtQuick
import QtQuick.Controls.Basic as Controls
import "qrc:/ui" as B

// The usual things for the open work. Everything else is behind 更多.
B.ActionMenu {
    id:menu
    required property var page
    readonly property var file:page.file
    readonly property bool web:!!file?.web
    readonly property bool absent:!!file?.absent
    readonly property bool seen:!!page.work&&page.shelf.nowOf(page.work).done
    function later(run){Qt.callLater(run)}
    component Row_:Controls.MenuItem {height:visible?implicitHeight:0}
    Row_ {objectName:"togetherEntry";visible:menu.page.syncEnabled&&!!menu.file&&!menu.web&&!menu.absent;text:"一起看";onTriggered:menu.later(()=>menu.page.action("together",menu.page.selectedId))}
    Row_ {visible:menu.page.searchEnabled&&!!menu.page.work&&!menu.absent;text:"找其他版本";onTriggered:menu.page.seekWork()}
    Row_ {text:"换海报和背景…";onTriggered:menu.later(()=>menu.page.request("art",menu.page.chosen,menu.page.selectedId))}
    Row_ {visible:!menu.web;text:"重新获取资料";onTriggered:menu.page.provider.needAbout(menu.page.chosen,true)}
    Row_ {
        visible:!!menu.file&&!(menu.web&&!menu.page.webEntry&&menu.file.watched)
        text:menu.web?(menu.page.webEntry?menu.page.webEntry.watched:menu.file?.watched)?"撤销已看过":"标为已看过":menu.seen?"标为没看过":"标为看过"
        onTriggered:{
            if(!menu.web)menu.page.provider.markWork(menu.page.chosen,!menu.seen)
            else if(menu.page.webEntry)menu.page.provider.webPart(menu.file.ident,menu.page.webEntry.url,menu.page.webEntry.watched?"undo":"mark")
            else menu.page.provider.markWeb(menu.file.ident,1,0)
        }
    }
    Controls.MenuSeparator {}
    Row_ {visible:!menu.web&&!menu.absent;text:"打开所在文件夹";onTriggered:menu.page.action("folder",menu.page.selectedId)}
    Row_ {visible:menu.web&&!!menu.page.webEntry;text:"复制地址";onTriggered:menu.page.provider.webPart(menu.file.ident,menu.page.webEntry.url,"copy")}
    Row_ {visible:!menu.web&&!menu.absent;text:"从影视库移除";onTriggered:menu.later(()=>menu.page.provider.hideWork(menu.page.chosen))}
    Row_ {objectName:"dropRecord";visible:menu.absent;text:"删除归档记录";onTriggered:menu.later(()=>menu.page.archive.set(menu.page.chosen,false))}
    Row_ {objectName:"moreManage";visible:!menu.absent;text:"更多…";onTriggered:menu.page.manageFile(menu.page.selectedId)}
}
