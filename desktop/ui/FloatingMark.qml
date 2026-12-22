import QtQuick
Item {
    id:face
    readonly property bool isMark:true
    required property string who
    required property string mark
    required property int slot
    required property var people
    property int copies:1
    readonly property bool group:people.length>=3
    readonly property real size:Math.max(28,Math.min(48,parent.height*.055))
    readonly property real col:Math.max(46,size*1.35)
    readonly property real anchorX:parent.width-26-col*(4-slot%4)
    readonly property real anchorY:parent.height*(slot>=4?.56:.70)
    property real startY:Theme.still?0:20
    property real drift:0
    property real gone:0
    property real action:1
    property real pulse:0
    property bool ending:false
    signal ended(var markItem)
    width:col;height:size+20
    x:anchorX-(mark==="🍅"?(1-action)*38:0)
    y:anchorY+startY-drift-gone
    opacity:Theme.still?1:Math.max(0,1-startY/20-gone/22)
    function start(){
        expiry.restart()
        if(!Theme.still){rise.start();move.start();play()}
    }
    function play(){
        if(mark==="🍿"&&copies!==1&&copies%3!==0)return
        action=0;effect.restart()
    }
    function repeatMark(){
        ++copies;expiry.restart()
        if(!Theme.still){pulse=1;beat.restart();play()}
    }
    function detach(key){
        people=people.filter(k=>k!==key)
        if(!people.length)retire()
    }
    function retire(){
        if(ending)return
        ending=true;expiry.stop();exit.duration=Theme.still?0:160;exit.restart()
    }
    Timer {id:expiry;interval:2200;onTriggered:{face.ending=true;exit.start()}}
    NumberAnimation {id:rise;target:face;property:"startY";to:0;duration:230;easing.type:Easing.OutCubic}
    NumberAnimation {id:move;target:face;property:"drift";to:34;duration:2600;easing.type:Easing.OutCubic}
    NumberAnimation {id:effect;target:face;property:"action";to:1;duration:face.mark==="🍅"?480:620}
    NumberAnimation {id:beat;target:face;property:"pulse";to:0;duration:Theme.motion;easing.type:Easing.OutCubic}
    NumberAnimation {id:exit;target:face;property:"gone";to:22;duration:Theme.still?0:420;easing.type:Easing.InCubic;onFinished:face.ended(face)}
    Item {
        width:parent.width;height:parent.height
        scale:face.group?1.35:1
        Behavior on scale {NumberAnimation{duration:Theme.still?0:230;easing.type:Easing.OutCubic}}
        Txt {
            id:icon
            readonly property real t:face.action
            readonly property real wave:Math.sin(t*6*Math.PI)*(1-t)
            anchors.horizontalCenter:parent.horizontalCenter
            anchors.horizontalCenterOffset:face.mark==="😱"?3*wave:0
            text:face.mark;font.pixelSize:face.size
            y:face.mark==="😭"?4*wave:face.mark==="🍅"?-20*Math.sin(t*Math.PI):0
            rotation:face.mark==="😂"?9*wave:0
            scale:1-face.startY*.02+(face.copies>1?face.pulse*.18:0)+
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
        Txt {visible:face.copies>1;anchors.right:parent.right;y:-4;text:"×"+face.copies;font.bold:true;color:"white";style:Text.Outline;styleColor:"black";scale:1+face.pulse*.35}
    }
    Txt {width:parent.width;y:face.size*(face.group?1.35:1)+8;text:face.people.length>1?face.people.length+" 人":face.who;horizontalAlignment:Text.AlignHCenter;font.pixelSize:12;color:"white";style:Text.Outline;styleColor:"black"}
}
