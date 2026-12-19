import QtQuick
import QtQuick.Controls.Basic
// Thin scroll bar that blends into the page: no track, the thumb shows while
// scrolling or when the pointer is over the list, and widens under the pointer.
ScrollBar {
    id:bar
    interactive:true
    hoverEnabled:true
    implicitWidth:bar.horizontal?100:10
    implicitHeight:bar.horizontal?10:100
    padding:2
    minimumSize:.08
    background:Item {}
    contentItem:Rectangle {
        implicitWidth:bar.hovered||bar.pressed?6:4
        implicitHeight:bar.hovered||bar.pressed?6:4
        radius:3
        color:Theme.dim
        opacity:bar.size>=1?0:bar.pressed?.55:bar.hovered?.42:bar.active?.28:0
        Behavior on opacity {NumberAnimation{duration:Theme.motion}}
        Behavior on implicitWidth {NumberAnimation{duration:Theme.fast}}
    }
}
