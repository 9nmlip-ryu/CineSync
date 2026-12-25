import QtQuick

// The voice sign of the rail. The ring stays; on connecting the three bars inside
// open into one line, and from then on that line follows the voices.
Canvas {
    id:sign
    property bool live:false
    property bool speaking:false
    property real loud:0
    property real clock:0
    property color off:Theme.bareOff
    property color on:Theme.logoGreen
    property bool lineless:false                 // the line of a card is on its way here
    property real opened:live?1:0
    property real voiced:live&&speaking&&opened===1?1:0
    Behavior on opened {enabled:!Theme.still;NumberAnimation {duration:400}}
    Behavior on voiced {enabled:!Theme.still;NumberAnimation {duration:220}}
    width:32;height:32
    renderStrategy:Canvas.Cooperative
    Accessible.ignored:true
    onOpenedChanged:requestPaint()
    onVoicedChanged:requestPaint()
    onClockChanged:if(visible&&opened>0)requestPaint()
    onOffChanged:requestPaint()
    onOnChanged:requestPaint()
    onLinelessChanged:requestPaint()
    onVisibleChanged:if(visible)requestPaint()
    onPaint:{
        const g=getContext("2d"),u=width/24,cy=height/2,X=v=>width/2+(v-12)*u
        const lerp=(a,b,v)=>a+(b-a)*v,ramp=(a,b,v)=>{v=Math.max(0,Math.min(1,(v-a)/(b-a)));return v*v*(3-2*v)}
        const c=opened,a=ramp(0,.5,c),b=ramp(.35,.8,c),w=ramp(.6,1,c),v=voiced
        g.reset();g.clearRect(0,0,width,height)
        g.strokeStyle=g.fillStyle=Theme.mix(off,on,ramp(0,.6,c))
        g.lineWidth=2.5*u;g.beginPath();g.arc(width/2,cy,9.3*u,0,7);g.stroke()
        if(b<1){
            [8.2,12,15.8].forEach((x,i)=>{
                const bw=lerp(2,4.3,b)*u,bh=lerp([5.6,10.6,7.2][i],1.5,a)*u,r=Math.min(bw,bh,u)/2
                g.beginPath();g.roundedRect(X(lerp(x,12+(i-1)*4.1,b))-bw/2,cy-bh/2,bw,bh,r,r);g.fill()
            })
            return
        }
        if(lineless)return
        // Without a voice the line still swings a little: a dead straight one would read as "no entry".
        g.lineWidth=1.6*u;g.lineCap=g.lineJoin="round";g.beginPath()
        for(let i=0;i<=60;i++){
            const p=i/60,e=Math.sin(Math.PI*p)**2,q=lerp(1.7,4.8*(.28+.72*v*Math.max(0,Math.min(1,loud))),v)
            const x=X(6.4+p*11.2),y=cy+w*e*q*u*(Math.sin(p*7-clock*lerp(2.2,8.5,v))*.75+Math.sin(p*12-clock*lerp(3,11,v))*.35)
            if(i)g.lineTo(x,y);else g.moveTo(x,y)
        }
        g.stroke()
    }
}
