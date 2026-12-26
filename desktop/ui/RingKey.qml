import QtQuick
import QtQuick.Controls.Basic

// Two rings: a click makes one card out of the two, another one parts them. At
// rest between two cards they sit on a small bridge of card colour.
AbstractButton {
    id:key
    property real seam:0            // 0 two cards, 1 one card
    property bool lie:false         // the cards stand side by side
    property real turn:0            // degrees
    property color start:Theme.sheet // colour of the first card where the bridge touches it
    property bool united:false
    property real span:1            // how much of the bridge is there
    readonly property bool near:zone.hovered||visualFocus||down
    property real hover:near?1:0
    Behavior on hover {id:nearing;enabled:!Theme.still;NumberAnimation {duration:nearing.targetValue===1?230:205;easing.type:Easing.OutCubic}}
    readonly property real neck:11+10*hover
    readonly property real bend:11+6*hover
    readonly property string tip:united?"分成两张卡片":"融合成一张卡片"
    padding:0;hoverEnabled:true
    Accessible.name:tip
    ToolTip.visible:hovered;ToolTip.delay:650;ToolTip.text:tip
    HoverHandler {id:zone;margin:10}
    HoverHandler {cursorShape:Qt.PointingHandCursor}
    background:Item {
        Rectangle {anchors.fill:parent;visible:key.visualFocus;radius:9;color:"transparent";border.color:Theme.accent}
    }
    contentItem:Item {
        Canvas {
            id:art
            anchors.centerIn:parent;width:84;height:84
            readonly property real hover:key.hover
            readonly property real seam:key.seam
            readonly property real turn:key.turn
            readonly property bool lie:key.lie
            readonly property real span:key.span
            onSpanChanged:requestPaint()
            property color card:Theme.sheet
            property color start:key.start
            property color line:Theme.line
            property color first:Theme.logoGreen
            property color second:Theme.logoBlue
            onHoverChanged:requestPaint()
            onSeamChanged:requestPaint()
            onTurnChanged:requestPaint()
            onLieChanged:requestPaint()
            onCardChanged:requestPaint()
            onStartChanged:requestPaint()
            onLineChanged:requestPaint()
            onFirstChanged:requestPaint()
            onSecondChanged:requestPaint()
            function ramp(a,b,n){const r=Math.max(0,Math.min(1,(n-a)/(b-a)));return r*r*(3-2*r)}
            onPaint:{
                const c=getContext("2d")
                c.reset()
                c.translate(width/2,height/2)
                if(seam===0&&span>0){c.globalAlpha=span;bridge(c);c.globalAlpha=1}
                const caught=ramp(0,.2,seam),still=.55+(Theme.day?.25:0)
                const apart=7.6-3.6*hover,joined=4+hover
                const d=apart+(joined-apart)*caught-.7*Math.sin(Math.PI*ramp(0,.36,seam))
                const pop=1+.2*Math.sin(Math.PI*ramp(.04,.5,seam))
                c.rotate(turn*Math.PI/180);c.scale(pop,pop)
                c.globalAlpha=Math.max(still+(1-still)*hover,Math.sin(Math.PI*seam))
                c.fillStyle=Qt.alpha(first,.12);disc(c,-d);c.fill()
                c.fillStyle=Qt.alpha(second,.12);disc(c,d);c.fill()
                c.lineWidth=2
                c.strokeStyle=second;disc(c,d);c.stroke()
                c.strokeStyle=first;disc(c,-d);c.stroke()
                // Where they cross, green lies above at one place and blue at the other.
                if(d<6){
                    const at=Math.acos(d/6)
                    c.beginPath();c.arc(d,0,6,Math.PI+at-.42,Math.PI+at+.42)
                    c.strokeStyle=second;c.stroke()
                }
            }
            function disc(c,x){c.beginPath();c.arc(x,0,6,0,2*Math.PI);c.closePath()}
            // The edges of both cards run together into a waist.
            function bridge(c){
                const x=key.neck,f=key.bend,y=8
                c.save()
                if(lie)c.rotate(-Math.PI/2)
                const edge=(k,down)=>{
                    const v=down?1:-1
                    c.bezierCurveTo(k*(x+f*.35),-v*y,k*x,-v*y*.55,k*x,0)
                    c.bezierCurveTo(k*x,v*y*.55,k*(x+f*.35),v*y,k*(x+f),v*y)
                }
                const wash=c.createLinearGradient(0,-y,0,y)
                wash.addColorStop(0,start);wash.addColorStop(1,card)
                c.beginPath();c.moveTo(-x-f,-y);edge(-1,true);c.lineTo(x+f,y);edge(1,false);c.closePath()
                c.fillStyle=wash;c.fill()
                c.strokeStyle=line;c.lineWidth=1
                c.beginPath();c.moveTo(-x-f,-y+.5);edge(-1,true);c.stroke()
                c.beginPath();c.moveTo(x+f,-y+.5);edge(1,true);c.stroke()
                c.restore()
            }
        }
    }
}
