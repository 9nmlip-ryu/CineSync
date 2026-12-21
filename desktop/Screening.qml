import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "qrc:/ui" as B

Item {
    id: roomPage
    property var shell
    DropArea {
        anchors.fill:parent
        enabled:roomPage.visible&&roomPage.info.online&&!roomPage.shell?.settingsShown
        onEntered:drag=>{drag.accepted=drag.hasUrls}
        onDropped:drop=>{if(drop.hasUrls&&desk.dropSource(drop.urls))drop.accept(Qt.CopyAction)}
    }
    signal browse()
    signal dismiss()
    property var info: screening.info
    property var time: screening.timeline
    // Hover previews don't acknowledge messages. Only an open, foreground chat does.
    readonly property bool chatMode:embedded?panel==="chat":stage.mainWidth>0
    // Right strip: 影厅 / 定时对齐 (and 聊天 when the picture is embedded). Clicking the open entry closes it.
    property string plainTab:"hall"
    property bool details:false
    readonly property string current:embedded?panel:saved("hallMembersFold")?"":plainTab
    function pick(key){
        preview.dismiss()
        if(embedded){panel=panel===key?"":key}
        else if(key==="chat"){desk.preference("hallMembersFold",true);return}
        else if(current===key)desk.preference("hallMembersFold",true)
        else{plainTab=key;desk.preference("hallMembersFold",false)}
    }
    // A data-only Mumble transport carries no voice text messages.
    readonly property bool viaChannel:!!info.mumble && !!voice.info.online && !voice.info.syncOnly
    readonly property string chatLabel:viaChannel?"频道聊天":"房间聊天"
    readonly property string chatKey:viaChannel?voice.info.channelTarget:"room/"+(info.me||"")
    readonly property bool readingChat:visible&&enabled&&Window.active&&info.online&&!shell?.settingsShown&&!shell?.compact&&chatMode
    onReadingChatChanged:if(readingChat)unread=0
    readonly property bool readingChannel:viaChannel&&readingChat
    onReadingChannelChanged:voice.readingChannel(readingChannel)

    readonly property var feed:viaChannel?voice.channelMessages:screening.messages
    property var bubbles:({})
    Connections {
        target:screening
        function onChatChanged(){
            if(roomPage.viaChannel)return
            const rows=screening.messages
            if(!rows.length){roomPage.bubbles={};return}
            let msg=rows[rows.length-1]
            if(roomPage.readingChat)roomPage.unread=0
            else if(!msg.mine)roomPage.unread++
            if(!msg.sender||desk.setting("noBubbles"))return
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
    property int unread:0
    property int revision:0
    readonly property real tick:shell?shell.roomTime:Date.now()/1000
    readonly property string remaining:!info.utc?"--:--:--":info.utc<=tick?"已开播":stamp(Math.ceil(info.utc-tick))
    readonly property bool folded:saved("hallPlayerFold")
    readonly property bool flipped:saved("hallFlip")
    readonly property bool small:width<665
    readonly property bool still:desk.reduceMotion()
    readonly property bool canEmbed:Qt.platform.os==="windows"&&!webPlayer.selected
    readonly property bool embedded:info.online&&canEmbed&&saved("embedPlayer")
    readonly property var embedState:desk.embedding
    property string panel:""
    property string chatDraft:""
    onChatKeyChanged:chatDraft=""
    onEmbeddedChanged:if(!embedded){desk.releasePlayer();panel=""}
    Component.onDestruction:{desk.releasePlayer();if(typeof voice!=="undefined"&&voice)voice.readingChannel(false)}
    readonly property bool allow:time.ready&&info.canControl
    readonly property bool request:info.members.some(m=>m.uid===info.me&&m.requesting)
    readonly property string status:info.demo?"演示模式":info.online?(info.route||"已连接"):info.connecting?"正在连接":"未连接"
    Connections {target:desk;function onUpdated(){roomPage.revision++}}
    Connections {target:roomPage.shell||null;function onPreviewChatChanged(){roomPage.setChat(true)}}
    onInfoChanged:if(!info.online)unread=0
    function saved(key){const r=revision;return desk.setting(key)}
    function toggle(key){desk.preference(key,!desk.setting(key))}
    function stamp(value){
        let sec=Math.max(0,Math.floor(value||0))
        return [Math.floor(sec/3600),Math.floor(sec/60)%60,sec%60].map(n=>("0"+n).slice(-2)).join(":")
    }
    function setChat(show){
        if(!show)return
        if(embedded)panel="chat"
        else if(stage.narrow)desk.preference("hallMembersFold",true)
    }
    function restorePanel(tab,width){plainTab=tab;stage.desired=width}
    function resetLayout(){
        for(let key of ["NoPlayer","NoMembers","NoTimer","NoAlign","TimerFold","PlayerFold","MembersFold","MessagesFold","Align","Flip"])
            desk.preference("hall"+key,false)
        plainTab="hall"
        stage.desired=360;desk.layoutValue("hall-v4-width",360)
    }
    function layoutMenu(){layoutPopup.popup(roomPage,Math.max(0,width-246),3)}
    function seatTalking(m){
        const person=B.Theme.roomIdentity(m,info,voice.info)
        return !!(person&&person.id!==undefined&&person.talking&&!person.mute&&!person.deaf)
    }
    function takeSeat(who){
        if(!who.uid)screening.chooseSeat(who.seat)
        else if(info.leading&&who.uid!==info.me){
            handover.targetName=who.name;handover.targetUid=who.uid;handover.open()
        }
    }
    B.ActionMenu {
        id:leadMenu;objectName:"leadMenu"
        MenuItem {
            objectName:"roomControl";text:"全员可控";checkable:true;enabled:roomPage.info.leading
            checked:!roomPage.info.locked
            onTriggered:{screening.setLocked(!roomPage.info.locked);checked=Qt.binding(()=>!roomPage.info.locked)}
        }
        MenuItem {text:roomPage.request?"取消申请主控":"申请主控";visible:!roomPage.info.leading;onTriggered:screening.requestLead(!roomPage.request)}
        MenuItem {text:"把所有人同步到我这里";enabled:roomPage.allow;onTriggered:screening.resync(true)}
        MenuItem {text:"移交主控与房间操作…";visible:roomPage.info.leading;onTriggered:desk.roomMenu("tools")}
    }
    B.ActionMenu {
        id:playOptions
        // Fallbacks for when automatic detection picks the wrong window or track.
        property int windows:0
        onAboutToShow:windows=desk.playerWindows()
        MenuItem {text:"选择要同步的 PotPlayer 窗口…";visible:playOptions.windows>1;onTriggered:desk.roomMenu("bind")}
        MenuItem {text:"对齐音轨与声音来源…";onTriggered:desk.roomMenu("track")}
        MenuSeparator{}
        MenuItem {text:"继续上次播放   "+roomPage.stamp(desk.continueAt);visible:desk.continueAt>0;enabled:roomPage.allow;onTriggered:desk.roomMenu("resume")}
        MenuItem {text:"重新同步";enabled:roomPage.time.ready;onTriggered:screening.resync(false)}
        MenuSeparator{}
        MenuItem {text:"房间与连接";onTriggered:roomPage.shell.connection()}
        MenuItem {text:"查看日志";objectName:"openLogs";onTriggered:roomPage.shell.logs()}
        MenuItem {text:"房间操作与分享…";onTriggered:desk.roomMenu("tools")}
    }
    B.ActionMenu {
        id:layoutPopup
        MenuItem {text:roomPage.shell&&roomPage.shell.theaterOnly?"退出影院模式":"影院模式"
            onTriggered:roomPage.shell.setView(roomPage.shell.theaterOnly?0:2)}
        MenuItem {text:"交换左右布局";onTriggered:roomPage.toggle("hallFlip")}
        MenuSeparator{}
        MenuItem {text:"播放控制";checkable:true;checked:!roomPage.saved("hallNoPlayer");onTriggered:roomPage.toggle("hallNoPlayer")}
        MenuSeparator{}
        MenuItem {text:"恢复默认布局";onTriggered:roomPage.resetLayout()}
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
                    property string bubble:(roomPage.bubbles["@"+modelData.uid]||{}).body||""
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
                Badge {visible:parent.modelData.host&&people.width>228;label:"房主"}
                Badge {visible:parent.lead;label:"主控"}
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
                        MenuItem {text:"拒绝申请";visible:!!memberActions.member.requesting;onTriggered:screening.deny(memberActions.member.uid)}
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
                onClicked:{offsetValue.text=roomPage.info.offsetValue.toFixed(2);adjust.open();offsetValue.selectAll();offsetValue.forceActiveFocus()}}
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
        anchors.fill:parent;visible:!roomPage.info.online
            ColumnLayout {
                anchors.centerIn:parent
                width:Math.min(parent.width-24,455)
                spacing:13
                RowLayout {B.Txt {text:"房间与连接";font.pixelSize:B.Theme.textHeading;Layout.fillWidth:true} B.Btn {symbol:"close";onClicked:roomPage.dismiss()}}
                RowLayout {
                    B.Btn {kind:"normal";text:"单机定时播放";enabled:!roomPage.info.connecting;onClicked:desk.roomMenu("solo")}
                    B.Btn {kind:"normal";text:"Tailscale 重建";onClicked:{desk.saveName(nickname.text);desk.roomMenu("tailscale")}}
                    B.Btn {kind:"normal";text:webPlayer.enabled?"关闭网页连接":"连接网页扩展";onClicked:webPlayer.enable(!webPlayer.enabled)}
                }
                B.Field {
                    id:nickname
                    text:roomPage.shell?roomPage.shell.nickname:"我"
                    placeholderText:"你的昵称"
                    maximumLength:20
                    onEditingFinished:{desk.saveName(text);if(roomPage.shell)roomPage.shell.nickname=text}
                }
                B.Btn {
                    kind:"primary";Layout.fillWidth:true;text:roomPage.info.connecting?"查看连接进度":"创建或加入房间"
                    onClicked:{roomPage.shell.nickname=nickname.text;roomPage.shell.connection()}
                }
            }

        B.Txt {x:18;y:parent.height-36;width:parent.width-36;text:roomPage.info.status;color:B.Theme.accent}
    }
    Item {
        id:main
        anchors.fill:parent;anchors.topMargin:12;anchors.leftMargin:13;anchors.rightMargin:12;anchors.bottomMargin:7
        visible:roomPage.info.online
        B.Card {
            id:player;objectName:"playbackCard"
            anchors.bottom:parent.bottom;anchors.bottomMargin:32
            width:parent.width
            readonly property bool splitTools:roomPage.embedded&&roomPage.embedState.available&&width<900
            // Item.visible inherits the tab's visibility. Treating a tab
            // change as a fold animates the controls from zero on return and
            // repeatedly forces the native video window to resize.
            readonly property bool controlsEnabled:!roomPage.saved("hallNoPlayer")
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
            readonly property string statusText:!roomPage.time.ready?"等待片源":roomPage.info.waiting?"等待缓冲":roomPage.time.playing?"正在播放":"已暂停"
            readonly property string titleText:webPlayer.selected?webPlayer.status:roomPage.info.local||(roomPage.info.film?roomPage.info.film+"  "+roomPage.info.ep:"选择本机片源")
            // Row 1: what is playing, who controls it.
            RowLayout {
                x:16;y:9;height:32;width:parent.width-28;spacing:roomPage.small?4:8
                Badge {label:player.statusText;implicitHeight:22}
                B.Marquee {
                    objectName:"playerTitle";Layout.fillWidth:true;Layout.minimumWidth:0
                    text:player.titleText;font.pixelSize:roomPage.small?15:17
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
                    id:leadButton;objectName:"leadButton"
                    text:(roomPage.info.leading?"●  主控":roomPage.request?"取消申请":"申请主控")
                        +(roomPage.info.leading&&!roomPage.small?(roomPage.info.locked?" · 仅主控":" · 全员可控"):"")
                    pixels:B.Theme.textSmall;menu:true;ink:roomPage.info.leading?B.Theme.green:B.Theme.accent
                    onClicked:leadMenu.popup(leadButton,0,leadButton.height+4)
                }
                B.Btn {objectName:"playOptionsButton";symbol:"more";ink:B.Theme.dim;tip:"播放与房间操作";onClicked:playOptions.popup()}
                B.Btn {symbol:roomPage.folded?"right":"down";size:15;ink:B.Theme.dim;tip:roomPage.folded?"展开播放器":"收起播放器";onClicked:roomPage.toggle("hallPlayerFold")}
            }
            Item {
                visible:!roomPage.folded;x:18;y:46;width:parent.width-36;height:100
                // Row 2: progress with elapsed and total time.
                RowLayout {
                    width:parent.width;height:26;spacing:10
                    B.Txt {text:roomPage.stamp(progress.pressed?progress.value:roomPage.time.position);font.pixelSize:B.Theme.textSmall;font.features:{"tnum":1}}
                    B.RangeBar {
                        id:progress;objectName:"movieProgress";Layout.fillWidth:true
                        enabled:roomPage.allow&&roomPage.time.duration>0
                        from:0;to:Math.max(1,roomPage.time.duration);value:roomPage.time.position
                        onPressedChanged:if(!pressed&&enabled)screening.seek(value)
                        Keys.onLeftPressed:screening.seek(value-10)
                        Keys.onRightPressed:screening.seek(value+10)
                        ToolTip.visible:pressed;ToolTip.text:roomPage.stamp(value)
                    }
                    B.Txt {text:roomPage.stamp(roomPage.time.duration);color:B.Theme.dim;font.pixelSize:B.Theme.textSmall;font.features:{"tnum":1}}
                }
                // Row 3: source on the left, transport in the middle, local volume on the right.
                Row {
                    y:38;height:52;spacing:roomPage.small?4:8
                    B.Segmented {
                        id:sourceChoice;objectName:"sourceChoice"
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
                    B.Btn {symbol:"back";size:26;tip:"快退 10 秒";enabled:roomPage.allow;onClicked:screening.seek(roomPage.time.position-10)}
                    B.Btn {symbol:roomPage.time.playing?"pause":"play";objectName:"togglePlay";kind:"primary";tip:roomPage.time.playing?"暂停":"播放"
                        implicitWidth:52;implicitHeight:52;rounding:26;size:23;enabled:roomPage.allow||!!roomPage.info.manualHold;onClicked:screening.toggle()}
                    B.Btn {symbol:"next";size:26;tip:"快进 10 秒";enabled:roomPage.allow;onClicked:screening.seek(roomPage.time.position+10)}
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
                    enabled:roomPage.time.ready&&level>=0
                    B.Btn {
                        symbol:"speaker";size:17;implicitWidth:25;implicitHeight:29
                        ink:sound.level===0?B.Theme.accent:B.Theme.dim
                        tip:"本机音量，不同步给其他成员"
                        onClicked:{if(sound.level>0)sound.last=sound.level; screening.setLocalVolume(sound.level>0?0:sound.last)}
                    }
                    B.RangeBar {
                        id:volume;objectName:"playerVolume";width:roomPage.small?74:104;anchors.verticalCenter:parent.verticalCenter
                        from:0;to:100;stepSize:1
                        Accessible.name:"本机播放器音量"
                        Binding on value {when:!volume.pressed;value:Math.max(0,sound.level);restoreMode:Binding.RestoreNone}
                        onMoved:screening.setLocalVolume(Math.round(value))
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
            function videoWidth(w){return open?(w<700?0:w-stripWidth-20-panelWidthAt(w)):w-stripWidth-10}
            readonly property int mainWidth:videoWidth(width)
            B.Card {
                id:mainCard;objectName:roomPage.embedded?"pictureCard":"roomChatCard"
                visible:stage.mainWidth>0
                x:stage.flip?stage.width-stage.mainWidth:0
                width:stage.mainWidth;height:parent.height
                color:roomPage.embedded?"#07090c":B.Theme.card
                Behavior on width {enabled:!roomPage.still&&!split.pressed&&!roomPage.embedded&&!roomPage.shell?.viewChanging;SpringAnimation{spring:B.Theme.springSmooth;damping:B.Theme.dampSmooth;epsilon:.25}}
                Behavior on x {enabled:!roomPage.still&&!split.pressed&&!roomPage.embedded&&!roomPage.shell?.viewChanging;SpringAnimation{spring:B.Theme.springSmooth;damping:B.Theme.dampSmooth;epsilon:.25}}
                // Chat when not embedded.
                Item {
                    anchors.fill:parent;visible:!roomPage.embedded
                    B.Txt {
                        x:18;y:8;height:34;objectName:"roomChatTab";text:roomPage.chatLabel;font.pixelSize:B.Theme.textTitle
                        MouseArea {anchors.fill:parent;onClicked:roomPage.setChat(true)}
                    }
                    B.Messages {
                        id:roomChat;x:17;y:48;width:parent.width-34;height:parent.height-y-62
                        entries:roomPage.feed;conversation:roomPage.chatKey
                    }
                    B.Composer {
                        channelOnly:roomPage.viaChannel;enabled:!channelOnly||!voice.info.guard
                        x:18;y:parent.height-52;width:parent.width-36
                        placeholder:roomPage.viaChannel?"发送到当前频道…":"发送消息…";targetKey:roomPage.info.online&&!roomPage.embedded?roomPage.chatKey:""
                        onSubmitted:roomChat.positionViewAtEnd()
                    }
                }
                // PotPlayer's picture when embedded.
                Item {id:picture;objectName:"embedPicture";anchors.fill:parent;anchors.margins:6;visible:roomPage.embedded}
                Column {
                    anchors.centerIn:parent;spacing:12
                    visible:roomPage.embedded&&!roomPage.embedState.active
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
            B.Card {
                id:sidePanel;objectName:"roomPanel"
                // Keep the previous page alive through the exit. Never animate
                // the native video rectangle or intercept clicks while closing.
                property string shownKey:""
                Component.onCompleted:shownKey=roomPage.current
                readonly property string targetKey:roomPage.current
                onTargetKeyChanged:if(targetKey){
                    if(shownKey&&shownKey!==targetKey&&stage.open&&visible&&!roomPage.still)swapPage.restart()
                    shownKey=targetKey
                }
                property real reveal:stage.open?1:0
                Behavior on reveal {
                    enabled:roomPage.visible&&!roomPage.still&&!split.pressed
                    NumberAnimation {duration:B.Theme.layoutMotion;easing.type:Easing.OutCubic}
                }
                visible:stage.open||reveal>0;enabled:stage.open;clip:true
                opacity:reveal
                x:(stage.flip?stage.stripWidth+10:stage.width-stage.stripWidth-10-stage.panelWidth)
                    +(stage.flip?-1:1)*Math.round(24*(1-reveal))
                width:stage.panelWidth;height:parent.height
                B.Txt {x:18;y:10;height:32;font.pixelSize:B.Theme.textTitle;text:({hall:"影厅",chat:roomPage.chatLabel,timer:"定时与对齐"})[sidePanel.shownKey]||""}
                Loader {
                    id:sideContent
                    NumberAnimation {id:swapPage;target:sideContent;property:"opacity";from:.35;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
                    x:0;y:48;width:parent.width;height:parent.height-48
                    active:stage.open||sidePanel.reveal>0
                    sourceComponent:sidePanel.shownKey==="chat"?chatPanel:sidePanel.shownKey==="timer"?timerPanel:hallPanel
                }
            }
            B.Card {
                id:strip;objectName:"roomStrip"
                x:stage.flip?0:parent.width-width;width:stage.stripWidth;height:parent.height
                Column {
                    y:8;width:parent.width;spacing:4
                    Repeater {
                        model:[{key:"hall",label:"影厅",icon:"users",name:"seatsTab"},{key:"chat",label:roomPage.chatLabel,icon:"chat",name:"chatTab"},{key:"timer",label:"定时对齐",icon:"clock",name:"timeTab"}]
                        delegate:B.RailEntry {
                            id:stripEntry
                            required property var modelData
                            visible:modelData.key!=="chat"||roomPage.embedded||stage.narrow
                            objectName:modelData.name
                            width:strip.width;height:visible?58:0
                            title:modelData.label;glyph:modelData.icon
                            selected:roomPage.current===modelData.key||(preview.visible&&preview.key===modelData.key)
                            quiet:!stage.open
                            onHoveredChanged:if(hovered)preview.hover(stripEntry);else preview.leave(stripEntry)
                            count:modelData.key==="chat"?(roomPage.viaChannel?voice.info.channelBadge:roomPage.unread):0
                            barRight:!stage.flip
                            MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:roomPage.pick(stripEntry.modelData.key)}
                            Accessible.onPressAction:roomPage.pick(modelData.key)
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
                        width:strip.width;height:58
                        title:"嵌入画面";glyph:"film"
                        selected:roomPage.embedded;barRight:!stage.flip
                        MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:roomPage.toggle("embedPlayer")}
                        Accessible.role:Accessible.CheckBox;Accessible.checked:roomPage.embedded
                        Accessible.onPressAction:roomPage.toggle("embedPlayer")
                    }
                }
            }
            // Preview without changing the pinned panel, layout or video geometry.
            Popup {
                id:preview;objectName:"roomPreview"
                property string key:""
                property var anchorEntry:null
                readonly property bool allowed:roomPage.visible&&roomPage.enabled&&!roomPage.shell?.compact&&roomPage.info.online&&!stage.open&&
                    !roomPage.shell?.settingsShown&&!roomPage.embedState.fullscreen
                onAllowedChanged:if(!allowed)dismiss()
                function duplicate(entry){return entry?.modelData?.key==="chat"&&!roomPage.embedded&&stage.mainWidth>0}
                function dismiss(){offer.stop();linger.stop();anchorEntry=null;close()}
                function hover(entry){
                    if(!allowed||duplicate(entry)){dismiss();return}
                    anchorEntry=entry
                    linger.stop()
                    if(visible)present()
                    else offer.restart()
                }
                function present(){
                    if(!allowed||!anchorEntry?.hovered||duplicate(anchorEntry)){dismiss();return}
                    key=anchorEntry.modelData.key
                    open()
                    linger.restart()
                }
                function leave(entry){
                    if(anchorEntry===entry){offer.stop();if(visible)linger.restart()}
                }
                Timer {id:offer;interval:380;onTriggered:preview.present()}
                Timer {id:linger;interval:320;onTriggered:{
                    if(overPreview.hovered||preview.anchorEntry?.hovered||preview.key==="chat"&&previewInput.item?.typing)restart()
                    else preview.dismiss()
                }}
                popupType:roomPage.embedState.active?Popup.Window:Popup.Item
                x:stage.flip?stage.stripWidth+6:stage.width-stage.stripWidth-width-6
                y:0;width:Math.min(stage.panelWidth,420);height:stage.height;padding:1
                focus:false;modal:false
                // Use a stable hover target even for a separate popup window.
                enter:Transition {
                    NumberAnimation {property:"opacity";from:0;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
                }
                exit:Transition {
                    NumberAnimation {property:"opacity";to:0;duration:B.Theme.fast;easing.type:Easing.InCubic}
                }
                background:B.Card{}
                contentItem:Item {
                    HoverHandler {id:overPreview}
                    B.Txt {x:18;y:10;height:32;font.pixelSize:B.Theme.textTitle;text:({hall:"影厅",chat:roomPage.chatLabel,timer:"定时与对齐"})[preview.key]||""}
                    Loader {
                        id:previewInput
                        x:0;y:48;width:parent.width;height:parent.height-48
                        active:preview.visible
                        sourceComponent:preview.key==="chat"?chatPanel:preview.key==="timer"?timerPanel:hallPanel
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
                    !roomPage.shell.settingsShown&&!roomPage.shell.compact&&roomPage.visible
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
            B.Txt {MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:roomPage.shell.preferences(8)} text:"●  "+roomPage.status+"  "+(roomPage.info.demo?"":Math.max(0,roomPage.info.rtt)+" ms");color:B.Theme.green;font.pixelSize:B.Theme.textSmall}
            B.Txt {text:roomPage.info.status;Layout.fillWidth:true;color:B.Theme.dim;font.pixelSize:B.Theme.textSmall}

        }
    }
    Component {
        id:hallPanel
        Flickable {
            contentHeight:hallColumn.height+20;clip:true;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:B.Scroll {}
            Column {
                id:hallColumn;x:16;width:parent.width-32;spacing:12
                SeatGrid {width:parent.width;height:Math.round(width*(roomPage.embedded?.62:.78));screen:!roomPage.embedded}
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
            readonly property bool typing:composer.input.activeFocus
            B.Messages {id:panelChat;x:12;y:0;width:parent.width-24;height:parent.height-64;entries:roomPage.feed;conversation:roomPage.chatKey}
            B.Composer {
                id:composer
                Component.onCompleted:input.text=roomPage.chatDraft
                Connections {
                    target:composer.input
                    function onTextEdited(){roomPage.chatDraft=composer.input.text}
                }
                channelOnly:roomPage.viaChannel;enabled:!channelOnly||!voice.info.guard
                x:14;y:parent.height-56;width:parent.width-28
                placeholder:roomPage.viaChannel?"发送到当前频道…":"发送消息…";targetKey:roomPage.info.online?roomPage.chatKey:""
                onSubmitted:{roomPage.chatDraft="";panelChat.positionViewAtEnd()}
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
    B.Decision {
        id:handover
        property string targetUid
        property string targetName
        title:"确认转交主控";confirmText:"转交"
        message:"将主控交给 "+targetName+"？"
        onAccepted:screening.give(targetUid)
    }
    B.Decision {
        id:adjust
        width:310
        title:"本机偏移（秒）"
        acceptable:offsetValue.acceptableInput
        fields:[
            B.Field {
                id:offsetValue;Layout.fillWidth:true
                validator:DoubleValidator {bottom:-86400;top:86400;decimals:3;locale:"C";notation:DoubleValidator.StandardNotation}
                onAccepted:if(acceptableInput){adjust.close();screening.offset(Number(text))}
            }
        ]
        onAccepted:screening.offset(Number(offsetValue.text))
    }
}
