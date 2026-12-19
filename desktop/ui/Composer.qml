import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
Rectangle {
    id:box
    property bool channelOnly:false
    property bool channel:channelOnly
    property string targetKey
    property var drafts:({})
    property string previous:""
    property alias placeholder:entry.placeholderText
    property alias input:entry
    signal submitted()
    implicitHeight:channel?47:38
    radius:10;color:Theme.field;border.color:entry.activeFocus?Theme.edge:Theme.stroke
    function send(){
        if(!entry.text.trim())return
        if(channel){if(!voice.submit(entry.text,channelOnly))return}
        else screening.sendChat(entry.text)
        entry.clear();entry.forceActiveFocus();submitted()
    }
    onTargetKeyChanged:{
        if(!targetKey){drafts={};previous="";entry.clear();return}
        if(previous)drafts[previous]=entry.text
        previous=targetKey;entry.text=drafts[targetKey]||""
    }
    RowLayout {
        anchors.fill:parent;anchors.leftMargin:10;anchors.rightMargin:7;spacing:5
        TextField {
            id:entry;objectName:box.channel?"voiceMessage":"movieMessage"
            Layout.fillWidth:true;Layout.fillHeight:true
            color:Theme.ink;font.pixelSize:14;placeholderTextColor:"#888b92";selectByMouse:true
            maximumLength:box.channel?1000:500;background:null
            Keys.onPressed:event=>{if(event.matches(StandardKey.Paste)&&desk.picture(box.channel,true,box.channelOnly))event.accepted=true}
            onAccepted:box.send()
            TapHandler {acceptedButtons:Qt.RightButton;onTapped:editMenu.popup()}
            ActionMenu {
                id:editMenu
                MenuItem {text:"撤销";enabled:entry.canUndo;onTriggered:entry.undo()}
                MenuItem {text:"剪切";enabled:!!entry.selectedText;onTriggered:entry.cut()}
                MenuItem {text:"复制";enabled:!!entry.selectedText;onTriggered:entry.copy()}
                MenuItem {text:"粘贴";onTriggered:if(!desk.picture(box.channel,true,box.channelOnly))entry.paste()}
                MenuItem {text:"全选";enabled:!!entry.text;onTriggered:entry.selectAll()}
            }
        }
        Btn {symbol:"image";size:21;tip:"发送图片";onClicked:desk.picture(box.channel,false,box.channelOnly)}
        Btn {symbol:"send";size:22;ink:Theme.accent;tip:"发送";onClicked:box.send()}
    }
}
