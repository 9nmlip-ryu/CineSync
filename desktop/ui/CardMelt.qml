import QtQuick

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
    property color fill:Theme.card
    property color line:Theme.line
    property color first:Theme.green
    property color second:Theme.accent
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
    function ramp(a,b,n){const r=Math.max(0,Math.min(1,(n-a)/(b-a)));return r*r*(3-2*r)}
    onPaint:{
        const c=getContext("2d")
        c.reset()
        // `across` runs along the gap, `down` from the first card to the second.
        const across=(lie?height:width)-1,down=(lie?width:height)-1
        if(across<40||down<40||cut<=0)return
        const s=seam,r=Math.min(18,across/2),y1=cut-1,y2=cut+gap,mid=(y1+y2)/2,g=y2-y1
        const n=neck+(across/2-neck)*ramp(.06,.74,s)
        const f=(bend+(15-bend)*ramp(0,.2,s))*Math.min(1,n/11)
        const drop=n>across/2-1?2.2*Math.sin(Math.PI*Math.max(0,Math.min(1,(s-.7)/.28))):0
        const deep=across/2-n-drop
        c.translate(.5,.5)
        // Both axes change places on the home page.
        const move=(a,b)=>lie?c.moveTo(b,a):c.moveTo(a,b)
        const to=(a,b)=>lie?c.lineTo(b,a):c.lineTo(a,b)
        const corner=(a,b,x,y)=>lie?c.arcTo(b,a,y,x,r):c.arcTo(a,b,x,y,r)
        const curve=(a,b,p,q,x,y)=>lie?c.bezierCurveTo(b,a,q,p,y,x):c.bezierCurveTo(a,b,p,q,x,y)
        // One side of the gap, seen from the edge inwards. The other side is the
        // same turned by half a circle around the middle of the gap.
        function side(back,open){
            const X=a=>back?a:across-a,Y=b=>back?y1+y2-b:b
            if(deep>r+f){
                const from=Math.max(r,deep-f-34)
                if(open)move(X(from),Y(y1))
                else{to(X(0),Y(y1-r));corner(X(0),Y(y1),X(r),Y(y1))}
                to(X(deep-f),Y(y1))
                curve(X(deep-f*.35),Y(y1),X(deep),Y(mid-g*.28),X(deep),Y(mid))
                curve(X(deep),Y(mid+g*.28),X(deep-f*.35),Y(y2),X(deep-f),Y(y2))
                if(open)to(X(from),Y(y2))
                else{to(X(r),Y(y2));corner(X(0),Y(y2),X(0),Y(y2+r))}
                return
            }
            const a=r*1.25*Math.max(.55,Math.min(1,Math.abs(deep)/(r+f)))
            if(open)move(X(0),Y(y1-a));else to(X(0),Y(y1-a))
            curve(X(0),Y(y1-a*.35),X(deep),Y(mid-g*.5),X(deep),Y(mid))
            curve(X(deep),Y(mid+g*.5),X(0),Y(y2+a*.35),X(0),Y(y2+a))
        }
        function box(from,end){
            move(r,from);to(across-r,from);corner(across,from,across,from+r);to(across,end-r);corner(across,end,across-r,end)
            to(r,end);corner(0,end,0,end-r);to(0,from+r);corner(0,from,r,from);c.closePath()
        }
        c.beginPath()
        if(n<.5){box(0,y1);box(y2,down)}
        else{
            move(r,0);to(across-r,0);corner(across,0,across,r)
            side(false,false)
            to(across,down-r);corner(across,down,across-r,down)
            to(r,down);corner(0,down,0,down-r)
            side(true,false)
            to(0,r);corner(0,0,r,0);c.closePath()
        }
        c.fillStyle=fill;c.fill()
        const green=1-ramp(.1,.75,s)
        if(green>0){
            const tinted=Theme.mix(fill,first,.085)
            const wash=c.createLinearGradient(0,0,lie?y1:across,0)
            wash.addColorStop(0,Qt.alpha(fill,green));wash.addColorStop(1,Qt.alpha(tinted,green))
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
            c.beginPath();side(false,true);side(true,true);c.stroke()
        }
    }
}
