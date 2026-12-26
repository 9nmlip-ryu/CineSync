import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "qrc:/ui" as B

Item {
    id: roomPage
    property var shell
    DropArea {
        anchors.fill:parent
        objectName:"screeningDrop"
        enabled:roomPage.visible&&(roomPage.inRoom||(roomPage.alone&&!roomPage.info.connecting))&&!roomPage.shell?.settingsShown
        onEntered:drag=>{drag.accepted=drag.hasUrls}
        onDropped:drop=>{if(drop.hasUrls&&desk.dropSource(drop.urls))drop.accept(Qt.CopyAction)}
    }
    signal browse()
    signal dismiss()
    property var info: screening.info
    // Without a room the controls act on this computer's player alone.
    property var time: inRoom?screening.timeline:desk.solo
    readonly property bool alone:!inRoom&&visible&&!webPlayer.selected
    onAloneChanged:desk.soloWatch(alone)
    Component.onCompleted:desk.soloWatch(alone)
    function playPause(){if(inRoom)screening.toggle();else desk.soloToggle()}
    function seek(seconds){if(inRoom)screening.seek(seconds);else desk.soloSeek(seconds)}
    function setVolume(percent){if(inRoom)screening.setLocalVolume(percent);else desk.soloVolume(percent)}
    // Hover previews don't acknowledge messages. Only an open, foreground chat does.
    readonly property bool chatMode:embedded?current==="chat":stage.mainWidth>0
    // Keep one form alive for both the home ticket and the workspace.
    readonly property alias roomStart:connectionForm
    readonly property bool inRoom:!!info.online
    property bool managing:false
    // Keep the in-room panel choices when leaving or playing locally.
    property string plainTab:desk.preferenceText("layout/hallTab")==="timer"?"timer":"hall"
    // "talk" is the chat in a room and the form without one.
    property string panel:{
        const last=desk.preferenceText("layout/embedPanel")
        return ["talk","hall","timer"].includes(last)?last:""
    }
    property bool details:false
    readonly property string current:cinema?"":!inRoom?(embedded&&panel==="talk"?"connect":""):
        managing?"connect":embedded?(panel==="talk"?"chat":panel):
        saved("hallMembersFold")?"":plainTab
    onInRoomChanged:managing=false
    // A dropped connection keeps the seat, and with it the picture, while it is restored.
    readonly property bool seated:!!info.online||!!info.rejoining
    function setPanel(key){panel=key;desk.navigation("embedPanel",key)}
    function canPick(key){return inRoom||key==="connect"}
    function showConnection(){
        preview.dismiss()
        managing=inRoom
        if(inRoom)return
        if(embedded)setPanel("talk")
        roomLobby.contentY=0
    }
    function pick(key,entry){
        if(!canPick(key)||(!inRoom&&!embedded))return
        if(cinema){preview.turn(entry);return}
        preview.dismiss()
        if(key==="connect"&&inRoom){managing=!managing;return}
        if(managing){
            managing=false
            if(current===key)return
        }
        if(embedded){
            const want=key==="chat"||key==="connect"?"talk":key
            setPanel(panel===want?"":want)
        }
        else if(key==="chat"){desk.preference("hallMembersFold",true);return}
        else if(current===key)desk.preference("hallMembersFold",true)
        else{plainTab=key;desk.navigation("hallTab",key);desk.preference("hallMembersFold",false)}
    }
    readonly property string chatLabel:"影厅聊天"
    readonly property string chatTitle:whispers?"":voiceSide?"语音频道聊天":chatLabel
    // Draft, quote and unread count belong to the window. Alone, the page has its own.
    B.RoomTalk {id:ownLine}
    readonly property var line:shell?.roomTalk??ownLine
    readonly property bool chatReconnecting:line.reconnecting
    readonly property string chatKey:line.chatKey
    readonly property bool localMovie:Qt.platform.os==="windows"&&inRoom&&!webPlayer.selected&&!!time.ready&&!!screening.interactionReady
    readonly property var options:desk.interaction
    readonly property bool interactive:localMovie&&(options.danmaku||options.emoji)
    Loader {
        id:interactionLayer
        active:roomPage.interactive||roomPage.talksOver||roomPage.localMovie&&roomPage.unseen>0
        sourceComponent:Component {B.VideoChat {page:roomPage}}
    }
    readonly property bool readingChat:visible&&enabled&&Window.active&&info.online&&!shell?.settingsShown&&!shell?.compact&&chatMode
    // The chat stands on the page, whichever of the two conversations it shows.
    readonly property bool chatOpen:chatMode&&inRoom
    readonly property var chatNow:embedded?panelChat:mainChat
    property var panelChat:null
    // Turns the chat that stands on the page to a conversation.
    function showTalk(key,peer,typing){return chatOpen&&!filmFull&&!!chatNow?.show(key,peer,typing)}
    // The panel over the film shows a conversation. The picture keeps its size.
    property bool talksOver:false
    readonly property var overlay:interactionLayer.item
    readonly property string overKey:overlay?.talkKey??""
    readonly property bool filmFull:!!overlay?.full
    function talkOver(key,peer){
        if(!inRoom)return false
        talksOver=true
        if(overlay?.talkTo(key,peer))return true
        talksOver=overKey!==""
        return false
    }
    function talkGone(){Qt.callLater(()=>{if(roomPage.overKey==="")roomPage.talksOver=false})}
    // What is new while neither the cards nor the page can say it: the handle over the
    // film carries the number.
    readonly property int unseen:shell?.news?shell.news.total:0
    readonly property int waiting:filmFull||visible&&embedded&&!chatOpen&&!!shell?.cardsAway?unseen:0
    function answer(){const last=shell?.news?.newest(["voice","private","room"]);if(last)shell.openTalk(last.key,last.peer??-1)}
    readonly property bool whispers:chatOpen&&!!chatNow?.whispers
    readonly property bool voiceSide:chatOpen&&!whispers&&!!chatNow?.aimed
    readonly property bool readingPrivate:readingChat&&whispers
    readonly property bool readingVoice:readingChat&&voiceSide
    Binding {target:ownLine;property:"showing";value:roomPage.readingChat&&!roomPage.voiceSide&&!roomPage.whispers;when:roomPage.line===ownLine}
    property var bubbles:({})
    readonly property string newestBubble:"@"+((screening.messages[screening.messages.length-1]||{}).sender||"")
    Connections {
        target:screening
        function onLiveLine(msg){
            if(!msg.sender||desk.setting("noBubbles")||(msg.live&&roomPage.localMovie&&roomPage.options.danmaku))return
            const text=msg.text || "［图片］"
            const min=Number(desk.preferenceText("bubbleMin"))||4,max=Number(desk.preferenceText("bubbleMax"))||12
            let next=Object.assign({},roomPage.bubbles)
            next["@"+msg.sender]={body:text.slice(0,72),expires:Date.now()+Math.max(min,Math.min(max,2+.2*text.length))*1000}
            roomPage.bubbles=next
        }
    }
    Timer {
        interval:250;repeat:true;running:Object.keys(roomPage.bubbles).length>0
        onTriggered:{
            let next=Object.assign({},roomPage.bubbles),changed=false
            for(let k of Object.keys(next))if(next[k].expires<=Date.now()||desk.setting("noBubbles")){delete next[k];changed=true}
            if(changed)roomPage.bubbles=next
        }
    }
    readonly property int unread:line.unread
    property int revision:0
    readonly property real tick:shell?shell.roomTime:Date.now()/1000
    readonly property string remaining:!info.utc?"--:--:--":info.utc<=tick?"已开播":stamp(Math.ceil(info.utc-tick))
    // Cinema mode: the picture has the page. The rail comes back at the edge, what the panel
    // showed comes as a preview beside it, the player is one line. Nothing of it is saved.
    readonly property bool cinema:shell?.theaterOnly===true
    property bool barOpen:false
    onCinemaChanged:{barOpen=false;preview.dismiss()}
    readonly property bool folded:cinema?!barOpen:saved("hallPlayerFold")
    // How much of the film the rails cover, for its handle.
    readonly property real leftOver:shell?.railOver??0
    readonly property real rightOver:stripEdge.share*62
    readonly property bool flipped:saved("hallFlip")
    readonly property bool small:width<665
    readonly property bool still:desk.reduceMotion()
    // A page that opens because a room was entered shows the room at once. The form
    // for joining only steps out where somebody has seen it.
    property bool seen:false
    readonly property bool moves:seen&&!still
    onVisibleChanged:if(!visible)seen=false
    Timer {interval:180;running:roomPage.visible&&!roomPage.seen;onTriggered:roomPage.seen=true}
    readonly property bool canEmbed:Qt.platform.os==="windows"&&!webPlayer.selected
    B.EmbedChoice {
        id:stand
        seated:roomPage.seated;inRoom:roomPage.saved("embedPlayer");alone:roomPage.saved("embedIdle")
        mini:!!roomPage.shell?.compact;film:()=>desk.filmOpen()
        onChosen:(seated,on)=>desk.preference(seated?"embedPlayer":"embedIdle",on)
    }
    // The form for joining and creating is in sight.
    readonly property bool showsForm:!inRoom&&(embedded?current==="connect":stage.mainWidth>0)
    readonly property bool embedded:canEmbed&&stand.on
    // What the page wants, also while the window is too small for it.
    readonly property bool embeds:canEmbed&&stand.wanted
    function toggleEmbed(){stand.toggle()}
    // Into its own window for now. The habit stays.
    function popOut(){stand.wanted=false}
    readonly property var embedState:desk.embedding
    function exclusiveNotice(){exclusiveTip.help=false;exclusiveExpire.restart()}
    Timer {id:exclusiveExpire;interval:8500}
    Rectangle {
        id:exclusiveTip;z:70;property bool help:false
        visible:exclusiveExpire.running
        anchors.horizontalCenter:parent.horizontalCenter;anchors.bottom:parent.bottom;anchors.bottomMargin:12
        width:Math.min(parent.width-18,542);height:Math.max(44,detail.implicitHeight+16);radius:10
        color:B.Theme.card;border.color:B.Theme.edge
        B.Txt {
            id:detail;x:10;width:parent.width-100;anchors.verticalCenter:parent.verticalCenter;wrapMode:Text.Wrap
            text:exclusiveTip.help?"在 PotPlayer 的视频渲染设置里关闭独占全屏，再重新进入全屏。":"PotPlayer 用了独占全屏，弹幕和互动刚才显示不出来"
        }
        B.Btn {
            x:parent.width-82;anchors.verticalCenter:parent.verticalCenter;text:exclusiveTip.help?"知道了":"怎么改"
            onClicked:if(exclusiveTip.help)exclusiveExpire.stop();else {exclusiveTip.help=true;exclusiveExpire.restart()}
        }
    }
    onChatKeyChanged:bubbles={}
    onEmbeddedChanged:if(!embedded)desk.releasePlayer()
    Component.onDestruction:{desk.soloWatch(false);desk.releasePlayer()}
    readonly property bool allow:!!time.ready&&(!inRoom||info.canControl)
    readonly property bool request:info.members.some(m=>m.uid===info.me&&m.requesting)
    readonly property string status:info.demo?"演示模式":info.online?(info.route||"已连接"):info.connecting?"正在连接":"未连接"
    Connections {target:desk;function onUpdated(){roomPage.revision++}}
    Connections {target:roomPage.shell||null;function onPreviewChatChanged(){roomPage.setChat(true)}}
    function saved(key){const r=revision;return desk.setting(key)}
    function toggle(key){desk.preference(key,!desk.setting(key))}
    function stamp(value){
        let sec=Math.max(0,Math.floor(value||0))
        return [Math.floor(sec/3600),Math.floor(sec/60)%60,sec%60].map(n=>("0"+n).slice(-2)).join(":")
    }
    function setChat(show){
        if(!show||!inRoom)return
        managing=false
        if(embedded)setPanel("talk")
        else if(stage.narrow)desk.preference("hallMembersFold",true)
    }
    function restorePanel(tab,width,last){plainTab=tab;panel=last||"";stage.desired=width}
    function resetLayout(){
        managing=false
        for(let key of ["NoPlayer","NoMembers","NoTimer","NoAlign","TimerFold","PlayerFold","MembersFold","IdleOpen","MessagesFold","Align","Flip"])
            desk.preference("hall"+key,false)
        plainTab="hall";desk.navigation("hallTab","");setPanel("")
        stage.desired=360;desk.layoutValue("hall-v4-width",360)
    }
    function layoutMenu(){layoutPopup.need().popup(roomPage,Math.max(0,width-246),3)}
    function seatTalking(m){
        const person=B.Theme.roomIdentity(m,info,voice.info)
        return !!(person&&person.id!==undefined&&person.talking&&!person.mute&&!person.deaf)
    }
    function takeSeat(who){
        if(!who.uid)screening.chooseSeat(who.seat)
        else if(info.leading&&who.uid!==info.me){
            const ask=handover.need()
            ask.targetName=who.name;ask.targetUid=who.uid;ask.open()
        }
    }
    B.Later {
        id:leadMenu;owner:roomPage
        B.ActionMenu {
            objectName:"leadMenu"
            MenuItem {
                objectName:"roomControl";text:"全员可控";checkable:true;enabled:roomPage.info.leading
                checked:!roomPage.info.locked
                onTriggered:{screening.setLocked(!roomPage.info.locked);checked=Qt.binding(()=>!roomPage.info.locked)}
            }
            MenuItem {text:roomPage.request?"取消申请主控":"申请主控";visible:!roomPage.info.leading;height:visible?implicitHeight:0;onTriggered:screening.requestLead(!roomPage.request)}
            MenuItem {text:"把所有人同步到我这里";enabled:roomPage.allow;onTriggered:screening.resync(true)}
            MenuItem {text:"移交主控与影厅操作…";visible:roomPage.info.leading;height:visible?implicitHeight:0;onTriggered:desk.roomMenu("tools")}
        }
    }
    B.Later {
        id:playOptions;owner:roomPage
        B.ActionMenu {
            id:playMenu
            // Fallbacks for when automatic detection picks the wrong window or track.
            property int windows:0
            onAboutToShow:windows=desk.playerWindows()
            MenuItem {text:"选择要同步的 PotPlayer 窗口…";visible:playMenu.windows>1;height:visible?implicitHeight:0;onTriggered:desk.roomMenu("bind")}
            MenuItem {text:"对齐音轨与声音来源…";onTriggered:desk.roomMenu("track")}
            MenuSeparator{}
            MenuItem {text:"继续上次播放   "+roomPage.stamp(desk.continueAt);visible:desk.continueAt>0;height:visible?implicitHeight:0;enabled:roomPage.allow;onTriggered:desk.roomMenu("resume")}
            MenuItem {text:"重新同步";enabled:roomPage.time.ready;onTriggered:screening.resync(false)}
            MenuSeparator{}
            MenuItem {text:"影厅与连接";onTriggered:roomPage.shell.connection()}
            MenuItem {text:"查看日志";objectName:"openLogs";onTriggered:roomPage.shell.logs()}
            MenuItem {text:"影厅操作与分享…";onTriggered:desk.roomMenu("tools")}
        }
    }
    B.Later {
        id:layoutPopup;owner:roomPage
        B.ActionMenu {
            MenuItem {text:roomPage.shell&&roomPage.shell.theaterOnly?"退出影院模式":"影院模式"
                onTriggered:roomPage.shell.setView(roomPage.shell.theaterOnly?0:2)}
            MenuItem {text:"交换左右布局";onTriggered:roomPage.toggle("hallFlip")}
            MenuSeparator{}
            MenuItem {text:"播放控制";checkable:true;checked:!roomPage.saved("hallNoPlayer");onTriggered:roomPage.toggle("hallNoPlayer")}
            MenuSeparator{}
            MenuItem {text:"恢复默认布局";onTriggered:roomPage.resetLayout()}
        }
    }
    component SeatGrid: Item {
        id:seats
        property bool screen:true
        B.ScreenLight {
            visible:seats.screen&&!roomPage.saved("hallNoScreen")&&seats.height>175
            id:screenGlow;width:parent.width;height:60;playing:roomPage.time.playing
        }
        Item {
            id:grid
            readonly property real topSpace:screenGlow.visible?56:0
            readonly property real available:Math.max(60,seats.height-topSpace-30)
            readonly property real stepX:Math.max(1,Math.min(width*.142,available*.385))
            readonly property real stepY:Math.min(available/4,stepX*.75)*(B.Theme.arcHall?.92:1)
            // Arc hall: rows bow toward the screen, following its curve setting.
            readonly property real bow:B.Theme.arcHall?stepY*(.2+B.Theme.curve/100*.6):0
            function lift(column){const u=(column-2.5)/2.5;return bow*u*u}
            width:parent.width;height:stepY*4
            y:topSpace+20+Math.max(0,(available-height)/2)
            Repeater {
                model:6
                delegate:B.Txt {
                    required property int index
                    objectName:"seatNumber"+(index+1)
                    text:index+1;color:B.Theme.dim;font.pixelSize:B.Theme.textCaption
                    x:grid.width/2+(index-2.5)*grid.stepX-width/2;y:-15-grid.lift(index)
                }
            }
            Repeater {
                model:8
                delegate:B.Txt {
                    required property int index
                    text:"ABCD"[index%4];color:B.Theme.dim;font.pixelSize:B.Theme.textSmall
                    x:grid.width/2+(index<4?-3.27:3.27)*grid.stepX-width/2;y:(index%4+.5)*grid.stepY-height/2-grid.bow
                }
            }
            // A count, not the array: room state refreshes every second and must not
            // rebuild the seats (speaking rings, hover and menus would restart).
            Repeater {
                model:(roomPage.info.seats||[]).length
                delegate:B.Seat {
                    id:seat
                    required property int index
                    readonly property var modelData:(roomPage.info.seats||[])[index]||({})
                    mine:modelData.uid===roomPage.info.me
                    property string bubble:roomPage.chatMode&&roomPage.newestBubble!=="@"+modelData.uid?"":(roomPage.bubbles["@"+modelData.uid]||{}).body||""
                    x:grid.width/2+(index%6-2.5)*grid.stepX-width/2;y:(Math.floor(index/6)+.5)*grid.stepY-height/2-grid.lift(index%6)
                    tilt:B.Theme.arcHall?-(index%6-2.5)/2.5*12:0
                    person:modelData.name||""
                    voiceMember:B.Theme.roomIdentity(modelData,roomPage.info,voice.info)
                    talking:roomPage.seatTalking(modelData)
                    width:grid.stepX*.85;height:Math.min(width*.6,grid.stepY*.72);z:bubble?5:0
                    hovered:hit.containsMouse
                    objectName:"seat"+modelData.seat
                    nickname:roomPage.saved("hallNoNames")&&seat.modelData.uid?seat.modelData.seat:seat.modelData.name
                    MouseArea {
                        id:hit;anchors.fill:parent;cursorShape:Qt.PointingHandCursor;hoverEnabled:true
                        onClicked:roomPage.takeSeat(seat.modelData)
                        ToolTip.visible:containsMouse;ToolTip.delay:520;ToolTip.text:seat.modelData.seat+"  "+(seat.modelData.name||"换到这里")
                    }
                    B.Txt {
                        visible:B.Theme.arcHall&&!!seat.modelData.uid&&!roomPage.saved("hallNoNames")&&grid.stepY>=40
                        anchors.horizontalCenter:parent.horizontalCenter;y:parent.height/2+Math.min(seat.width*.8,seat.height*1.05)/2+2
                        width:grid.stepX;horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight
                        text:seat.modelData.name||"";font.pixelSize:B.Theme.textCaption
                        color:seat.talking?B.Theme.green:seat.mine?B.Theme.accent:B.Theme.ink
                    }
                    Rectangle {
                        visible:!!seat.bubble;radius:B.Theme.cornerControl;color:"#edf0f5";height:words.height+14
                        width:Math.min(grid.width*.64,words.implicitWidth+22)
                        x:Math.min(grid.width-seat.x-width,Math.max(-seat.x,(seat.width-width)/2));y:-height-7
                        B.Txt {id:words;x:11;y:7;width:parent.width-22;text:seat.bubble;color:"#15191f";font.pixelSize:B.Theme.textSmall;wrapMode:Text.WrapAnywhere;maximumLineCount:3}
                        Rectangle {width:8;height:8;rotation:45;color:parent.color;x:seat.width/2-parent.x-4;y:parent.height-5;z:-1}
                    }
                }
            }
        }
    }
    component SpatialRow: RowLayout {
        spacing:5
        B.Btn {symbol:"head";size:15;implicitHeight:28;rounding:14;pixels:B.Theme.textCaption;text:"空间音效"
            checked:voice.audio.spatial===true||voice.audio.spatial==="true";fill:checked?B.Theme.selected:B.Theme.bubble;ink:checked?B.Theme.accent:B.Theme.dim;onClicked:voice.option("spatial",!checked)}
        B.Btn {symbol:"talk";size:15;implicitHeight:28;rounding:14;pixels:B.Theme.textCaption;text:"影厅混响"
            checked:voice.audio.reverb===true||voice.audio.reverb==="true";fill:checked?B.Theme.selected:B.Theme.bubble;ink:checked?B.Theme.accent:B.Theme.dim;onClicked:voice.option("reverb",!checked)}
        B.Btn {symbol:"settings";size:16;tip:"影厅音效";onClicked:roomPage.shell.preferences(4)}
    }
    component Roster: Column {
        id:people
        property bool details:false
        Repeater {
            model:B.StableRows {
                id:roster;keyField:"uid"
                entries:roomPage.info.members.slice().sort((a,b)=>Number(b.host)-Number(a.host)||Number(b.uid===roomPage.info.leader)-Number(a.uid===roomPage.info.leader))
            }
            delegate:Column {
                id:memberView
                required property string rowKey
                readonly property var modelData:roster.byKey[rowKey]||{name:"",uid:"",seat:""}
                width:people.width
                RowLayout {
                readonly property var modelData:memberView.modelData
                readonly property bool mine:modelData.uid===roomPage.info.me
                readonly property bool lead:modelData.uid===roomPage.info.leader
                width:people.width;height:36;spacing:7
                Rectangle {
                    readonly property var who:B.Theme.roomIdentity(parent.modelData,roomPage.info,voice.info)
                    implicitWidth:28;implicitHeight:28;radius:14
                    color:who?.id!==undefined?B.Theme.avatarColor(who,voice.info):parent.mine?B.Theme.deep:"#155c5d"
                    B.Txt {anchors.centerIn:parent;text:B.Theme.avatarText(parent.who,voice.info);font.pixelSize:text.length>1?10:13;color:"white"}
                    Image {anchors.fill:parent;visible:status===Image.Ready;source:parent.who?.avatar?"data:image/jpeg;base64,"+parent.who.avatar:"";fillMode:Image.PreserveAspectCrop;sourceSize.width:56;sourceSize.height:56}
                }
                B.Txt {text:parent.modelData.name;Layout.fillWidth:true
                    HoverHandler {id:memberHover}
                    ToolTip.visible:memberHover.hovered
                    ToolTip.text:parent.modelData.name+"  ·  "+(parent.modelData.ready?
                        (parent.modelData.playing?"播放中":"已暂停")+"  "+parent.modelData.delay+" ms":"等待片源")
                }
                Badge {visible:parent.modelData.host&&people.width>228;label:parent.lead?"房主 · 主控":"房主"}
                Badge {visible:parent.lead&&!(parent.modelData.host&&people.width>228);label:"主控"}
                B.Txt {visible:people.width>205;text:parent.mine?"本机":parent.modelData.requesting?"申请中":parent.modelData.seat;color:B.Theme.dim;font.pixelSize:B.Theme.textSmall}
                B.Btn {
                    objectName:"roomMemberActions"
                    visible:!parent.mine;symbol:"more";ink:B.Theme.dim;tip:roomPage.info.leading?"转交主控":"成员信息"
                    onClicked:if(roomPage.info.leading)memberActions.popup();else desk.roomMenu("tools")
                    TapHandler {acceptedButtons:Qt.RightButton;onTapped:if(parent.parent.modelData.requesting&&roomPage.info.leading)memberActions.popup()}
                    B.ActionMenu {
                        id:memberActions
                        enabled:!!member.uid&&roomPage.info.leading
                        readonly property var member:parent.parent.modelData
                        MenuItem {text:memberActions.member.requesting?"同意申请":"转交主控";onTriggered:roomPage.takeSeat(memberActions.member)}
                        MenuItem {text:"拒绝申请";visible:!!memberActions.member.requesting;height:visible?implicitHeight:0;onTriggered:screening.deny(memberActions.member.uid)}
                    }
                }
                }
                B.Txt {
                    visible:people.details||!!memberView.modelData.sourceWarning
                    width:parent.width;leftPadding:4;bottomPadding:5;font.pixelSize:B.Theme.textCaption
                    wrapMode:Text.Wrap;elide:Text.ElideNone
                    color:memberView.modelData.sourceWarning?B.Theme.red:B.Theme.dim
                    text:(people.details?(memberView.modelData.syncText||"等待数据")+
                        (memberView.modelData.ready?" · 往返 "+memberView.modelData.delay+" ms":""):"")+
                        ((people.details&&memberView.modelData.sourceInfo?"\n":"")+
                        (people.details?memberView.modelData.sourceInfo||"":memberView.modelData.sourceWarning||""))
                }
            }
        }
        B.Txt {
            visible:people.details;width:parent.width;font.pixelSize:B.Theme.textCaption;color:B.Theme.dim
            wrapMode:Text.Wrap;elide:Text.ElideNone;topPadding:4
            text:"相对主控估算，已扣除手动偏移。\n本机纠偏阈值 "+(roomPage.info.health?.thresholdMs||0)+" ms · 往返抖动 "+roomPage.info.jitter+" ms"
        }
    }
    component TimerBody: Item {
        B.Txt {text:"距离开播";color:B.Theme.dim;font.pixelSize:B.Theme.textSmall}
        B.Txt {y:21;height:46;text:roomPage.remaining;color:B.Theme.day?B.Theme.accent:B.Theme.bright;font.pixelSize:34;font.letterSpacing:3}
        B.Txt {y:72;font.pixelSize:B.Theme.textSmall;color:B.Theme.dim;text:roomPage.info.schedule?"本机时间  "+roomPage.info.schedule:"正在使用本机时间"}
        Flow {
            y:97;width:parent.width;spacing:4
            B.Btn {kind:"outline";text:"设置时间";pixels:B.Theme.textSmall;enabled:roomPage.info.canControl;onClicked:roomPage.shell.schedule()
                TapHandler {acceptedButtons:Qt.RightButton;onTapped:desk.roomMenu("code")}}
            B.Btn {text:"复制约定码";pixels:B.Theme.textSmall;enabled:!!roomPage.info.utc;onClicked:desk.roomMenu("copyTime")}
            B.Btn {text:"取消定时";pixels:B.Theme.textSmall;enabled:!!roomPage.info.utc&&roomPage.info.canControl;onClicked:desk.roomMenu("cancel")}
        }
    }
    component AlignBody: ColumnLayout {
        spacing:7
        B.Combo {id:versions;visible:screening.candidates.length>0;Layout.fillWidth:true;model:screening.candidates;textRole:"title";valueRole:"ident"}
        B.Btn {visible:versions.visible;text:"打开匹配";kind:"outline";Layout.fillWidth:true;onClicked:screening.choose(versions.currentValue)}
        Flow {
            Layout.fillWidth:true;spacing:5
            B.Btn {kind:"outline";text:"自动对齐";enabled:roomPage.info.leading&&!roomPage.info.calibrating;onClicked:screening.align()}
            B.Btn {text:roomPage.info.calibrating?"取消对齐":"手动对齐";enabled:roomPage.info.leading;onClicked:desk.roomMenu("manualAlign")}
            B.Btn {visible:roomPage.info.calibrating;text:"确认画面";kind:"primary";onClicked:screening.calibrate("ready")}
        }
        RowLayout {
            Layout.fillWidth:true
            B.Btn {kind:"normal";Layout.fillWidth:true;text:"本机偏移  "+roomPage.info.offsetValue.toFixed(2)+" 秒"
                onClicked:{const box=adjust.need(),value=box.value;value.text=roomPage.info.offsetValue.toFixed(2);box.open();value.selectAll();value.forceActiveFocus()}}
            B.SwitchBar {checked:roomPage.info.offsetEnabled;enabled:!!roomPage.info.offsetValue;onClicked:screening.enableOffset(checked)}
        }
        RowLayout {
            Layout.fillWidth:true
            Repeater {
                model:[-1,-.1,.1,1]
                B.Btn {required property real modelData;kind:"normal";text:(modelData>0?"+":"")+modelData+"s"
                    pixels:B.Theme.textSmall;Layout.fillWidth:true;onClicked:screening.nudge(modelData)}
            }
        }
    }
    component Badge: Rectangle {
        id:tag
        property string label
        color:B.Theme.selected;radius:6;implicitWidth:word.implicitWidth+16;implicitHeight:23
        B.Txt {id:word;text:tag.label;font.pixelSize:B.Theme.textCaption;color:B.Theme.accent;anchors.centerIn:parent}
    }
    Item {
        id:main
        anchors.fill:parent;anchors.topMargin:12;anchors.leftMargin:13;anchors.rightMargin:12;anchors.bottomMargin:7
        B.Card {
            id:player;objectName:"playbackCard"
            anchors.bottom:parent.bottom;anchors.bottomMargin:32
            width:parent.width
            readonly property bool splitTools:roomPage.embedded&&roomPage.embedState.available&&width<900
            // Item.visible inherits the tab's visibility. Treating a tab
            // change as a fold animates the controls from zero on return and
            // repeatedly forces the native video window to resize.
            readonly property bool controlsEnabled:!roomPage.saved("hallNoPlayer")
            B.Dusk {radius:parent.radius}
            function controlHeight(w){
                return !controlsEnabled?0:roomPage.folded?50:
                    roomPage.embedded&&roomPage.embedState.available&&w<900?187:152
            }
            height:controlHeight(width)
            visible:controlsEnabled
            Behavior on height {
                enabled:!roomPage.embedded||!roomPage.embedState.available
                NumberAnimation{duration:B.Theme.motion;easing.type:Easing.OutCubic}
            }
            clip:true
            readonly property string statusText:!roomPage.time.ready?"等待片源":roomPage.inRoom&&roomPage.info.waiting?"等待缓冲":roomPage.time.playing?"正在播放":"已暂停"
            readonly property string titleText:!roomPage.inRoom?(roomPage.time.name||""):webPlayer.selected?webPlayer.status:roomPage.info.local||(roomPage.info.film?roomPage.info.film+"  "+roomPage.info.ep:"选择本机片源")
            // Row 1: what is playing, who controls it.
            RowLayout {
                x:16;y:9;height:32;width:parent.width-28;spacing:roomPage.small?4:8
                Badge {label:player.statusText;implicitHeight:22}
                Item {
                    id:titleSlot;Layout.fillWidth:true;Layout.minimumWidth:0;implicitHeight:32
                    implicitWidth:title.implicitWidth
                    readonly property bool preview:roomPage.folded&&roomPage.time.ready&&roomPage.time.duration>0&&
                        (titleHover.hovered||progress.pressed)
                    HoverHandler {id:titleHover;enabled:roomPage.folded;blocking:false}
                    B.Marquee {
                        id:title;objectName:"playerTitle";anchors.fill:parent;visible:!titleSlot.preview
                        text:player.titleText;font.pixelSize:roomPage.small?15:17
                    }
                }
                // The library opens the module, or a file dialog when it is not installed.
                B.Btn {
                    objectName:"playerLibrary"
                    symbol:"library";size:15;pixels:B.Theme.textSmall
                    text:roomPage.small?"":roomPage.shell&&roomPage.shell.hasLibrary?"影视库":"打开文件"
                    tip:roomPage.shell&&roomPage.shell.hasLibrary?"从影视库选片":"选择本机视频"
                    ink:B.Theme.dim;onClicked:roomPage.browse()
                }
                // Who controls playback: one button, its menu holds 全员可控 and the handover.
                B.Btn {
                    id:leadButton;objectName:"leadButton";visible:roomPage.inRoom
                    text:(roomPage.info.leading?"●  主控":roomPage.request?"取消申请":"申请主控")
                        +(roomPage.info.leading&&!roomPage.small?(roomPage.info.locked?" · 仅主控":" · 全员可控"):"")
                    pixels:B.Theme.textSmall;menu:true;ink:roomPage.info.leading?B.Theme.green:B.Theme.accent
                    onClicked:leadMenu.need().popup(leadButton,0,leadButton.height+4)
                }
                B.Btn {objectName:"playOptionsButton";visible:roomPage.inRoom;symbol:"more";ink:B.Theme.dim;tip:"播放与影厅操作";onClicked:playOptions.need().popup()}
                B.Btn {symbol:roomPage.folded?"right":"down";size:15;ink:B.Theme.dim;tip:roomPage.folded?"展开播放器":"收起播放器";onClicked:if(roomPage.cinema)roomPage.barOpen=!roomPage.barOpen;else roomPage.toggle("hallPlayerFold")}
            }
            // The same scrubber moves into the title slot when the controls are folded.
            RowLayout {
                parent:roomPage.folded?titleSlot:transport
                visible:!roomPage.folded||titleSlot.preview
                width:parent.width;height:roomPage.folded?parent.height:26;spacing:10
                B.Txt {
                    visible:!roomPage.folded||parent.width>=178
                    text:roomPage.stamp(progress.pressed?progress.value:roomPage.time.position)
                    font.pixelSize:B.Theme.textSmall;font.features:{"tnum":1}
                }
                B.RangeBar {
                    id:progress;objectName:"movieProgress";Layout.fillWidth:true;Layout.minimumWidth:0
                    Layout.fillHeight:roomPage.folded
                    enabled:roomPage.allow&&roomPage.time.duration>0
                    from:0;to:Math.max(1,roomPage.time.duration)
                    // A time update during a drag must not move the handle back under the pointer.
                    Binding on value {when:!progress.pressed;value:roomPage.time.position;delayed:true;restoreMode:Binding.RestoreNone}
                    readonly property string sourceKey:roomPage.inRoom?"room/"+roomPage.info.me+"/"+roomPage.info.mediaPath:"solo/"+roomPage.time.name
                    property string pressedSource:""
                    onPressedChanged:{
                        if(pressed)pressedSource=sourceKey
                        else if(enabled&&player.visible&&pressedSource===sourceKey)roomPage.seek(value)
                    }
                    Keys.onLeftPressed:roomPage.seek(value-10)
                    Keys.onRightPressed:roomPage.seek(value+10)
                    ToolTip.visible:pressed;ToolTip.text:roomPage.stamp(value)
                }
                B.Txt {
                    visible:!roomPage.folded||parent.width>=278
                    text:roomPage.stamp(roomPage.time.duration);color:B.Theme.dim
                    font.pixelSize:B.Theme.textSmall;font.features:{"tnum":1}
                }
            }
            Item {
                id:transport;visible:!roomPage.folded;x:18;y:46;width:parent.width-36;height:100
                // Row 3: source on the left, transport in the middle, local volume on the right.
                Row {
                    y:38;height:52;spacing:roomPage.small?4:8
                    B.Segmented {
                        id:sourceChoice;objectName:"sourceChoice"
                        // The browser is only a source for a room.
                        enabled:roomPage.inRoom||webPlayer.selected;opacity:enabled?1:.5
                        anchors.verticalCenter:parent.verticalCenter
                        implicitWidth:roomPage.small?150:176
                        model:[(Qt.platform.os==="osx"?"本地播放":"PotPlayer"),"浏览器"]
                        currentIndex:webPlayer.selected?1:0
                        onPicked:index=>{
                            webPlayer.selectBrowser(index===1)
                            currentIndex=Qt.binding(()=>webPlayer.selected?1:0)
                        }
                    }
                }
                RowLayout {
                    y:38;height:52;anchors.horizontalCenter:parent.horizontalCenter;spacing:roomPage.small?9:16
                    B.Btn {symbol:"back";size:26;tip:"快退 10 秒";enabled:roomPage.allow;onClicked:roomPage.seek(roomPage.time.position-10)}
                    B.Btn {symbol:roomPage.time.playing?"pause":"play";objectName:"togglePlay";kind:"primary";tip:roomPage.time.playing?"暂停":"播放"
                        implicitWidth:52;implicitHeight:52;rounding:26;size:23;enabled:roomPage.allow||roomPage.inRoom&&!!roomPage.info.manualHold;onClicked:roomPage.playPause()}
                    B.Btn {symbol:"next";size:26;tip:"快进 10 秒";enabled:roomPage.allow;onClicked:roomPage.seek(roomPage.time.position+10)}
                }
                // 全屏 acts on the picture, so it stays with the player controls.
                Row {
                    id:viewTools;anchors.right:parent.right;y:player.splitTools?90:38+(52-32)/2;height:32;spacing:roomPage.small?2:4
                    B.Btn {
                        anchors.verticalCenter:parent.verticalCenter
                        objectName:"playerFullscreen";visible:roomPage.embedded&&roomPage.embedState.available
                        symbol:"fullscreen";size:15;pixels:B.Theme.textSmall;text:roomPage.small?"":"全屏";tip:"全屏"
                        ink:B.Theme.dim;onClicked:desk.playerFullscreen()
                    }
                    B.Btn {
                        objectName:"closeEmbeddedPlayer";visible:roomPage.embedded&&roomPage.embedState.active
                        anchors.verticalCenter:parent.verticalCenter
                        text:"关闭 PotPlayer";pixels:B.Theme.textSmall;tip:"关闭播放器，保留嵌入偏好";ink:B.Theme.dim
                        onClicked:desk.closeEmbeddedPlayer()
                    }
                }
                Row {
                    id:sound;anchors.right:player.splitTools?parent.right:viewTools.left;anchors.rightMargin:!player.splitTools&&viewTools.width>0?(roomPage.small?6:12):0
                    y:38+(52-29)/2;height:29;spacing:roomPage.small?4:7
                    property int last:65
                    readonly property int level:roomPage.time.volume??-1
                    enabled:!!roomPage.time.ready&&level>=0
                    B.Btn {
                        symbol:"speaker";size:17;implicitWidth:25;implicitHeight:29
                        ink:sound.level===0?B.Theme.accent:B.Theme.dim
                        tip:"本机音量，不同步给其他成员"
                        onClicked:{if(sound.level>0)sound.last=sound.level; roomPage.setVolume(sound.level>0?0:sound.last)}
                    }
                    B.RangeBar {
                        id:volume;objectName:"playerVolume";width:roomPage.small?74:104;anchors.verticalCenter:parent.verticalCenter
                        from:0;to:100;stepSize:1
                        Accessible.name:"本机播放器音量"
                        Binding on value {when:!volume.pressed;value:Math.max(0,sound.level);restoreMode:Binding.RestoreNone}
                        onMoved:roomPage.setVolume(Math.round(value))
                        ToolTip.visible:pressed||hovered
                        ToolTip.text:"本机音量 "+Math.round(value)+"% · 不同步"
                    }
                    B.Txt {height:29;width:39;color:B.Theme.dim;text:sound.enabled?Math.round(volume.value)+"%":"—";font.pixelSize:B.Theme.textCaption}
                }
            }
        }
        Item {
            id:stage;objectName:"roomStage"
            x:1;width:parent.width-2
            height:Math.max(0,parent.height-(player.controlsEnabled?player.height+12:0)-32)
            readonly property int stripWidth:62
            // Too narrow for both: the open panel takes the place of the chat or the picture.
            readonly property bool narrow:width<700
            property real desired:Number(desk.preferenceText("layout/hall-v4-width"))||360
            function panelWidthAt(w){return w<700?w-stripWidth-10:Math.round(Math.max(300,Math.min(w-stripWidth-10-330,desired)))}
            readonly property int panelWidth:panelWidthAt(width)
            readonly property bool open:roomPage.current!==""
            readonly property bool flip:roomPage.flipped
            function videoWidth(w){return roomPage.cinema?w:open?(w<700?0:w-stripWidth-20-panelWidthAt(w)):w-stripWidth-10}
            readonly property int mainWidth:videoWidth(width)
            B.Card {
                id:mainCard;objectName:!roomPage.inRoom?"screenIdle":roomPage.embedded?"pictureCard":"roomChatCard"
                visible:stage.mainWidth>0
                x:place.value;width:span.value;height:parent.height
                clip:true
                // Without a room the form has this place, in a room the chat.
                B.SideStep {id:body;Component.onCompleted:to(mainCard.bodyKey,1,false)}
                readonly property string bodyKey:roomPage.inRoom?"chat":"form"
                onBodyKeyChanged:body.to(bodyKey,bodyKey==="chat"?1:-1,roomPage.moves&&!roomPage.embedded&&visible)
                // The card keeps its last width under the picture that covers it.
                property real kept:width
                onWidthChanged:if(!roomPage.embedded)kept=width
                readonly property real bodyWidth:roomPage.embedded&&curtain.opacity<1?kept:width
                readonly property bool springs:roomPage.moves&&!split.pressed&&!roomPage.embedded&&!roomPage.shell?.viewChanging
                B.Spring {id:span;goal:stage.mainWidth;stiff:B.Theme.springSmooth;damp:B.Theme.dampSmooth;enabled:mainCard.springs}
                B.Spring {id:place;goal:stage.flip?stage.width-stage.mainWidth:0;stiff:B.Theme.springSmooth;damp:B.Theme.dampSmooth;enabled:mainCard.springs}
                // Joining and creating a room, while no picture covers it.
                Item {
                    id:formPlace
                    width:mainCard.bodyWidth;height:parent.height
                    visible:body.shows("form")&&curtain.opacity<1;enabled:!roomPage.inRoom&&!roomPage.embedded
                    opacity:body.share("form");transform:Translate {x:body.shift("form")}
                    readonly property int headEnd:height<300?46:48
                    B.Txt {id:formTitle;x:18;y:8;height:34;text:"加入或创建影厅";font.pixelSize:B.Theme.textTitle;width:Math.min(implicitWidth,parent.width-32)}
                    B.SourceChips {
                        visible:!connectionForm.sourcesBelow&&roomLobby.parent===formPlace
                        opacity:connectionForm.shown;shell:roomPage.shell;playerFound:connectionForm.installedPlayer
                        onCheckPlayer:connectionForm.installedPlayer=desk.playerInstalled()
                        x:formTitle.x+formTitle.width+16;width:Math.max(0,parent.width-x-14);y:parent.headEnd-37
                    }
                }
                // Chat when not embedded.
                Item {
                    width:mainCard.bodyWidth;height:parent.height
                    visible:body.shows("chat")&&curtain.opacity<1;enabled:roomPage.inRoom&&!roomPage.embedded
                    opacity:body.share("chat");transform:Translate {x:body.shift("chat")}
                    B.Txt {
                        x:18;y:8;height:34;objectName:"roomChatTab";text:roomPage.chatTitle;font.pixelSize:B.Theme.textTitle
                        MouseArea {anchors.fill:parent;onClicked:roomPage.setChat(true)}
                    }
                    B.HallChat {
                        id:mainChat;y:48;width:parent.width;height:parent.height-48;side:18;headY:-40
                        line:roomPage.line;talk:voice.info;drafts:roomPage.shell?.voiceDrafts??null;news:roomPage.shell?.news??null
                        targetKey:roomPage.info.online&&!roomPage.embedded?roomPage.chatKey:""
                    }
                }
                // Only this black card fades. The native picture is never animated.
                Rectangle {
                    id:curtain
                    anchors.fill:parent;radius:parent.radius;color:"#07090c";border.color:B.Theme.stroke
                    opacity:roomPage.embedded?1:0;visible:opacity>0
                    Behavior on opacity {enabled:roomPage.visible&&!roomPage.still;NumberAnimation {duration:165;easing.type:Easing.OutCubic}}
                }
                // PotPlayer's picture when embedded.
                Item {id:picture;objectName:"embedPicture";anchors.fill:parent;anchors.margins:6;visible:roomPage.embedded}
                Column {
                    anchors.centerIn:parent;spacing:12
                    visible:roomPage.embedded&&!roomPage.embedState.active
                    opacity:Math.max(0,(curtain.opacity-.7)/.3)
                    B.Icon {name:"film";size:34;tint:B.Theme.dim;anchors.horizontalCenter:parent.horizontalCenter}
                    B.Txt {
                        anchors.horizontalCenter:parent.horizontalCenter;color:B.Theme.dim;font.pixelSize:B.Theme.textBody
                        text:roomPage.embedState.available?"":"未接管 PotPlayer"
                        visible:!!text
                    }
                    // Open PotPlayer windows: one click takes the window over and embeds it.
                    Repeater {
                        id:potChoices
                        property var rows:[]
                        model:B.StableRows {entries:potChoices.rows;keyField:"window"}
                        delegate:B.Btn {
                            required property string rowKey
                            readonly property var row:potChoices.model.byKey[rowKey]||({})
                            anchors.horizontalCenter:parent.horizontalCenter
                            kind:"primary";symbol:"play";pixels:B.Theme.textSmall;text:"嵌入 "+(row.name||"")
                            width:Math.max(0,Math.min(implicitWidth,picture.width-40));tip:row.name||""
                            onClicked:desk.bindPlayer(rowKey)
                        }
                    }
                    Timer {
                        interval:1500;repeat:true;triggeredOnStart:true
                        running:roomPage.embedded&&!roomPage.embedState.available&&roomPage.visible
                        onTriggered:desk.refreshPlayers()
                        onRunningChanged:if(!running)potChoices.rows=[]
                    }
                    Connections {
                        target:desk
                        function onPlayersReady(next){
                            if(roomPage.visible&&roomPage.embedded&&!roomPage.embedState.available&&JSON.stringify(next)!==JSON.stringify(potChoices.rows))potChoices.rows=next
                        }
                    }
                    Row {
                        anchors.horizontalCenter:parent.horizontalCenter;spacing:8
                        visible:!roomPage.embedState.available
                        B.Btn {kind:"normal";text:"选择片源";onClicked:desk.action("manual",0)}
                    }
                }
            }
            B.Split {
                id:split;objectName:"hallDivider"
                horizontal:true;line:false
                visible:stage.open&&!stage.narrow
                x:stage.flip?mainCard.x-11:mainCard.width-1;width:12;height:parent.height
                opacity:pressed||containsMouse?1:0
                onMoved:delta=>stage.desired=Math.max(300,Math.min(stage.width-stage.stripWidth-10-330,stage.panelWidth+(stage.flip?delta:-delta)))
                onFinished:desk.layoutValue("hall-v4-width",Math.round(stage.desired))
                onReset:{stage.desired=360;desk.layoutValue("hall-v4-width",360)}
            }
            // Holds the form alone (it has cards of its own) or one card with a page.
            Item {
                id:sidePanel;objectName:"roomPanel"
                readonly property string targetKey:roomPage.inRoom?roomPage.current:roomPage.current==="connect"?"form":""
                function rankOf(key){return key==="hall"?0:key==="timer"?2:1}
                // Two holders take turns, so the old page stays while it steps
                // out, and through the exit of the panel. Never animate the
                // native video rectangle or intercept clicks while closing.
                property var keys:["",""]
                property int slot:0
                readonly property string shownKey:keys[slot]
                B.SideStep {id:turn;now:"0"}
                function follow(moving){
                    if(!targetKey||keys[slot]===targetKey)return
                    const old=keys[slot],next=1-slot
                    keys=next?[old,targetKey]:[targetKey,old]
                    slot=next
                    turn.to(String(next),rankOf(targetKey)>=rankOf(old)?1:-1,moving&&!!old)
                }
                onTargetKeyChanged:follow(stage.open&&visible&&reveal>0&&roomPage.moves)
                Component.onCompleted:follow(false)
                property real reveal:stage.open?1:0
                Behavior on reveal {
                    enabled:roomPage.moves&&!split.pressed
                    NumberAnimation {duration:B.Theme.layoutMotion;easing.type:Easing.OutCubic}
                }
                visible:stage.open||reveal>0;enabled:stage.open;clip:true
                opacity:reveal
                x:(stage.flip?stage.stripWidth+10:stage.width-stage.stripWidth-10-stage.panelWidth)
                    +(stage.flip?-1:1)*Math.round(24*(1-reveal))
                width:stage.panelWidth;height:parent.height
                B.Dusk {part:.55;radius:15}
                Repeater {
                    model:2
                    delegate:Item {
                        id:holder
                        required property int index
                        readonly property string key:sidePanel.keys[index]
                        readonly property bool shown:turn.shows(String(index))
                        width:sidePanel.width;height:sidePanel.height
                        visible:shown;enabled:sidePanel.slot===index
                        opacity:turn.share(String(index));transform:Translate {x:turn.shift(String(index))}
                        B.Card {
                            anchors.fill:parent;visible:holder.key!==""&&holder.key!=="form"
                            B.Txt {
                                x:18;y:10;height:32;font.pixelSize:B.Theme.textTitle
                                text:({connect:"影厅连接",hall:"影厅",chat:roomPage.chatTitle,timer:"定时与对齐"})[holder.key]||""
                            }
                            Loader {
                                y:48;width:parent.width;height:parent.height-y
                                active:holder.shown&&(stage.open||sidePanel.reveal>0)&&parent.visible&&
                                       roomPage.inRoom&&(holder.key!=="connect"||roomPage.managing)
                                sourceComponent:holder.key==="connect"?connectionPanel:holder.key==="chat"?chatPanel:holder.key==="timer"?timerPanel:hallPanel
                            }
                        }
                    }
                }
                // The form's place when the picture has the main card.
                Item {
                    id:formAside
                    readonly property string at:sidePanel.keys[0]==="form"&&turn.shows("0")?"0":"1"
                    anchors.fill:parent
                    opacity:turn.share(at);transform:Translate {x:turn.shift(formAside.at)}
                    visible:sidePanel.keys[Number(at)]==="form"&&turn.shows(at)
                }
            }
            // The form must remain instantiated even when the connection
            // was started from the home screen, or an async join is lost.
            Flickable {
                id:roomLobby;objectName:"roomLobby"
                readonly property bool aside:roomPage.embedded&&(roomPage.current==="connect"||curtain.opacity===1)
                parent:aside?formAside:formPlace
                x:aside?0:18;y:aside?0:formPlace.headEnd
                width:aside?parent.width:parent.width-28;height:aside?parent.height:parent.height-formPlace.headEnd-(parent.height<300?8:16)
                readonly property bool selected:connectionForm.shell?.mode===2&&!roomPage.inRoom
                onSelectedChanged:if(selected&&connectionForm&&!connectionForm.openedSync&&!connectionForm.busy){
                    contentY=0
                    connectionForm.openRoom(false)
                }
                clip:true;boundsBehavior:Flickable.StopAtBounds
                contentHeight:connectionForm.y+connectionForm.implicitHeight+(aside?2:0)
                ScrollBar.vertical:B.Scroll {}
                B.RoomStart {
                    id:connectionForm;objectName:"roomStart";shell:roomPage.shell;inlineView:true
                    readonly property real room:Math.max(1,roomLobby.width-8)
                    width:Math.min(room,fittedWidth);viewportHeight:roomLobby.height
                    goalWidth:roomLobby.aside?room:stage.mainWidth>0?stage.mainWidth-36:room
                    titleWidth:roomLobby.aside?0:roomLobby.width+28-96
                    moving:roomPage.visible&&!roomPage.still&&!roomPage.inRoom
                    x:Math.round((room-width)/2);y:roomLobby.aside?0:Math.round(Math.max(0,roomLobby.height-implicitHeight)*.4)
                }
            }
            B.Card {
                id:strip;objectName:"roomStrip"
                parent:roomPage.cinema?stripEdge.slot:stage
                Rectangle {z:-2;anchors.fill:parent;radius:parent.radius;visible:roomPage.cinema;color:B.Theme.side}
                x:roomPage.cinema||stage.flip?0:parent.width-width;width:stage.stripWidth;height:parent.height
                readonly property bool compact:height<336
                B.Dusk {radius:parent.radius}
                readonly property int entryHeight:Math.max(26,Math.min(58,Math.floor((height-40)/(roomPage.canEmbed?5:4))))
                // 连接 leaves while the form has the main card, like the chat in a room.
                readonly property var order:["connect","hall","chat","timer"].filter(key=>
                    key==="connect"?roomPage.inRoom||roomPage.embedded||stage.narrow:
                    key==="chat"?roomPage.inRoom&&(roomPage.embedded||stage.narrow):true)
                // A narrow page shows the form or the chat where a panel would open.
                readonly property string mainKey:stage.narrow&&!roomPage.embedded&&!stage.open?(roomPage.inRoom?"chat":"connect"):""
                Item {
                    y:8;width:parent.width
                    Repeater {
                        model:[{key:"connect",label:"连接",icon:"route",name:"connectTab"},{key:"hall",label:"影厅",icon:"users",name:"seatsTab"},{key:"chat",label:roomPage.chatLabel,icon:"chat",name:"chatTab"},{key:"timer",label:"定时对齐",icon:"clock",name:"timeTab"}]
                        delegate:B.RailEntry {
                            id:stripEntry
                            required property var modelData
                            readonly property int rank:strip.order.indexOf(modelData.key)
                            readonly property bool present:rank>=0
                            // New entries appear in their place, the others glide aside.
                            property bool settled:false
                            property real place:Math.max(0,rank)
                            property real born:present?1:0
                            Component.onCompleted:settled=present
                            onPresentChanged:if(present)Qt.callLater(()=>settled=present);else settled=false
                            Behavior on place {enabled:stripEntry.settled&&roomPage.visible&&!roomPage.still;NumberAnimation {duration:180;easing.type:Easing.OutCubic}}
                            Behavior on born {enabled:stripEntry.present&&roomPage.visible&&!roomPage.still;NumberAnimation {duration:160}}
                            y:Math.round((strip.entryHeight+4)*place)
                            visible:present
                            enabled:roomPage.canPick(modelData.key)
                            opacity:born*(enabled?1:.4)
                            objectName:modelData.name
                            width:strip.width;height:strip.entryHeight;tight:strip.compact
                            title:modelData.label;glyph:modelData.icon
                            selected:roomPage.current===modelData.key||strip.mainKey===modelData.key||(preview.visible&&preview.key===modelData.key)
                            quiet:!stage.open
                            onHoveredChanged:if(hovered)preview.hover(stripEntry);else preview.leave(stripEntry)
                            count:roomPage.inRoom&&modelData.key==="chat"?roomPage.unread:0
                            barRight:roomPage.cinema||!stage.flip
                            MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:roomPage.pick(stripEntry.modelData.key,stripEntry)}
                            Accessible.onPressAction:roomPage.pick(modelData.key,stripEntry)
                        }
                    }
                }
                // Panels above, the page's own switch at the bottom, like the left rail's tools.
                Column {
                    anchors.bottom:parent.bottom;anchors.bottomMargin:8;width:parent.width;spacing:6
                    visible:roomPage.canEmbed
                    Rectangle {x:14;width:parent.width-28;height:1;color:B.Theme.line}
                    B.RailEntry {
                        id:embedEntry;objectName:"embedToggle"
                        width:strip.width;height:strip.entryHeight;tight:strip.compact
                        title:"嵌入画面";glyph:"film"
                        selected:roomPage.embedded;barRight:roomPage.cinema||!stage.flip
                        MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:roomPage.toggleEmbed()}
                        Accessible.role:Accessible.CheckBox;Accessible.checked:roomPage.embedded
                        Accessible.onPressAction:roomPage.toggleEmbed()
                    }
                }
            }
            // Preview without changing the pinned panel, layout or video geometry.
            Popup {
                id:preview;objectName:"roomPreview"
                property string key:""
                property var anchorEntry:null
                readonly property bool allowed:roomPage.visible&&roomPage.enabled&&!roomPage.shell?.compact&&!stage.open&&
                    !roomPage.shell?.settingsShown&&!roomPage.embedState.fullscreen
                onAllowedChanged:if(!allowed)dismiss()
                // Without a room there is only the way into one.
                function useful(k){return roomPage.info.online||k==="connect"}
                readonly property bool orphan:visible&&!useful(key)
                onOrphanChanged:if(orphan)dismiss()
                function duplicate(entry){const k=entry?.modelData?.key;return !useful(k)||k==="connect"&&(roomPage.current===k||strip.mainKey===k||!roomPage.inRoom&&!roomPage.embedded)||k==="chat"&&!roomPage.embedded&&stage.mainWidth>0}
                function dismiss(){offer.stop();linger.stop();anchorEntry=null;close()}
                function hover(entry){
                    // A half written address is not lost to a pointer that passes by.
                    if(visible&&key==="connect"&&previewInput.item?.typing)return
                    if(!allowed||duplicate(entry)){dismiss();return}
                    anchorEntry=entry
                    linger.stop()
                    if(visible)present()
                    else offer.restart()
                }
                function present(now){
                    if(!allowed||!now&&!anchorEntry?.hovered||duplicate(anchorEntry)){dismiss();return}
                    key=anchorEntry.modelData.key
                    open()
                    linger.restart()
                }
                // A click does not wait.
                function turn(entry){
                    if(!entry||!allowed||duplicate(entry)){dismiss();return}
                    offer.stop();anchorEntry=entry;present(true)
                }
                function leave(entry){
                    if(anchorEntry===entry){offer.stop();if(visible)linger.restart()}
                }
                Timer {id:offer;interval:380;onTriggered:preview.present()}
                Timer {id:linger;interval:320;onTriggered:{
                    if(overPreview.hovered||preview.anchorEntry?.hovered||previewInput.item?.typing)restart()
                    else preview.dismiss()
                }}
                popupType:roomPage.embedState.active?Popup.Window:Popup.Item
                x:stage.flip&&!roomPage.cinema?stage.stripWidth+6:stage.width-stage.stripWidth-width-6
                y:0;width:Math.min(stage.panelWidth,420);height:stage.height;padding:1
                focus:false;modal:false
                // Use a stable hover target even for a separate popup window.
                enter:Transition {
                    NumberAnimation {property:"opacity";from:0;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
                }
                exit:Transition {
                    NumberAnimation {property:"opacity";to:0;duration:B.Theme.fast;easing.type:Easing.InCubic}
                }
                background:B.Card{raised:true}
                contentItem:Item {
                    HoverHandler {id:overPreview}
                    B.Txt {x:18;y:10;height:32;font.pixelSize:B.Theme.textTitle;text:({connect:roomPage.inRoom?"连接":"加入或创建影厅",hall:"影厅",chat:roomPage.chatLabel,timer:"定时与对齐"})[preview.key]||""}
                    Loader {
                        id:previewInput
                        x:0;y:48;width:parent.width;height:parent.height-48
                        active:preview.visible
                        sourceComponent:preview.key==="connect"?roomPage.inRoom?connectionPanel:joinPanel:preview.key==="chat"?chatPanel:preview.key==="timer"?timerPanel:hallPanel
                    }
                }
            }
            // Sample after the whole QML animation step, including translations
            // of ancestors. Never send two half-updated rectangles for a frame.
            Item {
                id:placement
                readonly property bool tracking:roomPage.embedded&&roomPage.embedState.available
                // A real page change must conceal immediately. During a window
                // resize the layout can report a transient zero before polish.
                readonly property bool selected:!!roomPage.shell&&roomPage.shell.mode===2&&
                    !roomPage.shell.settingsShown&&!roomPage.shell.compact&&!roomPage.shell.pageMoving&&roomPage.visible
                onSelectedChanged:{
                    if(!tracking||!roomPage.embedState.active)return
                    if(selected)picture.Window.window?.update()
                    else desk.embedPlayer(0,0,0,0)
                }
                Connections {
                    target:placement.tracking?picture.Window.window:null
                    function onAfterAnimating(){placement.syncArea()}
                }
                // A layout pass may briefly collapse the viewport while the
                // same page is still selected. Give polish one frame before
                // concealing it. Navigation always hides it immediately.
                Timer {
                    id:zeroGrace;interval:32
                    onTriggered:if(placement.tracking&&(!picture.visible||picture.width<8||picture.height<8))
                        desk.embedPlayer(0,0,0,0)
                }
                property rect lastFrame:Qt.rect(0,0,0,0)
                Timer {id:settle;interval:64;onTriggered:if(placement.tracking)placement.syncArea()}
                function syncArea(){
                    if(!tracking)return
                    if(!selected){
                        zeroGrace.stop();settle.stop();lastFrame=Qt.rect(0,0,0,0)
                        desk.embedPlayer(0,0,0,0)
                        return
                    }
                    if(!picture.visible||picture.width<8||picture.height<8){
                        if(!zeroGrace.running)zeroGrace.start()
                        return
                    }
                    zeroGrace.stop()
                    const at=picture.mapToItem(null,0,0)
                    const shell=roomPage.shell
                    const drag=split.pressed||!!shell.channelDragging
                    const sliding=!!shell.channelSliding
                    const next=Qt.rect(at.x,at.y,picture.width,picture.height)
                    if(!sliding&&!drag){
                        if(lastFrame.width>0&&(lastFrame.width>next.width||lastFrame.height>next.height))settle.restart()
                        lastFrame=next
                        if(settle.running){desk.embedViewport(next,next,true);return}
                        desk.embedPlayer(at.x,at.y,picture.width,picture.height)
                        return
                    }
                    // Reveal the larger picture by clipping it, not by
                    // continuously renegotiating the decoder's surface size.
                    const view=Qt.rect(at.x,at.y,picture.width,picture.height)
                    settle.stop();lastFrame=view
                    if(drag){desk.embedViewport(view,view,true);return}
                    const delta=shell.channelWidth-(shell.channelsShown?shell.leftSize:0)
                    const w=stage.width+delta
                    const full=stage.videoWidth(w)
                    const off=stage.flip?w-full:0
                    const h=player.height-player.controlHeight(player.width+delta)
                    const goal=Qt.rect(at.x-delta+off-mainCard.x,at.y,
                                       full-(mainCard.width-picture.width),picture.height+h)
                    desk.embedViewport(view,goal,delta<=0)
                }
                onTrackingChanged:Qt.callLater(()=>{
                    if(tracking)syncArea()
                    else if(roomPage.embedded)desk.embedPlayer(0,0,0,0)
                    else desk.releasePlayer()
                })
            }
        }
        RowLayout {
            x:5;y:parent.height-24;width:parent.width-5;height:24;spacing:8
            B.Txt {MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:roomPage.shell.preferences(8)} text:"●  "+roomPage.status+(roomPage.info.demo||!roomPage.inRoom?"":"  "+Math.max(0,roomPage.info.rtt)+" ms");color:roomPage.inRoom?B.Theme.green:B.Theme.dim;font.pixelSize:B.Theme.textSmall}
            B.LoadingMark {objectName:"compareWaiting";side:18;running:roomPage.inRoom&&!!roomPage.info.comparing}
            B.Txt {text:roomPage.inRoom||roomPage.info.connecting?roomPage.info.status:"";Layout.fillWidth:true;color:B.Theme.dim;font.pixelSize:B.Theme.textSmall}

        }
    }
    // The rail of this page in cinema mode, always on the right: the left edge is the
    // window's own.
    B.EdgeRail {
        id:stripEdge;z:20;atRight:true;x:parent.width-width;y:main.y+stage.y;height:stage.height;span:75
        allowed:roomPage.cinema&&roomPage.visible&&!roomPage.shell.viewChanging&&!roomPage.embedState.fullscreen
        held:preview.visible
    }
    Component {
        id:connectionPanel
        Flickable {
            id:connectionView;objectName:"roomConnection"
            contentHeight:facts.implicitHeight+24;clip:true;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:B.Scroll {}
            ColumnLayout {
                id:facts;x:16;y:6;width:parent.width-32
                height:Math.max(implicitHeight,connectionView.height-24);spacing:12
                RowLayout {
                    Layout.fillWidth:true;spacing:8
                    B.Icon {name:"film";tint:B.Theme.green}
                    B.Txt {
                        Layout.fillWidth:true;elide:Text.ElideRight;font.bold:true
                        text:roomPage.info.mumble&&roomPage.info.mumbleChannel===voice.info.channel?voice.info.room:"影厅"
                    }
                    B.Txt {text:roomPage.info.members.length+" / 8 人";color:B.Theme.dim}
                }
                Rectangle {Layout.fillWidth:true;implicitHeight:1;color:B.Theme.stroke}
                Repeater {
                    model:["连接方式","往返延迟","主控","我的座位"]
                    RowLayout {
                        required property int index
                        required property string modelData
                        Layout.fillWidth:true
                        B.Txt {text:parent.modelData;color:B.Theme.dim}
                        B.Txt {
                            Layout.fillWidth:true;horizontalAlignment:Text.AlignRight;elide:Text.ElideRight
                            text:parent.index===0?roomPage.status:parent.index===1?
                                (roomPage.info.demo||roomPage.info.rtt<0?"—":roomPage.info.rtt+" ms"):
                                parent.index===2?roomPage.info.members.find(m=>m.uid===roomPage.info.leader)?.name||"—":
                                roomPage.info.members.find(m=>m.uid===roomPage.info.me)?.seat||"—"
                        }
                    }
                }
                Item {Layout.fillHeight:true}
                B.Txt {
                    visible:!!roomPage.info.mumble;Layout.fillWidth:true;wrapMode:Text.Wrap
                    color:B.Theme.dim;font.pixelSize:B.Theme.textSmall
                    text:"好友进入同一 Mumble 频道后，选择「在当前频道同步」即可加入。"
                }
                B.Btn {visible:!roomPage.info.mumble;Layout.fillWidth:true;kind:"outline";symbol:"copy";text:"复制邀请链接";onClicked:screening.copyInvite()}
                B.Btn {Layout.fillWidth:true;kind:"normal";symbol:"route";text:"管理连接与切换影厅";onClicked:roomPage.shell.connection()}
                B.Btn {Layout.fillWidth:true;kind:"danger";symbol:"leave";text:roomPage.info.host&&roomPage.info.members.length>1?"结束影厅":"退出影厅";onClicked:desk.roomMenu("leave")}
            }
        }
    }
    Component {
        id:joinPanel
        Flickable {
            id:joinView
            // Somebody writes an address, or the connection is being made.
            readonly property bool typing:joinForm.busy||joinForm.leadJoin||within(Window.activeFocusItem)
            function within(o){for(;o;o=o.parent)if(o===joinForm)return true;return false}
            contentHeight:joinForm.implicitHeight+24;clip:true;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:B.Scroll {}
            B.RoomStart {
                id:joinForm;objectName:"previewStart";shell:roomPage.shell;inlineView:true
                x:14;y:2;width:joinView.width-28;goalWidth:width;viewportHeight:joinView.height-24
            }
        }
    }
    Component {
        id:hallPanel
        Flickable {
            id:hallScroll
            contentHeight:hallColumn.height+20;clip:true;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:B.Scroll {}
            Column {
                id:hallColumn;x:16;width:parent.width-32;spacing:12
                SeatGrid {width:parent.width;height:Math.round(Math.min(width*(roomPage.embedded?.62:.78),Math.max(168,hallScroll.height*.40)));screen:!roomPage.embedded}
                SpatialRow {visible:desk.installed("voice");anchors.horizontalCenter:parent.horizontalCenter}
                Rectangle {width:parent.width;height:1;color:B.Theme.stroke}
                RowLayout {
                    width:parent.width
                    B.Txt {text:"成员  "+roomPage.info.members.length+" / 8";color:B.Theme.dim;font.pixelSize:B.Theme.textSmall;Layout.fillWidth:true}
                    B.Btn {
                        visible:roomPage.info.members.length>1
                        objectName:visible?"syncDiagnostics":""
                        text:roomPage.info.health?.sourceWarnings?"核对片源 "+roomPage.info.health.sourceWarnings:"同步详情"
                        ink:roomPage.info.health?.sourceWarnings?B.Theme.red:B.Theme.accent
                        pixels:B.Theme.textCaption;implicitHeight:26;checked:roomPage.details
                        onClicked:roomPage.details=!roomPage.details
                    }
                }
                Roster {width:parent.width;details:roomPage.details}
                B.Btn {width:parent.width;height:34;kind:"normal";text:"＋  邀请成员";objectName:"roomInvite";onClicked:desk.roomMenu("invite")}
            }
        }
    }
    Component {
        id:chatPanel
        Item {
            readonly property bool typing:hallChat.typing
            B.HallChat {
                id:hallChat;anchors.fill:parent;line:roomPage.line;talk:voice.info;drafts:roomPage.shell?.voiceDrafts??null;news:roomPage.shell?.news??null
                // The chat of the panel, not the one of its preview.
                onVisibleChanged:if(visible&&enabled)roomPage.panelChat=hallChat
                Component.onCompleted:if(enabled)roomPage.panelChat=hallChat
                Component.onDestruction:if(roomPage.panelChat===hallChat)roomPage.panelChat=null
            }
        }
    }
    Component {
        id:timerPanel
        Flickable {
            contentHeight:timerColumn.height+20;clip:true;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:B.Scroll {}
            Column {
                id:timerColumn;x:18;width:parent.width-36;spacing:14
                TimerBody {width:parent.width;height:140}
                Rectangle {width:parent.width;height:1;color:B.Theme.stroke}
                B.Txt {text:"片源对齐";color:B.Theme.dim;font.pixelSize:B.Theme.textSmall}
                AlignBody {width:parent.width}
            }
        }
    }
    B.Later {
        id:handover;owner:roomPage
        B.Decision {
            property string targetUid
            property string targetName
            title:"确认转交主控";confirmText:"转交"
            message:"将主控交给 "+targetName+"？"
            onAccepted:screening.give(targetUid)
        }
    }
    B.Later {
        id:adjust;owner:roomPage
        B.Decision {
            id:offsetBox
            readonly property alias value:offsetValue
            width:310
            title:"本机偏移（秒）"
            acceptable:offsetValue.acceptableInput
            fields:[
                B.Field {
                    id:offsetValue;Layout.fillWidth:true
                    validator:DoubleValidator {bottom:-86400;top:86400;decimals:3;locale:"C";notation:DoubleValidator.StandardNotation}
                    onAccepted:if(acceptableInput){offsetBox.close();screening.offset(Number(text))}
                }
            ]
            onAccepted:screening.offset(Number(offsetValue.text))
        }
    }
}
