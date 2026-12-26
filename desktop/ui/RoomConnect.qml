import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
Sheet {
    id:dialog
    objectName:"connectionWindow"
    title:connected?"影厅与连接":"进入影厅"
    property alias join:form.join
    property bool switching:false
    readonly property var state:screening.info
    readonly property bool connected:state.online&&!switching
    function openRoom(viaChannel){
        switching=false
        current.text=screening.inviteUrl()
        form.openRoom(viaChannel)
        present()
    }
    function leave(all){
        desk.roomMenu(all?"leaveBoth":"leave")
        if(!screening.info.online)close()
    }
    onVisibleChanged:if(!visible)form.reset()
    onHeightChanged:if(visible)y=Math.max(shell.screen.virtualY,Math.min(y,shell.screen.virtualY+shell.screen.height-height))
    Txt {text:"已加入";color:Theme.accent;visible:dialog.connected}
    Field {id:current;Layout.fillWidth:true;readOnly:true;visible:dialog.connected}
    Btn {visible:dialog.connected&&dialog.state.mumble&&dialog.shell.hasVoice
        Layout.fillWidth:true;kind:"outline";text:voice.info.syncOnly?"加入语音（默认闭麦）":"关闭语音，保留同步"
        onClicked:voice.setAudioEnabled(voice.info.syncOnly)}
    Btn {text:"复制邀请链接";visible:dialog.connected&&!dialog.state.mumble;kind:"outline";Layout.fillWidth:true;onClicked:desk.roomMenu("invite")}
    Btn {
        objectName:"switchRoom";text:"切换影厅";visible:dialog.connected;kind:"normal";Layout.fillWidth:true
        onClicked:{dialog.switching=true;form.switchToJoin()}
    }
    Btn {symbol:"leave";text:dialog.state.host&&dialog.state.members.length>1?"结束影厅":"退出影厅";kind:"danger";visible:dialog.connected;Layout.fillWidth:true;onClicked:dialog.leave(false)}
    Btn {symbol:"leave";text:"同时退出语音和影厅";kind:"danger";visible:dialog.connected&&voice.info.online&&!voice.info.syncOnly;Layout.fillWidth:true;onClicked:dialog.leave(true)}
    Flickable {
        Layout.fillWidth:true;visible:!dialog.connected;clip:true
        implicitHeight:Math.min(contentHeight,Math.max(300,dialog.shell.screen.height-145))
        contentHeight:form.implicitHeight;boundsBehavior:Flickable.StopAtBounds
        ScrollBar.vertical:Scroll {}
        RoomStart {
            id:form;shell:dialog.shell;width:parent.width
            switching:dialog.switching
            onBack:dialog.switching=false
            onFinished:dialog.close()
        }
    }
}
