import QtQuick
import CineSync.Frames 1.0

// The end of the start (opening.h): the main window takes over the resting sign. The &
// flies on a curve to the user's picture in the lower left corner and becomes it on
// landing, while the interface opens. Lives above everything, once per start.
Item {
    id:opening
    required property var shell
    required property Item stage            // everything of the window but its ground
    property Item goal:null                 // the picture; without one the & goes out in the corner
    property bool first:false               // icon, M and C are there as well
    property bool still:false
    property var paint:({})
    signal done()
    readonly property bool lands:!!goal&&goal.visible&&!shell.compact
    readonly property real letters:Math.max(36,Math.min(92,width/7.5,height/8))
    property point from:Qt.point(width/2+(first?1.02*letters:0),height/2)
    property point to:Qt.point(39,height-34)
    // 0..1 for the way, the landing and the interface.
    property real way:0
    property real gone:0                    // icon, M and C
    property real landing:0
    property real open:0
    function spot(t){
        // Leaves to the left, rises a little and drops into the corner.
        const x=from.x+(to.x-from.x)*.64,y=from.y-height*.05,u=1-t
        return Qt.point(u*u*from.x+2*u*t*x+t*t*to.x,u*u*from.y+2*u*t*y+t*t*to.y)
    }
    property bool flying:false              // from here on it is the picture of this window
    function play(){
        flying=true
        if(!still&&lands)goal.opacity=0
        if(still){fade.start();return}
        if(lands){
            // The rail is still a little to the left.
            const p=goal.mapToItem(opening,goal.width/2,goal.height/2)
            to=Qt.point(p.x+18*shell.arrives(0),p.y)
        }
        flight.start()
    }
    Component.onCompleted:stage.opacity=still?0:.004     // drawn once unseen, so that opening it costs nothing
    Component.onDestruction:{stage.opacity=1;shell.unfold=1;if(goal){goal.opacity=1;goal.arrival=1}}
    onOpenChanged:{stage.opacity=Math.max(.004,Math.min(1,open/.7));shell.unfold=open}
    onLandingChanged:if(lands){goal.opacity=Math.min(1,landing/.4);goal.arrival=.5+.5*landing}
    component Part:LogoPicture {
        width:opening.letters*(part==="round"?5.6:1.6);height:opening.letters*1.9;letters:opening.letters
        green:opening.paint.green;blue:opening.paint.blue;blend:opening.paint.blend;ink:opening.paint.ink
    }
    // Until then the running one, see opening.cpp: a round never breaks off.
    RunningSign {id:running;objectName:"openingRunning";anchors.fill:parent;visible:live&&!opening.flying}
    Part {
        part:"round";visible:opening.first&&opacity>0&&!running.visible
        anchors.centerIn:parent;opacity:1-opening.gone;scale:1-.06*opening.gone
    }
    // The ring that opens around the picture as the & arrives.
    Rectangle {
        visible:opening.lands&&opening.landing>0&&opening.landing<1
        x:opening.to.x-width/2;y:opening.to.y-height/2
        width:36+30*opening.landing;height:width;radius:width/2
        color:"transparent";border.width:2;border.color:opening.paint.green||"transparent";opacity:.7*(1-opening.landing)
    }
    Part {
        readonly property point at:opening.spot(opening.way)
        objectName:"openingSign";part:"sign";mipmap:true;visible:!running.visible
        x:at.x-width/2;y:at.y-height/2
        scale:1+(24/opening.letters-1)*opening.way
        opacity:1-(opening.lands?Math.min(1,opening.landing/.35):Math.max(0,(opening.way-.8)/.2))
    }
    SequentialAnimation {
        id:flight
        ParallelAnimation {
            NumberAnimation {target:opening;property:"gone";from:0;to:1;duration:opening.first?200:0;easing.type:Easing.OutCubic}
            PauseAnimation {duration:opening.first?120:0}
        }
        ParallelAnimation {
            NumberAnimation {target:opening;property:"way";from:0;to:1;duration:680;easing.type:Easing.BezierSpline;easing.bezierCurve:[.6,0,.1,1,1,1]}
            SequentialAnimation {PauseAnimation {duration:220}NumberAnimation {target:opening;property:"open";from:0;to:1;duration:480;easing.type:Easing.OutCubic}}
            SequentialAnimation {PauseAnimation {duration:430}NumberAnimation {target:opening;property:"landing";from:0;to:1;duration:340;easing.type:Easing.OutCubic}}
        }
        ScriptAction {script:opening.done()}
    }
    SequentialAnimation {
        id:fade
        ParallelAnimation {
            NumberAnimation {target:opening;property:"opacity";to:0;duration:160}
            NumberAnimation {target:opening.stage;property:"opacity";to:1;duration:160}
        }
        ScriptAction {script:opening.done()}
    }
}
