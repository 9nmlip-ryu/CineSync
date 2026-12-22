import QtQuick

// The voice line at the size of the rail: green, two strokes, the same curve at
// any width up to the one in the card. `big` runs from the rail (0) to the card (1).
Canvas {
    id:line
    property real from:0
    property real span:width
    property real big:0
    property real loud:0
    property real clock:0
    property color ink:Theme.green
    renderStrategy:Canvas.Cooperative
    onClockChanged:if(visible)requestPaint()
    onSpanChanged:if(visible)requestPaint()
    onInkChanged:requestPaint()
    onVisibleChanged:if(visible)requestPaint()
    onPaint:{
        const g=getContext("2d"),sin=Math.sin,tau=2*Math.PI,n=48,cy=height/2,t=clock
        g.reset();g.clearRect(0,0,width,height)
        const calm=1.25+.45*big,reach=(9.5+24*big)*Math.pow(Math.max(0,loud),.8)
        const soft=x=>{x=Math.min(1,x);return x*x*(3-2*x)}
        g.lineCap="round";g.lineJoin="round";g.strokeStyle=ink
        for(const [lag,alpha,wide] of reach>.3?[[.5,.34,1.1],[0,1,1.75]]:[[0,1,1.75]]){
            g.globalAlpha=alpha;g.lineWidth=wide;g.beginPath()
            for(let i=0;i<=n;i++){
                const u=i/n,e=sin(Math.PI*u)
                const swell=soft(Math.min(u,1-u)/.24)*(.64*sin(tau*(1.15*u-t/3.6))+.36*sin(tau*(2.2*u+t/5.1)))
                const y=cy+calm*swell-reach*(1-.25*lag)*e*e*sin(8.6*u-t/.19+lag),x=from+1+(span-2)*u
                if(i)g.lineTo(x,y);else g.moveTo(x,y)
            }
            g.stroke()
        }
    }
}
