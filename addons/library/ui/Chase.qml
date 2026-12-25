import QtQuick
import QtQuick.Controls.Basic as C
import "qrc:/ui" as B

// What is followed now, one line of posters below the week, the month and the year. A
// poster under the pointer lights only its own labels in the calendar above.
Column {
    id:chase;objectName:"calendarFollows"
    property var cal
    readonly property var rows:cal.chased
    spacing:6
    function soon(f){
        const n=f.next
        if(f.failed)return "取不到时间"
        if(!n?.n)return f.eps.length?"已全部看完":f.seen?"看到第 "+f.seen+" 集":"等待资料"
        if(n.out)return "第 "+n.n+" 集已更新"
        const d=cal.parse(n.date),wait=Math.round((d-cal.parse(cal.today))/864e5)
        return (wait===0?"今天":wait===1?"明天":wait<7?"周"+cal.weekdays[cal.wday(d)]:(d.getMonth()+1)+"/"+d.getDate())+(n.time?" "+n.time:"")
    }
    Row {
        spacing:8;height:28
        B.Txt {text:"正在追";font.pixelSize:15;font.bold:true;height:28}
        B.Txt {visible:chase.rows.length>0;text:String(chase.rows.length);color:B.Theme.dim;height:28}
    }
    LineView {
        visible:chase.rows.length>0;width:parent.width;height:92*1.5+30;picture:92*1.5
        Row {
            spacing:12
            Repeater {
                model:chase.rows.length
                Poster {
                    required property int index
                    readonly property var f:chase.rows[index]||({eps:[],title:""})
                    objectName:"followRow"
                    width:92;flat:true;art:chase.cal.artOf(f.group,f.title,f.cover);say:f.title;sub:chase.soon(f)
                    peek:chase.cal.library.peek;subject:chase.cal.shelf?.byId[f.group]||({plain:true,title:f.title})
                    onOver:on=>chase.cal.shine=on?f.title:chase.cal.shine===f.title?"":chase.cal.shine
                    onPicked:chase.cal.openWork(f.group,f.title)
                    onMenu:{keys.f=f;keys.popup()}
                }
            }
        }
    }
    Rectangle {
        visible:!chase.rows.length;width:parent.width;height:48;radius:12;color:"#1f6e82a0"
        B.Txt {x:14;height:parent.height;text:"还没有正在追的作品";color:B.Theme.dim}
        B.Btn {anchors.right:parent.right;anchors.rightMargin:10;anchors.verticalCenter:parent.verticalCenter;height:29;kind:"normal";pixels:12;text:"看看本季新番";onClicked:chase.cal.show("season",new Date())}
    }
    B.ActionMenu {
        id:keys;objectName:"followMenu"
        property var f:({})
        C.MenuItem {text:"追番设置";enabled:!!chase.cal.shelf?.byId[keys.f.group]&&chase.cal.canTrack;onTriggered:chase.cal.library.trackWork(keys.f.group)}
        C.MenuItem {text:keys.f.enabled?"暂停自动下载":"继续自动下载";enabled:!!keys.f.rule&&chase.cal.canTrack;onTriggered:chase.cal.tracking.enable(keys.f.rule,!keys.f.enabled)}
        C.MenuItem {text:"搜索资源";enabled:!!chase.cal.library?.searchEnabled;onTriggered:chase.cal.library.seek(keys.f.title,keys.f.season,keys.f.next?.n||0,keys.f.group)}
        C.MenuItem {text:"重新匹配资料";enabled:!keys.f.eps?.length&&!keys.f.wanted;onTriggered:chase.cal.service.rematch(keys.f.key)}
        C.MenuItem {text:"不再追";onTriggered:if(keys.f.wanted)chase.cal.service.unwant(keys.f.wanted);else chase.cal.service.hide(keys.f.key)}
    }
}
