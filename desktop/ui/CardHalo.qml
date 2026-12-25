import QtQuick
import "CardOutline.js" as Outline

// Light on the edges of the two session cards while the pointer is on the rings:
// green at the voice card, blue at the film card, one running into the other at the
// bridge. It starts at the rings and spreads. A soft light lies right under them.
Item {
    id:halo
    property real strength:0        // 0…1
    property real seam:0
    property bool lie:false
    property real cut:0
    property real gap:14
    property real neck:11
    property real bend:11
    property point at:Qt.point(0,0)  // the middle of the rings
    visible:strength>.003;enabled:false
    property color first:Theme.logoGreen
    property color second:Theme.logoBlue
    readonly property var parts:[strength,seam,lie,cut,neck,bend,at.x,at.y,width,height,first,second]
    onPartsChanged:if(visible){edge.requestPaint();ground.requestPaint()}
    onVisibleChanged:if(visible){edge.requestPaint();ground.requestPaint()}
    opacity:Math.min(1,strength)
    component Sheet:Canvas {
        // The colours change across the gap; in the one card from end to end.
        function colours(c,o,reach){
            const from=(o.y1-reach)*(1-o.s),to=o.y2+reach+(o.down-o.y2-reach)*o.s
            const g=o.lie?c.createLinearGradient(from,0,to,0):c.createLinearGradient(0,from,0,to)
            g.addColorStop(0,halo.first);g.addColorStop(1,halo.second)
            return g
        }
        function mask(c,radius,stops){
            const g=c.createRadialGradient(halo.at.x,halo.at.y,0,halo.at.x,halo.at.y,radius)
            for(const [where,much] of stops)g.addColorStop(where,Qt.rgba(1,1,1,much))
            c.globalCompositeOperation="destination-in";c.globalAlpha=1;c.fillStyle=g;c.fillRect(-2,-2,width+4,height+4)
        }
        function outline(){return Outline.shape(halo.width,halo.height,halo.lie,halo.seam,halo.cut,halo.gap,halo.neck,halo.bend)}
    }
    Sheet {
        id:ground;x:Math.floor(halo.at.x)-40;y:Math.floor(halo.at.y)-40;width:80;height:80;opacity:.27
        onPaint:{
            const c=getContext("2d"),o=outline();c.reset();if(!o)return
            c.translate(-x+.5,-y+.5)
            Outline.whole(c,o)
            // The rings of the one card lie side by side: so does their light.
            if(o.s>.5){const g=c.createLinearGradient(halo.at.x-14,0,halo.at.x+14,0);g.addColorStop(0,halo.first);g.addColorStop(1,halo.second);c.fillStyle=g}
            else c.fillStyle=colours(c,o,24)
            c.fill()
            const g=c.createRadialGradient(halo.at.x,halo.at.y,0,halo.at.x,halo.at.y,22+16*halo.strength)
            for(const [where,much] of [[0,1],[.35,.72],[.7,.2],[1,0]])g.addColorStop(where,Qt.rgba(1,1,1,much))
            c.globalCompositeOperation="destination-in";c.fillStyle=g;c.fillRect(x-1,y-1,82,82)
        }
    }
    Sheet {
        id:edge;anchors.fill:parent
        onPaint:{
            const c=getContext("2d"),o=outline();c.reset();if(!o)return
            c.save();c.translate(.5,.5)
            Outline.whole(c,o);c.strokeStyle=colours(c,o,3)
            c.globalAlpha=.13;c.lineWidth=5;c.stroke()
            c.globalAlpha=.85;c.lineWidth=1.5;c.stroke()
            c.restore()
            mask(c,Math.max(width,height)*(.2+.52*Math.min(1,halo.strength)),[[0,1],[.22,.9],[.6,.58],[1,.42]])
        }
    }
}
