import QtQuick
import QtQuick.Controls.Basic as C
import "qrc:/ui" as B

// 观影日历: week, month and year show what was watched and what comes out; the season
// shows what is new. Only posters and labels, the records of a day open on a click.
FocusScope {
    id:cal
    objectName:"calendarPage"
    property var library:null        // Library.qml
    property var service:null        // Diary
    property var tracking:null
    property bool canTrack:false
    signal manageTracking()
    readonly property var shelf:library?.shelf??null
    readonly property bool day:B.Theme.day
    readonly property alias sheetView:scroll
    // ---- which time, and which way to look at it
    property string span:"month"     // week month season year
    property date at:new Date()
    property string picked           // the opened day of the month
    property string shine            // the followed work under the pointer
    property date now:new Date()
    Timer {interval:60000;repeat:true;running:cal.visible;onTriggered:{const t=new Date();if(cal.iso(t)!==cal.iso(cal.now)||t.getMinutes()%10===0)cal.now=t}}
    readonly property string today:iso(now)
    readonly property string weekdays:"一二三四五六日"
    function iso(d){return Qt.formatDate(d,"yyyy-MM-dd")}
    function parse(s){const p=s.split("-").map(Number);return new Date(p[0],p[1]-1,p[2])}
    function plus(d,n){return new Date(d.getFullYear(),d.getMonth(),d.getDate()+n)}
    function wday(d){return (d.getDay()+6)%7}
    function quarter(d){return Math.floor(d.getMonth()/3)}
    readonly property date monday:plus(at,-wday(at))
    readonly property bool current:span==="week"?iso(monday)===iso(plus(now,-wday(now))):at.getFullYear()===now.getFullYear()&&
        (span==="year"||(span==="month"?at.getMonth()===now.getMonth():quarter(at)===quarter(now)))
    readonly property string heading:{
        const y=at.getFullYear()
        if(span==="year")return y+" 年"
        if(span==="month")return y+" 年 "+(at.getMonth()+1)+" 月"
        if(span==="season")return y+" 年"+["冬","春","夏","秋"][quarter(at)]+"季新番"
        const a=monday,b=plus(a,6)
        return (a.getMonth()+1)+" 月 "+a.getDate()+" 日至 "+(b.getMonth()===a.getMonth()?"":(b.getMonth()+1)+" 月 ")+b.getDate()+" 日"
    }
    function move(s){
        picked=""
        at=span==="week"?plus(at,7*s):span==="month"?new Date(at.getFullYear(),at.getMonth()+s,1):span==="season"?new Date(at.getFullYear(),at.getMonth()+3*s,1):new Date(at.getFullYear()+s,at.getMonth(),1)
        if(!B.Theme.still){turn.way=s;turn.restart()}
    }
    function show(v,d){picked="";if(d)at=iso(d).slice(0,7)===today.slice(0,7)&&v==="month"?now:d;if(v===span)return;span=v;scroll.contentY=0;if(!B.Theme.still)rise.restart()}
    function showLog(){show("month",now);picked=today}
    // One day at a time: an opened one is put away first, whatever is picked then.
    function pick(s){
        picked=picked?"":s
        if(picked)Qt.callLater(reach)
    }
    onPickedChanged:if(picked)library?.peek?.off()
    // Moves the page so far that the whole opened day is in sight.
    function reach(){
        const box=body.item?.opened
        if(!box)return
        const y=box.mapToItem(scroll.contentItem,0,0).y,over=y+box.full+10-scroll.contentY-scroll.height
        const to=y-6<scroll.contentY?y-6:over>0?scroll.contentY+Math.min(over,y-6-scroll.contentY):scroll.contentY
        glide.stop();if(B.Theme.still)scroll.contentY=to;else{glide.to=Math.max(0,to);glide.start()}
    }
    onVisibleChanged:if(visible&&service)service.refresh(false)
    Component.onCompleted:if(service)service.refresh(false)
    // ---- what happened
    readonly property int revision:service?service.revision:0
    readonly property var status:{revision;return service?service.status:({})}
    readonly property int weeks:Math.ceil((wday(new Date(at.getFullYear(),at.getMonth(),1))+new Date(at.getFullYear(),at.getMonth()+1,0).getDate())/7)
    readonly property date first:span==="month"?plus(new Date(at.getFullYear(),at.getMonth(),1),-wday(new Date(at.getFullYear(),at.getMonth(),1))):monday
    readonly property var days:{revision;return service&&visible&&(span==="week"||span==="month")?service.span(iso(first),span==="week"?7:weeks*7):({})}
    readonly property var chased:{revision;now;return service&&visible?service.followed():[]}
    readonly property bool failing:!!status.failed
    readonly property color seenTone:"#3fcf8e"
    readonly property color halfTone:"#efb547"
    readonly property color newTone:"#4f9cff"
    readonly property color oldTone:day?"#7b8799":"#8c96a8"
    function mixed(c){const i=B.Theme.ink;return Qt.rgba(c.r*.45+i.r*.55,c.g*.45+i.g*.55,c.b*.45+i.b*.55,1)}
    function partName(season,a,b){return !a?"":(season>1?"第 "+season+" 季 ":"")+(a===b?"第 "+a+" 集":"第 "+a+" 至 "+b+" 集")}
    // Watched first, episodes in a row as one, then what came out and was not watched.
    function dayOf(s){
        const d=days[s]||{},ups=(d.updates||[]).slice().sort((x,y)=>(x.time||"9")<(y.time||"9")?-1:1),out=[]
        const logs=(d.watched||[]).filter(w=>!w.ticket).sort((x,y)=>x.name===y.name&&x.season===y.season?x.n-y.n:x.at-y.at)
        for(const w of logs){
            const last=out.find(o=>o.name===w.name&&o.season===w.season&&w.n>0&&o.b===w.n-1&&o.done===!!w.done&&!w.web)
            if(last){last.rows.push(w);last.b=w.n;continue}
            if(w.n>0&&out.some(o=>o.name===w.name&&o.season===w.season&&w.n>=o.a&&w.n<=o.b))continue
            out.push({rows:[w],name:w.name,group:w.group,season:w.season,a:w.n,b:w.n,done:!!w.done,share:w.share,id:w.id,part:w.part,web:!!w.web})
        }
        for(const o of out){
            o.title=o.name;o.mark=o.done?"done":"half";o.tone=o.done?seenTone:halfTone
            o.also=ups.some(u=>u.name===o.name&&u.episode>=o.a&&u.episode<=o.b)
            o.label=partName(o.season,o.a,o.b)||o.part||(o.done?"看过":o.share>0?"看到 "+Math.round(100*o.share)+"%":o.web?"在网页看过":"未看完")
            o.brief=o.a?(o.a===o.b?String(o.a):o.a+"-"+o.b):""
        }
        const rest=ups.filter(u=>!out.some(o=>o.name===u.name&&u.episode>=o.a&&u.episode<=o.b)).map(u=>({
            name:u.name,title:u.name,group:u.group,cover:u.cover,season:u.season,a:u.episode,b:u.episode,also:true,time:u.time,date:s,id:u.ident||0,act:u.act,row:u,
            mark:u.seen?"past":u.out?"new":"soon",tone:u.seen?oldTone:newTone,label:partName(u.season,u.episode,u.episode),brief:String(u.episode),
            markable:u.out&&!u.seen&&(u.act==="play"||!!u.canMark)}))
        return out.concat(rest)
    }
    function artOf(group,title,cover){
        const w=shelf?.byId[group]
        if(w)return shelf.artOf(w)
        const found=cover||!group?covers.look(title,cover):({cover:"",hue:0})
        return {title:title,hue:0,cover:found.cover||"",still:""}
    }
    Covers {id:covers;desk:cal.library?.provider?.covers??null}
    // ---- what a click does
    function openWork(group,title){if(shelf?.byId[group]){library.peek.off();library.choose(group)}else library.seek(title,1,0,"")}
    function openEntry(e){
        if(e.rows&&e.id<0){library.showDiaryItem(e.id,e.rows[0].episode||"",e.rows[0].sourceId||"");return}
        if(e.act==="web")library.showDiaryItem(e.id,"S"+e.season+"E"+e.a)
        else openWork(e.group,e.title)
    }
    function markEntry(e,on){
        if(e.rows){for(const w of e.rows)service.setWatchDone(w.date,w.id,w.episode,on,w.sourceId||"");return}
        if(e.act==="web")library.provider.markWeb(e.id,e.season,e.a)
        else say(service.markAired(e.date,e.id,fileCode(e)))
    }
    function fileCode(e){const p=n=>String(n).padStart(2,"0");return "S"+p(e.season)+"E"+p(e.a)}
    function dropEntry(e){for(const w of e.rows)service.deferRemoval(w.date,w.id,w.episode,w.sourceId||"")}
    function recordMenu(e,at,x,y){records.e=e;records.popup(at,x,y)}
    B.ActionMenu {
        id:records;objectName:"recordMenu"
        property var e:({})
        C.MenuItem {objectName:"watchDone";visible:!records.e.done;height:visible?implicitHeight:0;text:"标为已看完";onTriggered:cal.markEntry(records.e,true)}
        C.MenuItem {objectName:"watchOpen";visible:!!records.e.done;height:visible?implicitHeight:0;text:"标为没看完";onTriggered:cal.markEntry(records.e,false)}
        C.MenuItem {objectName:"deleteWatch";visible:!!records.e.rows;height:visible?implicitHeight:0;text:"删除记录";onTriggered:cal.dropEntry(records.e)}
    }
    function say(t){if(t)library.provider.toast(t,false)}
    // A viewing that was not noticed: first what came out and is still open, then anything.
    function addLog(anchor,s){
        const list=[]
        for(const e of dayOf(s))if(!e.rows&&e.mark==="new"&&e.act==="play")list.push({title:e.title,season:e.season,n:e.a,id:e.id})
        for(const f of chased){
            const w=shelf?.byId[f.group],n=f.next
            if(!w||!n?.n||!n.out||n.date>s||list.some(x=>x.title===f.title))continue
            const file=w.seasons.find(x=>x.id===f.season)?.entries.find(x=>x.num===n.n)?.files[0]
            if(file)list.push({title:f.title,season:f.season,n:n.n,id:file.ident})
        }
        adding.date=s;adding.rows=list.slice(0,6);adding.popup(anchor,0,anchor.height+3)
    }
    B.ActionMenu {
        id:adding;objectName:"addViewing"
        property string date
        property var rows:[]
        C.MenuItem {text:"补记观看";enabled:false}
        Instantiator {
            model:adding.rows
            delegate:C.MenuItem {required property var modelData;text:modelData.title+" "+cal.partName(modelData.season,modelData.n,modelData.n)
                onTriggered:cal.say(cal.service.markAired(adding.date,modelData.id,cal.fileCode({season:modelData.season,a:modelData.n})))}
            onObjectAdded:(i,o)=>adding.insertItem(i+1,o)
            onObjectRemoved:(i,o)=>adding.removeItem(o)
        }
        C.MenuItem {text:"选其他作品…";onTriggered:past.show(adding.date)}
    }
    C.Popup {
        id:past;objectName:"pastViewing"
        parent:C.Overlay.overlay;anchors.centerIn:parent;modal:true;focus:true;width:Math.min(430,(parent?.width||460)-24);padding:18
        background:Rectangle {color:B.Theme.card;radius:16;border.color:B.Theme.edge}
        property string date
        property var choices:[]
        property string error
        function show(s){
            date=s;error=""
            const out=[]
            for(const row of (cal.library.provider?.homeRows||[])){
                const parts=row.web&&row.parts?.length?row.parts:[{}]
                for(const p of parts)out.push({id:row.ident,ep:row.ep||"",source:p.sourceId||"",label:(row.homeTitle||row.displayTitle||row.title)+"  "+(p.episode||row.ep||(parts.length>1?"分段 "+p.part:""))})
            }
            choices=out;choice.currentIndex=0;open()
        }
        function save(){
            const e=choices[choice.currentIndex]
            if(!e)return
            error=date===cal.today&&e.id>0?cal.service.markAired(date,e.id,e.ep):cal.service.backdate(date,e.id,e.ep,e.source)
            if(!error)close()
        }
        contentItem:Column {
            spacing:12
            B.Txt {text:"补记观看   "+past.date;font.pixelSize:17;font.bold:true}
            B.Combo {id:choice;objectName:"pastChoice";width:parent.width;model:past.choices;textRole:"label";enabled:count>0}
            B.Txt {width:parent.width;wrapMode:Text.Wrap;color:past.error?B.Theme.red:B.Theme.dim;font.pixelSize:13
                text:past.error||(choice.count?"只添加这一条记录，不改续播进度。":"还没有可选的作品，先添加目录。")}
            Row {
                spacing:8;anchors.right:parent.right
                B.Btn {text:"取消";kind:"normal";onClicked:past.close()}
                B.Btn {objectName:"savePast";text:"保存";kind:"primary";enabled:choice.count>0;onClicked:past.save()}
            }
        }
    }
    Keys.onEscapePressed:e=>{if(picked)picked="";else e.accepted=false}
    Shortcut {sequence:"Escape";enabled:!!cal.picked&&cal.visible&&!past.opened&&!adding.opened&&!records.opened;onActivated:cal.picked=""}
    // The last deleted record can be brought back for a few seconds.
    readonly property int ticket:{let n=0;for(const k in days)for(const w of days[k].watched||[])n=Math.max(n,w.ticket||0);return n}
    Rectangle {
        objectName:"undoBar";visible:cal.ticket>0;z:9;anchors.horizontalCenter:parent.horizontalCenter;anchors.bottom:parent.bottom;anchors.bottomMargin:14
        width:undoRow.implicitWidth+28;height:46;radius:12;color:B.Theme.btn;border.color:B.Theme.edge
        Row {
            id:undoRow;anchors.centerIn:parent;spacing:14
            B.Txt {height:30;text:"已删除这条观看记录"}
            B.Btn {objectName:"undoWatch";height:30;kind:"primary";pixels:13;text:"撤销";onClicked:cal.service.undoWatch(cal.ticket)}
        }
    }
    // A click anywhere outside the opened day only puts it away.
    component Away:MouseArea {
        visible:!!cal.picked;anchors.fill:parent;z:9;acceptedButtons:Qt.LeftButton|Qt.RightButton
        onPressed:e=>{const box=body.item?.opened,p=box?mapToItem(box,e.x,e.y):null;e.accepted=!p||p.x<0||p.y<0||p.x>=box.width||p.y>=box.full}
        onClicked:cal.picked=""
    }
    // ---- the head
    Item {
        id:head;x:22;width:parent.width-44;height:40;z:2
        readonly property bool brief:width<470
        Away {objectName:"awayHead"}
        Row {
            spacing:4;anchors.verticalCenter:parent.verticalCenter
            B.Btn {objectName:"calendarBack";symbol:"left";size:16;width:32;height:32;tip:"往前";onClicked:cal.move(-1)}
            B.Btn {
                objectName:"calendarMonth";text:cal.heading;pixels:head.brief?15:17;height:32;leftPadding:6;rightPadding:6;font.bold:true
                enabled:cal.span==="week"||cal.span==="month"
                opacity:1;tip:cal.span==="week"?"回到 "+(cal.at.getMonth()+1)+" 月":cal.span==="month"?"回到 "+cal.at.getFullYear()+" 年":""
                onClicked:cal.show(cal.span==="week"?"month":"year",cal.at)
            }
            B.Btn {objectName:"calendarForward";symbol:"right";size:16;width:32;height:32;tip:"往后";onClicked:cal.move(1)}
            B.Btn {objectName:"calendarNow";visible:!cal.current&&!head.brief;kind:"normal";pixels:12;height:30;text:({week:"本周",month:"今天",season:"本季",year:"今年"})[cal.span];onClicked:{cal.picked="";cal.at=new Date()}}
        }
        B.Segmented {
            objectName:"calendarSpan";anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter;width:head.brief?164:198;height:32
            readonly property var spans:["week","month","season","year"]
            model:["周","月","季","年"];currentIndex:spans.indexOf(cal.span)
            onPicked:i=>{cal.show(spans[i]);currentIndex=Qt.binding(()=>spans.indexOf(cal.span))}
        }
    }
    // ---- the page
    Flickable {
        id:scroll;objectName:"calendarScroll"
        x:22;y:head.height+4;width:parent.width-30;height:parent.height-y-(cal.docked?dock.height:0)
        contentHeight:sheet.height+18;boundsBehavior:Flickable.StopAtBounds;clip:true
        C.ScrollBar.vertical:B.Scroll {}
        onContentYChanged:if(moving||glide.running)cal.library?.peek?.off()
        NumberAnimation {id:glide;target:scroll;property:"contentY";duration:280;easing.type:Easing.OutCubic}
        onMovementStarted:glide.stop()
        Away {objectName:"awayPage"}
        Column {
            id:sheet;width:scroll.width-14;spacing:14
            transform:Translate {id:shove}
            SequentialAnimation {
                id:turn;property int way:1
                ParallelAnimation {
                    NumberAnimation {target:shove;property:"x";from:turn.way*22;to:0;duration:205;easing.type:Easing.OutCubic}
                    NumberAnimation {target:body;property:"opacity";from:0;to:1;duration:205}
                }
            }
            NumberAnimation {id:rise;target:body;property:"opacity";from:0;to:1;duration:230;easing.type:Easing.OutCubic}
            Loader {
                id:body;width:parent.width
                sourceComponent:cal.span==="month"?months:cal.span==="week"?week:cal.span==="year"?years:season
            }
            Failing {visible:cal.failing&&cal.span!=="season"&&!cal.chased.some(f=>f.eps.length);width:parent.width;text:"暂时取不到更新时间";busy:!!cal.status.loading;onRetry:cal.service.refresh(true)}
        }
    }
    // 正在追 stays at the foot of the page, at the same place in the week and in the month:
    // only the calendar above it changes and moves. A very low window scrolls all of it.
    readonly property bool docked:(span==="week"||span==="month")&&height>=580
    Item {
        id:dock;x:22;y:cal.height-height;width:sheet.width;height:chase.height+22;visible:cal.docked
        Rectangle {width:parent.width;height:1;color:B.Theme.line}
        Away {objectName:"awayFoot"}
    }
    Chase {
        id:chase;parent:cal.docked?dock:sheet;visible:cal.span!=="season";width:parent.width;cal:cal
        onParentChanged:if(parent===dock){x=0;y=10}
        Component.onCompleted:if(parent===dock)y=10
    }
    Component {id:months;MonthView {cal:cal_.self;room:scroll.height-(cal.docked?18:chase.height+42)}}
    Component {id:years;YearView {cal:cal_.self}}
    Component {id:season;SeasonView {cal:cal_.self}}
    QtObject {id:cal_;readonly property var self:cal}
    Component {
        id:week
        Item {
            id:strip;objectName:"weekView"
            readonly property Item opened:null
            readonly property real cell:(width-6*gap)/7
            readonly property real gap:width<620?4:8
            property var tops:[]
            height:Math.max(296,Math.max(0,...tops)+8)
            Repeater {
                model:7
                Rectangle {
                    id:one
                    required property int index
                    readonly property date date:cal.plus(cal.monday,index)
                    readonly property string key:cal.iso(date)
                    readonly property bool now:key===cal.today
                    objectName:"weekDay"+index
                    x:index*(strip.cell+strip.gap);width:strip.cell;height:strip.height;radius:12;color:"#1a6e82a0";border.width:now?1.5:0;border.color:B.Theme.accent
                    HoverHandler {id:over}
                    B.Txt {x:11;y:6;height:24;text:"周"+cal.weekdays[one.index];font.pixelSize:12;color:one.now?B.Theme.accent:B.Theme.dim}
                    B.Txt {anchors.right:parent.right;anchors.rightMargin:11;y:6;height:24;text:String(one.date.getDate());font.pixelSize:15;font.bold:true;color:one.now?B.Theme.accent:B.Theme.ink}
                    DayList {
                        id:list;x:6;y:34;width:parent.width-12;cal:cal_.self;key:one.key;add:over.hovered
                        onHeightChanged:{const t=strip.tops.slice();t[one.index]=y+height;strip.tops=t}
                    }
                }
            }
        }
    }
}
