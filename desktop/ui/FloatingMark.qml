import QtQuick
Item {
    id:face;objectName:"floatingMark"
    readonly property bool isMark:true
    required property string who
    required property string mark
    required property int slot
    required property real size
    required property bool still
    required property int row
    required property real safeBottom
    property int delay:0
    property int side:1
    property real variation:.5
    property bool crowded:false
    property real fan:crowded?1:0
    Behavior on fan {NumberAnimation{duration:165;easing.type:Easing.OutCubic}}
    readonly property bool special:mark==="🍅"||mark==="🍿"
    // The clipped canvas reveals the icon first and its caption afterwards.
    // Only a still reaction needs to be placed fully inside the picture.
    readonly property real baseY:special?parent.height*.78-height:
        face.still?Math.max(0,parent.height-safeBottom-height):parent.height
    readonly property real rise:Math.min(parent.height*.24,height+size*(1.3-.25*row))
    readonly property real launchLeft:Math.max(0,1-flight*2.5)
    // Each of the six columns has a small launch area. Spread out quickly,
    // then drift back across the seat axis as the upward motion slows.
    readonly property real reach:Math.min(size*1.55,parent.width*.048)
    readonly property real arc:Math.sin(.36+flight*(4.8+variation*1.4))
    readonly property real sway:side*reach*((1-fan)*.78*arc+fan*(.72+.24*arc))
    readonly property real center:parent.width*(slot+.5)/6
    readonly property real drift:special?flight*Math.min(parent.height*.40,size*6):
        rise*(1-launchLeft*launchLeft)+flight*(1.13-.13*flight)*Math.min(parent.height*.43,size*7.6)
    property real flight:0
    property real lift:0
    property real action:1
    property real entry:face.still?1:0
    property real fade:1
    signal ended()
    height:size+20
    x:special?parent.width-14-width*(slot+1)-(mark==="🍅"?(1-action)*38:0):
        Math.max(0,Math.min(parent.width-width,center-width/2+(face.still?0:sway)))
    y:baseY-drift-lift
    opacity:entry*fade
    function start(){
        if(delay>0)launch.start()
        else beginFlight()
    }
    Timer {id:launch;interval:face.delay;onTriggered:face.beginFlight()}
    function beginFlight(){
        expiry.start()
        if(!face.still){entryMotion.start();move.start();action=0;effect.start()}
    }
    // Static reactions and software fallbacks keep their original stacking.
    function makeRoom(below){
        const offset=Math.max(drift+lift,below+height+5)
        if(offset>baseY){visible=false;ended();return offset}
        lift=offset-drift
        return offset
    }
    Behavior on lift {NumberAnimation{duration:face.still?0:185;easing.type:Easing.OutCubic}}
    readonly property int duration:special||face.still?2620:2160
    Timer {id:expiry;interval:face.duration-420;onTriggered:exit.start()}
    NumberAnimation {id:entryMotion;target:face;property:"entry";to:1;duration:180;easing.type:Easing.OutCubic}
    NumberAnimation {id:move;target:face;property:"flight";to:1;duration:face.duration}
    NumberAnimation {id:effect;target:face;property:"action";to:1;duration:face.mark==="🍅"?480:620}
    NumberAnimation {id:exit;target:face;property:"fade";to:0;duration:face.still?0:420;easing.type:Easing.InCubic;onFinished:face.ended()}
    Item {
        width:parent.width;height:parent.height
        Txt {
            id:icon
            readonly property real t:face.action
            readonly property real wave:Math.sin(t*6*Math.PI)*(1-t)
            anchors.horizontalCenter:parent.horizontalCenter
            anchors.horizontalCenterOffset:face.mark==="😱"?3*wave:0
            text:face.mark;font.pixelSize:face.size
            y:face.mark==="😭"?4*wave:face.mark==="🍅"?-20*Math.sin(t*Math.PI):0
            rotation:face.mark==="😂"?9*wave:0
            scale:.6+.4*face.entry+
                (face.mark==="👏"||face.mark==="❤️"?(face.mark==="👏"?.16:.14)*Math.abs(Math.sin(2*Math.PI*t)):
                face.mark==="😮"?.2*Math.sin(t*Math.PI):0)
            transform:Scale {origin.y:icon.height;yScale:face.mark==="🍅"?1-.2*Math.max(0,1-Math.abs(icon.t-.84)*7):1}
        }
        Repeater {
            model:face.mark==="🍿"&&!face.still?5:0
            Rectangle {
                required property int index
                width:5;height:5;radius:2;color:"white";opacity:1-face.action
                x:face.width/2+Math.cos(index*1.6)*face.action*face.size*.75
                y:face.size*.25-Math.sin(face.action*Math.PI)*(16+index*4)
            }
        }
    }
    Txt {width:parent.width;y:face.size+8;text:face.who;horizontalAlignment:Text.AlignHCenter;font.pixelSize:12;color:"white";style:Text.Outline;styleColor:"black"}
}
