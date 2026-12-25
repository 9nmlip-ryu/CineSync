pragma ComponentBehavior: Bound
import QtQuick

// The people of a card with their names, 36 px a row. The columns and rows
// follow the space: the fewest columns that leave some air, else the fewest that
// hold everybody. Whoever speaks is never left out.
Item {
    id:crew
    required property var talk
    property var people:[]
    property real room:0             // free height
    property bool motion:true
    property bool shown:true         // see Portrait
    property bool meters:false       // room for what everybody is doing
    // How far the plain row of portraits (0) has opened into the list (1).
    // origin(key,index) gives the place a portrait comes from, or null.
    property real unfold:1
    property var origin:null
    property bool named:false        // the names already stand at the origin
    readonly property int count:Math.min(people.length,limit)
    property int limit:64
    property var says:null         // says(person) gives {text,ink} for the right edge
    readonly property var fit:arrange(count,widest,width,room)
    readonly property int rows:fit?fit.rows:0
    readonly property real tall:rows?rows*36-8:0
    implicitHeight:tall
    FontMetrics {id:letters;font.pixelSize:13}
    readonly property real widest:{
        let most=0
        for(let i=0;i<count;i++)most=Math.max(most,Math.ceil(letters.advanceWidth(label(people[i]))))
        return Math.min(88,most)
    }
    function label(person){return person?.note||person?.name||""}
    function speaks(person){return !!person.talking&&!person.mute&&!person.deaf&&!person.muted}
    function arrange(n,name,w,h){
        const tall=Math.floor((h+8)/36)
        if(tall<1||n<1||w<60)return null
        const need=36+name+14,across=k=>Math.max(1,Math.floor((w+14)/k)),down=c=>Math.ceil(n/c)
        const wide=Math.min(n,across(need)),most=Math.min(n,Math.max(wide,across(Math.min(need,90))))
        let c=0
        for(let k=1;k<=wide&&!c;k++)if(down(k)*36-8<=h*(says?1:.6))c=k
        for(let k=1;k<=most&&!c;k++)if(down(k)<=tall)c=k
        c=c||most
        const r=Math.min(tall,down(c)),over=c*r<n
        if(over&&r<2)return null
        return {columns:c,rows:r,cell:c>1?(w+12)/c:w,shown:over?c*r-1:n,over:over}
    }
    // The usual order, but nobody who is speaking stays behind "还有 N 人".
    readonly property var front:{
        if(!fit)return []
        const list=people.slice(0,fit.shown)
        for(const p of people.slice(fit.shown,count)){
            if(!speaks(p))continue
            for(let i=list.length-1;i>=0;i--)if(!speaks(list[i])){list[i]=p;break}
        }
        return list.map(p=>Object.assign({},p,{crewKey:String(p.uid??p.id)}))
    }
    function placeOf(key){
        for(let i=0;i<seats.count;i++){
            const item=seats.itemAt(i)
            if(item&&item.rowKey===key)return Qt.point(item.x,item.y)
        }
        return null
    }
    readonly property real eased:unfold<.5?4*unfold*unfold*unfold:1-Math.pow(2-2*unfold,3)/2
    readonly property real late:ramp(.42,1,unfold)
    function ramp(a,b,n){const r=Math.max(0,Math.min(1,(n-a)/(b-a)));return r*r*(3-2*r)}
    Repeater {
        id:seats
        model:StableRows {id:line;keyField:"crewKey";entries:crew.front}
        Item {
            id:seat
            required property string rowKey
            required property int index
            readonly property var who:line.byKey[rowKey]||({})
            readonly property bool lit:crew.speaks(who)
            readonly property int columns:crew.fit?.columns??1
            readonly property real cell:crew.fit?.cell??crew.width
            readonly property var spot:({c:index%columns,r:Math.floor(index/columns),x:index%columns*cell,y:Math.floor(index/columns)*36})
            readonly property var from:crew.unfold<1&&crew.origin?crew.origin(rowKey,index):null
            // A name that changes its row or column glides there. One whose
            // card only gets wider simply goes along.
            property var was:null
            property real dx:0
            property real dy:0
            property real rest:0
            NumberAnimation {id:glide;target:seat;property:"rest";from:1;to:0;duration:180;easing.type:Easing.OutCubic}
            onSpotChanged:{
                if(was&&(was.c!==spot.c||was.r!==spot.r)&&crew.motion&&crew.visible){
                    dx=was.x+dx*rest-spot.x;dy=was.y+dy*rest-spot.y
                    rest=1;glide.restart()
                }
                was=spot
            }
            Component.onCompleted:was=spot
            readonly property real homeX:spot.x+dx*rest
            readonly property real homeY:spot.y+dy*rest
            x:from?from.x+(homeX-from.x)*crew.eased:homeX
            y:from?from.y+(homeY-from.y)*crew.eased:homeY+8*(1-crew.eased)
            width:columns>1?cell-12:cell;height:28
            opacity:from?1:crew.late
            Rectangle {
                x:-6;y:-3;width:parent.width+12;height:34;radius:10;visible:crew.meters&&face.glow>.01
                color:Qt.alpha(face.ring,.1);opacity:face.glow*crew.late
            }
            TapHandler {
                acceptedButtons:Qt.RightButton;gesturePolicy:TapHandler.ReleaseWithinBounds
                enabled:!!crew.talk.online&&seat.who.id!==undefined&&seat.who.id!==crew.talk.session&&typeof crew.Window.window?.memberMenu==="function"
                onTapped:crew.Window.window.memberMenu(seat.who.id)
            }
            Portrait {id:face;member:seat.who;talk:crew.talk;order:seat.index;motion:crew.motion;shown:crew.shown;marks:!crew.meters;markShade:crew.late}
            Marquee {
                id:title;objectName:"crewName"
                readonly property real used:(signs.visible&&crew.meters?signs.width+5:0)+(remark.visible?remark.width+8:0)
                x:36;height:28;text:crew.label(seat.who)
                width:Math.max(0,Math.min(Math.ceil(implicitWidth),seat.width-36-(crew.meters?(seat.width<150?used:40):used)))
                font.pixelSize:13;color:Theme.mix(Theme.ink,face.ring,face.glow)
                opacity:face.opacity*(crew.named?1:crew.late)
            }
            Icon {
                id:signs;visible:crew.meters&&face.silent
                name:seat.who.deaf?"deaf":"mute";tint:crew.meters?Theme.red:Theme.dangerInk;size:crew.meters?16:14
                anchors.verticalCenter:parent.verticalCenter
                x:crew.meters?seat.width-18:title.x+title.width+5;opacity:crew.late
            }
            Txt {
                id:remark
                readonly property var word:crew.says&&seat.columns===1?crew.says(seat.who):null
                visible:!!word?.text;text:word?.text||"";color:word?.ink??Theme.dim;font.pixelSize:12
                x:seat.width-width;height:28;opacity:crew.late
            }
            Loader {
                active:crew.meters&&seat.lit&&seat.width>=150&&crew.visible
                x:seat.width-24;anchors.verticalCenter:parent.verticalCenter;opacity:crew.late
                sourceComponent:VoiceBars {who:seat.who;talk:crew.talk;ink:face.ring}
            }
        }
    }
    Txt {
        visible:!!crew.fit?.over;opacity:crew.late
        x:crew.fit?crew.fit.shown%crew.fit.columns*crew.fit.cell+4:0
        y:crew.fit?Math.floor(crew.fit.shown/crew.fit.columns)*36:0
        height:28;font.pixelSize:13;color:Theme.dim;text:"还有 "+(crew.count-(crew.fit?.shown??0))+" 人"
    }
}
