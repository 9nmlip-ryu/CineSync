import QtQuick
import QtQuick.Controls.Basic
import "Land.js" as Land

Item {
    id:net
    required property var provider
    required property bool awake
    required property bool simple
    signal open()
    // On its way between the home page and the side bar the card changes its size with
    // every frame. The drawing is only scaled then and made anew at the end.
    property bool moving:false
    // Beside the words on a wide card, below them on a tall one.
    readonly property real tall:{const n=Math.max(0,Math.min(1,(height/Math.max(1,width)-.62)/.42));return n<.5?4*n*n*n:1-Math.pow(2-2*n,3)/2}
    function between(a,b,t){return a+(b-a)*t}
    function smooth(a,b,n){const t=Math.max(0,Math.min(1,(n-a)/(b-a)));return t*t*(3-2*t)}
    readonly property real ball:Math.max(20,between(Math.min(height*.424,width*.36),Math.min(width*.44,(height-150)*.5),tall))
    readonly property real ballX:between(width-ball-17*smooth(431,478,width)-26*smooth(478,613,width)+44*smooth(431,332,width),width*.5,tall)
    readonly property real ballY:between(height*.5,96+ball+Math.max(0,height-96-100-2*ball)/2,tall)
    readonly property real fadeFrom:between(Math.min(pad+textWidth,width-90),-60,tall)
    readonly property bool dormant:!!provider?.dormant
    readonly property var activity:dormant?({}):(provider?.plugin?.railActivity||{})
    readonly property string status:dormant?"休眠":activity.state==="error"?"运行异常":
        activity.state==="busy"?"处理中":activity.state==="running"?"运行中":"状态未知"
    readonly property int pad:Math.max(14,Math.min(24,width*.055))
    readonly property int textWidth:simple?Math.max(0,width-2*pad):Math.max(120,width-pad-298)

    // The globe is a local illustration, independent of the provider state.
    // Land.js contains just the occupied cells on the atlas' equal-spaced
    // latitude bands. Restore the small sea dots on that same grid once.
    Canvas {
        id:globe
        // Round the ball only, a little larger for the dots at the limb.
        property real drawn:net.ball
        function fit(){if(!net.moving)drawn=net.ball}
        width:Math.ceil(2*drawn)+4;height:width
        x:net.ballX-width/2;y:net.ballY-height/2
        scale:net.ball/drawn
        Connections {target:net;function onBallChanged(){globe.fit()}function onMovingChanged(){globe.fit();globe.requestPaint()}function onFadeFromChanged(){if(!net.moving)globe.requestPaint()}}
        visible:!net.simple
        antialiasing:true
        property real longitude:93
        readonly property color pointColor:Theme.day?"#4b4b4b":"#cecece"
        property var sphere:null
        function makeSphere(){
            const rad=Math.PI/180,step=1.66,tau=2*Math.PI,land=Land.points
            const dots=[]
            let next=0
            for(let row=0;row<108;row++){
                const lat=(-89.2+row*step)*rad,co=Math.cos(lat),si=Math.sin(lat)
                const cells=Math.round(360/step*co)
                for(let j=0;j<cells;j++){
                    const lon=((j+.5)/cells-.5)*tau
                    const ground=next<land.length&&Math.abs(lat-land[next+1])<.0001&&Math.abs(lon-land[next])<.0001
                    if(ground)next+=2
                    dots.push(co*Math.cos(lon),co*Math.sin(lon),si,ground?1:0)
                }
            }
            return new Float32Array(dots)
        }
        onPointColorChanged:requestPaint()
        onVisibleChanged:if(visible)requestPaint()
        Timer {
            interval:50;repeat:true
            running:net.awake&&globe.visible&&!Theme.still&&globe.Window.visibility!==Window.Minimized
            onTriggered:{globe.longitude=(globe.longitude+4.9*interval/1000)%360;globe.requestPaint()}
        }
        onPaint:{
            if(!visible||width<2||height<2)return
            if(!sphere)sphere=makeSphere()
            const dots=sphere,ctx=getContext("2d")
            ctx.reset()
            const smooth=net.smooth,r=drawn,cx=width/2,cy=height/2,card=net.width-net.ballX+cx
            const fadeStart=net.fadeFrom-net.ballX+cx,fadeEnd=fadeStart+49
            const angle=longitude*Math.PI/180,ca=Math.cos(angle),sa=Math.sin(angle)
            const pitch=17*Math.PI/180,cb=Math.cos(pitch),sb=Math.sin(pitch)
            const ct=Math.cos(-.19),st=Math.sin(-.19)
            ctx.fillStyle=pointColor
            // Front-facing dots have more weight. A soft fade at the limb
            // gives the sphere depth without latitude/longitude lines.
            for(let i=0;i<dots.length;i+=4){
                const x=dots[i],y=dots[i+1],z=dots[i+2]
                const along=ca*x+sa*y,depth=along*cb+sb*z
                if(depth<.025)continue
                const east=ca*y-sa*x,south=sb*along-cb*z
                const xx=ct*east-st*south,yy=ct*south+st*east
                const px=cx+r*xx
                if(px<fadeStart||px>card)continue
                const py=cy+r*yy,land=dots[i+3]
                const shade=Math.max(0,Math.min(1,.52+.35*depth-.24*xx-.27*yy))
                const a=(land?1.09+.15*shade:.63+.10*shade)*(.53+.47*Math.sqrt(depth))
                const alpha=(land ? .49+.45*shade : .19+.19*shade)*smooth(.025,.235,depth)*smooth(fadeStart,fadeEnd,px)
                if(alpha<.02)continue
                ctx.globalAlpha=alpha
                if(land){
                    ctx.beginPath();ctx.arc(px,py,a,0,2*Math.PI);ctx.fill()
                }else{
                    ctx.fillRect(px-.85*a,py-.85*a,1.7*a,1.7*a)
                }
            }
            ctx.globalAlpha=1
        }
    }

    Txt {
        x:net.pad;y:net.simple?15:20;width:net.textWidth
        text:"网络代理";font.pixelSize:net.width>415?14:13
    }
    Txt {
        x:net.pad;y:net.simple?43:55;width:net.textWidth
        font.pixelSize:Math.max(20,Math.min(24,net.width*.053));font.bold:true
        text:net.status;color:net.activity.state==="error"?Theme.dangerInk:Theme.ink
    }
    Txt {
        id:details
        x:net.pad;y:net.simple?76:91;width:net.textWidth
        text:net.activity.detail||"";color:Theme.dim;font.pixelSize:13
        wrapMode:Text.Wrap;maximumLineCount:2;elide:Text.ElideRight
        HoverHandler {id:detailHover}
        ToolTip.visible:truncated&&detailHover.hovered
        ToolTip.text:details.text
    }
    Btn {
        x:net.pad;y:net.height-height-(net.simple?24:net.between(50,20,net.tall));width:119;height:40
        kind:"normal";symbol:"route";size:16;text:"打开网络代理"
        onClicked:net.open()
    }
}
