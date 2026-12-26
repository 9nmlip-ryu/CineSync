import QtQuick
import "qrc:/ui" as B

// Year, country, length and kinds of a work as lines of small labels.
Item {
    id:line
    property var tags:[]
    property int pixels:13
    property int rows:0              // 0 as many as it takes
    property bool solid:false        // a click on it is not one on the page behind
    readonly property int step:Math.round(pixels*2.05)+1
    clip:rows>0
    height:rows?Math.min(flow.implicitHeight,rows*step+(rows-1)*flow.spacing):flow.implicitHeight
    Flow {
        id:flow;width:parent.width;spacing:7
        Repeater {
            model:line.tags
            Rectangle {
                required property var modelData
                height:line.step;width:Math.min(line.width,word.implicitWidth+20);radius:8
                color:B.Theme.over?B.Theme.over(B.Theme.btn,.78):B.Theme.btn;border.color:B.Theme.edge
                B.Txt {id:word;x:10;width:Math.min(implicitWidth,parent.width-20);height:parent.height;text:String(modelData);font.pixelSize:line.pixels}
            }
        }
    }
    MouseArea {visible:line.solid;width:Math.min(line.width,flow.childrenRect.width);height:line.height}
}
