import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
ColumnLayout {
    id:dialog
    required property var shell
    property bool inlineView:false
    property real viewportHeight:0
    readonly property bool horizontalCards:inlineView&&width>=552&&viewportHeight>0&&viewportHeight<350&&!showSyncCards
    signal finished()
    signal back()
    spacing:10
    readonly property var nearby:state.channelRoom||({})
    readonly property bool busy:state.connecting||waiting
    property bool installedPlayer:false
    property bool join:false
    property bool switching:false
    readonly property bool viaMumble:!join&&method.currentIndex===5
    readonly property var methods:["auto","tailscale","lan","interface","web","mumble"]
    readonly property bool showSyncCards:method.currentIndex===5&&!voice.info.connected&&(inlineView||!join)
    property string selectedProfile:""
    property string syncAddress:""
    property int syncPort:0
    property string syncName:""
    property var syncChoice:({})
    property bool continueSync:false
    property bool openedSync:false
    function beginSync(id,address,port,name,choice){
        join=false
        notice=""
        selectedProfile=id
        syncAddress=address
        syncPort=port
        syncName=name
        syncChoice=choice
        openedSync=true
        continueSync=true
        deadline.remaining=30000;deadline.restart()
    }
    function connectSync(id,address,port,name,password,remember,choice){
        if(busy||voice.info.connected||voice.info.busy||!showSyncCards)return
        if(!name.trim()||!address.trim()||port<1||port>65535){
            notice="请填写服务器地址、端口和昵称";return
        }
        beginSync(id,address.trim(),port,name.trim(),choice)
        voice.enterSync(syncAddress,port,syncName,password,id,remember,choice)
        // Manual mumble:// links are resolved by the same parser as voice.
        if(voice.info.busy){
            syncAddress=voice.info.host
            syncPort=voice.info.port
            syncName=voice.info.nick
        }
    }
    Connections {
        target:voice
        function onSyncServerRequested(profile,address,port,nick,channel,owner){
            if(dialog.visible&&dialog.showSyncCards&&owner===dialog&&!dialog.busy)
                dialog.beginSync(profile,address,port,nick,channel)
        }
    }
    Timer {
        id:deadline;interval:200;repeat:true;property int remaining:30000
        onTriggered:{if(voice.info.pending)return; remaining-=interval; if(remaining<=0){dialog.cancelSync();dialog.notice="连接超时，请重试"}}
    }
    Timer {
        id:resumeSync;interval:100;repeat:true;running:dialog.continueSync
        onTriggered:{
            if(!dialog.viaMumble||!dialog.openedSync){dialog.cancelSync();return}
            if(!voice.info.connected){
                if(!voice.info.busy){dialog.continueSync=false;deadline.stop();dialog.notice=voice.info.notice}
                return
            }
            if(!voice.info.syncOnly||voice.info.host.toLowerCase()!==dialog.syncAddress.toLowerCase()||
               voice.info.port!==dialog.syncPort||voice.info.nick!==dialog.syncName){dialog.cancelSync();return}
            if(voice.info.moving||voice.info.channel<0)return
            if(voice.info.guard){
                dialog.continueSync=false;deadline.stop()
                dialog.notice=voice.info.notice||"请确认当前频道"
                return
            }
            dialog.continueSync=false;deadline.stop()
            if(dialog.syncChoice.id!==-2)dialog.start()
        }
    }
    function cancelSync(){
        continueSync=false;deadline.stop()
        if(openedSync&&voice.info.syncOnly&&!screening.info.mumble)voice.leave()
        openedSync=false
        selectedProfile=""
        notice=""
    }
    onViaMumbleChanged:if(!viaMumble&&openedSync)cancelSync()
    onVisibleChanged:if(!visible&&openedSync&&!waiting&&!screening.info.mumble)cancelSync()
    property bool advanced:false
    property bool waiting:false
    property string notice:""
    property var addresses:[]
    property var state:screening.info
    property var pendingVoice:null
    readonly property var attached:join?voice.offer(invitation.text.trim()):({})
    readonly property var choices:attached.invited?[attached].concat(voice.profiles):voice.profiles
    readonly property var profile:choices[server.currentIndex]||({})
    readonly property var channels:[{id:-1,name:"服务器默认频道"}].concat(profile.channels||[])
    property var saved:({})
    function restoreChannel(){
        if(!profile||!channels||!saved)return 0
        if(profile.invited)return 1
        if(profile.id!==saved.server||saved.channel<0)return 0
        const n=channels.findIndex(c=>c.id===saved.channel&&c.name===saved.title)
        return n<0?0:n
    }
    function restoreServer(){
        if(!choices||!saved||!attached)return -1
        if(attached.invited)return 0
        const n=choices.findIndex(p=>p.id===saved.server)
        return n>=0?n:choices.length?0:-1
    }
    function arrived(){
        let plan=pendingVoice
        pendingVoice=null
        openedSync=false;waitReset();finished()
        if(!plan&&!state.mumble&&desk.installed("voice"))voice.clearJoint()
        if(plan&&desk.installed("voice"))voice.joinChoice(plan.profile,plan.channel,plan.nick,plan.password)
    }
    onProfileChanged:if(secret){secret.clear();channel.currentIndex=restoreChannel()}
    // viaChannel: preselect "Mumble 频道" to sync inside the current voice channel.
    function shareDraft(){
        if(state.online||busy||switching||typeof shell.updateDraft!=="function")return
        shell.updateDraft({method:methods[method.currentIndex]||"auto",invite:invitation.text,
            nickname:nickname.text,address:method.currentIndex===3?net.currentText:"",port:Number(port.text)})
    }
    function openRoom(viaChannel,homeMethod){
        if(waiting)return
        installedPlayer=desk.playerInstalled()
        join=false
        const draft=!viaChannel&&!homeMethod&&!state.online&&typeof shell.roomDraft==="function"?shell.roomDraft():({})
        method.currentIndex=viaChannel===true?5:Math.max(0,methods.indexOf(homeMethod||draft.method||desk.preferenceText("layout/roomMethod")))
        advanced=method.currentIndex===5||method.currentIndex===3
        notice="";waitReset();saved=voice.jointPreference()
        server.currentIndex=Qt.binding(()=>restoreServer())
        channel.currentIndex=restoreChannel()
        together.checked=desk.installed("voice")&&!voice.info.online&&!!saved.server&&profile.id===saved.server&&(saved.channel<0||channel.currentIndex>0)
        nickname.text=draft.nickname||shell.nickname;addresses=screening.addresses
        if(draft.port)port.text=String(draft.port)
        if(draft.invite){invitation.text=draft.invite;join=true;together.checked=false}
        if(method.currentIndex===3){
            const remembered=draft.address||desk.preferenceText("layout/roomAddress")
            if(remembered)net.currentIndex=addresses.indexOf(remembered)
            if(net.currentIndex<0)notice="上次的网卡不可用，请重新选择"
        }
        if(!inlineView&&!state.online&&!viaMumble)nickname.forceActiveFocus()
    }
    // The home ticket reuses this form's normal validation. A quick action
    // never opts into a remembered joint voice connection implicitly.
    function fromTicket(value,chosen,settingsOnly,options){
        if(busy||openedSync||state.online)return false
        openRoom(false,chosen)
        if(settingsOnly){advanced=true;return false}
        if(options){
            if(options.nickname)nickname.text=options.nickname
            if(options.port)port.text=String(options.port)
            if(method.currentIndex===3&&options.address)net.currentIndex=addresses.indexOf(options.address)
        }
        together.checked=false
        if(value){join=true;acceptInvite(value);return true}
        if(viaMumble&&(!voice.info.connected||voice.info.moving||voice.info.guard))return false
        if(method.currentIndex===3&&net.currentIndex<0)return false
        start(false)
        return true
    }
    function waitReset(){waiting=false;pendingVoice=null;secret.clear();invitation.clear()}
    function reset(){waitReset();cancelSync()}
    function acceptInvite(value){invitation.text=value;start(true)}
    function switchToJoin(){join=true;invitation.forceActiveFocus()}
    function start(joining=false){
        if(busy)return
        // An optional voice selection applies only to the card that displayed it.
        const withVoice=together.checked&&joining===join
        join=joining
        notice=""
        if(viaMumble&&!voice.info.connected)return
        if(viaMumble&&voice.info.moving){notice="请等待服务器确认频道";return}
        if(viaMumble&&voice.info.syncOnly&&voice.info.guard){
            // Only the explicit current-channel button may confirm a fallback.
            if(continueSync)return
            voice.action("confirm",-1,voice.info.channelTarget)
        }
        const name=viaMumble?voice.info.nick:nickname.text.trim()
        if(!name){notice="请填写昵称";return}
        const invite=join?invitation.text.trim():""
        if(join&&!invite){notice="请粘贴邀请链接";return}
        const addr=method.currentIndex===3?net.currentText:method.currentIndex===4?"网页房间":viaMumble?"Mumble 频道":screening.hostingAddress(method.currentIndex)
        if(!join&&!addr){notice="没有找到可用的网络接口，请选择其他连接方式";return}
        if(!join&&method.currentIndex<4&&!port.acceptableInput){notice="请输入有效端口";return}
        if(withVoice&&!viaMumble&&!profile.address){notice="请选择语音服务器";return}
        const plan=withVoice&&!viaMumble?{profile:profile,channel:channels[channel.currentIndex],nick:name,password:secret.text}:null
        if(!desk.switchRoom(name,invite,addr||"",Number(port.text),false,join?"auto":methods[method.currentIndex]||"auto")){
            if(!screening.info.online)notice=screening.info.status
            return
        }
        pendingVoice=plan;secret.clear()
        if(!viaMumble){shell.nickname=name;desk.saveName(name)}
        waiting=true
        if(screening.info.online){arrived();return}
        if(!screening.info.connecting&&!screening.info.online){notice=screening.info.status;waiting=false;pendingVoice=null}
    }
    Connections {
        target:screening
        function onChanged(){
            if(dialog.waiting&&screening.info.online)dialog.arrived()
            else if(dialog.waiting&&!screening.info.connecting){dialog.notice=screening.info.status;dialog.waiting=false;dialog.pendingVoice=null}
        }
    }
    ColumnLayout {
        id:methodHeader
        Layout.fillWidth:true;visible:!dialog.inlineView||dialog.showSyncCards
    }
    // The method selector stays the same control as the popup and ticket use.
    // With a Mumble server list it moves above the list instead of hiding
    // inside the (then unavailable) direct hosting form.
    RowLayout {
        parent:dialog.inlineView&&!dialog.showSyncCards?methodSlot:methodHeader
        Layout.fillWidth:true;spacing:8
        Txt {visible:dialog.showSyncCards;text:"Mumble 服务器";font.pixelSize:dialog.inlineView?15:18;font.bold:true}
        Txt {
            visible:!dialog.showSyncCards||dialog.width>=455
            Layout.fillWidth:!dialog.inlineView;text:"连接方式"
            horizontalAlignment:dialog.inlineView?Text.AlignLeft:Text.AlignRight
            color:dialog.inlineView?Theme.dim:Theme.ink
        }
        Combo {
            id:method;objectName:"roomMethod";visible:dialog.inlineView||!dialog.join
            Layout.fillWidth:dialog.inlineView;Layout.minimumWidth:dialog.inlineView?100:210
            model:["自动选择","Tailscale","局域网","指定网卡","网页房间","Mumble 频道"]
            enabled:!dialog.busy
            onActivated:dialog.shareDraft()
            onCurrentIndexChanged:{
                if(dialog.inlineView){
                    dialog.join=false
                    if(currentIndex===3||currentIndex===5)dialog.advanced=true
                }
            }
        }
    }
    Card {
        Layout.fillWidth:true;implicitHeight:Math.max(86,banner.implicitHeight+30)
        visible:dialog.inlineView&&voice.info.connected&&!!dialog.nearby.count&&(method.currentIndex===0||method.currentIndex===5)
        objectName:"channelRoomBanner"
        border.color:Qt.rgba(Theme.green.r,Theme.green.g,Theme.green.b,.42)
        gradient:Gradient {
            orientation:Gradient.Horizontal
            GradientStop {position:0;color:Theme.greenSoft}
            GradientStop {position:1;color:Theme.card}
        }
        RowLayout {
            id:banner;anchors.fill:parent;anchors.margins:18;spacing:12
            Rectangle {implicitWidth:10;implicitHeight:10;radius:5;color:Theme.green}
            ColumnLayout {
                Layout.fillWidth:true
                Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;font.bold:true;font.pixelSize:17
                    text:dialog.nearby.count?"加入本频道同步 · "+dialog.nearby.count+" 人":"在当前频道同步"}
                Txt {Layout.fillWidth:true;elide:Text.ElideRight;color:Theme.dim;visible:!!dialog.nearby.count
                    text:(dialog.nearby.host||"")+" 正在主控"+(dialog.nearby.film?"《"+dialog.nearby.film+"》":"")}
            }
            Btn {objectName:"joinChannelRoom";text:dialog.nearby.count?"加入":"同步";fill:Theme.green;ink:Theme.day?"white":"#091923"
                implicitWidth:76;implicitHeight:40;enabled:!dialog.busy
                onClicked:if(dialog.nearby.count){method.currentIndex=5;dialog.start()}}
        }
    }
    RowLayout {
        visible:!dialog.inlineView;Layout.fillWidth:true;enabled:!dialog.busy
        Repeater {
            model:["创建房间","加入房间"]
            Btn {
                required property int index;required property string modelData
                Layout.fillWidth:true;text:modelData;checked:dialog.join===(index===1)
                fill:checked?Theme.checked:Theme.segment;ink:checked?Theme.ink:Theme.dim
                onClicked:{dialog.join=index===1;dialog.notice="";if(dialog.join)invitation.forceActiveFocus()}
            }
        }
    }
    Btn {visible:dialog.switching;text:"返回当前房间";onClicked:{dialog.reset();dialog.back()}}
    component Action:ColumnLayout {
        id:actionBox
        required property bool joining
        readonly property bool selected:dialog.join===joining
        readonly property bool channel:!joining&&method.currentIndex===5
        readonly property bool cancelable:selected&&dialog.busy||channel&&dialog.openedSync&&voice.info.busy&&!voice.info.connected
        Layout.fillWidth:true
        Txt {visible:actionBox.selected&&!!text;Layout.fillWidth:true;color:Theme.red;wrapMode:Text.Wrap;text:dialog.notice}
        RowLayout {
            Layout.fillWidth:true
            BusyIndicator {visible:cancelable&&!voice.info.pending;running:visible;implicitWidth:32;implicitHeight:32}
            Btn {
                objectName:joining?"joinRoomNow":"createRoomNow"
                Layout.fillWidth:true;implicitHeight:40;visible:!cancelable||channel&&!!voice.info.pending
                text:channel?(voice.info.connected?"在当前频道同步":voice.info.pending?"已核对指纹，信任并连接":"创建或加入并进入"):
                    dialog.inlineView?(joining?"加入房间":"创建房间"):(joining?"加入":"创建")
                symbol:dialog.inlineView&&!joining&&!channel?"plus":""
                kind:joining&&dialog.inlineView?"outline":"primary"
                enabled:!dialog.busy&&(!channel||!voice.info.busy||voice.info.connected||!!voice.info.pending)
                onClicked:dialog.start(joining)
            }
            Btn {visible:cancelable;text:"取消";onClicked:if(dialog.busy)screening.leave();else dialog.cancelSync()}
        }
    }
    component Header:RowLayout {
        required property bool hosting
        visible:dialog.inlineView;Layout.fillWidth:true;spacing:8
        Rectangle {
            implicitWidth:28;implicitHeight:28;radius:9;color:Theme.selected
            Icon {anchors.centerIn:parent;name:hosting?"film":"route";tint:Theme.accent}
        }
        Txt {text:hosting?"创建房间":"加入房间";Layout.fillWidth:true;font.pixelSize:16;font.bold:true}
        Btn {
            visible:hosting;objectName:hosting?"roomAdvanced":""
            tip:"高级设置";symbol:"settings";ink:Theme.dim;checked:dialog.advanced
            enabled:!dialog.busy
            onClicked:{dialog.join=false;dialog.advanced=!dialog.advanced}
        }
    }
    Loader {
        Layout.fillWidth:true;active:dialog.showSyncCards&&dialog.visible;visible:active
        sourceComponent:VoiceStart {syncForm:dialog}
    }
    Txt {visible:dialog.showSyncCards&&!!dialog.notice&&!dialog.openedSync;Layout.fillWidth:true
        text:dialog.notice;color:Theme.red;wrapMode:Text.Wrap}
    GridLayout {
        visible:dialog.inlineView||!dialog.showSyncCards
        columns:dialog.horizontalCards?2:1
        uniformCellWidths:dialog.horizontalCards
        columnSpacing:10;rowSpacing:10;Layout.fillWidth:true
        Card {
            Layout.alignment:Qt.AlignTop;Layout.minimumWidth:0
            Layout.fillWidth:true;visible:dialog.inlineView||dialog.join
            implicitHeight:joinBox.implicitHeight+(dialog.inlineView?24:0)
            border.width:dialog.inlineView?1:0
            color:dialog.inlineView?Theme.card:"transparent"
            ColumnLayout {
                id:joinBox;anchors.fill:parent;anchors.margins:dialog.inlineView?12:0;spacing:dialog.inlineView?8:12
                Header {hosting:false}
                Field {visible:dialog.inlineView&&dialog.showSyncCards&&dialog.join;Layout.fillWidth:true;maximumLength:20;placeholderText:"你的昵称"
                    text:nickname.text;onTextEdited:{nickname.text=text;dialog.shareDraft()}}
                Field {visible:!dialog.inlineView;Layout.fillWidth:true;maximumLength:20;placeholderText:"你的昵称"
                    text:nickname.text;onTextEdited:{nickname.text=text;dialog.shareDraft()}}
                Field {id:invitation;objectName:"roomInvitation";onTextEdited:dialog.shareDraft();Layout.fillWidth:true;placeholderText:"粘贴房间邀请链接"
                    maximumLength:2800;echoMode:activeFocus?TextInput.Normal:TextInput.Password
                    enabled:!dialog.busy;onAccepted:dialog.start(true);onTextChanged:if(dialog.inlineView)dialog.join=!!text}
                Item {
                    id:joinVoiceSlot;Layout.fillWidth:true;implicitHeight:joint.implicitHeight+18
                    visible:dialog.join&&!!dialog.shell?.hasVoice
                }
                Action {joining:true}
            }
        }
        Card {
            Layout.fillWidth:true
            Layout.alignment:Qt.AlignTop;Layout.minimumWidth:0
            visible:!dialog.showSyncCards&&(dialog.inlineView||!dialog.join)
            implicitHeight:createBox.implicitHeight+(dialog.inlineView?24:0)
            border.width:dialog.inlineView?1:0
            color:dialog.inlineView?Theme.card:"transparent"
            ColumnLayout {
                id:createBox;anchors.fill:parent;anchors.margins:dialog.inlineView?12:0;spacing:dialog.inlineView?8:12
                Header {hosting:true}
                Txt {visible:!dialog.inlineView&&!dialog.viaMumble;text:"昵称";color:Theme.dim;font.pixelSize:Theme.textSmall}
                RowLayout {
                    Layout.fillWidth:true;visible:dialog.inlineView||!dialog.viaMumble;spacing:8
                    Txt {visible:dialog.inlineView;text:"昵称";color:Theme.dim;Layout.preferredWidth:4*Theme.textBody}
                    Field {id:nickname;objectName:"roomNickname";onTextEdited:dialog.shareDraft()
                        Layout.fillWidth:true;maximumLength:20;placeholderText:"你的昵称";enabled:!dialog.busy}
                }
                ColumnLayout {id:methodSlot;visible:dialog.inlineView;Layout.fillWidth:true}
                ColumnLayout {
                    visible:!dialog.inlineView||dialog.advanced
                    Layout.fillWidth:true;enabled:!dialog.busy;spacing:8
                    ColumnLayout {
                        visible:method.currentIndex===5&&voice.info.connected;Layout.fillWidth:true
                        Txt {text:voice.info.nick+"   ·   "+voice.info.host;Layout.fillWidth:true;elide:Text.ElideRight}
                        Combo {Layout.fillWidth:true;objectName:"syncChannel"
                            model:StableRows {entries:voice.info.channels;labels:true}
                            textRole:"label";valueRole:"rowKey"
                            currentIndex:voice.info.channels.findIndex(c=>c.id===voice.info.channel)
                            enabled:!voice.info.moving
                            onActivated:if(currentIndex>=0){dialog.notice="";voice.changeChannel(Number(currentValue))}}
                        Btn {visible:dialog.openedSync;text:"更换服务器";onClicked:dialog.cancelSync()}
                    }
                    Combo {id:net;objectName:"roomInterface";onActivated:dialog.shareDraft();visible:method.currentIndex===3;model:dialog.addresses;Layout.fillWidth:true}
                    RowLayout {
                        visible:method.currentIndex<4;Layout.fillWidth:true
                        Txt {text:"房间端口";Layout.fillWidth:true}
                        Field {id:port;objectName:"roomPort";onTextEdited:dialog.shareDraft();text:"52520";Layout.preferredWidth:100;validator:IntValidator{bottom:1;top:65535}}
                    }
                }
                Item {
                    id:createVoice;Layout.fillWidth:true;implicitHeight:joint.implicitHeight+18
                    visible:!dialog.join&&!!dialog.shell?.hasVoice&&!dialog.viaMumble&&(!dialog.inlineView||dialog.advanced||together.checked)
                }
                Action {joining:false}
            }
        }
    }
    Card {
        parent:dialog.join?joinVoiceSlot:createVoice
        anchors.fill:parent;enabled:!dialog.busy
        ColumnLayout {
            id:joint;x:9;y:9;width:parent.width-18;spacing:9
            RowLayout {
                Layout.fillWidth:true
                Txt {text:voice.info.online?"更换当前语音":"同时加入语音";Layout.fillWidth:true}
                SwitchBar {id:together;objectName:"joinVoice"}
            }
            Txt {visible:!!dialog.attached.invited;Layout.fillWidth:true;color:Theme.dim;font.pixelSize:13
                wrapMode:Text.WrapAnywhere;text:dialog.attached.invited?dialog.attached.title+" / "+dialog.attached.channels[0].name:""}
            RowLayout {
                visible:together.checked;Layout.fillWidth:true
                Combo {id:server;Layout.fillWidth:true;model:dialog.choices;textRole:"title"
                    currentIndex:dialog.restoreServer();onActivated:{secret.clear();channel.currentIndex=dialog.restoreChannel()}}
                Btn {text:"添加";kind:"normal";onClicked:desk.shellOptions("addServer")}
            }
            Combo {id:channel;visible:together.checked&&!!dialog.profile.address;Layout.fillWidth:true;model:dialog.channels;textRole:"name"
                currentIndex:dialog.restoreChannel()}
            Field {id:secret;visible:channel.visible;Layout.fillWidth:true;echoMode:TextInput.Password;placeholderText:"密码（可选，仅本次连接使用）"}
        }
    }
    component Source:Btn {
        property bool ready:false
        implicitWidth:labelSize.implicitWidth+38
        implicitHeight:36;rounding:10
        background:Rectangle {radius:10;color:parent.hovered?Theme.hover:Theme.card;border.color:Theme.stroke;Behavior on color {ColorAnimation {duration:Theme.fast}}}
        contentItem:Row {
            leftPadding:12;rightPadding:12;spacing:7
            Rectangle {width:8;height:8;radius:4;anchors.verticalCenter:parent.verticalCenter;color:ready?Theme.green:"#dca344"}
            Txt {id:labelSize;anchors.verticalCenter:parent.verticalCenter;text:parent.parent.text}
        }
    }
    Flow {
        Layout.fillWidth:true;visible:dialog.inlineView;spacing:9
        Txt {height:36;text:"片源";color:Theme.dim}
        Source {ready:dialog.installedPlayer;text:ready?"PotPlayer":"PotPlayer 未找到"
            onClicked:{desk.action("player");dialog.installedPlayer=desk.playerInstalled()}}
        Source {ready:webPlayer.linked;text:"浏览器扩展 "+(ready?"已连接":"未连接");onClicked:dialog.shell.preferences(13)}
        Source {ready:!!dialog.shell?.hasLibrary;text:ready?"影视库 · "+(desk.workspace?.movies?.length||0)+" 部":"影视库 未启用"
            onClicked:if(ready)dialog.shell.openPage(0);else dialog.shell.preferences(11)}
    }
}
