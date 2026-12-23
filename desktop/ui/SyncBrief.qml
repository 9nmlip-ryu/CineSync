pragma ComponentBehavior: Bound
import QtQuick

// Beside the watch page the card names who is out of step, a line each. With
// `whole` everybody has a line, for when the page shows the members nowhere.
Item {
    id:brief
    required property var talk
    required property var room
    property var people:[]
    property var late:[]             // [{key,name,text}], the worst first
    property bool whole:false
    property var says:null           // says(person) gives {text,ink} for the right edge
    property bool motion:true
    property real reveal:1           // the words fade in after the portraits arrived
    property real travel:1
    property var origin:null         // origin(key) gives the place a portrait comes from, or null
    signal opened()
    readonly property color amber:Theme.day?"#8a5200":"#ffc066"
    readonly property int space:Math.max(0,Math.floor((height+8)/36))
    readonly property var all:{
        const lines=late.map(p=>({key:p.key,name:p.name,text:p.text,ink:amber}))
        if(whole)for(const p of people){
            const key=String(p.uid??p.id)
            if(lines.some(q=>q.key===key))continue
            const word=says?says(p):null
            lines.push({key,name:p.name,text:word?.text||"",ink:word?.ink??Theme.dim})
        }
        return lines
    }
    // The last line counts whoever has none.
    readonly property int shown:all.length>space?Math.max(1,space-1):all.length
    readonly property var list:all.slice(0,Math.min(shown,space))
    property var kept:[]
    onListChanged:if(list.length)kept=list
    Component.onCompleted:kept=list
    // What is gone fades with the names it had.
    property real there:list.length?1:0
    Behavior on there {enabled:brief.motion;NumberAnimation {duration:165}}
    MouseArea {anchors.fill:parent;enabled:brief.list.length>0;cursorShape:Qt.PointingHandCursor;onClicked:brief.opened()}
    Repeater {
        model:StableRows {id:lines;keyField:"key";entries:brief.kept}
        Item {
            id:line
            required property string rowKey
            required property int index
            readonly property var who:lines.byKey[rowKey]||({})
            readonly property var person:brief.people.find(p=>String(p.uid??p.id)===rowKey)||({})
            readonly property var from:brief.travel<1&&brief.origin?brief.origin(rowKey):null
            y:index*36;width:brief.width;height:28;opacity:brief.there*entrance
            property real entrance:1
            NumberAnimation on entrance {running:brief.motion&&brief.travel===1&&brief.there===1;from:0;to:1;duration:165}
            Behavior on y {enabled:brief.motion&&brief.travel===1;NumberAnimation {duration:205;easing.type:Easing.OutCubic}}
            Portrait {
                member:Theme.roomIdentity(line.person,brief.room,brief.talk);talk:brief.talk;motion:false
                x:line.from?line.from.x*(1-brief.travel):0
                y:line.from?(line.from.y-line.y)*(1-brief.travel):0
                opacity:line.from?1:brief.reveal
            }
            Marquee {x:36;height:28;width:Math.max(0,Math.min(Math.ceil(implicitWidth),parent.width-gap.implicitWidth-46));font.pixelSize:13;text:line.who.name||"";opacity:brief.reveal}
            Txt {id:gap;height:28;x:parent.width-implicitWidth;font.pixelSize:13;color:line.who.ink??Theme.dim;text:line.who.text||"";opacity:brief.reveal}
        }
    }
    Txt {
        readonly property int more:(brief.whole?brief.all.length:brief.late.length)-brief.list.length
        x:36;y:brief.list.length*36;height:20;font.pixelSize:12;color:Theme.dim;opacity:brief.reveal*brief.there
        visible:brief.list.length>0&&brief.list.length<brief.space&&!!text
        text:more>0?"还有 "+more+" 人":brief.whole||brief.people.length<=brief.late.length?"":"其余 "+(brief.people.length-brief.late.length)+" 人已对齐"
    }
}
