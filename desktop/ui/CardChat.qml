pragma ComponentBehavior: Bound
import QtQuick
import "Links.js" as Links

// The last messages of the current conversation and a field to answer in,
// sized for a card.
Item {
    id:chat
    required property var talk
    property var entries:[]
    property var line:null           // RoomTalk, when it is the room's chat
    property bool beside:false       // the private conversation of the floating window
    property bool shy:true
    property bool channelOnly:false  // the voice channel, whatever conversation is open
    property var drafts:null
    property bool twoWay:false
    property bool news:false
    property string hint:"回复…"
    property color ground:Theme.card
    property Item sheet:chat         // the card, for the pickers
    signal turned(bool keep)
    property string whisper:""       // whom it writes to, in a private chat
    signal whisperEnded()
    signal submitted()
    function writer(name){
        if(!talk.online||talk.syncOnly)return -1
        const all=(talk.all||[]).filter(u=>u.name===name)
        return all.length===1&&all[0].id!==talk.session?all[0].id:-1
    }
    readonly property var host:Window.window
    component Person:Item {
        property int who:-1
        anchors.fill:parent;visible:who>=0
        HoverHandler {cursorShape:Qt.PointingHandCursor}
        TapHandler {gesturePolicy:TapHandler.ReleaseWithinBounds;onTapped:if(typeof chat.host?.openTalk==="function")chat.host.openTalk("private",parent.who)}
        TapHandler {acceptedButtons:Qt.RightButton;gesturePolicy:TapHandler.ReleaseWithinBounds;onTapped:if(typeof chat.host?.memberMenu==="function")chat.host.memberMenu(parent.who)}
    }
    readonly property bool composing:entry.input.inputMethodComposing
    readonly property bool typing:entry.input.activeFocus||entry.popping
    readonly property bool holds:entry.hasText
    function type(){entry.input.forceActiveFocus()}
    // What the field expects of the list it belongs to.
    property var composer:null
    property var failed:null
    property bool follow:true
    function positionViewAtEnd(){feed.positionViewAtBeginning()}
    function searchHistory(){}
    ActivityGroup {id:grouped;entries:chat.entries}
    ListView {
        id:feed
        anchors {left:parent.left;right:parent.right;top:parent.top;bottom:entry.top;bottomMargin:10}
        readonly property real veil:Math.min(76,.26*height)
        clip:true;boundsBehavior:Flickable.StopAtBounds;spacing:0
        // The newest stands at the bottom, right above the field.
        verticalLayoutDirection:ListView.BottomToTop
        model:StableRows {id:lines;keyField:"lineId";entries:grouped.rows.slice(-40).reverse()}
        add:Transition {
            enabled:!Theme.still&&feed.count>1
            NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        }
        addDisplaced:Transition {NumberAnimation {property:"y";duration:Theme.motion;easing.type:Easing.OutCubic}}
        Txt {visible:!feed.count;anchors.centerIn:parent;text:"还没有消息";color:Theme.dim;font.pixelSize:13}
        delegate:Loader {
            id:line
            required property string rowKey
            required property int index
            readonly property var words:lines.byKey[rowKey]||({})
            readonly property var above:lines.entries[index+1]||null
            readonly property bool mine:!!words.mine
            readonly property bool joined:!!above&&!above.system&&above.name===words.name&&!!above.mine===mine&&above.stamp===words.stamp
            readonly property var person:chat.talk.all?.find(u=>u.name===words.name)||words
            readonly property int head:joined?4:29
            readonly property int writer:mine||words.system?-1:chat.writer(words.name)
            width:ListView.view.width
            // The older ones step back towards the top.
            readonly property real low:y+height-feed.contentY
            opacity:Math.max(0,Math.min(1,(low-8)/Math.max(1,feed.veil-8)))
            sourceComponent: line.words.system ? statusRow : messageRow
            Component {
                id:statusRow
                ChannelNotice {entry:line.words;view:feed;compact:true}
            }
            Component {
                id:messageRow
                Item {
                    implicitHeight:line.head+bubble.height
                    Txt {
                        visible:!line.joined;y:8;x:line.mine?parent.width-width:32;font.pixelSize:11;color:Theme.dim
                        width:Math.min(implicitWidth,parent.width-32);text:line.mine?line.words.stamp||"":(line.words.name||"")+"  "+(line.words.stamp||"")
                        Person {who:line.writer}
                    }
                    Rectangle {
                        visible:!line.joined&&!line.mine;y:10;width:24;height:24;radius:12;color:Theme.avatarColor(line.person,chat.talk)
                        Txt {anchors.centerIn:parent;color:"#fff";text:Theme.avatarText(line.person,chat.talk);font.pixelSize:text.length>1?9:12}
                        Person {who:line.writer}
                    }
                    Rectangle {
                        id:bubble;y:line.head;radius:10;color:line.mine?Theme.selected:Theme.bubble
                        width:Math.min(parent.width-32,(picture.visible?88:Math.ceil(content.implicitWidth))+22);height:(picture.visible?picture.height:content.height)+11
                        x:line.mine?parent.width-width:32
                        Txt {id:content;visible:!picture.visible;x:11;y:5;width:bubble.width-22;wrapMode:Text.WrapAnywhere;elide:Text.ElideNone;lineHeight:1;font.pixelSize:13
                            readonly property string said:line.words.text||line.words.body||""
                            readonly property bool linked:Links.has(said)
                            text:linked?Links.rich(said,Theme.accent):said;textFormat:linked?Text.RichText:Text.PlainText
                            onLinkActivated:url=>{if(Links.allowed(url))Qt.openUrlExternally(url)}
                            HoverHandler {enabled:content.linked&&!!content.hoveredLink;cursorShape:Qt.PointingHandCursor}
                        }
                        Image {id:picture;visible:!!line.words.image;x:11;y:5;width:88;height:visible?60:0;fillMode:Image.PreserveAspectFit;sourceSize.width:176
                            source:line.words.image?"data:image/jpeg;base64,"+line.words.image:""
                            MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:desk.viewPicture(line.words.image)}}
                    }
                }
            }
        }
    }
    Rectangle {
        anchors.top:feed.top;x:-6;width:parent.width+12;height:Math.min(34,feed.veil);visible:feed.contentHeight>feed.height
        gradient:Gradient {GradientStop {position:0;color:chat.ground}GradientStop {position:1;color:Qt.alpha(chat.ground,0)}}
    }
    Rectangle {
        visible:!!chat.failed;anchors.bottom:entry.top;anchors.bottomMargin:4;width:parent.width;height:26;radius:8;color:Theme.btn
        Txt {x:10;height:26;width:parent.width-64;text:"没发出去，内容还在";font.pixelSize:12;color:Theme.dangerInk}
        Btn {anchors.right:parent.right;height:26;text:"重发";pixels:12;ink:Theme.accent;onClicked:entry.send()}
    }
    Composer {
        id:entry;objectName:"cardMessage";sheet:chat.sheet;anchors.bottom:parent.bottom;width:parent.width
        least:chat.shy?36:40;shy:chat.shy;searchable:false;feed:chat;room:chat.line;channel:!chat.line;channelOnly:chat.channelOnly;beside:chat.beside
        enabled:!!chat.line||chat.channelOnly||chat.beside||chat.talk.peer!==-2
        twoWay:chat.twoWay;voiceSide:!chat.line;news:chat.news;placeholder:chat.hint;store:chat.line?null:chat.drafts
        targetKey:chat.line?(chat.line.inRoom?chat.line.chatKey:""):!chat.talk.online?"":chat.beside?chat.talk.besideTarget||"":
            chat.channelOnly||(chat.talk.peer??-1)<0?chat.talk.channelTarget||"":chat.talk.destination||""
        whisper:chat.whisper;onWhisperEnded:chat.whisperEnded()
        onSubmitted:chat.submitted()
        onTurned:keep=>chat.turned(keep)
    }
}
