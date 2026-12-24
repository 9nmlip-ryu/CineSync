import QtQuick
import CineSync.Frames 1.0
import "Land.js" as Land

// The dotted globe of the network card. It turns slowly, or turns to a place once,
// marks it and stands still. With an origin as well it comes closer until both places
// fill the card and joins them. Modules may use it for their own pages.
Item {
    id:view
    property var place:null         // {name, longitude, latitude} in degrees
    property var origin:null        // the same, for the near end of the connection
    property bool awake:true
    property real textEnd:0         // the dots fade in from here
    readonly property bool placed:known(place)
    readonly property bool joined:placed&&known(origin)
    readonly property bool apart:joined&&(origin.longitude!==place.longitude||origin.latitude!==place.latitude)
    readonly property bool settled:placed&&way===1
    readonly property bool live:awake&&visible&&!Theme.still&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    // Where to come to rest. It follows the size of the card.
    readonly property var fitting:course()
    readonly property string goal:name()
    property var from:course()
    property var to:from
    property string held
    property real path:0
    property real way:1             // of the move between the two
    property real spin:93           // where the free globe has turned to
    readonly property bool far:to.zoom>1||from.zoom>1
    readonly property int span:far?2100:1250
    function known(p){
        return !!p&&!!p.name&&isFinite(p.longitude)&&isFinite(p.latitude)&&Math.abs(p.longitude)<=180&&Math.abs(p.latitude)<=90
    }
    function at(p){return Qt.point(p.longitude,p.latitude)}
    function name(){return [place,origin].map(p=>known(place)&&known(p)?[p.name,p.longitude,p.latitude].join():"").join("|")}
    function course(){
        if(known(place)&&known(origin))return globe.frame(Qt.size(width,height),textEnd,at(origin),at(place))
        return {longitude:known(place)?place.longitude:0,latitude:17,tilt:-.19,zoom:1,centred:0,grain:0,blend:0}
    }
    function ease(a,b,n){const t=Math.max(0,Math.min(1,(n-a)/(b-a)));return t*t*(3-2*t)}
    // Away from the old view first, then to the new one, so that a long way is not crossed close to the ground.
    function mix(a,b,out,into){return a*(1-ease(0,out,way))+b*ease(into,1,way)}
    function aim(seen){
        const now={longitude:globe.longitude,latitude:globe.latitude,tilt:globe.tilt,zoom:globe.zoom,centred:globe.centred,grain:globe.grain,blend:globe.blend}
        const next=course(),some=known(place)
        held=name();spin=now.longitude
        path=some?((next.longitude-now.longitude)%360+540)%360-180:0
        way=seen&&(some||now.zoom>1||now.latitude!==17)?0:1
        from=now;to=next
    }
    property bool ready:false
    property bool used:visible      // the land is read when the globe is first seen
    onVisibleChanged:if(visible)used=true
    onGoalChanged:if(ready&&name()!==held)aim(live)
    onFittingChanged:if(ready&&name()===held)to=fitting
    // Out of sight there is nothing to watch: it is simply there.
    onLiveChanged:if(ready&&!live)way=1
    Component.onCompleted:{ready=true;aim(false)}
    DotGlobe {
        id:globe;objectName:"dotGlobe"
        anchors.fill:parent
        readonly property bool arrived:view.way===1
        readonly property real turn:view.ease(0,view.far?.62:1,view.way)
        longitude:!view.placed?view.spin:arrived?view.to.longitude:view.from.longitude+view.path*turn
        latitude:arrived?view.to.latitude:view.from.latitude+(view.to.latitude-view.from.latitude)*turn
        tilt:arrived?view.to.tilt:view.from.tilt+(view.to.tilt-view.from.tilt)*turn
        zoom:arrived?view.to.zoom:Math.exp(view.mix(Math.log(view.from.zoom),Math.log(view.to.zoom),.5,.36))
        centred:arrived?view.to.centred:view.mix(view.from.centred,view.to.centred,.5,.36)
        blend:arrived?view.to.blend:view.from.blend*(1-view.ease(0,.2,view.way))+view.to.blend*view.ease(.7,.98,view.way)
        grain:view.way<.45&&view.from.grain>0?view.from.grain:view.to.grain
        color:Theme.day?"#4b4b4b":"#cecece"
        textEnd:view.textEnd
        land:view.used?Land.points:[]
    }
    Timer {
        interval:view.way<1?(view.far?16:33):50;repeat:true
        running:view.live&&!view.settled
        property double last:0
        onRunningChanged:last=Date.now()
        onTriggered:{
            const now=Date.now(),gone=Math.min(100,now-last);last=now
            if(!view.placed)view.spin=(view.spin+4.9*Math.min(gone,interval)/1000)%360
            if(view.way<1)view.way=Math.min(1,view.way+gone/view.span)
        }
    }
    // The line comes after the map, from the near end to the far one, and stays as one still picture.
    Loader {
        anchors.fill:parent;active:view.apart&&view.settled
        sourceComponent:Canvas {
            id:line;objectName:"placeLine"
            readonly property point a:marks.near
            readonly property point b:marks.far
            readonly property point peak:marks.peak
            readonly property color ink:Theme.accent
            property real drawn:view.live?0:1
            NumberAnimation on drawn {running:view.live;from:0;to:1;duration:420;easing.type:Easing.OutCubic}
            onDrawnChanged:requestPaint()
            onAChanged:requestPaint()
            onBChanged:requestPaint()
            onPeakChanged:requestPaint()
            onInkChanged:requestPaint()
            onPaint:{
                const c=getContext("2d"),t=drawn;c.reset()
                // The first part of a curve is a curve again.
                const p=Qt.point(a.x+(peak.x-a.x)*t,a.y+(peak.y-a.y)*t),q=Qt.point(peak.x+(b.x-peak.x)*t,peak.y+(b.y-peak.y)*t)
                c.beginPath();c.moveTo(a.x,a.y);c.quadraticCurveTo(p.x,p.y,p.x+(q.x-p.x)*t,p.y+(q.y-p.y)*t)
                c.strokeStyle=ink;c.lineWidth=2;c.lineCap="round";c.stroke()
            }
        }
    }
    Item {
        id:marks
        anchors.fill:parent;visible:view.settled;opacity:visible?1:0
        Behavior on opacity {enabled:view.live;NumberAnimation {duration:180}}
        readonly property point far:view.placed?spot(view.place):Qt.point(0,0)
        readonly property point near:view.apart?spot(view.origin):far
        function spot(p){return globe.spot(Qt.size(view.width,view.height),view.textEnd,view.at(p),view.to)}
        readonly property real across:Math.abs(far.x-near.x)
        readonly property real gap:Math.hypot(far.x-near.x,far.y-near.y)
        // Names go under the places and the line over them. Where the names would meet, one above, one below, line aside.
        readonly property bool steep:view.apart&&across<(farPin.wide+nearPin.wide)/2+8
        readonly property point peak:steep?Qt.point((near.x+far.x)/2+Math.max(14,gap*.3),(near.y+far.y)/2):
            Qt.point((near.x+far.x)/2,(near.y+far.y)/2-Math.max(14,gap*.3))
        PlacePin {
            id:nearPin;limit:view.width;objectName:"originMark";visible:view.apart
            x:marks.near.x;y:marks.near.y;name:view.joined?view.origin.name:"";ink:Theme.ink
            above:marks.steep&&marks.near.y<=marks.far.y
        }
        PlacePin {
            id:farPin;limit:view.width;objectName:"placeMark"
            x:marks.far.x;y:marks.far.y;name:view.placed?view.place.name:""
            above:view.apart?marks.steep&&marks.near.y>marks.far.y:y>44
        }
    }
    component PlacePin:Item {
        id:pin
        property string name
        property bool above
        property color ink:Theme.accent
        property real limit             // width of the card
        readonly property real wide:words.implicitWidth+18
        Rectangle {anchors.centerIn:parent;width:20;height:20;radius:10;color:pin.ink;opacity:.28}
        Rectangle {anchors.centerIn:parent;width:9;height:9;radius:5;color:pin.ink;border.color:Theme.card;border.width:1.5}
        Rectangle {
            x:Math.max(6-pin.x,Math.min(-width/2,pin.limit-6-pin.x-width));y:pin.above?-height-15:15
            width:pin.wide;height:25;radius:8;color:Theme.card;border.color:Theme.line
            Txt {id:words;anchors.centerIn:parent;text:pin.name;font.pixelSize:12}
        }
    }
}
