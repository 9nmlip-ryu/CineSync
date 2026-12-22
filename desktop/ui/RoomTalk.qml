import QtQuick

// The room's chat as far as it is not in the messages themselves: the draft, the
// quoted line and what is unread. One for the window, so the watch page and the
// cards write into the same field.
Item {
    id:line
    visible:false
    readonly property var info:screening.info
    readonly property var options:desk.interaction
    readonly property bool inRoom:!!info.online
    readonly property bool reconnecting:!inRoom&&(!!info.retrying||!!info.connecting&&info.reconnects>0)
    readonly property string chatKey:inRoom||reconnecting?"room/"+(info.me||""):""
    readonly property bool localMovie:Qt.platform.os==="windows"&&inRoom&&!webPlayer.selected&&!!screening.timeline.ready&&!!screening.interactionReady
    readonly property bool interactive:localMovie&&(options.danmaku||options.emoji)
    property string chatDraft:""
    property string replyLine:""
    property string replyQuote:""
    property bool floatLine:true
    // Whoever shows the messages in the foreground sets this. They count as read
    // once they stand still: while pages change, a chat can be there for a frame.
    property bool showing:false
    property bool reading:false
    onShowingChanged:{
        if(showing)settle.restart()
        else {settle.stop();reading=false}
    }
    Timer {id:settle;interval:300;onTriggered:line.reading=line.showing}
    property int unread:0
    signal came(var row)             // a new one that nobody has seen
    function submitLine(){
        if(!chatDraft.trim()||!screening.sendLine(chatDraft,replyLine,replyQuote,interactive&&options.danmaku&&floatLine))return false
        chatDraft="";replyLine="";replyQuote=""
        return true
    }
    function reply(row,text){
        replyLine=row.lineId;replyQuote=(row.name+" · "+text).replace(/\s+/g," ").slice(0,140)
    }
    onReadingChanged:if(reading)unread=0
    onInRoomChanged:if(!inRoom)unread=0
    onChatKeyChanged:{chatDraft="";replyLine="";replyQuote="";unread=0}
    Connections {
        target:screening
        function onLiveLine(msg){if(line.reading)line.unread=0;else if(!msg.mine){line.unread++;line.came(msg)}}
    }
}
