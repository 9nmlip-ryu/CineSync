import QtQuick
import "qrc:/ui" as B

// Twelve lines, the newest month first, only what was watched.
Column {
    id:year;objectName:"yearView"
    property var cal
    readonly property Item opened:null
    readonly property int number:cal.at.getFullYear()
    readonly property var months:{cal.revision;return cal.service.year(number)}
    readonly property int last:number===cal.now.getFullYear()?cal.now.getMonth()+1:12
    spacing:10
    Item {
        width:parent.width;height:120;visible:!Object.keys(year.months).length
        B.Txt {anchors.centerIn:parent;text:year.number>year.cal.now.getFullYear()?"这一年还没有到":"这一年没有观看记录";font.pixelSize:15;color:B.Theme.dim}
    }
    Repeater {
        model:Object.keys(year.months).length?year.last:0
        Rectangle {
            id:row
            required property int index
            readonly property int month:year.last-index
            readonly property var works:year.months[String(month)]||[]
            readonly property bool now:year.number===year.cal.now.getFullYear()&&month===year.cal.now.getMonth()+1
            objectName:"yearMonth"+month
            width:year.width;height:works.length?132:58;radius:12;color:"#1a6e82a0"
            B.Btn {
                x:5;width:66;height:Math.min(64,parent.height-8);anchors.verticalCenter:parent.verticalCenter;rounding:10;tip:"看 "+row.month+" 月";Accessible.name:tip
                contentItem:Item {
                    Column {
                        anchors.centerIn:parent
                        B.Txt {anchors.horizontalCenter:parent.horizontalCenter;text:row.month+" 月";font.pixelSize:16;font.bold:true;color:row.now?B.Theme.accent:B.Theme.ink}
                        B.Txt {anchors.horizontalCenter:parent.horizontalCenter;text:row.works.length+" 部";font.pixelSize:12;color:B.Theme.dim}
                    }
                }
                onClicked:year.cal.show("month",new Date(year.number,row.month-1,1))
            }
            LineView {
                x:80;y:9;width:parent.width-92;height:114;picture:114;visible:row.works.length>0
                Row {
                    spacing:10
                    Repeater {
                        model:row.works.length
                        Poster {
                            required property int index
                            readonly property var w:row.works[index]||({title:""})
                            width:76;art:year.cal.artOf(w.group,w.title,"");say:w.title
                            peek:year.cal.library.peek;subject:year.cal.shelf?.byId[w.group]||({plain:true,title:w.title})
                            onPicked:year.cal.openWork(w.group,w.title)
                        }
                    }
                }
            }
        }
    }
}
