import QtQuick
import QtQuick.Controls.Basic

// Where a message goes: to the room or to the voice channel. A click changes over.
AbstractButton {
    id:key
    property bool voice:false
    property bool brief:false        // only the sign, in a narrow field
    property bool news:false         // something new on the other side
    readonly property color ink:voice?Theme.green:Theme.accent
    objectName:"chatAim"
    implicitWidth:brief?30:face.width+16;implicitHeight:26;padding:0
    hoverEnabled:true;focusPolicy:Qt.TabFocus    // a click leaves the focus in the field
    Accessible.name:voice?"发到语音频道，切换到影厅":"发到影厅，切换到语音频道"
    ToolTip.visible:hovered;ToolTip.delay:650;ToolTip.text:voice?"切换到影厅聊天":"切换到语音聊天"
    HoverHandler {cursorShape:Qt.PointingHandCursor}
    background:Rectangle {
        radius:8;color:Theme.mix(Theme.field,key.ink,key.hovered||key.down?.26:.17)
        border.color:key.visualFocus?key.ink:"transparent"
        Behavior on color {ColorAnimation {duration:Theme.fast}}
        Rectangle {
            x:parent.width-5;y:-3;width:8;height:8;radius:4;visible:key.news
            color:key.voice?Theme.accent:Theme.green;border.color:Theme.field
        }
    }
    contentItem:Item {
        Row {
            id:face;anchors.centerIn:parent;spacing:4
            Icon {name:key.voice?"network":"film";size:14;tint:key.ink;anchors.verticalCenter:parent.verticalCenter}
            Txt {visible:!key.brief;text:key.voice?"语音":"影厅";font.pixelSize:12;color:key.ink}
        }
    }
}
