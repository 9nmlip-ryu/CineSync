import QtQuick
import QtQuick.Controls.Basic
TextField {
    id: input
    implicitHeight:34
    implicitWidth:210
    color:Theme.ink
    selectionColor:Theme.orange
    selectedTextColor:Theme.bg
    placeholderTextColor:Theme.dim
    font.pixelSize:14
    selectByMouse:true
    leftPadding:12;rightPadding:10
    background: Rectangle {color:Theme.side;border.color:input.activeFocus?Theme.orange:Theme.edge;radius:8}
}
