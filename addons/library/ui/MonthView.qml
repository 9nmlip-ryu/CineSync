import QtQuick
import "qrc:/ui" as B

// The month. A day grows down out of its own cell and holds its records, like a column of
// the week; near the bottom it grows upwards. The month itself does not move.
Item {
    id:month;objectName:"monthView"
    property var cal
    property real room:500           // what the page has left for it
    readonly property int weeks:cal.weeks
    readonly property real side:width<560?22:30
    readonly property real cellW:(width-side-6*6)/7
    readonly property real cellH:Math.max(58,Math.min(112,Math.floor((room-26)/weeks)-6))
    readonly property bool tight:cellW<82||cellH<63
    readonly property int fits:tight?Math.max(1,Math.floor((cellW-30)/13)+1):Math.max(1,Math.floor((cellH-25)/18))
    readonly property Item opened:day.item
    height:Math.max(26+weeks*(cellH+6)-6,day.item?day.y+day.item.full+4:0)
    Repeater {
        model:7
        B.Txt {required property int index;x:month.side+index*(month.cellW+6);width:month.cellW;height:22;text:month.cal.weekdays[index];color:B.Theme.dim;font.pixelSize:12;horizontalAlignment:Text.AlignHCenter}
    }
    Repeater {
        model:month.weeks
        B.Btn {
            required property int index
            objectName:"calendarWeek"+(index+1)
            readonly property date from:month.cal.plus(month.cal.first,7*index)
            y:26+index*(month.cellH+6);width:month.side-6;height:month.cellH;rounding:8;tip:"看这一周";Accessible.name:"看第 "+(index+1)+" 周"
            opacity:month.cal.picked?.34:1
            contentItem:Item {
                B.Txt {anchors.centerIn:parent;text:"第\n"+(index+1)+"\n周";horizontalAlignment:Text.AlignHCenter;font.pixelSize:11;lineHeight:.95;color:parent.parent.hovered?B.Theme.accent:B.Theme.dim}
            }
            onClicked:{
                const c=month.cal,m=c.at.getMonth(),end=c.plus(from,6)
                c.show("week",c.iso(from)<=c.today&&c.iso(end)>=c.today?new Date():from.getMonth()===m?from:end.getMonth()===m?end:from)
            }
        }
    }
    Repeater {
        model:month.weeks*7
        Rectangle {
            id:cell
            required property int index
            readonly property date date:month.cal.plus(month.cal.first,index)
            readonly property string key:month.cal.iso(date)
            readonly property bool inside:date.getMonth()===month.cal.at.getMonth()
            readonly property bool now:key===month.cal.today
            readonly property bool chosen:month.cal.picked===key
            readonly property var list:month.cal.dayOf(key).sort((p,q)=>(q.mark==="new")-(p.mark==="new"))
            readonly property int hidden:list.length>month.fits?list.length-month.fits+(month.tight?0:1):0
            // A followed work under the pointer comes out from behind "still 2 more".
            readonly property var shown:{
                const n=hidden?month.fits-(month.tight?0:1):list.length,a=list.slice(0,n),shine=month.cal.shine
                const deep=shine?list.slice(n).find(e=>e.also&&e.title===shine):null
                return deep?[deep].concat(a.slice(0,Math.max(0,n-1))):a
            }
            objectName:inside?"calendarDay"+date.getDate():""
            x:month.side+(index%7)*(month.cellW+6);y:26+Math.floor(index/7)*(month.cellH+6);width:month.cellW;height:month.cellH;radius:9
            color:hit.containsMouse?"#336e82a0":"#1f6e82a0"
            border.width:now||activeFocus?1.5:0;border.color:B.Theme.accent
            opacity:month.cal.picked&&!chosen?hit.containsMouse?.85:.34:inside?1:.5
            Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:230}}
            Behavior on color {ColorAnimation {duration:B.Theme.fast}}
            activeFocusOnTab:true
            Accessible.role:Accessible.Button;Accessible.name:(date.getMonth()+1)+" 月 "+date.getDate()+" 日，"+(list.length?list.map(e=>e.title).join("、"):"没有记录")
            Keys.onReturnPressed:month.cal.pick(key)
            Keys.onSpacePressed:month.cal.pick(key)
            Keys.onPressed:e=>{
                const step=({[Qt.Key_Left]:-1,[Qt.Key_Right]:1,[Qt.Key_Up]:-7,[Qt.Key_Down]:7})[e.key]
                const to=step?days.itemAt(index+step):null
                if(to){to.forceActiveFocus();e.accepted=true}
            }
            B.Txt {x:7;y:3;height:18;text:String(cell.date.getDate());font.pixelSize:13;font.bold:true;color:cell.now?B.Theme.accent:B.Theme.ink}
            Column {
                visible:!month.tight;x:5;y:23;width:parent.width-10;spacing:2
                Repeater {
                    model:month.tight?0:cell.shown.length
                    Rectangle {
                        id:tag
                        required property int index
                        readonly property var e:cell.shown[index]||({tone:"gray"})
                        readonly property bool bright:!!month.cal.shine&&!!e.also&&e.title===month.cal.shine
                        width:parent.width;height:16;radius:4
                        color:bright?Qt.alpha(e.tone,.55):e.mark==="soon"?"transparent":Qt.alpha(e.tone,.3)
                        border.width:bright?1.5:e.mark==="soon"?1:0;border.color:Qt.alpha(e.tone,bright?1:.6)
                        opacity:month.cal.shine&&!bright?.28:1
                        Behavior on opacity {NumberAnimation {duration:B.Theme.fast}}
                        B.Txt {x:5;height:16;width:parent.width-10-(number.visible?number.implicitWidth+4:0);text:tag.e.title||"";font.pixelSize:11;color:month.cal.mixed(tag.e.tone)}
                        B.Txt {id:number;visible:!!text&&parent.width>46;anchors.right:parent.right;anchors.rightMargin:5;height:16;text:tag.e.brief||"";font.pixelSize:11;color:month.cal.mixed(tag.e.tone)}
                    }
                }
                B.Txt {visible:cell.hidden>0;x:3;height:15;width:parent.width-3;text:"还有 "+cell.hidden+" 项";font.pixelSize:11;color:B.Theme.dim}
            }
            // Too narrow for words: the posters themselves, with a line in the same colours.
            Row {
                visible:month.tight;x:6;anchors.bottom:parent.bottom;anchors.bottomMargin:5;spacing:-7
                Repeater {
                    model:month.tight?cell.shown.length:0
                    Item {
                        id:mini
                        required property int index
                        readonly property var e:cell.shown[index]||({tone:"gray"})
                        width:20;height:30;opacity:month.cal.shine&&!(e.also&&e.title===month.cal.shine)?.28:e.mark==="soon"?.6:1
                        Picture {anchors.fill:parent;radius:4;rim:false;art:month.cal.artOf(mini.e.group,mini.e.title,mini.e.cover)}
                        Rectangle {anchors.fill:parent;radius:4;color:"transparent";border.width:1.5;border.color:mini.e.tone}
                    }
                }
            }
            B.Txt {visible:month.tight&&cell.hidden>0;anchors.right:parent.right;anchors.rightMargin:6;y:3;height:18;text:"+"+cell.hidden;font.pixelSize:11;color:B.Theme.dim}
            MouseArea {id:hit;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor;onClicked:month.cal.pick(cell.key)}
        }
        id:days
    }
    MouseArea {anchors.fill:parent;visible:!!month.cal.picked;z:3;onClicked:e=>{
        // Another day may be picked right away, anything else puts the opened one away.
        const d=days
        for(let i=0;i<d.count;++i){const c=d.itemAt(i);if(c&&e.x>=c.x&&e.x<c.x+c.width&&e.y>=c.y&&e.y<c.y+c.height){month.cal.pick(c.key);return}}
        month.cal.picked=""
    }}
    Loader {
        id:day;z:4
        readonly property int index:{if(!month.cal.picked)return -1;return Math.round((month.cal.parse(month.cal.picked)-month.cal.first)/864e5)}
        readonly property Item cell:index>=0&&index<days.count?days.itemAt(index):null
        active:!!cell
        readonly property real wide:Math.max(month.cellW+12,Math.min(118,month.width))
        width:wide;x:cell?Math.max(0,Math.min(month.width-wide,cell.x+cell.width/2-wide/2)):0
        readonly property real grid:26+month.weeks*(month.cellH+6)-6
        y:cell?Math.max(0,Math.min(cell.y-2,grid-(item?.full||0))):0
        sourceComponent:Item {
            id:box;objectName:"openedDay"
            readonly property real full:list.y+list.height+7
            readonly property real rise:day.cell?day.cell.y-day.y:0
            property real grown:B.Theme.still?1:0
            width:day.wide;height:full
            Component.onCompleted:if(!B.Theme.still)grow.start()
            NumberAnimation {id:grow;target:box;property:"grown";from:0;to:1;duration:300;easing.type:Easing.BezierSpline;easing.bezierCurve:[.3,0,.1,1,1,1]}
            Item {
                y:box.rise*(1-box.grown);height:month.cellH+(box.full-month.cellH)*box.grown;width:parent.width;clip:true
                Rectangle {anchors.fill:parent;radius:12;color:B.Theme.day?B.Theme.card:"#1c2331";border.width:1.5;border.color:B.Theme.accent}
                MouseArea {anchors.fill:parent}
                B.Btn {
                    objectName:"closeDay";x:4;y:4;width:parent.width-8;height:26;tip:"收起";Accessible.name:"收起"
                    contentItem:Item {
                        B.Txt {x:6;height:parent.height;text:"周"+month.cal.weekdays[Math.max(0,day.index)%7];font.pixelSize:12;color:B.Theme.dim}
                        B.Txt {anchors.right:parent.right;anchors.rightMargin:6;height:parent.height;text:String(day.cell?.date.getDate()||"");font.pixelSize:15;font.bold:true;color:B.Theme.accent}
                    }
                    onClicked:month.cal.picked=""
                }
                DayList {id:list;x:6;y:33;width:parent.width-12;cal:month.cal;key:month.cal.picked}
            }
        }
    }
}
