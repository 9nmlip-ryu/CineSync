import QtQuick
import QtQuick.Controls.Basic
AbstractButton {
    id: control
    checkable:true
    implicitWidth:41;implicitHeight:22
    hoverEnabled:true
    opacity:enabled?1:.46
    HoverHandler {cursorShape:Qt.PointingHandCursor}
    background: Rectangle {
        radius:height/2
        Behavior on color {ColorAnimation{duration:Theme.fast}}
        color:control.checked?Theme.colors.toggle:(Theme.day?"#c3cad5":"#484e59")
        border.color:control.visualFocus||control.hovered?Theme.ink:"transparent"
        Rectangle {
            width:16;height:16;radius:8;y:3;x:control.checked?parent.width-19:3;color:"white"
            Behavior on x {enabled:!Theme.still;SpringAnimation {spring:Theme.springSnappy;damping:Theme.dampSnappy;epsilon:.25}}
        }
    }
}
