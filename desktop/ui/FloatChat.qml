import QtQuick
import QtQuick.Window

// A small chat over the page: private, of the voice channel or of the room. It is there
// only while no other field is in sight (Main.qml, openTalk). The window of an embedded
// player covers everything drawn in ours, so beside one this chat gets a window of its
// own. With a room the panel over the film answers there (VideoPanel.qml).
Item {
    id:chatter
    required property var shell
    property string key:""           // "voice", "room", "private" or nothing
    property int peer:-1
    readonly property bool open:key!==""
    readonly property bool secret:key==="private"
    readonly property bool apart:open&&!!shell.filmHere
    readonly property var talk:shell.talk
    readonly property var person:secret?talk.all?.find(p=>p.id===peer)??null:null
    readonly property color tone:secret?Theme.whisper:key==="room"?Theme.logoBlue:Theme.logoGreen
    readonly property bool active:open&&(own.active||!!Window.window?.active)
    readonly property alias typing:pane.typing
    // Nothing is left to talk to, or the small window answers in its cards.
    readonly property bool useless:open&&(shell.compact||(key==="room"?!shell.room.online:!talk.online||secret&&!person))
    onUselessChanged:if(useless)Qt.callLater(()=>{if(useless)close()})
    anchors.fill:parent

    // Where it was dragged to, else the lower right corner.
    property var placed:null
    property point at:Qt.point(0,0)
    readonly property int low:Math.min(400,Math.max(260,Math.round(height*.5)))
    readonly property int least:shell.navSize+6
    function fit(){
        if(!open||width<1||height<1)return
        const spot=placed??Qt.point(width-board.width-24,height-low-24)
        at=Qt.point(Math.round(Math.max(least,Math.min(width-board.width-6,spot.x))),
                    Math.round(Math.max(shell.headSize+5,Math.min(height-low-6,spot.y))))
    }
    onWidthChanged:fit()
    onHeightChanged:fit()

    function show(which,id){
        const fresh=!open,same=key===which&&peer===id
        leaving.stop()
        voice.openBeside(which==="private"?id:-1)
        if(!same){peer=id;key=which}
        fit()
        if(fresh){
            board.opacity=Theme.still?1:0;board.lift=Theme.still?0:-12;board.scale=Theme.still?1:.97
            if(!Theme.still)coming.restart()
        }else{board.opacity=1;board.lift=0;board.scale=1}
        if(apart)own.requestActivate()
        Qt.callLater(pane.type)
    }
    // Handed over, the conversation goes on in another field.
    function close(handed){
        if(!open)return
        const held=typing&&!handed
        coming.stop();leaving.stop();key="";peer=-1
        if(!handed)voice.openBeside(-1)
        if(held)shell.contentItem.forceActiveFocus()
    }
    // The cross and Esc let it fade, everything else takes it away at once.
    function dismiss(){if(Theme.still)close();else if(open)leaving.restart()}
    ParallelAnimation {
        id:coming
        NumberAnimation {target:board;property:"opacity";to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {target:board;property:"lift";to:0;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {target:board;property:"scale";to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    }
    SequentialAnimation {
        id:leaving
        ParallelAnimation {
            NumberAnimation {target:board;property:"opacity";to:0;duration:110;easing.type:Easing.InCubic}
            NumberAnimation {target:board;property:"lift";to:-8;duration:110;easing.type:Easing.InCubic}
        }
        ScriptAction {script:chatter.close()}
    }
    Window {
        id:own;objectName:"floatWindow";transientParent:chatter.Window.window;color:"transparent"
        flags:Qt.Tool|Qt.FramelessWindowHint|Qt.NoDropShadowWindowHint
        x:chatter.shell.x+chatter.at.x;y:chatter.shell.y+chatter.at.y;width:board.width;height:chatter.low
        visible:chatter.apart&&chatter.shell.foreground
        function openTalk(which,id){chatter.shell.openTalk(which,id)}
        function memberMenu(id){return chatter.shell.memberMenu(id)}
        function registerSearch(){}
        onClosing:e=>{e.accepted=false;chatter.dismiss()}
    }
    Rectangle {
        id:board;objectName:"floatChat"
        parent:chatter.apart?own.contentItem:chatter
        property real lift:0
        x:chatter.apart?0:chatter.at.x;y:chatter.apart?0:chatter.at.y;width:300;height:chatter.low
        visible:chatter.open;radius:14;color:Theme.card
        border.color:Qt.tint(Theme.edge,Qt.alpha(chatter.tone,.45))
        transform:Translate {y:board.lift}
        Accessible.role:Accessible.Dialog;Accessible.name:(chatter.secret?"私信，":"")+label.title
        Keys.onEscapePressed:chatter.dismiss()
        // Nothing falls through to the page.
        MouseArea {anchors.fill:parent;acceptedButtons:Qt.AllButtons;onWheel:w=>w.accepted=true;onPressed:board.forceActiveFocus()}
        Item {
            id:head;objectName:"floatHead";width:parent.width;height:44
            MouseArea {
                anchors.fill:parent;cursorShape:pressed?Qt.ClosedHandCursor:Qt.SizeAllCursor
                property point grip
                property point was
                property bool moved:false
                onPressed:m=>{grip=mapToGlobal(m.x,m.y);was=chatter.at;moved=false}
                onPositionChanged:m=>{
                    const now=mapToGlobal(m.x,m.y),dx=now.x-grip.x,dy=now.y-grip.y
                    if(!moved&&Math.hypot(dx,dy)<4)return
                    moved=true;chatter.placed=Qt.point(was.x+dx,was.y+dy);chatter.fit()
                }
                // What is kept is where it stands, not where the pointer went.
                onReleased:if(moved)chatter.placed=chatter.at
            }
            TalkName {id:label;x:12;y:9;room:board.width-x-46;talk:chatter.talk;key:chatter.key;peer:chatter.peer;nameId:"floatTitle"}
            Btn {objectName:"floatClose";x:parent.width-width-7;y:7;width:30;height:30;symbol:"close";size:15;ink:Theme.dim;tip:"关闭  Esc";onClicked:chatter.dismiss()}
            Rectangle {y:parent.height-1;x:1;width:parent.width-2;height:1;color:Theme.line}
        }
        TalkPane {
            id:pane;x:11;y:head.height;width:parent.width-22;height:parent.height-y-10
            shell:chatter.shell;key:chatter.key;sheet:board;ground:board.color;feedName:"floatFeed"
        }
    }
}
