import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "Links.js" as Links
ListView {
    id:feed
    clip:true;spacing:6
    property string emptyHint:"还没有消息"
    required property var entries
    property string conversation:""
    property var room:null
    property var composer:null
    property var failed:null
    property string pending:""
    property int deletion:0
    property string warning:""
    property string highlighted:""
    property var historical:null
    property int unread:0
    property string tail:""
    readonly property var search:finder.item
    readonly property bool searching:!!search?.visible
    property bool follow:true
    property var target:null
    property bool selection:false
    readonly property var selectedRow:target?.row||null
    readonly property bool canReact:!!selectedRow?.shared&&(!room||screening.info.chatCompatible!==false)
    readonly property bool readingError:!!conversation&&desk.chatUnreadable(!!room)
    readonly property var rows:grouped.rows
    ActivityGroup {
        id:grouped
        entries:{
            const v=feed.entries.filter(r=>!feed.pending||r.lineId!==feed.pending)
            if(feed.historical&&!v.some(r=>r.lineId===feed.historical.lineId))v.unshift(feed.historical)
            return v
        }
    }
    model:StableRows {id:lines;entries:feed.rows;keyField:"lineId"}
    function filmStamp(r){return new Date((r.at||0)*1000).toISOString().slice(11,19)}
    function searchHistory(){hideActions();finder.need().open(false)}
    function locate(id,old){
        if(!rows.some(r=>r.lineId===id)){
            if(!old)return
            historical=Object.assign({},old,{historic:true})
        }
        const i=rows.findIndex(r=>r.lineId===id)
        if(i<0)return
        follow=false;currentIndex=i;positionViewAtIndex(i,ListView.Center);forceLayout()
        Qt.callLater(()=>{
            const item=itemAtIndex(i)
            if(item)jump.to=Math.max(originY,Math.min(originY+contentHeight-height,item.y-.4*height))
            if(item)jump.restart()
            highlighted=id;highlight.restart()
        })
    }
    NumberAnimation {id:jump;target:feed;property:"contentY";duration:Theme.layoutMotion;easing.type:Easing.OutCubic}
    Timer {id:highlight;interval:1600;onTriggered:feed.highlighted=""}
    function reply(){
        if(!selectedRow||!composer)return
        const selected=target.content.selectedText
        const text=selected?"“"+selected+"”":selectedRow.text||selectedRow.body||"[图片]"
        if(room)room.reply(selectedRow,text)
        else composer.reply(selectedRow,text)
        closeMenus();hideActions();composer.input.forceActiveFocus()
    }
    // Whoever wrote it, if exactly one person in the voice has this name.
    function writer(name){
        if(!voice.info.online||voice.info.syncOnly)return -1
        const all=(voice.info.all||[]).filter(u=>u.name===name)
        return all.length===1&&all[0].id!==voice.info.session?all[0].id:-1
    }
    readonly property var host:Window.window
    function whisper(id){if(id>=0&&typeof host?.openTalk==="function")host.openTalk("private",id)}
    function memberMenu(id){if(id>=0&&typeof host?.memberMenu==="function")host.memberMenu(id)}
    // One press opens the private chat, the right key the menu of that person.
    component Person:Item {
        property int who:-1
        readonly property alias hovered:near.hovered
        anchors.fill:parent;visible:who>=0
        HoverHandler {id:near;cursorShape:Qt.PointingHandCursor}
        TapHandler {gesturePolicy:TapHandler.ReleaseWithinBounds;onTapped:feed.whisper(parent.who)}
        TapHandler {acceptedButtons:Qt.RightButton;gesturePolicy:TapHandler.ReleaseWithinBounds;onTapped:feed.memberMenu(parent.who)}
    }
    function copy(){
        if(!target)return
        const text=target.content
        if(!text.selectedText)text.selectAll()
        text.copy();text.deselect();closeMenus();hideActions()
    }
    function react(row,mark){
        if(!row)return
        const mine=Object.values(row.reactions?.[mark]||{}).some(p=>p.mine)
        if(room)screening.react(row.lineId,mark,!mine)
        else voice.react(row.lineId,mark,!mine)
        picker.need().remember(mark);menu.item?.close();hideActions()
    }
    function removeLine(){
        if(pending)commitRemoval()
        const id=selectedRow?.lineId,archive=selectedRow?._archive||""
        closeMenus();hideActions()
        if(id){deletion=desk.pendingDelete(!!room,id,archive);if(deletion){pending=id;undo.restart()}else warning="未能删除本机记录"}
    }
    function commitRemoval(){
        if(!pending)return
        if(!desk.finishDelete(deletion,false))warning="未能删除本机记录"
        else {
            if(historical?.lineId===pending)historical=null
            if(searching)search.run(false)
            else if(search?.cursor>=0)search.reset()
        }
        pending=""
    }
    Timer {id:undo;interval:5000;onTriggered:feed.commitRemoval()}
    function followLatest(){
        if(follow&&visible&&!moving&&!bar.pressed){positionViewAtEnd();unread=0}
    }
    function latest(){
        historical=null;follow=true;unread=0;positionViewAtEnd()
    }
    // Reply, reactions and deletion work on the open conversation. Off for a feed
    // that shows another one.
    property bool acts:true
    onActsChanged:if(!acts){closeMenus();hideActions()}
    readonly property bool choosing:!!menu.item?.visible||!!picker.item?.visible
    function closeMenus(){menu.item?.close();picker.item?.close()}
    function hideActions(){appear.stop();actions.shown=false;if(!choosing)target=null}
    function showActions(item,selected){
        if(!acts)return
        if(moving||searching||choosing||!item||item.row.welcome||item.row.peer===-2||item.row.failed)return
        target=item;selection=selected
        if(selected)actions.shown=true
        else appear.restart()
    }
    function openMenu(item){
        if(!acts||!item||item.row.welcome||item.row.peer===-2)return
        target=item;actions.shown=false;appear.stop()
        menu.need().present(actions.x+actions.width/2,actions.y+20)
    }
    Timer {id:appear;interval:80;onTriggered:if(feed.target)actions.shown=true}
    Timer {interval:150;running:actions.shown&&!feed.selection&&!feed.target?.hovered&&!over.hovered;onTriggered:feed.hideActions()}
    Connections {target:desk;function onHistoryReset(){
        undo.stop();desk.finishDelete(feed.deletion,true);feed.pending="";feed.deletion=0;feed.historical=null;feed.hideActions();feed.search?.reset()
        if(feed.composer)feed.composer.cancelQuote()
    }}
    onConversationChanged:{
        if(pending){undo.stop();commitRemoval()}
        follow=true;unread=0;tail="";historical=null;failed=null;warning="";pending=""
        search?.reset()
        if(menu){closeMenus();hideActions()}
        Qt.callLater(followLatest)
    }
    onMovementStarted:{follow=false;hideActions();closeMenus()}
    onHeightChanged:if(follow)Qt.callLater(followLatest)
    onMovementEnded:{follow=contentHeight+originY-contentY-height<24;if(follow)unread=0}
    onEntriesChanged:{
        if(!entries)return
        const last=entries[entries.length-1]
        if(last&&!last.system&&last.lineId!==tail){
            if(last.mine&&!last.historic)follow=true
            if(!follow&&tail)unread++
            tail=last.lineId
        }
        if(follow)Qt.callLater(followLatest)
    }
    onVisibleChanged:if(visible&&follow)Qt.callLater(followLatest)
    ScrollBar.vertical:Scroll {id:bar;interactive:true;onPressedChanged:{feed.follow=!pressed&&feed.contentHeight+feed.originY-feed.contentY-feed.height<24;if(pressed)feed.hideActions()}}
    Txt {visible:!feed.count;anchors.centerIn:parent;text:feed.emptyHint;color:Theme.dim}
    add:Transition {
        enabled:!Theme.still&&feed.follow&&feed.count>1
        NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {property:"scale";from:.97;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    }
    Rectangle {
        id:actions;objectName:"lineActions";z:12;property bool shown:false
        parent:feed;color:Theme.card;border.color:Theme.edge;radius:8
        width:feed.selection?96:89;height:30
        opacity:shown&&!!feed.target?1:0;visible:opacity>0;enabled:shown
        Behavior on opacity {NumberAnimation{duration:Theme.still?0:110}}
        property point point:{
            const scroll=feed.contentY
            const t=feed.target
            return t?t.mapToItem(feed,t.row.mine?0:t.width-width,-20):Qt.point(0,0)
        }
        x:Math.max(6,Math.min(feed.width-width-6,point.x));y:Math.max(4,Math.min(feed.height-height-4,point.y))
        HoverHandler {id:over}
        // The keys come with the first line that is pointed at.
        property bool used:false
        onShownChanged:if(shown)used=true
        Loader {
            anchors.fill:parent;active:actions.used
            sourceComponent:Item {
                Row {
                    anchors.centerIn:parent;visible:!feed.selection
                    Btn {symbol:"chatSmile";enabled:feed.canReact;size:16;width:29;height:28;onClicked:{actions.shown=false;picker.need().present(actions.x,actions.y+20)}}
                    Btn {symbol:"chatReply";size:16;width:29;height:28;onClicked:feed.reply()}
                    Btn {symbol:"more";size:18;width:29;height:28;onClicked:feed.openMenu(feed.target)}
                }
                Row {
                    anchors.centerIn:parent;visible:feed.selection
                    Btn {text:"引用";pixels:12;width:46;height:28;onClicked:feed.reply()}
                    Btn {text:"复制";pixels:12;width:46;height:28;onClicked:feed.copy()}
                }
            }
        }
    }
    Later {
        id:picker;owner:feed
        EmojiGrid {view:feed;reactions:true;onSelected:m=>feed.react(feed.selectedRow,m)}
    }
    Later {
        id:menu;owner:feed
        ChatPopup {
            id:lineMenu;objectName:"lineMenu";view:feed;desiredHeight:156;desiredWidth:256
            Flickable {
                clip:true;anchors.fill:parent;contentHeight:menuItems.height
                Column {
                    id:menuItems;width:parent.width
                    Row {
                        visible:feed.canReact;width:parent.width;height:36
                        Repeater {
                            model:(picker.item?.recent||Theme.usualMarks).slice(0,6)
                            Btn {
                                required property string modelData
                                width:menuItems.width/7;height:33;text:modelData;pixels:18
                                checked:Object.values(feed.selectedRow?.reactions?.[modelData]||{}).some(v=>v.mine)
                                onClicked:feed.react(feed.selectedRow,modelData)
                            }
                        }
                        Btn {width:menuItems.width/7;height:33;text:"＋";onClicked:{lineMenu.close();picker.need().present(lineMenu.atX,lineMenu.atY)}}
                    }
                    Btn {width:parent.width;text:feed.target?.content.selectedText?"引用选中文字":"回复";alignLeft:true;onClicked:feed.reply()}
                    Btn {width:parent.width;text:feed.target?.content.selectedText?"复制选中文字":"复制";enabled:!!feed.target?.content.text;alignLeft:true;onClicked:feed.copy()}
                    Btn {width:parent.width;text:"删除本机记录";ink:Theme.dangerInk;alignLeft:true;onClicked:feed.removeLine()}
                }
            }
        }
    }
    Btn {
        parent:feed;z:8;visible:!feed.follow&&feed.contentHeight+feed.originY-feed.contentY-feed.height>=24
        anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:8;kind:"normal"
        text:feed.unread?feed.unread+" 条新消息":"回到最新";onClicked:feed.latest()
    }
    Rectangle {
        parent:feed;visible:!!feed.pending||!!feed.warning||feed.readingError;z:16
        width:parent.width;height:Math.max(32,warningText.implicitHeight+8);color:Theme.btn;radius:8
        Txt {
            id:warningText;x:6;y:4;width:parent.width-(feed.pending?66:12);wrapMode:Text.WrapAnywhere
            text:feed.warning||(feed.pending?"已删除本机记录":"以前的聊天记录读不出来，原文件已保留。新消息照常保存。")
            font.pixelSize:12;color:Theme.dim
        }
        Btn {visible:!!feed.pending;text:"撤销";anchors.right:parent.right;onClicked:{undo.stop();desk.finishDelete(feed.deletion,true);feed.pending=""}}
    }
    Later {
        id:failure;owner:feed
        Rectangle {
            parent:feed;visible:!!feed.failed;z:18;anchors.bottom:parent.bottom
            width:parent.width;height:62;radius:8;color:Theme.card
            Txt {x:8;width:parent.width-16;height:24;text:feed.failed?.body||""}
            Row {
                y:25
                Txt {text:"没发出去";color:Theme.red;height:32}
                Btn {text:"重发";onClicked:feed.composer?.send()}
                Btn {text:"删除";onClicked:feed.composer?.discardFailed()}
            }
        }
    }
    onFailedChanged:if(failed)failure.need()
    Later {
        id:finder;owner:feed
        ChatSearch {parent:finder.owner;width:parent.width;height:parent.height;feed:finder.owner}
    }
    Later {
        id:results;owner:feed
        Rectangle {
            id:strip
            readonly property var search:feed.search
            parent:feed;visible:!search.visible&&search.cursor>=0;z:14;width:parent.width;height:32;radius:8;color:Theme.btn
            RowLayout {
                anchors.fill:parent;spacing:0
                Btn {text:"返回结果";pixels:12;onClicked:strip.search.open(true)}
                Txt {Layout.fillWidth:true;text:(strip.search.cursor+1)+" / "+strip.search.matches.total;font.pixelSize:12}
                Btn {text:feed.width<270?"‹":"较新";implicitWidth:feed.width<270?28:48;enabled:strip.search.cursor>0;onClicked:strip.search.jump(strip.search.cursor-1)}
                Btn {text:feed.width<270?"›":"较早";implicitWidth:feed.width<270?28:48;enabled:strip.search.cursor+1<strip.search.matches.hits.length;onClicked:strip.search.jump(strip.search.cursor+1)}
                Btn {symbol:"close";onClicked:{strip.search.reset();feed.historical=null}}
            }
        }
    }
    Connections {target:feed.search;function onCursorChanged(){if(feed.search.cursor>=0)results.need()}}
    delegate:Loader {
        id:msg
        required property string rowKey
        required property int index
        readonly property var modelData:lines.byKey[rowKey]||{}
        readonly property bool mine:!!modelData.mine
        readonly property var person:voice.info.all?.find(u=>u.name===modelData.name)||modelData
        readonly property var before:index>0?feed.rows[index-1]:null
        readonly property bool joined:!!before&&!before.system&&before.name===modelData.name&&!!before.mine===mine&&before.stamp===modelData.stamp&&before.date===modelData.date&&before.actor===modelData.actor&&(!modelData.date||!!modelData.actor)&&!!before.historic===!!modelData.historic&&before.movie===modelData.movie
        readonly property int writer:mine||modelData.system||modelData.historic?-1:feed.writer(modelData.name)
        width:feed.width-10
        sourceComponent:modelData.system?statusRow:messageRow
        Component {id:statusRow;ChannelNotice {entry:msg.modelData;view:feed}}
        Component {
            id:messageRow
            Column {
                spacing:4
                Txt {
                    width:parent.width;color:Theme.dim;font.pixelSize:12;horizontalAlignment:Text.AlignHCenter
                    text:[msg.before?.date!==msg.modelData.date?msg.modelData.date:"",
                          msg.before?.historic&&!msg.modelData.historic?"以上是以前的记录":"",
                          msg.before?.movie!==msg.modelData.movie?msg.modelData.movie:""].filter(Boolean).join("   ·   ")
                    visible:!!text;height:24
                }
                Item {
                    width:parent.width;height:body.height
                    Rectangle {
                        visible:!msg.joined
                        x:msg.mine?parent.width-32:2;width:32;height:32;radius:Theme.cornerCard;color:msg.mine?Theme.deep:Theme.avatarColor(msg.person,voice.info)
                        Txt {anchors.centerIn:parent;color:"white";font.pixelSize:text.length>1?12:14;text:Theme.avatarText(msg.person,voice.info)}
                        Rectangle {anchors.fill:parent;anchors.margins:-2;radius:parent.radius+2;color:"transparent";border.width:2;border.color:Theme.whisper;visible:face.hovered}
                        Person {id:face;objectName:"writerFace";who:msg.writer}
                    }
                    Column {
                        id:body;x:msg.mine?6:42;width:Math.max(0,parent.width-48);spacing:4
                        Row {
                            visible:!msg.joined||!!msg.modelData.movie;height:18;spacing:4
                            x:msg.mine?parent.width-width:0
                            Txt {
                                text:(msg.modelData.name||"影厅")+"  "+(msg.modelData.stamp||"")
                                color:Theme.dim;font.pixelSize:Theme.textCaption;height:18
                                width:Math.min(implicitWidth,Math.max(0,body.width-(msg.modelData.movie?84:0)))
                                Person {who:msg.writer}
                            }
                            Rectangle {
                                visible:!!msg.modelData.movie&&!!msg.modelData.overlay;width:15;height:15;radius:4;color:Theme.selected
                                Txt {anchors.centerIn:parent;text:"弹";font.pixelSize:10;color:Theme.accent}
                            }
                            Txt {
                                visible:!!msg.modelData.movie;text:feed.filmStamp(msg.modelData);font.pixelSize:12;color:Theme.dim
                                HoverHandler {id:filmHover}
                                ToolTip.visible:filmHover.hovered
                                ToolTip.text:(msg.modelData.overlay?"飘过画面：":"只在聊天里：")+(msg.modelData.movie||"")+" "+text
                            }
                        }
                        Rectangle {
                            id:bubble;objectName:"messageBubble"
                            readonly property var row:msg.modelData
                            readonly property alias content:words
                            readonly property bool hovered:cursor.hovered
                            x:msg.mine?parent.width-width:0
                            width:Math.min(parent.width,Math.max(words.implicitWidth,quoteText.implicitWidth,msg.modelData.image?240:0)+26)
                            height:inside.implicitHeight+14
                            color:msg.mine?Theme.selected:Theme.bubble;radius:Theme.cornerControl
                            border.color:Theme.accent;border.width:feed.highlighted===msg.rowKey?2:0
                            HoverHandler {id:cursor;onHoveredChanged:if(hovered)feed.showActions(bubble,false)}
                            TapHandler {acceptedButtons:Qt.RightButton;onTapped:feed.openMenu(bubble)}
                            Column {
                                id:inside;x:13;y:7;spacing:4;width:Math.max(1,parent.width-26)
                                Txt {
                                    id:quoteText;visible:!!text;text:msg.modelData.quote?"↪ "+msg.modelData.quote:""
                                    color:Theme.accent;width:parent.width;font.pixelSize:13
                                    TapHandler {enabled:!!quoteText.text&&feed.rows.some(r=>r.lineId===msg.modelData.reference);onTapped:feed.locate(msg.modelData.reference)}
                                }
                                TextEdit {
                                    id:words;visible:!!text;readOnly:true;selectByMouse:true;persistentSelection:true
                                    readonly property string said:msg.modelData.text||msg.modelData.body||""
                                    readonly property bool linked:Links.has(said)
                                    text:linked?Links.rich(said,Theme.accent):said
                                    textFormat:linked?TextEdit.RichText:TextEdit.PlainText
                                    onLinkActivated:url=>{if(Links.allowed(url))Qt.openUrlExternally(url)}
                                    HoverHandler {enabled:words.linked;cursorShape:words.hoveredLink?Qt.PointingHandCursor:Qt.IBeamCursor}
                                    wrapMode:TextEdit.WrapAnywhere;color:Theme.ink;font.pixelSize:Theme.textBody;width:parent.width
                                    onSelectedTextChanged:if(selectedText)feed.showActions(bubble,true);else if(feed.target===bubble&&feed.selection)feed.hideActions()
                                }
                                Image {
                                    property string jpeg:msg.modelData.image||""
                                    visible:!!jpeg;source:jpeg?"data:image/jpeg;base64,"+jpeg:""
                                    width:parent.width;height:visible?145:0;fillMode:Image.PreserveAspectFit
                                    horizontalAlignment:msg.mine?Image.AlignRight:Image.AlignLeft
                                    sourceSize.width:450
                                    MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:desk.viewPicture(parent.jpeg)}
                                }
                            }
                        }
                        Flow {
                            width:parent.width;spacing:5;visible:childrenRect.height>0
                            Repeater {
                                model:{
                                    const all=Object.keys(msg.modelData.reactions||{}),order=msg.modelData.reactionOrder||[]
                                    return order.filter(k=>all.includes(k)).concat(all.filter(k=>!order.includes(k)))
                                }
                                Btn {
                                    required property string modelData
                                    readonly property var people:Object.values(msg.modelData.reactions?.[modelData]||{})
                                    text:modelData+" "+people.length;checked:people.some(p=>p.mine);pixels:13
                                    enabled:!feed.room||screening.info.chatCompatible
                                    tip:people.map(p=>p.name).join("、");height:24;rounding:12;kind:"normal"
                                    onClicked:feed.react(msg.modelData,modelData)
                                    NumberAnimation on scale {from:.8;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
