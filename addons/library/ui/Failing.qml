import QtQuick
import "qrc:/ui" as B
Rectangle {
    id:bar;objectName:"calendarAlert"
    property string text
    property bool busy:false
    signal retry()
    height:visible?48:0;radius:12;color:"#1f6e82a0"
    B.Icon {x:14;anchors.verticalCenter:parent.verticalCenter;name:"info";size:17;tint:B.Theme.dim}
    B.Txt {x:42;height:parent.height;width:parent.width-(bar.busy?172:140);text:bar.text;color:B.Theme.dim}
    Searching {anchors {right:parent.right;rightMargin:100;verticalCenter:parent.verticalCenter}running:bar.busy;side:22}
    B.Btn {objectName:"calendarRetry";anchors.right:parent.right;anchors.rightMargin:10;anchors.verticalCenter:parent.verticalCenter;height:29;kind:"normal";pixels:12;enabled:!bar.busy;text:bar.busy?"正在重试…":"重试";onClicked:bar.retry()}
}
