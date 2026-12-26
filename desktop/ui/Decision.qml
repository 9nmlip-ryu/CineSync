import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
Popup {
    id:prompt
    property string title
    property string confirmText:"确定"
    property string message
    property bool acceptable:true
    property alias fields:rows.data
    signal accepted()
    // A second way out, in the ordinary colour beside the main one.
    property string otherText
    signal other()
    property bool cancels:true
    anchors.centerIn:parent
    width:Math.min(360,parent.width-22)
    modal:true;padding:20;focus:true
    background:Card{raised:true}
    // While it grows, the content is scaled as one picture.
    Binding {target:prompt.contentItem;property:"layer.enabled";value:prompt.scale!==1}
    Binding {target:prompt.contentItem;property:"layer.smooth";value:true}
    enter:Transition {
        NumberAnimation {property:"scale";from:.98;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    }
    exit:Transition {NumberAnimation{property:"opacity";to:0;duration:Theme.fast;easing.type:Easing.InCubic}}
    contentItem:ColumnLayout {
        spacing:14
        Txt {text:prompt.title;Layout.fillWidth:true;font.pixelSize:18}
        Txt {text:prompt.message;visible:!!text;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;color:Theme.dim}
        ColumnLayout {id:rows;Layout.fillWidth:true;visible:children.length>0}
        RowLayout {
            Layout.fillWidth:true;spacing:8
            Item {Layout.fillWidth:true}
            Btn {visible:prompt.cancels;kind:"normal";text:"取消";onClicked:prompt.close()}
            Btn {objectName:"decisionOther";visible:!!text;kind:"normal";text:prompt.otherText;onClicked:{prompt.close();prompt.other()}}
            Btn {objectName:"decisionMain";kind:"primary";text:prompt.confirmText;enabled:prompt.acceptable;onClicked:{prompt.close();prompt.accepted()}}
        }
    }
}
