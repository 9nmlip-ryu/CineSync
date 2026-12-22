import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
Rectangle {
    id:box
    property var room:null
    property var feed:null
    property string refId:""
    property string quote:""
    readonly property string excerpt:room?room.replyQuote:quote
    readonly property bool local:!!room&&room.localMovie
    readonly property bool danmaku:local&&desk.interaction.danmaku
    readonly property bool emoji:local&&desk.interaction.emoji
    property bool channelOnly:false
    property bool channel:channelOnly
    property string targetKey
    property var drafts:({})
    property string previous:""
    property string placeholder:"发消息"
    property alias input:entry
    readonly property bool disconnected:!!room&&!room.inRoom
    readonly property bool hasText:!!entry.text.trim()
    readonly property int limit:channel?1000:500
    readonly property int bytesLeft:!channel&&hasText&&screening.info.mumble?
        screening.messageBudget(entry.text,room?.replyLine||"",excerpt,!!room?.floatLine):1000
    readonly property bool tooLong:entry.length>limit||bytesLeft<0
    property bool unsent:false
    readonly property bool images:channel||!screening.info.mumble
    signal submitted()
    implicitHeight:Math.max(40,Math.min(88,entry.contentHeight)+14)+quoteBar.height
    radius:10;color:Theme.field;border.color:entry.activeFocus?Theme.edge:Theme.stroke
    opacity:disconnected?.65:1
    function reply(row,text){refId=row.lineId;quote=(row.name+" · "+text).replace(/\s+/g," ").slice(0,140)}
    function cancelQuote(){
        if(room){room.replyLine="";room.replyQuote=""}
        else {refId="";quote=""}
    }
    function send(){
        if(!hasText||tooLong||disconnected||entry.inputMethodComposing)return
        if(room)room.chatDraft=entry.text
        const ok=channel?(refId?voice.replyTo(entry.text,refId,quote):voice.submit(entry.text,channelOnly)):
            room?room.submitLine():screening.sendLine(entry.text)
        if(!ok){
            if(feed)feed.failed={body:entry.text}
            unsent=true;entry.forceActiveFocus();return
        }
        if(feed)feed.failed=null
        cancelQuote()
        if(room)room.chatDraft=""
        entry.clear();entry.forceActiveFocus()
        if(feed){feed.follow=true;feed.positionViewAtEnd()}
        if(ok)submitted()
    }
    function discardFailed(){
        if(feed)feed.failed=null
        if(!unsent)return
        cancelQuote();entry.clear()
        if(room)room.chatDraft=""
    }
    function showHistory(){if(feed)feed.searchHistory()}
    Component.onCompleted:{
        registerSearch()
        if(feed)feed.composer=box
        if(room)entry.text=room.chatDraft
    }
    Connections {target:box.room;function onChatDraftChanged(){if(entry.text!==box.room.chatDraft)entry.text=box.room.chatDraft}}
    onTargetKeyChanged:{
        if(room){entry.text=room.chatDraft;return}
        if(previous)drafts[previous]=[entry.text,refId,quote]
        const d=targetKey?drafts[targetKey]:null
        previous=targetKey;entry.text=d?.[0]||"";refId=d?.[1]||"";quote=d?.[2]||""
    }
    onEmojiChanged:if(!emoji)interactMenu.close()
    onDanmakuChanged:if(!danmaku)options.close()
    Rectangle {
        id:quoteBar;width:parent.width;height:box.excerpt?34:0;clip:true;radius:8;color:Theme.btn
        Behavior on height {NumberAnimation{duration:Theme.motion;easing.type:Easing.OutCubic}}
        Txt {x:8;height:34;width:parent.width-48;text:"↪  "+box.excerpt;color:Theme.accent}
        Btn {anchors.right:parent.right;height:32;symbol:"close";onClicked:box.cancelQuote()}
    }
    readonly property var hostWindow:Window.window
    property var searchHost:null
    function registerSearch(){
        if(searchHost&&searchHost!==hostWindow)searchHost.registerSearch(box,false)
        searchHost=hostWindow&&typeof hostWindow.registerSearch==="function"?hostWindow:null
        if(searchHost)searchHost.registerSearch(box,!!feed&&visible&&enabled)
    }
    onFeedChanged:registerSearch()
    onHostWindowChanged:registerSearch()
    onVisibleChanged:registerSearch()
    onEnabledChanged:registerSearch()
    Component.onDestruction:if(searchHost)searchHost.registerSearch(box,false)
    Shortcut {sequence:"Ctrl+F";enabled:!box.searchHost&&box.visible&&box.enabled&&!!box.feed;onActivated:box.showHistory()}
    EmojiGrid {
        id:ordinary;view:box.feed
        onSelected:m=>{entry.insert(entry.cursorPosition,m);entry.forceActiveFocus()}
    }
    ChatPopup {
        id:interactMenu;view:box.feed;desiredWidth:384;desiredHeight:editMode?251:52
        property bool editMode:false
        onClosed:editMode=false
        ReactionStrip {page:box.room;visible:!interactMenu.editMode;width:parent.width;inlineEdit:true;onEdit:i=>{ed.slot=i;interactMenu.editMode=true}}
        Flickable {anchors.fill:parent;visible:interactMenu.editMode;clip:true;contentHeight:ed.height
            QuickMarks {id:ed;width:parent.width}}
    }
    InteractionOptions {
        id:options;parent:box.feed||box;x:6;y:Math.max(6,parent.height-height-6)
        width:Math.max(1,Math.min(360,parent.width-12));height:Math.max(1,Math.min(360,parent.height-12))
    }
    ChatPopup {
        id:editMenu;view:box.feed;desiredWidth:186;desiredHeight:174
        Flickable {
            anchors.fill:parent;clip:true;contentHeight:tools.height
            Column {
                id:tools;width:parent.width
                Btn {width:parent.width;text:"撤销";enabled:entry.canUndo;onClicked:{entry.undo();editMenu.close()}}
                Btn {width:parent.width;text:"剪切";enabled:!!entry.selectedText;onClicked:{entry.cut();editMenu.close()}}
                Btn {width:parent.width;text:"复制";enabled:!!entry.selectedText;onClicked:{entry.copy();editMenu.close()}}
                Btn {width:parent.width;text:"粘贴";onClicked:{if(!box.images||!desk.picture(box.channel,true,box.channelOnly))entry.paste();editMenu.close()}}
                Btn {width:parent.width;text:"全选";onClicked:{entry.selectAll();editMenu.close()}}
            }
        }
    }
    RowLayout {
        anchors.fill:parent;anchors.topMargin:quoteBar.height;anchors.leftMargin:8;anchors.rightMargin:5;spacing:2
        Item {
            visible:box.danmaku;Layout.preferredWidth:24;Layout.preferredHeight:24
            Rectangle {
                anchors.fill:parent;radius:7;border.color:box.room?.floatLine?Theme.accent:Theme.dim
                color:box.room?.floatLine?Theme.selected:"transparent"
                Txt {anchors.centerIn:parent;text:"弹";font.strikeout:!box.room?.floatLine;color:parent.border.color}
                MouseArea {
                    anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton
                    onClicked:m=>{if(m.button===Qt.RightButton)options.open();else box.room.floatLine=!box.room.floatLine}
                }
            }
        }
        Flickable {
            id:scroller;Layout.fillWidth:true;Layout.minimumWidth:10;Layout.fillHeight:true;clip:true
            contentHeight:entry.height;boundsBehavior:Flickable.StopAtBounds
            TextArea {
                id:entry;objectName:box.channel?"voiceMessage":"movieMessage"
                width:scroller.width;height:Math.max(scroller.height,contentHeight+12);padding:5
                verticalAlignment:TextEdit.AlignVCenter;wrapMode:TextEdit.WrapAnywhere
                readOnly:box.disconnected;selectByMouse:true;persistentSelection:true
                textFormat:TextEdit.PlainText;color:Theme.ink;font.pixelSize:14;placeholderTextColor:Theme.dim;background:null
                placeholderText:box.disconnected?"已断开，正在重连…":box.danmaku?(box.room.floatLine?"发消息，同时飘过画面":"发消息"):box.placeholder
                onTextChanged:{
                    if(inputMethodComposing)return
                    if(box.feed)box.feed.failed=null
                    box.unsent=false
                    if(box.room&&activeFocus&&box.room.chatDraft!==text)box.room.chatDraft=text
                }
                onCursorRectangleChanged:{
                    const y=cursorRectangle.y,h=cursorRectangle.height
                    if(y<scroller.contentY)scroller.contentY=y
                    else if(y+h>scroller.contentY+scroller.height)scroller.contentY=y+h-scroller.height
                }
                Keys.onPressed:e=>{
                    if(inputMethodComposing)return
                    if(box.images&&e.matches(StandardKey.Paste)&&desk.picture(box.channel,true,box.channelOnly))e.accepted=true
                    else if(e.key===Qt.Key_Return||e.key===Qt.Key_Enter){
                        if(e.modifiers&Qt.ShiftModifier){
                            if(selectedText)remove(selectionStart,selectionEnd)
                            insert(cursorPosition,"\n")
                        }else box.send()
                        e.accepted=true
                    }
                    else if(e.key===Qt.Key_Escape&&box.excerpt){box.cancelQuote();e.accepted=true}
                }
                TapHandler {acceptedButtons:Qt.RightButton;onTapped:editMenu.present(box.width/2,box.feed.height)}
            }
        }
        Btn {visible:box.emoji;implicitWidth:29;text:"🍿";tip:"互动表情";onClicked:interactMenu.present(box.width,box.feed.height)}
        Txt {
            visible:box.tooLong||(box.unsent&&!box.feed)||box.bytesLeft<100
            color:box.tooLong||box.unsent?Theme.dangerInk:Theme.dim
            font.pixelSize:12
            text:entry.length>box.limit?("超出 "+(entry.length-box.limit)+" 字"):box.bytesLeft<0?("超出 "+(-box.bytesLeft)+" B"):
                box.unsent?"未发出，请重试":("剩余 "+box.bytesLeft+" B")
        }
        Btn {implicitWidth:29;symbol:"chatSmile";tip:"插入表情";onClicked:ordinary.present(box.width,box.feed.height)}
        Btn {
            implicitWidth:30;visible:box.images||box.hasText;enabled:!box.disconnected&&!box.tooLong
            symbol:box.hasText?"send":"image";size:20;ink:box.hasText?Theme.accent:Theme.dim
            tip:box.hasText?"发送":"发送图片"
            onSymbolChanged:if(!Theme.still)swap.restart()
            NumberAnimation {id:swap;target:parent;property:"opacity";from:.32;to:1;duration:110}
            onClicked:if(box.hasText)box.send();else desk.picture(box.channel,false,box.channelOnly)
        }
    }
}
