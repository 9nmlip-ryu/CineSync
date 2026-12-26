import QtQuick
import "qrc:/ui" as B

// The records of one day under each other.
Column {
    id:list
    property var cal
    property string key
    property bool add:true           // the key for a forgotten viewing is in sight
    property var entries:cal.dayOf(key)
    spacing:6
    Repeater {
        model:list.entries.length
        DayCard {
            required property int index
            objectName:"watchRow"
            width:list.width;cal:list.cal;entry:list.entries[index]||({tone:"gray",label:"",title:""})
            art:list.cal.artOf(entry.group,entry.title,entry.cover)
            bright:!!list.cal.shine&&!!entry.also&&list.cal.shine===entry.title;dimmed:!!list.cal.shine&&!bright
        }
    }
    B.Txt {visible:!list.entries.length&&list.add;width:parent.width;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap;elide:Text.ElideNone;topPadding:5;bottomPadding:5;font.pixelSize:12;color:B.Theme.dim
        text:list.key>list.cal.today?"还没到这一天":"没有记录"}
    B.Btn {
        id:plus;objectName:"backdateWatch"
        visible:list.key<=list.cal.today;width:parent.width;height:28;pixels:12;size:14;ink:hovered?B.Theme.ink:B.Theme.dim
        opacity:list.add||visualFocus?1:0;symbol:"plus";text:width<92?"":"补记观看";tip:width<92?"补记观看":""
        onClicked:list.cal.addLog(plus,list.key)
    }
}
