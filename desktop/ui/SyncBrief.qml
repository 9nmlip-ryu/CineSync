pragma ComponentBehavior: Bound
import QtQuick

// How well everybody is in step. One line while all is well, otherwise a line
// for each member who falls behind: their portraits leave the row for it.
Item {
    id:brief
    required property var talk
    required property var room
    property var people:[]
    property var late:[]             // [{key,name,text}]
    property bool motion:true
    property real reveal:1           // the words fade in after the portraits arrived
    property var origin:null
    property real travel:1
    readonly property var list:late.slice(0,Math.max(1,Math.floor((height+6)/34)))
    property real apart:late.length?1:0
    Behavior on apart {enabled:brief.motion;NumberAnimation {duration:260;easing.type:Easing.InOutCubic}}
    // Keep the names while their lines fade out.
    property var kept:[]
    onListChanged:if(list.length)kept=list
    Component.onCompleted:kept=list
    readonly property int row:Math.min(4,people.length)
    function ramp(a,b,n){const r=Math.max(0,Math.min(1,(n-a)/(b-a)));return r*r*(3-2*r)}
    function keyOf(p){return String(p.uid??p.id)}
    signal opened()
    readonly property color amber:Theme.day?"#8a5200":"#ffc066"
    MouseArea {anchors.fill:parent;anchors.margins:-6;cursorShape:Qt.PointingHandCursor;onClicked:brief.opened()}
    Repeater {
        model:StableRows {id:faces;keyField:"faceKey";entries:brief.people.slice(0,8).map(p=>Object.assign({},p,{faceKey:brief.keyOf(p)}))}
        Portrait {
            required property string rowKey
            required property int index
            readonly property int line:brief.kept.findIndex(p=>p.key===rowKey)
            readonly property var from:brief.travel<1&&brief.origin?brief.origin(index):null
            readonly property real home:from?from.x+(23*index-from.x)*brief.travel:23*index
            readonly property real level:from?from.y*(1-brief.travel):0
            member:Theme.roomIdentity(faces.byKey[rowKey]||({}),brief.room,brief.talk)
            talk:brief.talk;motion:false
            x:line<0?home:home*(1-brief.apart);y:level+(line<0?0:line*34*brief.apart)
            opacity:line<0?(index<brief.row?1-brief.ramp(0,.6,brief.apart):0):index<brief.row?1:brief.ramp(.7,1,brief.apart)
            visible:opacity>0
        }
    }
    Item {
        anchors.fill:parent;opacity:brief.reveal*(1-brief.ramp(0,.4,brief.apart));visible:opacity>0
        Txt {
            id:fine;x:28+23*(brief.row-1)+12;height:28;font.pixelSize:14;color:Theme.green;width:parent.width-x
            text:x+whole.width<=parent.width?whole.text:"已对齐"
        }
        TextMetrics {id:whole;font.pixelSize:14;text:brief.people.length+" 人已对齐"}
        Icon {name:"check";size:16;tint:Theme.green;x:parent.width-18;y:6;visible:fine.x+fine.implicitWidth+24<=parent.width}
    }
    Item {
        anchors.fill:parent;opacity:brief.reveal*brief.ramp(.7,1,brief.apart);visible:opacity>0
        Repeater {
            model:brief.kept.length
            Item {
                id:laggard
                required property int index
                readonly property var who:brief.kept[index]||({})
                y:index*34;width:parent.width;height:28
                Marquee {x:36;height:28;width:Math.max(0,parent.width-gap.implicitWidth-48);font.pixelSize:13;text:laggard.who.name||""}
                Txt {id:gap;height:28;x:parent.width-implicitWidth;font.pixelSize:13;color:brief.amber;text:laggard.who.text||""}
            }
        }
        Txt {
            readonly property int rest:brief.people.length-brief.late.length
            x:36;y:brief.kept.length*34;visible:rest>0&&y+20<=brief.height;font.pixelSize:12;color:Theme.dim;text:"其余 "+rest+" 人已对齐"
        }
    }
}
