import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

import "qrc:/ui" as B

Item {
    id: roomPage
    property var shell
    signal browse()
    signal dismiss()
    property var info: screening.info
    property var time: screening.timeline
    readonly property bool chatMode:embedded?panel==="chat":!saved("hallMessagesFold")
    property var bubbles:({})
    Connections {
        target:screening
        function onChatChanged(){
            const rows=screening.messages
            if(!rows.length){roomPage.bubbles={};return}
            let msg=rows[rows.length-1]
            if(chatMode)unread=0
            else if(!msg.mine)unread++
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
    property alias boardView:board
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
    onEmbeddedChanged:if(!embedded){desk.releasePlayer();panel=""}
    Component.onDestruction:desk.releasePlayer()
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
        unread=0
        if(embedded)panel="chat"
        else desk.preference("hallMessagesFold",false)
    }
    function resetLayout(){
        for(let key of ["NoPlayer","NoMembers","NoTimer","NoAlign","TimerFold","PlayerFold","MembersFold","MessagesFold","Align","Flip"])
            desk.preference("hall"+key,false)
        board.reset()
    }
    function layoutMenu(){layoutPopup.popup(roomPage,Math.max(0,width-246),3)}
    function takeSeat(who){
        if(!who.uid)screening.chooseSeat(who.seat)
        else if(info.leading&&who.uid!==info.me){
            handover.targetName=who.name;handover.targetUid=who.uid;handover.open()
        }
    }
    B.ActionMenu {
        id:playOptions
        MenuItem {text:"选择本机片源…";onTriggered:desk.action("manual",0)}
        MenuItem {text:"影视库…";visible:!!desk.workspace;onTriggered:roomPage.browse()}
        MenuItem {text:"接管播放器…";onTriggered:desk.roomMenu("bind")}
        MenuItem {text:"对齐音轨与声音来源…";onTriggered:desk.roomMenu("track")}
        MenuSeparator{}
        MenuItem {text:"继续上次播放   "+roomPage.stamp(desk.continueAt);visible:desk.continueAt>0;enabled:roomPage.allow;onTriggered:desk.roomMenu("resume")}
        MenuItem {text:"重新同步";enabled:roomPage.time.ready;onTriggered:screening.resync(false)}
        MenuItem {text:roomPage.info.locked?"允许所有人控制":"仅主控可控制";enabled:roomPage.info.leading;onTriggered:screening.setLocked(!roomPage.info.locked)}
        MenuItem {text:"把所有人同步到我这里";enabled:roomPage.allow;onTriggered:screening.resync(true)}
        MenuSeparator{}
        MenuItem {text:"房间与连接";onTriggered:roomPage.shell.connection()}
        MenuItem {text:"房间操作与分享…";onTriggered:desk.roomMenu("tools")}
    }
    B.ActionMenu {
        id:layoutPopup
        MenuItem {text:board.editing?"完成编辑":"编辑布局";onTriggered:board.editing=!board.editing}
        MenuItem {text:roomPage.shell&&roomPage.shell.theater?"显示侧栏":"仅显示观影窗口"
            onTriggered:{roomPage.shell.openPage(2);roomPage.shell.theater=!roomPage.shell.theater;desk.layoutValue(roomPage.shell.scene,roomPage.shell.theater?2:0)}}
        MenuItem {text:"交换左右布局";onTriggered:roomPage.toggle("hallFlip")}
        MenuSeparator{}
        Repeater {
            model:["播放控制","影厅与定时"]
            delegate:MenuItem {
                required property string modelData
                required property int index
                property string key:"hallNo"+["Player","Members"][index]
                text:modelData;checkable:true;checked:!roomPage.saved(key)
                onTriggered:roomPage.toggle(key)
            }
        }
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
            readonly property real stepY:Math.min(available/4,stepX*.75)
            width:parent.width;height:stepY*4
            y:topSpace+20+Math.max(0,(available-height)/2)
            Repeater {
                model:6
                delegate:B.Txt {
                    required property int index
                    objectName:"seatNumber"+(index+1)
                    text:index+1;color:B.Theme.dim;font.pixelSize:12
                    x:grid.width/2+(index-2.5)*grid.stepX-width/2;y:-15
                }
            }
            Repeater {
                model:8
                delegate:B.Txt {
                    required property int index
                    text:"ABCD"[index%4];color:B.Theme.dim;font.pixelSize:13
                    x:grid.width/2+(index<4?-3.27:3.27)*grid.stepX-width/2;y:(index%4+.5)*grid.stepY-height/2
                }
            }
            Repeater {
                model:roomPage.info.seats
                delegate:B.Seat {
                    id:seat
                    required property int index
                    required property var modelData
                    mine:modelData.uid===roomPage.info.me
                    property string bubble:(roomPage.bubbles["@"+modelData.uid]||{}).body||""
                    x:grid.width/2+(index%6-2.5)*grid.stepX-width/2;y:(Math.floor(index/6)+.5)*grid.stepY-height/2
                    width:grid.stepX*.85;height:Math.min(width*.6,grid.stepY*.72);z:bubble?5:0
                    hovered:hit.containsMouse
                    objectName:"seat"+modelData.seat
                    nickname:roomPage.saved("hallNoNames")&&seat.modelData.uid?seat.modelData.seat:seat.modelData.name
                    MouseArea {
                        id:hit;anchors.fill:parent;cursorShape:Qt.PointingHandCursor;hoverEnabled:true
                        onClicked:roomPage.takeSeat(seat.modelData)
                        ToolTip.visible:containsMouse;ToolTip.delay:520;ToolTip.text:seat.modelData.seat+"  "+(seat.modelData.name||"换到这里")
                    }
                    Rectangle {
                        visible:!!seat.bubble;radius:10;color:"#edf0f5";height:words.height+14
                        width:Math.min(grid.width*.64,words.implicitWidth+22)
                        x:Math.min(grid.width-seat.x-width,Math.max(-seat.x,(seat.width-width)/2));y:-height-7
                        B.Txt {id:words;x:11;y:7;width:parent.width-22;text:seat.bubble;color:"#15191f";font.pixelSize:13;wrapMode:Text.WrapAnywhere;maximumLineCount:3}
                        Rectangle {width:8;height:8;rotation:45;color:parent.color;x:seat.width/2-parent.x-4;y:parent.height-5;z:-1}
                    }
                }
            }
        }
    }
    component SpatialRow: RowLayout {
        spacing:5
        B.Btn {symbol:"head";size:15;implicitHeight:28;rounding:14;pixels:12;text:"空间音效"
            checked:voice.audio.spatial===true||voice.audio.spatial==="true";fill:checked?B.Theme.selected:B.Theme.bubble;ink:checked?B.Theme.accent:B.Theme.dim;onClicked:voice.option("spatial",!checked)}
        B.Btn {symbol:"talk";size:15;implicitHeight:28;rounding:14;pixels:12;text:"影厅混响"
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
                    implicitWidth:28;implicitHeight:28;radius:14;color:parent.mine?B.Theme.deep:"#155c5d"
                    B.Txt {anchors.centerIn:parent;text:parent.parent.modelData.name.slice(0,1);color:"white"}
                }
                B.Txt {text:parent.modelData.name;Layout.fillWidth:true
                    HoverHandler {id:memberHover}
                    ToolTip.visible:memberHover.hovered
                    ToolTip.text:parent.modelData.name+"  ·  "+(parent.modelData.ready?
                        (parent.modelData.playing?"播放中":"已暂停")+"  "+parent.modelData.delay+" ms":"等待片源")
                }
                Badge {visible:parent.modelData.host&&people.width>228;label:"房主"}
                Badge {visible:parent.lead;label:"主控"}
                B.Txt {visible:people.width>205;text:parent.mine?"本机":parent.modelData.requesting?"申请中":parent.modelData.seat;color:B.Theme.dim;font.pixelSize:13}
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
                    width:parent.width;leftPadding:4;bottomPadding:5;font.pixelSize:12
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
            visible:people.details;width:parent.width;font.pixelSize:12;color:B.Theme.dim
            wrapMode:Text.Wrap;elide:Text.ElideNone;topPadding:4
            text:"相对主控估算，已扣除手动偏移。\n本机纠偏阈值 "+(roomPage.info.health?.thresholdMs||0)+" ms · 往返抖动 "+roomPage.info.jitter+" ms"
        }
    }
    component TimerBody: Item {
        B.Txt {text:"距离开播";color:B.Theme.dim;font.pixelSize:13}
        B.Txt {y:21;height:46;text:roomPage.remaining;color:B.Theme.day?B.Theme.accent:B.Theme.bright;font.pixelSize:34;font.letterSpacing:3}
        B.Txt {y:72;font.pixelSize:13;color:B.Theme.dim;text:roomPage.info.schedule?"本机时间  "+roomPage.info.schedule:"正在使用本机时间"}
        Flow {
            y:97;width:parent.width;spacing:4
            B.Btn {kind:"outline";text:"设置时间";pixels:13;enabled:roomPage.info.canControl;onClicked:roomPage.shell.schedule()
                TapHandler {acceptedButtons:Qt.RightButton;onTapped:desk.roomMenu("code")}}
            B.Btn {text:"复制约定码";pixels:13;enabled:!!roomPage.info.utc;onClicked:desk.roomMenu("copyTime")}
            B.Btn {text:"取消定时";pixels:13;enabled:!!roomPage.info.utc&&roomPage.info.canControl;onClicked:desk.roomMenu("cancel")}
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
                    pixels:13;Layout.fillWidth:true;onClicked:screening.nudge(modelData)}
            }
        }
    }
    component Badge: Rectangle {
        id:tag
        property string label
        color:B.Theme.selected;radius:6;implicitWidth:word.implicitWidth+16;implicitHeight:23
        B.Txt {id:word;text:tag.label;font.pixelSize:12;color:B.Theme.accent;anchors.centerIn:parent}
    }
    Item {
        anchors.fill:parent;visible:!roomPage.info.online
            ColumnLayout {
                anchors.centerIn:parent
                width:Math.min(parent.width-24,455)
                spacing:13
                RowLayout {B.Txt {text:"房间与连接";font.pixelSize:22;Layout.fillWidth:true} B.Btn {symbol:"close";onClicked:roomPage.dismiss()}}
                B.Txt {text:"选择局域网、Tailscale 或网页房间，两端各自播放";font.pixelSize:13;color:B.Theme.dim}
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
            height:!visible?0:roomPage.folded?50:152
            visible:!roomPage.saved("hallNoPlayer")
            Behavior on height {NumberAnimation{duration:B.Theme.motion;easing.type:Easing.OutCubic}}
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
                B.Btn {
                    objectName:"embedToggle";visible:roomPage.canEmbed
                    symbol:"film";size:16;pixels:13;text:roomPage.small?"":"嵌入画面"
                    tip:"嵌入画面";checked:roomPage.embedded
                    fill:checked?B.Theme.selected:"transparent";ink:checked?B.Theme.accent:B.Theme.dim
                    onClicked:roomPage.toggle("embedPlayer")
                }
                B.Btn {
                    text:roomPage.info.leading?"●  主控":roomPage.request?"取消申请":"申请主控";pixels:13
                    ink:roomPage.info.leading?B.Theme.green:B.Theme.accent
                    onClicked:if(roomPage.info.leading)desk.roomMenu("tools");else screening.requestLead(!roomPage.request)
                }
                B.Txt {visible:!roomPage.small;text:"全员可控";font.pixelSize:13;color:B.Theme.dim}
                B.SwitchBar {objectName:"roomControl";Accessible.name:"全员可控";checked:!roomPage.info.locked;enabled:roomPage.info.leading;onClicked:screening.setLocked(!checked)}
                B.Btn {symbol:"more";ink:B.Theme.dim;tip:"播放与房间操作";onClicked:playOptions.popup()}
                B.Btn {symbol:roomPage.folded?"right":"down";size:15;ink:B.Theme.dim;tip:roomPage.folded?"展开播放器":"收起播放器";onClicked:roomPage.toggle("hallPlayerFold")}
            }
            Item {
                visible:!roomPage.folded;x:18;y:46;width:parent.width-36;height:100
                // Row 2: progress with elapsed and total time.
                RowLayout {
                    width:parent.width;height:26;spacing:10
                    B.Txt {text:roomPage.stamp(progress.pressed?progress.value:roomPage.time.position);font.pixelSize:13;font.features:{"tnum":1}}
                    B.RangeBar {
                        id:progress;objectName:"movieProgress";Layout.fillWidth:true
                        enabled:roomPage.allow&&roomPage.time.duration>0
                        from:0;to:Math.max(1,roomPage.time.duration);value:roomPage.time.position
                        onPressedChanged:if(!pressed&&enabled)screening.seek(value)
                        Keys.onLeftPressed:screening.seek(value-10)
                        Keys.onRightPressed:screening.seek(value+10)
                        ToolTip.visible:pressed;ToolTip.text:roomPage.stamp(value)
                    }
                    B.Txt {text:roomPage.stamp(roomPage.time.duration);color:B.Theme.dim;font.pixelSize:13;font.features:{"tnum":1}}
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
                    B.Btn {
                        id:libraryShortcut;objectName:"playerLibrary"
                        anchors.verticalCenter:parent.verticalCenter
                        visible:roomPage.shell.hasLibrary;symbol:"library";size:17
                        text:roomPage.small?"":"影视库";tip:"打开本地资源"
                        onClicked:roomPage.browse()
                    }
                }
                RowLayout {
                    y:38;height:52;anchors.horizontalCenter:parent.horizontalCenter;spacing:roomPage.small?9:16
                    B.Btn {symbol:"back";size:26;tip:"快退 10 秒";enabled:roomPage.allow;onClicked:screening.seek(roomPage.time.position-10)}
                    B.Btn {symbol:roomPage.time.playing?"pause":"play";objectName:"togglePlay";kind:"primary";tip:roomPage.time.playing?"暂停":"播放"
                        implicitWidth:52;implicitHeight:52;rounding:26;size:23;enabled:roomPage.allow;onClicked:screening.toggle()}
                    B.Btn {symbol:"next";size:26;tip:"快进 10 秒";enabled:roomPage.allow;onClicked:screening.seek(roomPage.time.position+10)}
                }
                Row {
                    id:sound;anchors.right:parent.right;y:38+(52-29)/2;height:29;spacing:roomPage.small?4:7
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
                    B.Txt {height:29;width:39;color:B.Theme.dim;text:sound.enabled?Math.round(volume.value)+"%":"—";font.pixelSize:12}
                }
            }
        }
        Item {
            id:stage;objectName:"embedStage"
            visible:roomPage.embedded
            x:1;width:parent.width-2;height:board.height
            readonly property int strip:62
            readonly property int panelWidth:Math.round(Math.min(380,Math.max(300,width*.28)))
            readonly property bool open:roomPage.panel!==""
            B.Card {
                id:pictureCard;objectName:"pictureCard"
                width:Math.max(220,stage.width-stage.strip-10-(stage.open?stage.panelWidth+10:0));height:parent.height
                Behavior on width {enabled:!roomPage.still;NumberAnimation{duration:B.Theme.motion;easing.type:Easing.OutCubic}}
                color:"#07090c"
                Item {id:picture;objectName:"embedPicture";anchors.fill:parent;anchors.margins:6}
                Column {
                    anchors.centerIn:parent;spacing:12
                    visible:!roomPage.embedState.active||!roomPage.embedState.shown
                    B.Icon {name:"film";size:34;tint:B.Theme.dim;anchors.horizontalCenter:parent.horizontalCenter}
                    B.Txt {
                        anchors.horizontalCenter:parent.horizontalCenter;color:B.Theme.dim;font.pixelSize:14
                        text:roomPage.embedState.available?"":"未接管 PotPlayer"
                        visible:!!text
                    }
                    Row {
                        anchors.horizontalCenter:parent.horizontalCenter;spacing:8
                        visible:!roomPage.embedState.available
                        B.Btn {kind:"normal";text:"选择片源";onClicked:desk.action("manual",0)}
                        B.Btn {kind:"normal";text:"接管播放器";onClicked:desk.roomMenu("bind")}
                    }
                }
            }
            B.Card {
                id:sidePanel;objectName:"embedPanel"
                visible:stage.open;clip:true
                x:pictureCard.width+10;width:stage.panelWidth;height:parent.height
                B.Txt {x:18;y:10;height:32;font.pixelSize:18;text:({hall:"影厅",chat:"观影聊天",timer:"定时与对齐"})[roomPage.panel]||""}
                B.Btn {x:parent.width-width-10;y:10;symbol:"close";size:15;ink:B.Theme.dim;tip:"收起";onClicked:roomPage.panel=""}
                Loader {
                    x:0;y:48;width:parent.width;height:parent.height-48
                    active:stage.open&&roomPage.embedded
                    sourceComponent:roomPage.panel==="chat"?chatPanel:roomPage.panel==="timer"?timerPanel:hallPanel
                }
            }
            B.Card {
                id:strip;objectName:"embedStrip"
                x:parent.width-width;width:stage.strip;height:parent.height
                Column {
                    y:8;width:parent.width;spacing:4
                    Repeater {
                        model:[{key:"hall",label:"影厅",icon:"users"},{key:"chat",label:"聊天",icon:"chat"},{key:"timer",label:"定时对齐",icon:"clock"}]
                        delegate:Item {
                            id:stripEntry
                            required property var modelData
                            readonly property bool current:roomPage.panel===modelData.key
                            objectName:"embedTab-"+modelData.key
                            width:strip.width;height:58
                            Rectangle {anchors.fill:parent;anchors.margins:5;radius:10;color:stripEntry.current?B.Theme.selected:stripHit.containsMouse?B.Theme.bubble:"transparent"}
                            B.Icon {id:stripIcon;name:stripEntry.modelData.icon;size:20;tint:stripEntry.current?B.Theme.accent:B.Theme.dim;anchors.horizontalCenter:parent.horizontalCenter;y:10}
                            Rectangle {
                                visible:stripEntry.modelData.key==="chat"&&roomPage.unread>0
                                width:Math.max(16,count.implicitWidth+8);height:16;radius:8;color:B.Theme.red
                                x:stripIcon.x+stripIcon.width-6;y:stripIcon.y-6
                                B.Txt {id:count;anchors.centerIn:parent;text:roomPage.unread>99?"99+":roomPage.unread;color:"white";font.pixelSize:10}
                            }
                            B.Txt {anchors.horizontalCenter:parent.horizontalCenter;y:34;text:stripEntry.modelData.label;font.pixelSize:11;color:stripEntry.current?B.Theme.accent:B.Theme.dim}
                            MouseArea {
                                id:stripHit;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor
                                onClicked:{
                                    roomPage.panel=stripEntry.current?"":stripEntry.modelData.key
                                    if(roomPage.panel==="chat")roomPage.unread=0
                                }
                            }
                        }
                    }
                }
            }
            // Keep PotPlayer on the picture area. The C++ side also follows window moves itself.
            Timer {
                interval:100;repeat:true;triggeredOnStart:true
                running:roomPage.embedded&&roomPage.embedState.available
                onTriggered:{
                    if(!picture.visible||!roomPage.shell||roomPage.shell.mode!==2){desk.embedPlayer(0,0,0,0);return}
                    const at=picture.mapToItem(null,0,0)
                    desk.embedPlayer(at.x,at.y,picture.width,picture.height)
                }
                onRunningChanged:if(!running)desk.releasePlayer()
            }
        }
        B.Board {
            id:board;objectName:"hallBoard";visible:!roomPage.embedded
            reverse:roomPage.flipped
            tiles:[chatCard,hallCard]
            excluded:[false,roomPage.saved("hallNoMembers")]
            labels:["","聊天","影厅与定时"]
            readonly property real controlsHeight:player.visible?player.height+12:0
            width:parent.width-2;x:1;y:0;clip:true
            height:Math.max(0,parent.height-controlsHeight-32)
            B.Tile {
                id:chatCard;board:roomPage.boardView;slot:1
                collapsed:roomPage.saved("hallMessagesFold")
                RowLayout {
                    x:17;y:6;height:35;width:parent.width-31;spacing:5
                    B.Txt {
                        objectName:"roomChatTab";text:"聊天";font.pixelSize:18
                        MouseArea {anchors.fill:parent;onClicked:roomPage.setChat(true)}
                    }
                    Rectangle {
                        visible:roomPage.unread>0
                        implicitWidth:Math.max(18,unreadCount.implicitWidth+10);implicitHeight:18;radius:9;color:B.Theme.red
                        B.Txt {id:unreadCount;anchors.centerIn:parent;text:roomPage.unread>99?"99+":roomPage.unread;color:"white";font.pixelSize:11}
                    }
                    Item {Layout.fillWidth:true}
                    B.Btn {symbol:roomPage.saved("hallMessagesFold")?"right":"down";size:15;ink:B.Theme.dim;tip:roomPage.saved("hallMessagesFold")?"展开":"收起";onClicked:roomPage.toggle("hallMessagesFold")}
                }
                B.Messages {
                    id:roomChat;x:17;y:48;width:parent.width-34;height:parent.height-y-62
                    visible:!roomPage.saved("hallMessagesFold");entries:screening.messages
                    conversation:roomPage.info.me
                }
                B.Composer {
                    visible:!roomPage.saved("hallMessagesFold")
                    x:18;y:parent.height-52;width:parent.width-36
                    placeholder:"发送消息…";targetKey:roomPage.info.online?"room":""
                    onSubmitted:roomChat.positionViewAtEnd()
                }
            }
            B.Tile {
                property bool details:false
                property int tab:0
                id:hallCard;board:roomPage.boardView;slot:2;collapsed:roomPage.saved("hallMembersFold")
                natural:(tab?timeBody.height:hallBody.height)+60
                RowLayout {
                    x:12;y:5;height:38;width:parent.width-24;spacing:2
                    Repeater {
                        model:["影厅","定时与对齐"]
                        delegate:B.Btn {
                            required property int index
                            required property string modelData
                            readonly property bool current:hallCard.tab===index
                            objectName:index?"timeTab":"seatsTab"
                            text:modelData+(index===0?"  "+roomPage.info.members.length+"/8":index===1&&roomPage.info.utc&&!current?"  "+roomPage.remaining:"")
                            pixels:15;implicitHeight:36;ink:current?B.Theme.accent:B.Theme.dim
                            Rectangle {visible:parent.current&&!hallCard.collapsed;width:parent.width-16;x:8;height:2;y:parent.height-2;color:B.Theme.brand}
                            onClicked:{hallCard.tab=index;if(hallCard.collapsed)roomPage.toggle("hallMembersFold")}
                        }
                    }
                    Item {Layout.fillWidth:true}
                    B.Btn {
                        visible:hallCard.tab===0&&roomPage.info.members.length>1&&!hallCard.collapsed
                        objectName:visible?"syncDiagnostics":""
                        text:roomPage.info.health?.sourceWarnings?"核对片源 "+roomPage.info.health.sourceWarnings:"同步详情"
                        ink:roomPage.info.health?.sourceWarnings?B.Theme.red:B.Theme.accent
                        pixels:12;implicitHeight:26;checked:hallCard.details
                        onClicked:hallCard.details=!hallCard.details
                    }
                    B.Btn {symbol:hallCard.collapsed?"right":"down";size:15;ink:B.Theme.dim;tip:hallCard.collapsed?"展开":"收起";onClicked:roomPage.toggle("hallMembersFold")}
                }
                Column {
                    id:hallBody;visible:!hallCard.collapsed&&hallCard.tab===0
                    x:18;y:50;width:parent.width-36;spacing:10
                    SeatGrid {
                        id:seats;visible:roomPage.info.online
                        width:parent.width;height:Math.round(Math.max(150,Math.min(320,width*.62)))
                        screen:width>300
                    }
                    SpatialRow {visible:desk.installed("voice");anchors.horizontalCenter:parent.horizontalCenter}
                    Rectangle {width:parent.width;height:1;color:B.Theme.stroke}
                    Roster {id:people;width:parent.width;details:hallCard.details}
                    B.Btn {
                        width:parent.width;height:34;kind:"normal";text:"＋  邀请成员";objectName:"roomInvite"
                        onClicked:desk.roomMenu("invite")
                    }
                }
                Column {
                    id:timeBody;visible:!hallCard.collapsed&&hallCard.tab===1
                    x:18;y:54;width:parent.width-36;spacing:12
                    TimerBody {width:parent.width;height:134}
                    Rectangle {width:parent.width;height:1;color:B.Theme.stroke}
                    B.Txt {text:"片源对齐";color:B.Theme.dim;font.pixelSize:13}
                    AlignBody {id:alignTools;width:parent.width}
                }
            }
        }
        RowLayout {
            x:5;y:parent.height-24;width:parent.width-5;height:24;spacing:8
            B.Txt {MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:roomPage.shell.preferences(8)} text:"●  "+roomPage.status+"  "+(roomPage.info.demo?"":Math.max(0,roomPage.info.rtt)+" ms");color:B.Theme.green;font.pixelSize:13}
            B.Txt {text:roomPage.info.status;Layout.fillWidth:true;color:B.Theme.dim;font.pixelSize:13}
            B.Btn {visible:board.editing;text:"完成编辑";ink:B.Theme.accent;implicitHeight:26;onClicked:board.editing=false}
            B.Btn {text:"查看日志";pixels:13;implicitHeight:26;objectName:"openLogs";onClicked:roomPage.shell.logs()}
        }
    }
    Component {
        id:hallPanel
        Flickable {
            contentHeight:hallColumn.height+20;clip:true;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:B.Scroll {}
            Column {
                id:hallColumn;x:16;width:parent.width-32;spacing:12
                SeatGrid {width:parent.width;height:Math.round(width*.62);screen:false}
                SpatialRow {visible:desk.installed("voice");anchors.horizontalCenter:parent.horizontalCenter}
                Rectangle {width:parent.width;height:1;color:B.Theme.stroke}
                B.Txt {text:"成员  "+roomPage.info.members.length+" / 8";color:B.Theme.dim;font.pixelSize:13}
                Roster {width:parent.width}
                B.Btn {width:parent.width;height:34;kind:"normal";text:"＋  邀请成员";onClicked:desk.roomMenu("invite")}
            }
        }
    }
    Component {
        id:chatPanel
        Item {
            B.Messages {id:panelChat;x:12;y:0;width:parent.width-24;height:parent.height-64;entries:screening.messages;conversation:roomPage.info.me}
            B.Composer {
                x:14;y:parent.height-56;width:parent.width-28
                placeholder:"发送消息…";targetKey:roomPage.info.online?"room":""
                onSubmitted:panelChat.positionViewAtEnd()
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
                B.Txt {text:"片源对齐";color:B.Theme.dim;font.pixelSize:13}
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
