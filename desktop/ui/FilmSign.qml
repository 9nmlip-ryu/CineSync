import QtQuick

// The name of the film below its poster. When somebody falls behind it turns over like
// a sign and names them, one at a time; when everybody is back it turns to the film.
Item {
    id:sign
    required property var talk
    required property var room
    property string film:""
    property string episode:""
    property var late:[]             // [{key,name,text}]
    property real size:22
    property real mid:1              // 1 centred, 0 at the left
    property bool motion:true
    property color amber:"#ffc066"
    signal opened()
    height:30
    // The one whose turn it is stays, wherever the list puts them, until the next one's turn.
    property string held:""
    readonly property var next:late.find(p=>p.key===held)||late[0]||null
    property var shown:null
    property string turned:""        // whom the side in front, or coming round, names
    readonly property string wanted:next?.key||""
    readonly property bool narrow:width<215
    Timer {interval:3200;repeat:true;running:sign.motion&&sign.visible&&sign.late.length>1;onTriggered:{
        const keys=sign.late.map(p=>p.key).sort()
        sign.held=keys[(keys.indexOf(sign.wanted)+1)%keys.length]
    }}
    Component.onCompleted:settle()
    onVisibleChanged:if(!visible)settle()
    function settle(){swing.stop();turn.angle=0;shown=next;turned=wanted}
    // Another number of the same person does not turn the sign.
    onNextChanged:{
        if(held!==wanted)Qt.callLater(()=>{if(sign.next)sign.held=sign.wanted})
        if(wanted===turned){if((shown?.key||"")===turned)shown=next;return}
        if(!motion||!visible){settle();return}
        if(!swing.running)swing.start()
    }
    SequentialAnimation {
        id:swing
        NumberAnimation {target:turn;property:"angle";to:90;duration:150;easing.type:Easing.InQuad}
        ScriptAction {script:{sign.shown=sign.next;sign.turned=sign.wanted;turn.angle=-90}}
        NumberAnimation {target:turn;property:"angle";to:0;duration:210;easing.type:Easing.OutCubic}
        onFinished:if(sign.wanted!==sign.turned)swing.start();else sign.shown=sign.next
    }
    Item {
        id:board
        readonly property real own:sign.shown?who.width:name.width+(tag.visible?tag.width+10:0)
        x:Math.max(0,(sign.width-own)/2)*sign.mid;width:own;height:parent.height
        transform:Rotation {id:turn;origin.x:board.width/2;origin.y:board.height/2;axis {x:1;y:0;z:0}}
        Marquee {
            id:name;objectName:"sheetFilmTitle";visible:!sign.shown;height:parent.height
            width:Math.min(Math.ceil(implicitWidth),sign.width-(tag.visible?tag.width+10:0))
            text:sign.film;font.bold:true;font.pixelSize:sign.size
        }
        Rectangle {
            id:tag;visible:!sign.shown&&!!sign.episode;x:name.width+10;anchors.verticalCenter:parent.verticalCenter
            width:number.implicitWidth+14;height:22;radius:7;color:Theme.bubble
            Txt {id:number;anchors.centerIn:parent;text:sign.episode;font.pixelSize:12;color:Theme.dim}
        }
        Row {
            id:who;objectName:"sheetLate";visible:!!sign.shown;height:parent.height;spacing:sign.narrow?6:8
            readonly property var person:(sign.room.members||[]).find(p=>String(p.uid)===sign.shown?.key)||({name:sign.shown?.name||""})
            Accessible.role:Accessible.Button;Accessible.name:(sign.shown?.name||"")+" "+(sign.shown?.text||"");Accessible.onPressAction:sign.opened()
            Item {
                visible:sign.width>=170;width:24;height:24;anchors.verticalCenter:parent.verticalCenter
                Portrait {anchors.centerIn:parent;scale:24/28;motion:false;member:Theme.roomIdentity(who.person,sign.room,sign.talk);talk:sign.talk}
            }
            Marquee {
                height:parent.height;font.bold:true;font.pixelSize:sign.narrow?15:17;text:sign.shown?.name||""
                width:Math.min(Math.ceil(implicitWidth),Math.max(30,sign.width-amount.implicitWidth-parent.spacing*2-(sign.width>=170?24:0)))
            }
            Txt {id:amount;height:parent.height;font.pixelSize:sign.narrow?12:14;color:sign.amber;text:sign.shown?.text||""}
        }
        MouseArea {anchors.fill:parent;enabled:!!sign.shown;cursorShape:Qt.PointingHandCursor;onClicked:sign.opened()}
    }
}
