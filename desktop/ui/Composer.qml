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
    property bool beside:false       // the private conversation of the floating window
    // A field that serves two conversations has a key for the other one.
    property bool twoWay:false
    property bool voiceSide:false
    property bool news:false
    signal turned(bool keep)         // keep: go on typing in the other field
    // Whom a private field writes to. The cross behind the name leaves it again.
    property string whisper:""
    signal whisperEnded()
    // On a card the tools come with the pointer, the focus or some text.
    property bool shy:false
    // In a narrow field the text and the send key come first. The other keys take
    // what is left, and with nothing written yet nearly all of it.
    readonly property real inside:width-13-(whisper?whom.width+5:0)-(warning.visible?Math.ceil(warning.implicitWidth)+2:0)
    readonly property bool aimBrief:twoWay&&inside<190
    readonly property real spare:inside-(twoWay?(aimBrief?30:62)+2:0)-(hasText?72:16)
    readonly property bool fitsPlus:spare>=31
    readonly property bool fitsMarks:hasText||spare>=(fitsPlus?31:0)+32
    readonly property bool fitsFloat:spare>=(fitsPlus?31:0)+(emoji||hasText?32:0)+26
    readonly property bool popping:[ordinary,adding,interactMenu,editMenu,options].some(l=>!!l.item?.visible)
    readonly property bool tools:!shy||over.hovered||entry.activeFocus||hasText||popping
    HoverHandler {id:over}
    // What the pickers open over: the messages, or on a card the whole card, whose
    // list may be lower than they are.
    property Item sheet:feed
    function lift(picker,x){
        const layer=picker.need()
        if(sheet===feed)layer.present(x,feed.height)
        else {const at=box.mapToItem(sheet,x,0);layer.present(at.x,at.y)}
    }
    // Ctrl+F of the window finds this conversation.
    property bool searchable:true
    // Drafts shared with the same conversation elsewhere: {key:[text,refId,quote]}.
    property var store:null
    property bool restoring:false
    function keep(){if(store&&targetKey&&!room&&!restoring)store[targetKey]=[entry.text,refId,quote]}
    function restore(){
        if(!store||room)return
        const d=targetKey?store[targetKey]:null
        restoring=true;entry.text=d?.[0]||"";refId=d?.[1]||"";quote=d?.[2]||"";restoring=false
    }
    onRefIdChanged:keep()
    onQuoteChanged:keep()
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
    property int least:40
    signal submitted()
    implicitHeight:Math.max(least,Math.min(88,entry.contentHeight)+14)+quoteBar.height
    radius:10;color:Theme.field;border.color:entry.activeFocus?whisper||beside?Theme.whisper:Theme.edge:Theme.stroke
    opacity:disconnected?.65:1
    function reply(row,text){refId=row.lineId;quote=(row.name+" · "+text).replace(/\s+/g," ").slice(0,140)}
    function cancelQuote(){
        if(room){room.replyLine="";room.replyQuote=""}
        else {refId="";quote=""}
    }
    function send(){
        if(!hasText||tooLong||disconnected||entry.inputMethodComposing)return
        if(room)room.chatDraft=entry.text
        const ok=beside?voice.submitBeside(entry.text,refId,quote):channel?(refId?voice.replyTo(entry.text,refId,quote,channelOnly):voice.submit(entry.text,channelOnly)):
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
        else restore()
    }
    Connections {target:box.room;function onChatDraftChanged(){if(entry.text!==box.room.chatDraft)entry.text=box.room.chatDraft}}
    onTargetKeyChanged:{
        if(room){entry.text=room.chatDraft;return}
        if(store){previous=targetKey;restore();return}
        if(previous)drafts[previous]=[entry.text,refId,quote]
        const d=targetKey?drafts[targetKey]:null
        previous=targetKey;entry.text=d?.[0]||"";refId=d?.[1]||"";quote=d?.[2]||""
    }
    onEmojiChanged:if(!emoji)interactMenu.item?.close()
    onDanmakuChanged:if(!danmaku)options.item?.close()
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
        if(searchHost)searchHost.registerSearch(box,!!feed&&searchable&&visible&&enabled)
    }
    onFeedChanged:registerSearch()
    onHostWindowChanged:registerSearch()
    onVisibleChanged:{registerSearch();if(visible)restore()}
    onSearchableChanged:registerSearch()
    onStoreChanged:restore()
    onEnabledChanged:registerSearch()
    Component.onDestruction:if(searchHost)searchHost.registerSearch(box,false)
    Shortcut {sequence:"Ctrl+F";enabled:!box.searchHost&&box.searchable&&box.visible&&box.enabled&&!!box.feed;onActivated:box.showHistory()}
    Later {
        id:ordinary;owner:box
        EmojiGrid {
            view:box.sheet
            onSelected:m=>{entry.insert(entry.cursorPosition,m);entry.forceActiveFocus()}
        }
    }
    Later {
        id:adding;owner:box
        ChatPopup {
            id:addLayer;objectName:"addMenu";view:box.sheet;desiredWidth:140;desiredHeight:box.images?80:44
            Column {
                width:parent.width
                Btn {objectName:"addEmoji";width:parent.width;height:36;alignLeft:true;symbol:"chatSmile";size:17;text:"表情";onClicked:{addLayer.close();box.lift(ordinary,plus.x+plus.width/2)}}
                Btn {objectName:"addPicture";visible:box.images;width:parent.width;height:36;alignLeft:true;symbol:"image";size:17;text:"图片";onClicked:{addLayer.close();desk.picture(box.channel,false,box.channelOnly,box.beside)}}
            }
        }
    }
    Later {
        id:interactMenu;owner:box
        ChatPopup {
            id:interactLayer;view:box.sheet;desiredWidth:384;desiredHeight:editMode?251:52
            property bool editMode:false
            onClosed:editMode=false
            ReactionStrip {page:box.room;visible:!interactLayer.editMode;width:parent.width;inlineEdit:true;onEdit:i=>{ed.slot=i;interactLayer.editMode=true}}
            Flickable {anchors.fill:parent;visible:interactLayer.editMode;clip:true;contentHeight:ed.height
                QuickMarks {id:ed;width:parent.width}}
        }
    }
    Later {
        id:options;owner:box
        InteractionOptions {
            parent:box.sheet||box;x:6;y:Math.max(6,parent.height-height-6)
            width:Math.max(1,Math.min(360,parent.width-12));height:Math.max(1,Math.min(360,parent.height-12))
        }
    }
    Later {
        id:editMenu;owner:box
        ChatPopup {
            id:editLayer;view:box.sheet;desiredWidth:186;desiredHeight:174
            Flickable {
                anchors.fill:parent;clip:true;contentHeight:editKeys.height
                Column {
                    id:editKeys;width:parent.width
                    Btn {width:parent.width;text:"撤销";enabled:entry.canUndo;onClicked:{entry.undo();editLayer.close()}}
                    Btn {width:parent.width;text:"剪切";enabled:!!entry.selectedText;onClicked:{entry.cut();editLayer.close()}}
                    Btn {width:parent.width;text:"复制";enabled:!!entry.selectedText;onClicked:{entry.copy();editLayer.close()}}
                    Btn {width:parent.width;text:"粘贴";onClicked:{if(!box.images||!desk.picture(box.channel,true,box.channelOnly,box.beside))entry.paste();editLayer.close()}}
                    Btn {width:parent.width;text:"全选";onClicked:{entry.selectAll();editLayer.close()}}
                }
            }
        }
    }
    RowLayout {
        anchors.fill:parent;anchors.topMargin:quoteBar.height;anchors.leftMargin:8;anchors.rightMargin:5;spacing:2
        AimKey {
            id:aim;brief:box.aimBrief;visible:box.twoWay;Layout.leftMargin:-3;Layout.rightMargin:3;voice:box.voiceSide;news:box.news
            onClicked:box.turned(entry.activeFocus||activeFocus)
        }
        Rectangle {
            id:whom;objectName:"whisperTo";visible:!!box.whisper;Layout.leftMargin:-3;Layout.rightMargin:3
            implicitWidth:Math.min(box.width*.36,whomName.implicitWidth+30);implicitHeight:26;radius:8
            color:Qt.alpha(Theme.whisper,whomAway.hovered?.28:.18)
            Txt {id:whomName;x:8;height:parent.height;width:parent.width-30;elide:Text.ElideRight;text:box.whisper;font.pixelSize:12;color:Theme.whisper}
            AbstractButton {
                id:whomAway;objectName:"leaveWhisper";anchors.right:parent.right;width:24;height:26;hoverEnabled:true
                Accessible.name:"关闭私信，回到之前的聊天";ToolTip.visible:hovered;ToolTip.delay:650;ToolTip.text:"回到之前的聊天"
                contentItem:Item {Icon {anchors.centerIn:parent;name:"close";size:12;tint:Theme.whisper}}
                background:Rectangle {radius:8;color:"transparent";border.color:whomAway.visualFocus?Theme.whisper:"transparent"}
                HoverHandler {cursorShape:Qt.PointingHandCursor}
                onClicked:box.whisperEnded()
            }
        }
        Item {
            objectName:"floatKey";visible:box.danmaku&&box.tools&&box.fitsFloat;Layout.preferredWidth:24;Layout.preferredHeight:24
            Rectangle {
                anchors.fill:parent;radius:7;border.color:box.room?.floatLine?Theme.accent:Theme.dim
                color:box.room?.floatLine?Theme.selected:"transparent"
                Txt {anchors.centerIn:parent;text:"弹";font.strikeout:!box.room?.floatLine;color:parent.border.color}
                MouseArea {
                    anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton
                    onClicked:m=>{if(m.button===Qt.RightButton)options.need().open();else box.room.floatLine=!box.room.floatLine}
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
                placeholderText:box.disconnected?"已断开，正在重连…":box.danmaku&&!box.shy&&!box.twoWay?(box.room.floatLine?"发消息，同时飘过画面":"发消息"):box.placeholder
                onTextChanged:{
                    if(inputMethodComposing)return
                    if(box.feed)box.feed.failed=null
                    box.unsent=false
                    box.keep()
                    if(box.room&&activeFocus&&box.room.chatDraft!==text)box.room.chatDraft=text
                }
                onCursorRectangleChanged:{
                    const y=cursorRectangle.y,h=cursorRectangle.height
                    if(y<scroller.contentY)scroller.contentY=y
                    else if(y+h>scroller.contentY+scroller.height)scroller.contentY=y+h-scroller.height
                }
                Keys.onPressed:e=>{
                    if(inputMethodComposing)return
                    if(box.images&&e.matches(StandardKey.Paste)&&desk.picture(box.channel,true,box.channelOnly,box.beside))e.accepted=true
                    else if(e.key===Qt.Key_Return||e.key===Qt.Key_Enter){
                        if(e.modifiers&Qt.ShiftModifier){
                            if(selectedText)remove(selectionStart,selectionEnd)
                            insert(cursorPosition,"\n")
                        }else box.send()
                        e.accepted=true
                    }
                    else if(e.key===Qt.Key_Escape&&box.excerpt){box.cancelQuote();e.accepted=true}
                }
                TapHandler {acceptedButtons:Qt.RightButton;onTapped:box.lift(editMenu,box.width/2)}
            }
        }
        Txt {
            id:warning;visible:box.tooLong||(box.unsent&&!box.feed)||box.bytesLeft<100
            color:box.tooLong||box.unsent?Theme.dangerInk:Theme.dim
            font.pixelSize:12
            text:entry.length>box.limit?("超出 "+(entry.length-box.limit)+" 字"):box.bytesLeft<0?("超出 "+(-box.bytesLeft)+" B"):
                box.unsent?"未发出，请重试":("剩余 "+box.bytesLeft+" B")
        }
        Btn {id:plus;objectName:"addKey";visible:box.tools&&box.fitsPlus;enabled:!box.disconnected;implicitWidth:29;symbol:"plus";size:18;tip:box.images?"表情和图片":"表情";onClicked:box.lift(adding,plus.x+plus.width/2)}
        // The marks for the film. While something is written the send key stands there.
        Btn {
            objectName:"sendKey";implicitWidth:30;visible:(box.emoji||box.hasText)&&box.tools&&box.fitsMarks
            enabled:!box.hasText||!box.disconnected&&!box.tooLong
            symbol:box.hasText?"send":"";text:box.hasText?"":"🍿";size:20;ink:Theme.accent
            tip:box.hasText?"发送":"互动表情"
            onSymbolChanged:if(!Theme.still)swap.restart()
            NumberAnimation {id:swap;target:parent;property:"opacity";from:.32;to:1;duration:110}
            onClicked:if(box.hasText)box.send();else box.lift(interactMenu,box.width)
        }
    }
}
