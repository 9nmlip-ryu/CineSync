import QtQuick
import "qrc:/ui" as B

// Year, country, length and kinds of a work as a line of small labels.
Flow {
    id:line
    property var tags:[]
    property int pixels:13
    property int rows:0              // 0 as many as it takes
    readonly property int step:Math.round(pixels*2.05)+1
    spacing:7
    clip:rows>0
    height:rows?Math.min(implicitHeight,rows*step+(rows-1)*spacing):implicitHeight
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
