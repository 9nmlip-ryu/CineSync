import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
Window {
    id:sheet
    required property var shell
    property alias fields:content
    default property alias body:content.data
    transientParent:shell;modality:Qt.WindowModal
    flags:Qt.Dialog|Qt.FramelessWindowHint
    color:Theme.bg;width:446;height:content.implicitHeight+85
    function present(){
        x=Math.max(shell.screen.virtualX,Math.min(shell.screen.virtualX+shell.screen.width-width,shell.x+(shell.width-width)/2))
        y=Math.max(shell.screen.virtualY,Math.min(shell.screen.virtualY+shell.screen.height-height,shell.y+(shell.height-height)/2))
        show();requestActivate();reveal.restart()
    }
    NumberAnimation {id:reveal;target:sheet.contentItem;property:"opacity";from:.35;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    Shortcut {sequence:"Escape";onActivated:sheet.close()}
    MouseArea {anchors.fill:parent;onPositionChanged:if(pressed)sheet.startSystemMove()}
    Txt {x:23;y:20;font.pixelSize:21;text:sheet.title}
    Btn {x:sheet.width-50;y:18;symbol:"close";ink:Theme.dim;onClicked:sheet.close()}
    ColumnLayout {id:content;x:24;y:62;width:sheet.width-48;spacing:12}
}
