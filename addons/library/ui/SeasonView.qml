import QtQuick
import "qrc:/ui" as B

// The new shows of a season, a line for every day of the week; or how far one is with
// those one follows, thirteen weeks wide.
Column {
    id:season;objectName:"seasonView"
    property var cal
    readonly property Item opened:null
    readonly property var desk:cal.service?.season??null
    readonly property int revision:desk?.revision??0
    readonly property int year:cal.at.getFullYear()
    readonly property int quarter:cal.quarter(cal.at)
    readonly property bool current:cal.current
    readonly property var told:{revision;return desk?desk.list(year,quarter):({rows:[],failed:true})}
    readonly property var all:told.rows||[]
    property string origin:"全部"
    property bool mine:false
    property bool matrix:false
    readonly property var origins:["全部","原创","漫画改","小说改"]
    // A show of the list and the same one in the library or among the followed.
    readonly property var works:{const m=new Map();for(const w of cal.shelf?.works||[])for(const n of w.names||[w.title])m.set(plain(n),w);return m}
    readonly property var kept:{const m=new Map();for(const f of cal.chased){m.set(plain(f.title),f);if(f.wanted)m.set(f.wanted,f)}return m}
    function plain(s){return String(s||"").toLowerCase().replace(/[\s·・:：!！?？,，.。~～\-—_「」『』()（）]/g,"")}
    function workOf(s){return works.get(plain(s.title))||works.get(plain(s.native))||null}
    function followed(s){return kept.get(s.id)||kept.get(plain(s.title))||kept.get(plain(s.native))||null}
    readonly property var rows:all.filter(s=>(origin==="全部"||s.source===origin)&&(!mine||followed(s)))
    spacing:12
    function sub(s){
        const from=cal.parse(s.date)
        if(!current||s.date>cal.today)return [s.time,(from.getMonth()+1)+"/"+from.getDate()+" 开播"].filter(t=>!!t).join(" · ")
        const n=Math.floor((cal.parse(cal.today)-from)/6048e5)+1
        return [s.time,"第 "+(s.episodes?Math.min(n,s.episodes):n)+" 集"].filter(t=>!!t).join(" · ")
    }
    function open(s){const w=workOf(s);if(w)cal.library.openWork(w.id);else cal.library.seek(s.title,1,0,"")}
    Item {
        width:parent.width;height:bar.height
        Flow {
            id:bar;width:parent.width-(look.width+10);spacing:8
            B.Segmented {visible:!season.matrix;width:276;height:32;model:season.origins;currentIndex:season.origins.indexOf(season.origin);onPicked:i=>season.origin=season.origins[i]}
            B.Btn {objectName:"onlyFollowed";visible:!season.matrix;height:32;pixels:13;kind:"normal";checked:season.mine;checkable:true;text:"只看正在追";onClicked:season.mine=checked}
            Item {visible:season.matrix;width:1;height:32}
        }
        B.Segmented {id:look;objectName:"seasonLook";anchors.right:parent.right;width:166;height:32;model:["新番表","追番进度"];currentIndex:season.matrix?1:0;onPicked:i=>season.matrix=i===1}
    }
    Failing {visible:!!season.told.failed;width:parent.width;text:"暂时取不到新番资料";busy:!!season.told.loading;onRetry:season.desk?.retry(season.year,season.quarter)}
    Item {
        visible:!season.all.length&&!season.told.failed&&!season.matrix||!season.matrix&&season.all.length>0&&!season.rows.length;width:parent.width;height:160
        B.LoadingMark {anchors.centerIn:parent;side:44;running:visible;visible:!!season.told.loading&&!season.all.length}
        B.Txt {anchors.centerIn:parent;visible:!season.told.loading||season.all.length>0;text:season.all.length?"没有符合的新番":"这一季还没有资料";font.pixelSize:15;color:B.Theme.dim}
    }
    Repeater {
        model:season.matrix?0:[1,2,3,4,5,6,7,0]
        Rectangle {
            id:row
            required property int modelData
            readonly property var list:season.rows.filter(s=>(s.day||0)===modelData)
            readonly property bool now:season.current&&modelData===season.cal.wday(season.cal.now)+1
            objectName:"seasonDay"+modelData
            visible:list.length>0;width:season.width;height:236;radius:12;color:"#1a6e82a0";border.width:now?1.5:0;border.color:B.Theme.accent
            Column {
                x:5;width:66;anchors.verticalCenter:parent.verticalCenter
                B.Txt {anchors.horizontalCenter:parent.horizontalCenter;text:row.modelData?"周"+season.cal.weekdays[row.modelData-1]:"网络";font.pixelSize:16;font.bold:true;color:row.now?B.Theme.accent:B.Theme.ink}
                B.Txt {anchors.horizontalCenter:parent.horizontalCenter;text:row.now?"今天":row.list.length+" 部";font.pixelSize:12;color:B.Theme.dim}
            }
            LineView {
                x:80;y:9;width:parent.width-92;height:222;picture:177
                Row {
                    spacing:14
                    Repeater {
                        model:row.visible?row.list.length:0
                        Poster {
                            id:tile
                            required property int index
                            readonly property var s:row.list[index]||({title:""})
                            readonly property var work:season.workOf(s)
                            width:118;art:work?season.cal.shelf.artOf(work):season.cal.artOf("",s.title,s.cover);say:s.title;name:s.title;sub:season.sub(s)
                            follow:!!season.followed(s)
                            peek:season.cal.library.peek;subject:work||({plain:true,title:s.title,tags:[String(season.year),s.source,s.episodes?"共 "+s.episodes+" 集":""].filter(t=>!!t),show:s,followed:follow})
                            onPicked:season.open(s)
                            onMenu:{const f=season.followed(s);if(f?.wanted)season.cal.service.unwant(f.wanted);else if(!f&&!work)season.cal.service.want(s)}
                        }
                    }
                }
            }
        }
    }
    // ---- how far one is
    Column {
        id:board;objectName:"seasonBoard";visible:season.matrix;width:parent.width;spacing:7
        readonly property date start:{const a=new Date(season.year,season.quarter*3,1);return season.cal.plus(a,-season.cal.wday(a))}
        readonly property int thisWeek:Math.floor((season.cal.parse(season.cal.today)-start)/6048e5)
        readonly property var list:{
            const a=season.cal.iso(start),b=season.cal.iso(season.cal.plus(start,90))
            return season.cal.chased.filter(f=>f.eps.some(e=>e.date>=a&&e.date<=b))
        }
        readonly property real names:Math.max(48,Math.min(190,width*.22))
        readonly property real cell:(width-names-13*5)/13
        B.Txt {visible:!board.list.length;width:parent.width;height:120;horizontalAlignment:Text.AlignHCenter;text:"这一季还没有正在追的新番";font.pixelSize:15;color:B.Theme.dim}
        Item {
            visible:board.list.length>0;width:parent.width;height:20
            Repeater {
                model:13
                B.Txt {
                    required property int index
                    readonly property date d:season.cal.plus(board.start,7*index)
                    x:board.names+5+index*(board.cell+5);width:board.cell;height:20;horizontalAlignment:Text.AlignHCenter;font.pixelSize:11
                    text:index===0||d.getDate()<=7?(d.getMonth()+1)+"/"+d.getDate():String(d.getDate())
                    color:index===board.thisWeek?B.Theme.accent:B.Theme.dim;font.bold:index===board.thisWeek
                }
            }
        }
        Repeater {
            model:board.list.length
            Item {
                id:line
                required property int index
                readonly property var f:board.list[index]||({eps:[],title:""})
                width:board.width;height:48
                B.Btn {
                    width:board.names;height:48;rounding:9;Accessible.name:line.f.title;onClicked:season.cal.openWork(line.f.group,line.f.title)
                    contentItem:Item {
                        Picture {x:3;y:3;width:28;height:42;radius:5;art:season.cal.artOf(line.f.group,line.f.title,line.f.cover)}
                        B.Txt {x:41;width:parent.width-x-5;height:parent.height;text:line.f.title;font.pixelSize:13;visible:width>30}
                    }
                }
                Repeater {
                    model:13
                    Rectangle {
                        id:box
                        required property int index
                        readonly property string from:season.cal.iso(season.cal.plus(board.start,7*index))
                        readonly property string to:season.cal.iso(season.cal.plus(board.start,7*index+6))
                        readonly property var e:line.f.eps.find(x=>x.date>=from&&x.date<=to)||null
                        readonly property string mark:!e?"no":e.seen?"ok":e.out?"new":"soon"
                        x:board.names+5+index*(board.cell+5);anchors.verticalCenter:parent.verticalCenter;width:board.cell;height:34;radius:7
                        color:mark==="no"?"#126e82a0":mark==="ok"?Qt.alpha(season.cal.seenTone,.3):mark==="new"?"#4f9cff":"transparent"
                        border.width:mark==="soon"?1:0;border.color:Qt.alpha(season.cal.newTone,.45)
                        B.Txt {anchors.centerIn:parent;text:box.e?String(box.e.n):"";font.pixelSize:12;font.bold:box.mark==="new";color:box.mark==="new"?"#08131f":season.cal.mixed(box.mark==="ok"?season.cal.seenTone:season.cal.newTone)}
                    }
                }
            }
        }
    }
}
