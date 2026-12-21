import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Item {
    id:root
    required property var shell
    required property bool firstUse
    property string salutation:""
    property bool hiddenByUser:desk.setting("homeSetupHidden")
    property bool simple:desk.setting("simpleHome")
    Connections {target:desk;function onUpdated(){root.simple=desk.setting("simpleHome");root.hiddenByUser=desk.setting("homeSetupHidden")}}
    readonly property bool motion:!simple&&!Theme.still&&visible&&!shell.settingsShown&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    property real viewportTop:0
    property real viewportBottom:height
    readonly property bool waveActive:voiceTrace.live
    readonly property var talk:shell.talk
    readonly property var room:shell.room
    property var time:screening.timeline
    readonly property var recent:voice.profiles.find(p=>p.recent)||voice.profiles[0]||({})
    readonly property bool online:talk.online
    readonly property bool showVoice:shell.hasVoice&&shell.homeShows("voice")
    readonly property bool showRoom:shell.hasSync&&shell.homeShows("sync")
    readonly property bool merged:!!(showVoice&&showRoom&&online&&room.online&&room.mumble&&talk.channel>=0&&talk.channel===room.mumbleChannel&&!talk.guard)
    property var library:shell.hasLibrary?desk.workspace:null
    readonly property var catalog:library?.homeRows??library?.movies??[]
    // Room statistics change frequently without changing the playing title.
    readonly property string mediaKey:room.online?(room.mediaPath||""):""
    readonly property var now:mediaKey?catalog.find(r=>r.path===mediaKey||r.url===mediaKey||r.parts?.some(p=>p.url===mediaKey)):null
    readonly property var art:now?(library.artwork[now.groupId]||now):({})
    readonly property var modules:shell.homeEntries.filter(e=>e.card&&shell.homeShows(e.key))
    readonly property var cells:modules.concat(shell.homeShows("quick")?[{key:"quick",page:-1}]:[])
    readonly property int count:cells.length
    readonly property bool stacked:width<620
    readonly property int columns:Math.max(1,Math.min(3,count,Math.floor(width/267)))
    readonly property int lowerRows:Math.ceil(count/columns)
    readonly property int gap:14
    readonly property int rowH:simple?210:stacked?274:306
    readonly property int lowerH:simple?202:232
    readonly property real total:Math.max(1,width-gap*(columns-1))
    readonly property real splitWidth:width-gap
    property var saved:desk.preferenceText("layout/homeWidths").split(",").map(Number)
    property real topSize:saved[0]||.436
    property real first:saved[1]||(columns===2?.55:.34)
    property real last:saved[2]||.32
    property real minVoice:Math.min(335,splitWidth*.427)
    property real minRoom:Math.min(406,splitWidth*.55)
    property real leftSize:Math.max(minVoice,Math.min(splitWidth-minRoom,splitWidth*topSize))
    property real lo:Math.max(250,Math.min(total-500,total*first))
    property real hi:Math.max(250,Math.min(total-lo-250,total*last))
    property real blend:merged?1:0
    Behavior on blend {enabled:root.motion&&root.showVoice&&root.showRoom;NumberAnimation{duration:920;easing.type:Easing.InOutCubic}}
    readonly property real topH:!showVoice&&!showRoom?0:rowH+(stacked&&showVoice&&showRoom?(rowH+gap)*(1-blend):0)
    readonly property real secondY:topH+(topH>0&&count?gap:0)
    implicitHeight:secondY+lowerRows*lowerH+Math.max(0,lowerRows-1)*gap
    function restoreWidths(){
        topSize=.436;first=columns===2?.55:.34;last=.32
        desk.navigation("homeWidths","")
    }
    function persist(){desk.navigation("homeWidths",[topSize,first,last].join(","))}
    function verifyVoice(){picker.resumeVerification()}
    function markVoice(){if(typeof shell.homeVoiceStarted!=="undefined")shell.homeVoiceStarted=true}
    function join(){
        if(talk.guard){picker.open();return}
        markVoice()
        if(online||!voice.profiles.length&&!talk.syncOnly){picker.open();return}
        picker.join()
    }
    function chooseVoice(){markVoice();picker.open()}
    function leaveAudio(){if(room.mumble)voice.setAudioEnabled(false);else voice.leave()}
    function leaveHall(){desk.roomMenu("leave")}
    readonly property real controlsBottom:m.y+m.height
    readonly property bool cancelable:m.waitingForResult&&m.pending
    function cancelJoin(){if(cancelable)m.submit()}
    function roomDraft(){return {method:m.chosen,invite:invite.text,nickname:connection.aliasName,
        port:connection.portNumber,address:connection.network}}
    function updateDraft(d){
        if(root.room.online||m.pending)return
        m.chosen=d.method;invite.text=d.invite;connection.aliasName=d.nickname
        if(d.port>0&&d.port<=65535)connection.portNumber=d.port
        connection.network=d.address;m.requestError=""
    }
    function stamp(n){n=Math.max(0,Math.floor(n||0));return [Math.floor(n/3600),Math.floor(n/60)%60,n%60].map(x=>String(x).padStart(2,"0")).join(":")}
    function rowCount(i){return Math.min(columns,count-i+i%columns)}
    function lowerWidth(i){
        const n=rowCount(i), col=i%columns
        if(n<=1)return width
        if(n===2){const w=width-gap,a=Math.max(250,Math.min(w-250,w*first));return col?w-a:a}
        return col===0?lo:col===1?total-lo-hi:hi
    }
    function lowerX(i){return i%columns===0?0:i%columns===1?lowerWidth(i-1)+gap:width-hi}
    component CardContext:TapHandler {
        required property string cardKey
        acceptedButtons:Qt.RightButton
        onTapped:point=>{
            cardActions.cardKey=cardKey
            cardActions.combined=cardKey==="sync"&&root.merged
            const pos=parent.mapToItem(root,point.position.x,point.position.y)
            cardActions.popup(root,pos.x,pos.y)
        }
    }
    ActionMenu {
        id:cardActions
        property string cardKey:""
        property bool combined:false
        MenuItem {
            text:cardActions.combined?"从首页移除同步观影":"从首页移除"
            onTriggered:root.shell.setHomeCard(cardActions.cardKey,false)
        }
        MenuItem {
            text:"从首页移除语音频道";visible:cardActions.combined;height:visible?implicitHeight:0
            onTriggered:root.shell.setHomeCard("voice",false)
        }
        MenuItem {text:"管理首页卡片";onTriggered:root.shell.manageHomeCards()}
    }
    component Panel:Rectangle {color:Theme.card;radius:18;border.color:Theme.line;clip:true}
    component Grip:MouseArea {
        required property int pair
        property bool start:false
        width:24;height:26;z:10;anchors.bottom:parent.bottom;x:start?0:parent.width-width
        property int rowSize:root.columns
        visible:pair<0?!root.stacked&&root.blend===0&&root.showVoice&&root.showRoom:rowSize>1
        cursorShape:Qt.SizeHorCursor;hoverEnabled:true;preventStealing:true
        ToolTip.visible:containsMouse&&!pressed&&!dragged;ToolTip.delay:650;ToolTip.text:"拖动调整相邻卡片宽度"
        property bool dragged:false
        onExited:dragged=false
        property real origin
        property real initial
        onPressed:m=>{origin=mapToItem(root,m.x,m.y).x;initial=pair<0?root.topSize:pair?root.last:root.first}
        onPositionChanged:m=>{
            if(!pressed)return
            let dx=mapToItem(root,m.x,m.y).x-origin,w=rowSize===2?root.width-root.gap:root.total
            if(pair<0)root.topSize=Math.min(1-root.minRoom/root.splitWidth,Math.max(root.minVoice/root.splitWidth,initial+dx/root.splitWidth))
            else if(pair===0)root.first=Math.max(250/w,Math.min(1-(250+(rowSize===3?root.hi:0))/w,initial+dx/w))
            else root.last=Math.max(250/w,Math.min(1-(root.lo+250)/w,initial-dx/w))
        }
        onReleased:{dragged=true;root.persist()}
        onCanceled:{if(pair<0)root.topSize=initial;else if(pair===0)root.first=initial;else root.last=initial}
        Item {anchors.centerIn:parent;width:12;height:12;scale:parent.start?-1:1
            Repeater{model:2;Rectangle{required property int index;x:index*4;y:5+index*2;width:11-index*4;height:1.5;rotation:-45;color:Theme.dim;opacity:.6}}
        }
    }
    component Faces:Row {
        id:faceRow
        required property var entries
        property bool cinema:false
        spacing:-5
        Item {id:departures;z:3}
        Component {
            id:exitFace
            Rectangle {
                id:ghost;required property string letter
                width:28;height:28;radius:14
                Txt {anchors.centerIn:parent;color:"#fff";text:parent.letter}
                ParallelAnimation {
                    running:true
                    NumberAnimation {target:ghost;property:"opacity";from:1;to:0;duration:230}
                    NumberAnimation {target:ghost;property:"scale";from:1;to:.5;duration:240;easing.type:Easing.InBack}
                    onFinished:ghost.destroy()
                }
            }
        }
        Repeater {
            onItemRemoved:(idx,item)=>{
                if(root.motion&&item&&faceRow.visible&&item.opacity>.5&&departures)
                    exitFace.createObject(departures,{x:item.x,y:0,color:item.color,letter:item.letter})
            }
            model:StableRows {id:faces;entries:faceRow.visible?faceRow.entries.slice(0,4).map(p=>Object.assign({},p,{faceKey:String(p.uid??p.id)})):[];keyField:"faceKey"}
            Rectangle {
                id:portrait
                required property string rowKey
                required property int index
                property var person:faces.byKey[rowKey]||({})
                property var member:faceRow.cinema?Theme.roomIdentity(person,root.room,root.talk):person
                property string letter:Theme.avatarText(member,root.talk)
                width:28;height:28;radius:14;color:Theme.avatarColor(member,root.talk)
                property real glow:member.talking?1:0
                Behavior on glow {enabled:root.motion&&faceRow.visible;NumberAnimation{duration:portrait.member.talking?65:300}}
                readonly property color ring:member.id!==undefined?Theme.speakerInk(member.id,root.talk.session):
                    Theme.day?color:Qt.lighter(color,1.95)
                border.width:1+glow*2;border.color:Theme.mix(Theme.card,ring,glow)
                Txt {anchors.centerIn:parent;color:"#fff";text:portrait.letter;font.pixelSize:text.length>1?11:14;visible:portraitPhoto.status!==Image.Ready}
                Image {id:portraitPhoto;anchors.centerIn:parent;width:20;height:20;visible:status===Image.Ready;sourceSize.width:48
                    source:portrait.member.avatar?"data:image/jpeg;base64,"+portrait.member.avatar:""}
                SequentialAnimation {
                    running:root.motion&&faceRow.visible
                    PropertyAction {target:portrait;property:"opacity";value:0}
                    PauseAnimation{duration:180+index*50}
                    ParallelAnimation {
                        NumberAnimation {target:portrait;property:"opacity";to:1;duration:140}
                        NumberAnimation {target:portrait;property:"scale";from:.6;to:1;duration:500;easing.type:Easing.BezierSpline;easing.bezierCurve:[.3,1.5,.5,1,1,1]}
                    }
                    onStopped:{portrait.opacity=1;portrait.scale=1}
                }
            }
        }
    }
    component AudioControls:Row {
        spacing:5
        Btn {kind:"normal";symbol:root.talk.mic?"mic":"mute";tip:root.talk.guard?"请先确认当前频道":root.talk.mic?"关闭麦克风":"打开麦克风";onClicked:if(root.talk.guard)root.shell.openPage(3);else voice.setMic(!root.talk.mic)}
        Btn {kind:"normal";symbol:root.talk.deaf?"deaf":"head";tip:root.talk.deaf?"开启耳机":"关闭耳机";checked:root.talk.deaf;onClicked:voice.setDeaf(!root.talk.deaf)}
    }
    HomeVoice {
        id:picker;shell:root.shell
        onSyncSelected:(profile,channel)=>connection.picked(profile,channel)
    }
    HomeSource {
        id:source;provider:root.library;rows:root.catalog;room:root.room
        onOpenLibrary:root.shell.openPage(0)
    }
    HomeConnect {
        id:connection;shell:root.shell;names:m.methodNames;method:m.method;previous:m.previous
        onApplied:chosen=>{m.chosen=chosen;m.requestError=""}
        onChooseServer:picker.pickSync()
        onReady:m.admit()
        onFailed:message=>m.requestError=message
    }
    component PageLink:Btn {
        implicitHeight:24;pixels:14;implicitWidth:88
        ink:hovered||visualFocus?Theme.accent:Theme.dim
    }
    Panel {
        id:v;objectName:"homeVoiceCard";height:root.rowH;width:root.stacked||!root.showRoom?parent.width:root.leftSize
        visible:root.showVoice&&root.blend<1;enabled:!root.merged&&root.blend<.12
        CardContext {cardKey:"voice"}
        opacity:Math.max(0,1-root.blend*1.9)
        readonly property bool guard:root.online&&!!root.talk.guard
        readonly property bool waiting:!root.online&&!!root.talk.busy&&!root.talk.syncOnly
        readonly property int pad:width<360?15:21
        Rectangle {
            anchors.fill:parent;radius:parent.radius
            gradient:Gradient {
                orientation:Gradient.Horizontal
                GradientStop{position:0;color:Theme.card}
                GradientStop{position:1;color:root.simple?Theme.card:Theme.mix(Theme.card,root.online?Theme.green:Theme.accent,.085)
                    Behavior on color{enabled:root.motion;ColorAnimation{duration:340}}}
            }
            border.color:Theme.line
        }
        RowLayout {
            x:v.pad;y:19;width:v.width-v.pad*2;spacing:6
            PageLink {objectName:"homeVoicePage";text:"语音频道 ↗";tip:"打开语音频道";onClicked:root.shell.openPage(3)}
            Item {Layout.fillWidth:true}
            Rectangle {width:6;height:6;radius:3;color:stateText.color}
            Txt {id:stateText;color:v.guard?Theme.dangerInk:root.online?Theme.green:Theme.dim;font.pixelSize:13
                text:v.guard?"待确认":root.online?(root.simple&&root.talk.members?.some(p=>p.talking)?"发言中":"已连接"):root.talk.retrying?"重新连接中":v.waiting?"连接中":"未连接"}
        }
        Txt {
            x:v.pad;y:root.simple?51:49;width:v.width-v.pad*2;visible:!root.online
            text:"未加入语音频道";font.bold:true;font.pixelSize:v.width<365?19:22;elide:Text.ElideRight
        }
        Row {
            x:v.pad;y:48;visible:root.online;spacing:6
            Icon {name:"network";size:15;tint:Theme.dim}
            Txt {width:v.width-v.pad*2-22;elide:Text.ElideRight;font.pixelSize:13;color:Theme.dim;text:root.talk.title||""}
        }
        RowLayout {
            x:v.pad;y:root.online?69:86;width:v.width-v.pad*2;spacing:8
            Behavior on y {enabled:root.motion;NumberAnimation{duration:340;easing.type:Easing.OutCubic}}
            Txt {text:root.online?root.talk.room:root.recent.lastChannel?("上次加入 · "+[root.recent.title,root.recent.lastChannel].filter(Boolean).join(" / ")):(root.recent.title||"尚未选择服务器")
                font.pixelSize:root.online?(v.width<365?20:24):14;color:root.online?Theme.ink:Theme.dim
                Behavior on font.pixelSize {enabled:root.motion;NumberAnimation{duration:320;easing.type:Easing.OutCubic}}
                font.bold:root.online;Layout.fillWidth:true;elide:Text.ElideRight}
            Faces {
                id:speakers;visible:!root.simple&&v.width>365&&(root.online||linger.running)
                entries:visible&&root.online?(root.talk.members||[]):[]
                Timer {id:linger;interval:260}
                Connections {target:root;function onOnlineChanged(){if(!root.online&&root.motion)linger.restart();else linger.stop()}}
            }
            Txt {id:onlineLabel;visible:root.online;color:Theme.dim;text:(root.talk.members?.length||0)+" 人在线";font.pixelSize:13
                SequentialAnimation on opacity {
                    running:root.motion&&root.online&&v.visible
                    PropertyAction{value:0}
                    PauseAnimation{duration:450}
                    NumberAnimation{to:1;duration:220}
                    onStopped:onlineLabel.opacity=1
                }
            }
        }
        RowLayout {
            x:v.pad;y:parent.height-60;width:parent.width-2*v.pad;spacing:7
            Btn {objectName:"homeOpenVoice";kind:"primary";implicitHeight:39
                tip:!root.online&&!v.waiting&&!root.talk.syncOnly?"先连接服务器分配的频道，再从实时列表切换":""
                text:v.guard?"确认频道并保持闭麦":root.online?"切换频道":root.talk.pending||root.talk.passwordNeeded?"继续验证":v.waiting?"取消连接":root.talk.syncOnly&&root.talk.connected?"加入语音":!voice.profiles.length?"选择服务器":"加入语音"
                enabled:!v.guard||!root.talk.moving
                onClicked:if(v.guard)voice.action("confirm",-1,root.talk.channelTarget);else if(!root.online&&(root.talk.pending||root.talk.passwordNeeded))root.chooseVoice();else if(v.waiting)voice.leave();else root.join()}
            Item {Layout.fillWidth:true}
            AudioControls{visible:root.online&&!v.guard}
            Btn {visible:root.online;kind:"normal";symbol:"leave";tip:"退出语音";ink:Theme.red;onClicked:root.leaveAudio()}
            Btn {objectName:"homeServers";visible:!root.online&&voice.profiles.length>0&&!v.waiting;kind:"flat";fill:Theme.bubble;implicitHeight:39;text:"选择服务器";onClicked:root.chooseVoice()}
        }
        Txt {
            visible:v.guard||(!root.online&&!!root.talk.notice&&root.talk.notice!=="已断开"&&!root.talk.busy)
            x:v.pad;y:parent.height-90;width:parent.width-2*v.pad;elide:Text.ElideRight;font.pixelSize:13
            text:v.guard?"频道已变更，已闭麦，请确认当前频道":root.talk.notice||"";color:v.guard?Theme.dangerInk:Theme.dim
        }
        Grip {objectName:"homeDivider";pair:-1}
    }
    Panel {
        id:m;objectName:"homeRoomCard";visible:root.showRoom;height:root.rowH
        CardContext {cardKey:"sync"}
        x:root.stacked||!root.showVoice?0:(root.leftSize+root.gap)*(1-root.blend)
        y:root.stacked&&root.showVoice?(height+root.gap)*(1-root.blend):0
        width:root.width-x
        z:1
        readonly property bool joined:root.blend>.45
        readonly property bool combined:root.merged&&joined
        readonly property bool narrowJoined:combined&&copyWidth<426
        readonly property int pad:width<400?15:21
        readonly property int space:root.simple?pad:foyer.occupied+14
        readonly property real copyWidth:Math.max(120,width-space-pad)
        readonly property bool pending:!!root.room.connecting||connection.working
        readonly property var offered:hasInvite?voice.offer(invite.text.trim()):({})
        readonly property bool directLink:invite.text.trim().startsWith("cinesync://")
        readonly property bool webLink:invite.text.trim().startsWith("https://")
        readonly property string linkKind:directLink?"直连邀请":webLink?"网页邀请":"房间邀请"
        readonly property bool throughVoice:!hasInvite&&method==="mumble"
        readonly property string heading:hasInvite?linkKind:throughVoice?"MUMBLE":methodNames[method]
        readonly property string subject:hasInvite?(directLink||webLink?"受邀影厅":"待验证"):throughVoice?connection.displayChannel:"我的影厅"
        readonly property string detail:hasInvite?(offered.invited?"附语音邀请":"入厅后核实"):throughVoice?connection.displayServer:
            method==="interface"?(connection.selectedAddress||"选择网卡"):method==="lan"?"同一局域网":connection.aliasName||root.shell.nickname||"我"
        readonly property var methodNames:({"auto":"自动选择","mumble":"Mumble 频道","tailscale":"Tailscale","lan":"局域网","interface":"指定网卡","web":"网页房间"})
        property string previous:desk.preferenceText("layout/roomMethod")
        property string chosen:""
        readonly property string method:chosen||(methodNames[previous]?previous:"auto")
        readonly property bool hasInvite:!!invite.text.trim()
        readonly property bool invalid:hasInvite&&!desk.validInvitation(invite.text)
        readonly property bool allowed:!sending&&(pending?waitingForResult:!invalid)
        readonly property string actionLabel:pending?(waitingForResult?"取消加入":"连接中…"):hasInvite?"加入影厅":
            throughVoice?(!root.talk.connected&&!connection.selection&&!connection.recent?"选择频道":"进入频道同步"):"创建影厅"
        readonly property string leaveLabel:root.room.host&&root.room.members?.length>1?"结束影厅":"退出影厅"
        property string requestError:""
        property bool sending:false
        property bool waitingForResult:false
        Connections {
            target:screening
            function onChanged(){
                if(screening.info.online){
                    m.previous=desk.preferenceText("layout/roomMethod")
                    m.chosen="";m.waitingForResult=false;m.requestError="";invite.clear();connection.resetChoice()
                }else if(m.waitingForResult&&!screening.info.connecting&&!m.sending){
                    m.waitingForResult=false;m.requestError=screening.info.status||"请检查连接设置"
                }
            }
        }
        function submit(){
            if(root.room.online||!allowed)return
            if(pending){
                waitingForResult=false
                screening.leave()
                requestError="已取消加入"
                return
            }
            connection.lastAddress=desk.preferenceText("layout/roomAddress")
            requestError=""
            if(throughVoice){
                if(connection.stale){
                    connection.edit();connection.problem="频道已变化，请核对服务器与频道后更新票面";return
                }
                if(!root.talk.connected){
                    if(root.talk.busy){requestError="请先完成服务器连接";return}
                    connection.startLink();return
                }
                if(root.talk.guard||root.talk.moving||root.talk.channel<0){requestError="请先确认当前频道";return}
            }
            if(!hasInvite&&method==="interface"&&!screening.addresses.includes(connection.selectedAddress)){
                connection.edit();connection.problem="请选择可用的网卡";return
            }
            admit()
        }
        function admit(){
            if(root.room.online||root.room.connecting||sending)return
            sending=true
            try{
                requestError=root.shell.homeTicket(invite.text.trim(),method,false,{
                    nickname:connection.aliasName,address:connection.selectedAddress,port:connection.portNumber})||""
                waitingForResult=!!root.room.connecting
            }finally{sending=false}
        }
        Foyer {
            id:foyer;anchors.fill:parent;visible:!root.simple;active:root.motion&&root.showRoom
            webSource:!!root.now?.web||/^https?:/i.test(root.room.mediaPath||"");available:m.allowed;ticketAction:m.actionLabel
            ticketKind:m.heading;ticketName:m.subject;ticketDetail:m.detail
            ticketIcon:m.hasInvite?"film":m.throughVoice?"head":m.method==="web"?"browser":m.method==="interface"||m.method==="tailscale"?"route":"network"
            inside:root.room.online;showing:root.room.online&&(!!root.room.film||!!root.room.local||root.time.ready)
            art:root.art;sourceName:root.room.mediaPath||"";pending:m.pending||m.sending;hasInvite:m.hasInvite
            baseWidth:root.stacked||!root.showVoice?root.width:(root.width-root.gap)*.565
            onJoinRequested:m.submit()
        }
        Column {
            x:m.pad;y:root.simple?15:21;width:m.copyWidth;spacing:root.simple?5:9
            Row {spacing:7
                Icon {name:"film";size:16;tint:Theme.dim;anchors.verticalCenter:parent.verticalCenter}
                PageLink {visible:m.joined;text:"语音频道 ↗";onClicked:root.shell.openPage(3)}
                PageLink {objectName:"homeScreenPage";text:"同步观影 ↗";tip:"打开同步观影";onClicked:root.shell.openPage(2)}
            }
            Txt {width:parent.width;font.pixelSize:m.copyWidth<201?18:m.copyWidth<248?20:root.simple?21:26;font.bold:true;elide:Text.ElideRight
                text:!root.room.online?(m.pending?(m.hasInvite?"正在联系影厅":"正在创建影厅"):"尚未加入影厅"):(root.now?.homeTitle||root.now?.displayTitle||root.room.local||root.room.film||(root.time.ready?"正在观影":root.room.mumble&&!m.joined?root.talk.room:"暂无排片"))+(root.room.ep?"  "+root.room.ep:"")}
            Txt {width:parent.width;color:m.requestError||m.invalid?Theme.dangerInk:Theme.dim;font.pixelSize:13;elide:Text.ElideRight
                text:m.joined?[root.talk.title,root.talk.room,root.time.ready?(root.time.playing?"正在放映":"已暂停"):""].filter(Boolean).join("  /  "):root.room.online?(!root.room.film&&!root.time.ready?"已入厅":root.time.playing?"正在放映":"已暂停"):m.pending&&m.waitingForResult?"正在尝试连接 · "+(root.room.attempt||1)+" / 4":m.invalid?"请粘贴完整的房间邀请链接":m.requestError||(m.hasInvite?(m.offered.invited?"仅加入影厅，不会自动加入语音":"使用邀请中的连接方式"):m.throughVoice?(root.talk.connected?"与当前频道同步 · ":"")+[connection.displayServer,connection.displayChannel].join(" / "):"留空创建，填入邀请后加入")}
            Row {visible:root.room.online;spacing:8
                Faces {cinema:true;visible:!root.simple&&m.copyWidth>(m.joined?332:246);entries:visible?(root.room.members||[]):[]}
                Txt {height:28;verticalAlignment:Text.AlignVCenter;color:Theme.dim;font.pixelSize:13;text:(root.room.members?.length||0)+" 人在厅"+(m.joined&&m.copyWidth>220?"   ·   "+root.talk.members.length+" 人在线":"")}
                Btn {objectName:"homeInvite";text:"邀请";implicitHeight:28;pixels:13;kind:"flat";ink:Theme.accent
                    tip:root.room.mumble?"请朋友进入同一台 Mumble 服务器的同一频道":"复制邀请链接"
                    onClicked:if(root.room.mumble)root.shell.connection();else desk.roomMenu("invite")}
            }
        }
        Column {
            x:m.pad;spacing:10;visible:!root.room.online
            width:Math.min(m.copyWidth,root.simple?420:Math.max(218,Math.min(310,m.width*.46)))
            y:root.simple?m.height-height-15:foyer.ticketMidY-height+20
            Btn {
                id:methodButton;objectName:"homeRoomMethod";width:parent.width
                implicitHeight:root.simple?32:38;alignLeft:true;kind:"flat";fill:Qt.alpha(Theme.bubble,.80)
                symbol:"settings";size:16;menu:true;pixels:width<202?12:13
                enabled:!m.sending&&!m.pending&&!m.hasInvite
                text:m.hasInvite?m.linkKind:m.methodNames[m.method]+(m.chosen||!m.previous?"":" · 上次使用")
                onClicked:connection.edit()
            }
            RowLayout {width:parent.width;spacing:6
                Field {
                    id:invite;objectName:"homeInviteInput";placeholderText:"房间邀请链接（可选）"
                    maximumLength:2800;echoMode:activeFocus?TextInput.Normal:TextInput.Password
                    Layout.fillWidth:true;Layout.minimumWidth:50;Layout.preferredHeight:40;font.pixelSize:width<195?12:13
                    enabled:!m.pending;leftPadding:32
                    Txt {x:11;anchors.verticalCenter:parent.verticalCenter;font.pixelSize:19;color:Theme.dim;text:"#"}
                    onTextChanged:m.requestError=""
                    onAccepted:if(m.hasInvite)m.submit();else if(!root.simple)foyer.focusAction();else simpleJoin.forceActiveFocus()
                }
                Btn {id:simpleJoin;visible:root.simple;kind:"primary";text:m.actionLabel;enabled:m.allowed;onClicked:m.submit()}
            }
        }
        Row {x:m.pad;y:parent.height-(root.time.ready?79:61);spacing:6;visible:root.room.online
            Btn {objectName:"homeChooseSource";visible:!root.time.ready||!root.room.canControl
                text:root.room.leading?"选片放映":m.copyWidth<218?"选片":"选择本机片源";symbol:m.copyWidth>207?"play":""
                kind:"primary";implicitHeight:36;onClicked:source.open()}
            Btn {visible:root.time.ready&&!!root.room.canControl;kind:"primary";implicitHeight:36;text:root.time.playing?"暂停":"播放";tip:"同步给全厅";onClicked:screening.toggle()}
            Btn {visible:root.time.ready&&!!root.room.canControl;symbol:"film";kind:"normal";tip:"更换片源";onClicked:source.open()}
            Btn {visible:m.combined&&m.copyWidth>=315;text:m.narrowJoined?"":"切换频道";symbol:m.narrowJoined?"talk":"";tip:"切换频道";kind:"normal";onClicked:root.chooseVoice()}
            AudioControls {visible:m.combined&&m.copyWidth>=355}
            Btn {objectName:"homeLeaveHall";kind:"danger";text:m.combined?"退出":m.copyWidth<225&&!root.room.host?"":m.leaveLabel;symbol:!m.combined&&m.copyWidth<225&&!root.room.host?"leave":"";tip:m.combined?"退出选项":m.leaveLabel;menu:m.combined;onClicked:if(m.combined)exitMenu.popup();else root.leaveHall()
                ActionMenu{id:exitMenu
                    MenuItem {text:"切换频道";visible:m.copyWidth<315;height:visible?implicitHeight:0;onTriggered:root.chooseVoice()}
                    MenuItem {text:root.talk.mic?"关闭麦克风":"打开麦克风";visible:m.copyWidth<355;height:visible?implicitHeight:0;onTriggered:if(!root.talk.guard)voice.setMic(!root.talk.mic)}
                    MenuItem {text:root.talk.deaf?"开启耳机":"关闭耳机";visible:m.copyWidth<355;height:visible?implicitHeight:0;onTriggered:voice.setDeaf(!root.talk.deaf)}
                    MenuItem{text:"只退出语音";onTriggered:root.leaveAudio()}
                    MenuItem{text:"只退出影厅";onTriggered:root.leaveHall()}
                    MenuItem{text:"同时退出";onTriggered:desk.roomMenu("leaveBoth")}
                }
            }
        }
        RowLayout {visible:root.room.online&&root.time.ready;x:18;y:parent.height-30;width:parent.width-36
            Txt {text:root.stamp(root.time.position);font.pixelSize:12}
            Rectangle {height:4;radius:2;color:Theme.line;Layout.fillWidth:true
                Rectangle{radius:2;color:Theme.accent;height:4;width:parent.width*Math.min(1,root.time.position/Math.max(1,root.time.duration))}}
            Txt {text:root.stamp(root.time.duration);font.pixelSize:12}
        }
        Grip {pair:-1;start:true}
    }
    VoiceWave {
        id:voiceTrace;objectName:"homeVoiceWave"
        info:root.talk;visible:root.showVoice&&!root.simple
        animate:root.motion&&root.showVoice&&root.viewportBottom>y&&root.viewportTop<y+height
        width:v.width+(root.width-v.width-m.space)*root.blend;height:128-root.blend*54
        y:root.rowH*.536-height/2+root.blend*15
        z:root.blend>.42?2:0
        opacity:root.blend<=.42?1:Math.min(1,(root.blend-.42)*4)
    }
    Repeater {
        model:StableRows {id:cardRows;keyField:"key";entries:root.cells}
        Panel {
            id:moduleCard
            required property string rowKey
            required property int index
            readonly property var entry:cardRows.byKey[rowKey]
            readonly property int page:entry?.page??-1
            readonly property int col:index%root.columns
            readonly property int rowSize:root.rowCount(index)
            readonly property bool awake:root.motion&&visible&&root.viewportBottom>y&&root.viewportTop<y+height
            objectName:"homeCell-"+rowKey
            CardContext {cardKey:moduleCard.rowKey}
            x:root.lowerX(index);width:root.lowerWidth(index);height:root.lowerH
            y:root.secondY+Math.floor(index/root.columns)*(height+root.gap)
            Loader {
                anchors.fill:parent
                sourceComponent:!moduleCard.entry?null:moduleCard.rowKey==="quick"?quick:moduleCard.entry.legacy?network:provided
                Component {
                    id:provided
                    HomeCardSlot {
                        entry:moduleCard.entry;simple:root.simple;awake:moduleCard.awake
                        onOpen:if(moduleCard.page>=0)root.shell.openPage(moduleCard.page)
                    }
                }
                Component{id:network;SignalGlobe {simple:root.simple;awake:moduleCard.awake;provider:moduleCard.entry?.source;onOpen:root.shell.openPage(moduleCard.page)}}
                Component {id:quick
                    Item {
                        id:shortcuts
                        readonly property bool setup:root.firstUse
                        objectName:setup?"homeSetup":"homeQuick"
                        readonly property int pad:width<300?15:20
                        Row {
                            visible:!root.simple&&!shortcuts.setup;anchors.right:parent.right;anchors.rightMargin:shortcuts.pad-5;y:14;spacing:-17
                            Repeater {model:3
                                Icon {required property int index;name:"right";size:34;tint:Theme.accent;opacity:.6-index*.13}
                            }
                            SequentialAnimation on opacity {running:root.motion&&!shortcuts.setup&&root.viewportBottom>moduleCard.y+y&&root.viewportTop<moduleCard.y+y+height;loops:Animation.Infinite;NumberAnimation{from:.55;to:1;duration:1450}NumberAnimation{to:.55;duration:1450}}
                        }
                        Row {
                            x:shortcuts.pad;y:19;spacing:9
                            Txt {text:shortcuts.setup?"快速开始":"快速访问";font.pixelSize:14}
                            Txt {objectName:"homeGreeting";visible:shortcuts.width>(shortcuts.setup?338:255)
                                text:root.salutation;color:Theme.dim;font.pixelSize:12;anchors.verticalCenter:parent.verticalCenter}
                        }
                        Btn {visible:shortcuts.setup&&root.shell.hasLibrary&&Qt.platform.os==="windows";text:"添加目录";pixels:12;ink:Theme.accent;y:11;anchors.right:hideSetup.left;onClicked:desk.workspace.action("add",0)}
                        Btn {id:hideSetup;visible:shortcuts.setup;text:"不再显示";pixels:12;ink:Theme.dim;y:11;anchors.right:parent.right;anchors.rightMargin:shortcuts.pad-8
                            onClicked:{desk.preference("homeSetupHidden",true);root.hiddenByUser=true}}
                        Grid {
                            x:shortcuts.pad;y:54;width:parent.width-2*x;height:parent.height-y-shortcuts.pad
                            columns:2;spacing:9
                            Repeater {
                                model:shortcuts.setup?["添加服务器","导入 Mumble",Qt.platform.os==="windows"?"设置播放器":"打开影视库","浏览器扩展"]:[v.guard?"确认频道并保持闭麦":root.online?"切换频道":"加入语音","观看记录","管理追番","下载管理"]
                                AbstractButton {
                                    id:shortcut
                                    required property string modelData
                                    required property int index
                                    width:(parent.width-parent.spacing)/2;height:(parent.height-parent.spacing)/2
                                    text:modelData;hoverEnabled:true
                                    enabled:shortcuts.setup?(index<2?root.shell.hasVoice:index===2&&Qt.platform.os!=="windows"?root.shell.hasLibrary:root.shell.hasSync):(!index?root.shell.hasVoice:root.shell.hasLibrary)
                                    opacity:enabled?1:.46
                                    background:Rectangle {radius:10;color:shortcut.down?Theme.selected:shortcut.hovered?Theme.hover:Theme.bubble;border.color:shortcut.visualFocus?Theme.accent:"transparent"}
                                    contentItem:Column {
                                        spacing:5;topPadding:(height-(root.simple?0:26)-nameLabel.implicitHeight)/2
                                        Icon {visible:!root.simple;anchors.horizontalCenter:parent.horizontalCenter
                                            name:(shortcuts.setup?["plus","importFile","play","network"]:["head","clock","calendar","importFile"])[shortcut.index];size:21;tint:Theme.accent}
                                        Txt {id:nameLabel;width:parent.width;horizontalAlignment:Text.AlignHCenter;font.pixelSize:shortcut.width<115?12:14;text:shortcut.text;elide:Text.ElideRight}
                                    }
                                    onClicked:{
                                        if(shortcuts.setup){
                                            if(!index)desk.shellOptions("addServer")
                                            else if(index===1)voice.importMumble()
                                            else if(index===2){if(Qt.platform.os==="windows")Qt.callLater(desk.action,"player",0);else root.shell.openPage(0)}
                                            else root.shell.preferences(13)
                                        }else if(!index){if(v.guard)voice.action("confirm",-1,root.talk.channelTarget);else root.join()}
                                        else root.shell.homeLibrary(["","history","track","downloads"][index])
                                    }
                                }
                            }
                        }
                    }
                }
            }
            TapHandler {id:hold;acceptedButtons:Qt.LeftButton;gesturePolicy:TapHandler.WithinBounds}
            DragHandler {
                id:shift;enabled:moduleCard.page>=0&&root.modules.length>1
                target:null;yAxis.enabled:root.lowerRows>1
                dragThreshold:hold.timeHeld>.42?10:10000
                acceptedButtons:Qt.LeftButton
                onActiveChanged:if(!active){
                    const dx=Math.abs(translation.x)>.65*moduleCard.width?Math.sign(translation.x):0
                    const dy=Math.abs(translation.y)>.65*moduleCard.height?Math.sign(translation.y):0
                    const to=moduleCard.index+dy*root.columns+dx
                    if(to<0||to>=root.modules.length||moduleCard.col+dx<0||moduleCard.col+dx>=root.columns)return
                    const i=root.shell.entryPages.indexOf(moduleCard.page),j=root.shell.entryPages.indexOf(root.modules[to].page)
                    if(i>=0&&j>=0)root.shell.reorder(root.shell.entryPages,i,j,true)
                }
            }
            Grip {visible:moduleCard.col>0;pair:moduleCard.col-1;rowSize:moduleCard.rowSize;start:true}
            Grip {visible:moduleCard.col<moduleCard.rowSize-1;pair:moduleCard.col;rowSize:moduleCard.rowSize}
        }
    }
}
