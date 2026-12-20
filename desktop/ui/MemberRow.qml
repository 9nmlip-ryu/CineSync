import QtQuick

// Trailing slot of a compact card. The avatar, label and menu stay on the
// same delegate so resizing cannot dismiss an open menu or reset its slider.
Item {
    id:row
    required property var member
    readonly property var person:member.person
    readonly property bool unread:!member.me&&!!person.badge
    readonly property bool recording:!unread&&!!person.recording
    readonly property string icon:!unread&&!recording?(person.deaf?"deaf":person.mute?"mute":""):""
    readonly property string label:unread?String(person.badge):recording?"录音":icon?"":person.directed?"密语":
        person.muted?"本地静音":!member.me&&member.volume!==100?member.volume+"%":""
    readonly property color ink:recording?Theme.red:person.directed?Theme.whisper:Theme.dim
    height:30;width:Math.max(30,pill.width)
    Item {
        anchors.fill:parent;opacity:1-row.member.reveal
        Rectangle {
            id:pill;anchors.centerIn:parent;height:21;width:tag.implicitWidth+14;radius:6;visible:!!row.label
            color:row.unread?Theme.brand:Qt.rgba(row.ink.r,row.ink.g,row.ink.b,Theme.day?.09:.14)
            Txt {id:tag;anchors.centerIn:parent;text:row.label;font.pixelSize:Theme.textCaption;color:row.unread?Theme.brandText:row.ink}
        }
        Icon {visible:!!row.icon;name:row.icon;size:16;tint:Theme.red;anchors.centerIn:parent}
    }
    Btn {
        objectName:"memberRowMore"+row.person.id
        anchors.right:parent.right;width:30;height:30;size:16;symbol:"more";kind:"normal";tip:"更多"
        opacity:row.member.reveal;visible:opacity>0;enabled:row.member.actionsShown;focusPolicy:Qt.NoFocus
        onClicked:row.member.openMenu()
    }
}
