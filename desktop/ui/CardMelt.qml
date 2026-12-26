import QtQuick
import "CardOutline.js" as Outline

// The outline of the two session cards while they become one, or part again.
// One closed line, drawn from a single number: 0 two cards, 1 one card. The gap
// closes from the ring key towards both sides, and the last dent smooths out
// like a drop. Exists only on the way. At rest the cards draw themselves.
Canvas {
    id:melt
    property real seam:0            // 0…1
    property bool lie:false         // side by side instead of one above the other
    property real cut:0             // where the first card ends
    property real gap:14
    property real neck:11           // half width of the bridge under the rings; 0 without rings
    property real bend:11           // how far its corners reach
    property color fill:Theme.sheet
    property color line:Theme.line
    property color first:Theme.logoGreen
    property color second:Theme.logoBlue
    onSeamChanged:requestPaint()
    onLieChanged:requestPaint()
    onCutChanged:requestPaint()
    onNeckChanged:requestPaint()
    onWidthChanged:requestPaint()
    onHeightChanged:requestPaint()
    onFillChanged:requestPaint()
    onLineChanged:requestPaint()
    onFirstChanged:requestPaint()
    onSecondChanged:requestPaint()
    onPaint:{
        const c=getContext("2d"),ramp=Outline.ramp
        c.reset()
        const o=Outline.shape(width,height,lie,seam,cut,gap,neck,bend)
        if(!o)return
        const {s,across,y1,y2,g,n}=o
        c.translate(.5,.5)
        Outline.whole(c,o)
        c.fillStyle=fill;c.fill()
        const green=1-ramp(.1,.75,s)
        if(green>0){
            const wash=c.createLinearGradient(0,0,lie?y1:across,0)
            wash.addColorStop(0,Qt.alpha(first,0));wash.addColorStop(1,Qt.alpha(first,.085*green))
            c.save();c.clip();c.fillStyle=wash
            if(lie)c.fillRect(-1,-1,y1+1,across+2);else c.fillRect(-1,-1,across+2,y1+1)
            // Once the gap has closed the green ends softly, not at a line.
            const tail=g/2+150*ramp(.12,.6,s),steps=15
            for(let i=0;i<steps;i++){
                c.globalAlpha=Math.pow(1-(i+.5)/steps,1.6)*ramp(0,.3,s)+(i<steps*g/2/tail?1-ramp(0,.3,s):0)
                if(lie)c.fillRect(y1+tail*i/steps,-1,tail/steps,across+2);else c.fillRect(-1,y1+tail*i/steps,across+2,tail/steps)
            }
            c.restore()
        }
        c.strokeStyle=line;c.lineWidth=1;c.stroke()
        // A short light on the edges of the gap. It goes where the gap goes.
        const glow=n<.5?0:.95*Math.sin(Math.PI*ramp(0,.86,s))
        if(glow>.01){
            const light=lie?c.createLinearGradient(y1-5,0,y2+5,0):c.createLinearGradient(0,y1-5,0,y2+5)
            light.addColorStop(0,first);light.addColorStop(1,second)
            c.globalAlpha=glow;c.lineCap="round";c.lineWidth=1.8;c.strokeStyle=light
            c.beginPath();Outline.side(c,o,false,true);Outline.side(c,o,true,true);c.stroke()
        }
    }
}
