import QtQuick

// The chat of the watch page. It serves the room and, by the key at the left of
// the field, the voice channel. Both sides keep their own field and place.
Item {
    id:hall
    required property var line       // RoomTalk
    property var talk:({})
    property var drafts:null         // of the voice page
    property real headY:-39          // where the search key stands
    property real side:14
    property string targetKey:line.inRoom?line.chatKey:""
    // Never into a private conversation: only the channel itself is offered.
    readonly property bool twoWay:line.inRoom&&!!talk.online&&!talk.guard&&!talk.syncOnly
    property bool voiceSide:false
    // A private chat beside the film. The cross behind the name leads back.
    property bool privateSide:false
    property var news:null           // NewsDesk
    readonly property bool whispers:privateSide&&!!talk.online&&(talk.peer??-1)>=0
    function leaveWhisper(){privateSide=false;voice.privateChat(-1)}
    // Opened again, it starts with the room.
    onVisibleChanged:if(!visible){voiceSide=false;privateSide=false}
    readonly property bool aimed:voiceSide&&twoWay
    readonly property var field:whispers?secret:aimed?below:composer
    readonly property bool typing:composer.input.activeFocus||below.input.activeFocus||secret.input.activeFocus
    function turn(keep){
        voiceSide=!aimed
        if(keep)field.input.forceActiveFocus()
    }
    property real way:aimed?1:0
    Behavior on way {enabled:!Theme.still&&hall.visible;NumberAnimation {duration:230;easing.type:Easing.OutCubic}}
    Btn {
        x:parent.width-width-14;y:hall.headY;symbol:"chatFind";tip:"查找聊天记录"
        // The search of the voice chat follows the open conversation of its page.
        visible:hall.whispers||!hall.aimed||(hall.talk.peer??-1)<0
        onClicked:hall.field.showHistory()
    }
    Item {
        anchors.fill:parent;visible:!hall.whispers&&(hall.way<1||!hall.aimed);opacity:1-hall.way;enabled:!hall.aimed
        Messages {
            id:roomFeed;x:hall.side-1-12*hall.way;y:0;width:parent.width-2*hall.side+2;height:Math.max(0,composer.y-8)
            entries:screening.messages;conversation:hall.line.chatKey;room:hall.line
        }
        Composer {
            id:composer;room:hall.line;feed:roomFeed;twoWay:hall.twoWay;news:(hall.talk.channelBadge||0)>0
            x:hall.side;y:parent.height-height-12;width:parent.width-2*hall.side
            placeholder:screening.info.chatCompatible===false?"请升级旧版成员或服务以启用互动":hall.twoWay?"发到影厅":"发送消息…";targetKey:hall.targetKey
            onSubmitted:roomFeed.positionViewAtEnd()
            onTurned:keep=>hall.turn(keep)
        }
    }
    Item {
        anchors.fill:parent;visible:!hall.whispers&&(hall.way>0||hall.aimed);opacity:hall.way;enabled:hall.aimed
        Messages {
            id:voiceFeed;x:hall.side-1+12*(1-hall.way);y:0;width:parent.width-2*hall.side+2;height:Math.max(0,below.y-8)
            entries:hall.talk.online?voice.channelMessages:[];conversation:hall.talk.channelTarget||""
            acts:(hall.talk.peer??-1)<0
        }
        Composer {
            id:below;feed:voiceFeed;channel:true;channelOnly:true;twoWay:true;voiceSide:true;news:hall.line.unread>0
            searchable:(hall.talk.peer??-1)<0
            x:hall.side;y:parent.height-height-12;width:parent.width-2*hall.side
            placeholder:"发到语音频道";store:hall.drafts;targetKey:hall.talk.online?hall.talk.channelTarget||"":""
            onSubmitted:voiceFeed.positionViewAtEnd()
            onTurned:keep=>hall.turn(keep)
        }
    }
    Item {
        anchors.fill:parent;visible:hall.whispers
        Messages {
            id:secretFeed;objectName:"hallWhisper";x:hall.side-1;y:0;width:parent.width-2*hall.side+2;height:Math.max(0,secret.y-8)
            entries:hall.whispers?voice.messages:[];conversation:hall.whispers?hall.talk.destination||"":""
        }
        Composer {
            id:secret;feed:secretFeed;channel:true
            x:hall.side;y:parent.height-height-12;width:parent.width-2*hall.side
            whisper:hall.whispers?hall.talk.all?.find(p=>p.id===hall.talk.peer)?.name||"私信":"";onWhisperEnded:hall.leaveWhisper()
            placeholder:"发私信";store:hall.drafts;targetKey:hall.whispers?hall.talk.destination||"":""
            onSubmitted:secretFeed.positionViewAtEnd()
        }
    }
    // Beside the film only private messages pop up: the channel has its card.
    MessageNote {
        id:secretNote;objectName:"hallNote";z:20;news:hall.news;keys:["private"];motion:!Theme.still
        x:hall.side;y:4;width:Math.min(320,parent.width-2*hall.side);allowed:hall.visible&&!hall.whispers
        onOpened:(key,peer)=>{stop();hall.Window.window?.openTalk(key,peer)}
        Connections {target:hall.news;function onArrived(key){if(key==="private"&&hall.visible&&hall.enabled)secretNote.start()}}
    }
}
