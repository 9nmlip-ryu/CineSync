import QtQuick

// A session card folded to 64 px: what it is, how it goes and the keys used
// most. A click anywhere opens it again.
Rectangle {
    id:bar
    required property var talk
    required property var room
    required property var time
    property bool movie:false        // the room card, or both in one
    property bool both:false
    property var art:({})
    property string film
    property var speaker:null
    property color tone:Theme.dim
    property string note             // replaces the second line
    property color noteInk:Theme.dim
    property bool timeless:false     // the page beside it shows the progress
    property real folded:0
    property real shade:1            // while two cards become one
    property bool bare:false         // no frame of its own then
    readonly property bool live:movie?!!room.online:!!talk.online
    readonly property bool playable:movie&&live&&!!time.ready
    signal unfold()
    visible:folded>0;enabled:folded>.5
    opacity:Math.min(1,2.2*folded)*shade
    radius:18;color:bare?"transparent":Theme.card;border.color:bare?"transparent":Theme.line;clip:true
    function clock(n){n=Math.max(0,Math.floor(n||0));return [Math.floor(n/3600),Math.floor(n/60)%60,n%60].map(x=>String(x).padStart(2,"0")).join(":")}
    Accessible.role:Accessible.Button;Accessible.name:title.text+"，展开卡片";Accessible.onPressAction:bar.unfold()
    MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:bar.unfold()}
    Item {
        anchors.fill:parent;opacity:2.2*bar.folded<1?0:Math.max(0,2*bar.folded-1)
        Rectangle {
            visible:!cover.visible;x:12;y:16;width:32;height:32;radius:10;color:bar.live?Theme.greenSoft:Theme.btn
            Icon {anchors.centerIn:parent;name:bar.movie?"film":"talk";size:18;tint:bar.live?Theme.green:Theme.dim}
        }
        Image {id:cover;visible:bar.movie&&bar.live&&status===Image.Ready;x:12;y:8;width:32;height:48
            source:bar.movie?bar.art?.poster||"":"";fillMode:Image.PreserveAspectCrop;asynchronous:true;sourceSize.height:144}
        Row {
            id:buttons;anchors.right:parent.right;anchors.rightMargin:8;y:16;spacing:8
            Btn {visible:bar.playable&&!bar.timeless&&!!bar.room.canControl;width:32;height:32;kind:"primary";size:15
                symbol:bar.time.playing?"pause":"play";tip:bar.time.playing?"暂停":"播放";onClicked:screening.toggle()}
            Btn {visible:(!bar.movie||bar.both)&&!!bar.talk.online;width:32;height:32;kind:bar.talk.mic?"normal":"danger"
                symbol:bar.talk.mic?"mic":"mute";tip:bar.talk.mic?"关闭麦克风":"打开麦克风"
                onClicked:if(bar.talk.guard)bar.unfold();else voice.setMic(!bar.talk.mic)}
            Btn {visible:(!bar.movie||bar.both)&&!!bar.talk.online;width:32;height:32;kind:bar.talk.deaf?"danger":"normal"
                symbol:bar.talk.deaf?"deaf":"head";tip:bar.talk.deaf?"开启耳机":"关闭耳机";onClicked:if(bar.talk.guard)bar.unfold();else voice.setDeaf(!bar.talk.deaf)}
            Btn {width:20;height:32;symbol:"down";size:16;ink:Theme.dim;tip:"展开卡片";onClicked:bar.unfold()}
        }
        Marquee {
            id:title;x:52;y:10;height:22;width:Math.max(0,buttons.x-60);font.pixelSize:15;font.bold:true
            text:!bar.live?(bar.movie?"未加入影厅":"未加入语音"):bar.movie?bar.film:bar.talk.room||""
        }
        Marquee {
            x:52;y:34;height:18;width:title.width;font.pixelSize:12
            color:bar.note&&bar.live?bar.noteInk:bar.live&&bar.speaker&&(!bar.movie||bar.both)?bar.tone:Theme.dim
            text:!bar.live?"点开卡片":bar.note?bar.note:
                bar.both?(bar.speaker?"● "+bar.speaker.name:bar.talk.room+" · "+(bar.talk.members?.length||0)+" 人在线"):
                bar.movie?(bar.time.ready?bar.clock(bar.time.position)+" / "+bar.clock(bar.time.duration):(bar.room.members?.length||0)+" 人在厅"):
                bar.speaker?"● "+bar.speaker.name+" 正在说话":(bar.talk.members?.length||0)+" 人在线"
        }
        Rectangle {
            visible:bar.playable&&!bar.timeless;x:14;y:60;width:parent.width-28;height:3;radius:1.5;color:Theme.line
            Rectangle {height:3;radius:1.5;color:Theme.accent;width:parent.width*Math.max(0,Math.min(1,bar.time.position/Math.max(1,bar.time.duration)))}
        }
    }
}
