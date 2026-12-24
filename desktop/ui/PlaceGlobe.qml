import QtQuick
import CineSync.Frames 1.0
import "Land.js" as Land

// The dotted globe of the network card. It turns slowly, or turns to a place
// once, marks it and stands still. Modules may use it for their own pages.
Item {
    id:view
    property var place:null         // {name, longitude, latitude} in degrees
    property bool awake:true
    property real textEnd:0         // the dots fade in from here
    readonly property bool placed:!!place&&!!place.name&&isFinite(place.longitude)&&isFinite(place.latitude)&&
        Math.abs(place.longitude)<=180&&Math.abs(place.latitude)<=90
    readonly property bool settled:placed&&way===1
    readonly property bool live:awake&&visible&&!Theme.still&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    property real from:93
    property real path:0
    property real way:0             // of the turn to the place
    readonly property string goal:placed?[place.name,place.longitude,place.latitude].join():""
    function aim(seen){
        way=0
        if(!placed)return
        from=globe.longitude;path=((place.longitude-from)%360+540)%360-180
        if(!seen){way=1;globe.longitude=place.longitude}
    }
    property bool ready:false
    property bool used:visible      // the land is read when the globe is first seen
    onVisibleChanged:if(visible)used=true
    onGoalChanged:if(ready)aim(live)
    // Out of sight there is nothing to watch: it is simply there.
    onLiveChanged:if(ready&&!live&&placed&&!settled)aim(false)
    Component.onCompleted:{ready=true;aim(false)}
    DotGlobe {
        id:globe;objectName:"dotGlobe"
        anchors.fill:parent
        longitude:93
        color:Theme.day?"#4b4b4b":"#cecece"
        textEnd:view.textEnd
        land:view.used?Land.points:[]
        // Where DotGlobe::picture draws the place.
        readonly property point spot:{
            if(!view.placed)return Qt.point(0,0)
            const ease=(a,b,n)=>{const t=Math.max(0,Math.min(1,(n-a)/(b-a)));return t*t*(3-2*t)},rad=Math.PI/180
            const r=height*.424,cx=width-r-17*ease(431,478,width)-26*ease(478,613,width)+44*ease(431,332,width)
            const la=view.place.latitude*rad,d=(view.place.longitude-longitude)*rad,p=17*rad
            const along=Math.cos(la)*Math.cos(d),east=Math.cos(la)*Math.sin(d),up=Math.sin(la)
            const south=Math.sin(p)*along-Math.cos(p)*up,ct=Math.cos(-.19),st=Math.sin(-.19)
            return Qt.point(cx+r*(ct*east-st*south),height*.5+r*(ct*south+st*east))
        }
    }
    Timer {
        interval:view.placed?33:50;repeat:true
        running:view.live&&!view.settled
        property double last:0
        onRunningChanged:last=Date.now()
        onTriggered:{
            if(!view.placed){globe.longitude=(globe.longitude+4.9*interval/1000)%360;return}
            const now=Date.now();view.way=Math.min(1,view.way+Math.min(100,now-last)/1250);last=now
            globe.longitude=view.settled?view.place.longitude:view.from+view.path*view.way*view.way*(3-2*view.way)
        }
    }
    Item {
        objectName:"placeMark"
        x:globe.spot.x;y:globe.spot.y;visible:opacity>0;opacity:view.settled?1:0
        Behavior on opacity {enabled:view.live;NumberAnimation {duration:180}}
        Rectangle {anchors.centerIn:parent;width:20;height:20;radius:10;color:Theme.accent;opacity:.28}
        Rectangle {anchors.centerIn:parent;width:9;height:9;radius:5;color:Theme.accent;border.color:Theme.card;border.width:1.5}
        Rectangle {
            x:Math.max(6-parent.x,Math.min(-width/2,view.width-6-parent.x-width));y:parent.y>44?-height-15:15
            width:where.implicitWidth+18;height:25;radius:8;color:Theme.card;border.color:Theme.line
            Txt {id:where;anchors.centerIn:parent;text:view.placed?view.place.name:"";font.pixelSize:12}
        }
    }
}
