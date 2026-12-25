import QtQuick
import QtQuick.Window

// A chat that floats over the page: private, of the voice channel or of the room. Popups,
// unread numbers, faces and names open it, the page and its own chat stay as they are.
// The window of an embedded player covers everything drawn in ours, so while a film is
// shown inside the window this chat gets a small window of its own.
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
    readonly property string title:secret?person?.name||"":key==="room"?"影厅聊天":(talk.all?.length?talk.room:"")||"语音频道"
    readonly property color tone:secret?Theme.whisper:key==="room"?Theme.logoBlue:Theme.logoGreen
    // Not over the film alone; it is back when that ends.
    readonly property bool shown:open&&!shell.theaterOnly&&!shell.settingsShown
    readonly property bool active:shown&&(own.active||!!Window.window?.active)
    readonly property var chat:secret?privately:key==="room"?roomTalk:key==="voice"?channelTalk:null
    readonly property bool typing:chat?.item?.typing??false
    // The same conversation stands on the page, or there is nothing left to talk to.
    readonly property bool useless:open&&(shell.compact||shell.chatFixed(key,peer)||
        (key==="room"?!shell.room.online:!talk.online||secret&&!person))
    onUselessChanged:if(useless)Qt.callLater(()=>{if(useless)close()})
    anchors.fill:parent

    // Where it was dragged to, else the place that belongs to the page.
    property var placed:null
    property point at:Qt.point(0,0)
    readonly property int low:Math.min(400,Math.max(260,Math.round(height*.5)))
    readonly property int least:shell.compact?0:shell.navSize+6
    function fit(){
        if(!open||width<1||height<1)return
        const spot=placed??shell.floatSpot(board.width,low)
        at=Qt.point(Math.round(Math.max(least,Math.min(width-board.width-6,spot.x))),
                    Math.round(Math.max(shell.headSize+5,Math.min(height-low-6,spot.y))))
    }
    property int span:300
    function measure(){if(open)span=Math.max(240,Math.min(320,shell.floatSpan()));fit()}
    onWidthChanged:measure()
    onHeightChanged:measure()
    // The page may still be on its way.
    Timer {id:settled;interval:Theme.layoutMotion+120;onTriggered:chatter.measure()}
    function follow(){measure();if(open)settled.restart()}
    Connections {
        target:chatter.shell
        function onModeChanged(){chatter.follow()}
        function onPageChatChanged(){chatter.follow()}
        function onRoomOnlineChanged(){chatter.follow()}
    }

    function show(which,id){
        const fresh=!open,same=key===which&&peer===id
        leaving.stop()
        if(which==="private")voice.openBeside(id)
        if(!same){peer=id;key=which}
        note.stop()
        measure()
        if(fresh){
            board.opacity=Theme.still?1:0;board.lift=Theme.still?0:-12;board.scale=Theme.still?1:.97
            if(!Theme.still)coming.restart()
        }else{board.opacity=1;board.lift=0;board.scale=1}
        if(apart)own.requestActivate()
        Qt.callLater(()=>{chat?.item?.positionViewAtEnd();chat?.item?.type()})
    }
    function close(){
        if(!open)return
        const held=typing
        coming.stop();key="";peer=-1;voice.openBeside(-1)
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
    readonly property bool reads:active&&secret
    readonly property string readsWhat:reads?String(peer):""
    // Later, not at once: it changes what this is bound to.
    onReadsWhatChanged:Qt.callLater(()=>voice.readingBeside(chatter.reads))

    Window {
        id:own;objectName:"floatWindow";transientParent:chatter.Window.window;color:"transparent"
        flags:Qt.Tool|Qt.FramelessWindowHint|Qt.NoDropShadowWindowHint
        x:chatter.shell.x+chatter.at.x;y:chatter.shell.y+chatter.at.y;width:board.width;height:chatter.low
        visible:chatter.apart&&chatter.shown&&chatter.shell.foreground
        function openTalk(which,id){chatter.shell.openTalk(which,id)}
        function memberMenu(id){return chatter.shell.memberMenu(id)}
        function registerSearch(){}
        onClosing:e=>{e.accepted=false;chatter.dismiss()}
    }
    Rectangle {
        id:board;objectName:"floatChat"
        parent:chatter.apart?own.contentItem:chatter
        property real lift:0
        x:chatter.apart?0:chatter.at.x;y:chatter.apart?0:chatter.at.y;width:chatter.span;height:chatter.low
        visible:chatter.shown;radius:14;color:Theme.card
        border.color:Qt.tint(Theme.edge,Qt.alpha(chatter.tone,.45))
        transform:Translate {y:board.lift}
        Accessible.role:Accessible.Dialog;Accessible.name:(chatter.secret?"私信，":"")+chatter.title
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
            Rectangle {
                visible:chatter.secret;x:12;y:9;width:26;height:26;radius:13;color:Theme.avatarColor(chatter.person,chatter.talk)
                Txt {anchors.centerIn:parent;color:"white";font.pixelSize:text.length>1?10:12;text:Theme.avatarText(chatter.person,chatter.talk)}
            }
            Sign {visible:!chatter.secret;x:13;y:11;size:22;film:chatter.key==="room"}
            Txt {
                id:name;objectName:"floatTitle";x:chatter.secret?47:44;height:parent.height;text:chatter.title;font.pixelSize:14;font.bold:true;elide:Text.ElideRight
                width:Math.min(implicitWidth,parent.width-x-46-(tag.visible?tag.width+8:0))
            }
            Rectangle {
                id:tag;visible:chatter.secret;x:name.x+name.width+8;y:13;width:word.implicitWidth+12;height:18;radius:5;color:Qt.alpha(Theme.whisper,.18)
                Txt {id:word;anchors.centerIn:parent;font.pixelSize:11;text:"私信";color:Theme.whisper}
            }
            Btn {objectName:"floatClose";x:parent.width-width-7;y:7;width:30;height:30;symbol:"close";size:15;ink:Theme.dim;tip:"关闭  Esc";onClicked:chatter.dismiss()}
            Rectangle {y:parent.height-1;x:1;width:parent.width-2;height:1;color:Theme.line}
        }
        // Three of them, made when first needed: each keeps its own field and drafts.
        component Talk:Loader {
            property bool mine:false
            property bool wanted:false
            onMineChanged:if(mine)wanted=true
            x:11;y:head.height;width:parent.width-22;height:parent.height-y-10
            active:wanted;visible:mine;enabled:mine
        }
        Talk {
            id:privately;mine:chatter.secret
            sourceComponent:CardChat {
                objectName:privately.mine?"floatFeed":"";sheet:board;ground:board.color;shy:false;talk:chatter.talk;beside:true
                entries:privately.mine?voice.besideMessages:[];drafts:chatter.shell.voiceDrafts;hint:"私信给 "+chatter.title
            }
        }
        Talk {
            id:channelTalk;mine:chatter.key==="voice"
            sourceComponent:CardChat {
                objectName:channelTalk.mine?"floatFeed":"";sheet:board;ground:board.color;shy:false;talk:chatter.talk;channelOnly:true
                entries:channelTalk.mine?voice.channelMessages:[];drafts:chatter.shell.voiceDrafts;hint:"发到语音频道"
            }
        }
        Talk {
            id:roomTalk;mine:chatter.key==="room"
            sourceComponent:CardChat {
                objectName:roomTalk.mine?"floatFeed":"";sheet:board;ground:board.color;shy:false;talk:chatter.talk;line:chatter.shell.roomTalk
                entries:roomTalk.mine?screening.messages:[];hint:"发到影厅"
            }
        }
        // Over the chat of the watch page this stands where the private popups would.
        // Everywhere else the cards or the rail show them.
        MessageNote {
            id:note;objectName:"floatNote";z:20;news:chatter.shell.news;keys:["private"];motion:!Theme.still
            x:10;y:head.height+6;width:parent.width-20;allowed:chatter.shown&&chatter.shell.mode===2&&chatter.shell.pageChat==="room"
            onOpened:(which,id)=>{stop();chatter.shell.openTalk(which,id)}
            Connections {target:chatter.shell.news;function onArrived(which){if(which==="private"&&note.allowed)note.start()}}
        }
    }
}
