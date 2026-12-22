import QtQuick
Item {
    id:face
    readonly property bool isMark:true
    required property string who
    required property string mark
    required property int slot
    required property real size
    readonly property real baseY:parent.height*.78-height
    readonly property real drift:flight*Math.min(parent.height*.40,size*6)
    property real flight:0
    property real lift:0
    property real action:1
    property real entry:Theme.still?1:0
    property real fade:1
    signal ended()
    height:size+20
    x:parent.width-14-width*(slot+1)-(mark==="🍅"?(1-action)*38:0)
    y:baseY-drift-lift
    opacity:entry*fade
    function start(){
        expiry.start()
        if(!Theme.still){entryMotion.start();move.start();action=0;effect.start()}
    }
    // If several clicks arrive together, only push earlier flights far enough
    // to keep their names clear. Empty space is filled by normal upward motion.
    function makeRoom(below){
        const offset=Math.max(drift+lift,below+height+5)
        if(offset>baseY){visible=false;ended();return offset}
        lift=offset-drift
        return offset
    }
    Behavior on lift {NumberAnimation{duration:Theme.still?0:185;easing.type:Easing.OutCubic}}
    Timer {id:expiry;interval:2200;onTriggered:exit.start()}
    NumberAnimation {id:entryMotion;target:face;property:"entry";to:1;duration:180;easing.type:Easing.OutCubic}
    NumberAnimation {id:move;target:face;property:"flight";to:1;duration:2620}
    NumberAnimation {id:effect;target:face;property:"action";to:1;duration:face.mark==="🍅"?480:620}
    NumberAnimation {id:exit;target:face;property:"fade";to:0;duration:Theme.still?0:420;easing.type:Easing.InCubic;onFinished:face.ended()}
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
            model:face.mark==="🍿"&&!Theme.still?5:0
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
