import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
ColumnLayout {
    id:dialog
    required property var shell
    property bool inlineView:false
    signal finished()
    signal back()
    spacing:inlineView?18:10
    readonly property var nearby:state.channelRoom||({})
    readonly property bool busy:state.connecting||waiting
    property bool installedPlayer:false
    property bool join:false
    property bool switching:false
    readonly property bool viaMumble:!join&&method.currentIndex===5
    readonly property var methods:["auto","tailscale","lan","interface","web","mumble"]
    property string selectedProfile:""
    property bool continueSync:false
    property bool openedSync:false
    Timer {
        id:deadline;interval:30000
        onTriggered:{dialog.cancelSync();dialog.notice="连接超时，请重试"}
    }
    Timer {
        id:resumeSync;interval:100;repeat:true;running:dialog.continueSync
        onTriggered:{
            if(!dialog.viaMumble||!dialog.openedSync){dialog.cancelSync();return}
            if(!voice.info.connected){
                if(!voice.info.busy){dialog.continueSync=false;deadline.stop();dialog.notice=voice.info.notice}
                return
            }
            if(!voice.info.syncOnly||voice.info.host.toLowerCase()!==syncHost.text.trim().toLowerCase()||
               voice.info.port!==Number(syncPort.text)){dialog.cancelSync();return}
            if(voice.info.moving||voice.info.guard||voice.info.channel<0)return
            dialog.continueSync=false;deadline.stop();dialog.start()
        }
    }
    function cancelSync(){
        continueSync=false;deadline.stop()
        if(openedSync&&voice.info.syncOnly&&!screening.info.mumble)voice.leave()
        openedSync=false
        syncPassword.clear()
    }
    onViaMumbleChanged:if(!viaMumble&&openedSync)cancelSync()
    onVisibleChanged:if(!visible&&continueSync)cancelSync()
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
        const savedMethod=state.mumble?"mumble":state.cloud?"web":join?"auto":methods[method.currentIndex]
        if(savedMethod)desk.navigation("roomMethod",savedMethod)
        if(savedMethod==="interface")desk.navigation("roomAddress",net.currentText)
        let plan=pendingVoice
        pendingVoice=null
        waitReset();finished()
        if(!plan&&!state.mumble&&desk.installed("voice"))voice.clearJoint()
        if(plan&&desk.installed("voice"))voice.joinChoice(plan.profile,plan.channel,plan.nick,plan.password)
    }
    onProfileChanged:if(secret){secret.clear();channel.currentIndex=restoreChannel()}
    // viaChannel: preselect "Mumble 频道" to sync inside the current voice channel.
    function openRoom(viaChannel){
        if(waiting)return
        installedPlayer=desk.playerInstalled()
        join=false
        method.currentIndex=viaChannel===true?5:Math.max(0,methods.indexOf(desk.preferenceText("layout/roomMethod")))
        advanced=method.currentIndex===5||method.currentIndex===3
        notice="";waitReset();saved=voice.jointPreference()
        server.currentIndex=Qt.binding(()=>restoreServer())
        channel.currentIndex=restoreChannel()
        together.checked=desk.installed("voice")&&!voice.info.online&&!!saved.server&&profile.id===saved.server&&(saved.channel<0||channel.currentIndex>0)
        nickname.text=shell.nickname;addresses=screening.addresses
        if(method.currentIndex===3){
            const remembered=desk.preferenceText("layout/roomAddress")
            if(remembered)net.currentIndex=addresses.indexOf(remembered)
            if(net.currentIndex<0)notice="上次的网卡不可用，请重新选择"
        }
        selectedProfile="";rememberSync.checked=false
        syncHost.text=voice.info.host;syncPort.text=String(voice.info.port)
        syncNick.text=voice.info.nick||shell.nickname
        if(!inlineView&&!state.online)nickname.forceActiveFocus()
    }
    function waitReset(){waiting=false;pendingVoice=null;secret.clear();invitation.clear()}
    function reset(){waitReset();cancelSync()}
    function switchToJoin(){join=true;invitation.forceActiveFocus()}
    function start(joining=false){
        if(busy)return
        // An optional voice selection applies only to the card that displayed it.
        const withVoice=together.checked&&joining===join
        join=joining
        notice=""
        if(viaMumble&&!voice.info.connected){
            if(voice.info.pending){voice.trust(voice.info.pending);return}
            if(voice.info.busy)return
            if(!syncNick.text.trim()||!syncHost.text.trim()||!syncPort.acceptableInput){
                notice="请填写服务器地址、端口和昵称";return
            }
            openedSync=true
            voice.enterSync(syncHost.text,Number(syncPort.text),syncNick.text,syncPassword.text)
            voice.credentialChoice(selectedProfile,rememberSync.checked)
            continueSync=true;deadline.restart()
            syncPassword.clear()
            return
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
        if(!desk.switchRoom(name,invite,addr||"",Number(port.text),false)){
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
    RowLayout {
        Layout.fillWidth:true
        Txt {Layout.fillWidth:true;text:"连接方式";horizontalAlignment:Text.AlignRight}
        Combo {
            id:method;objectName:"roomMethod";visible:dialog.inlineView||!dialog.join
            model:["自动选择","Tailscale","局域网","指定网卡","网页房间","Mumble 频道"]
            enabled:!dialog.busy
            onCurrentIndexChanged:if(dialog.inlineView){
                dialog.join=false
                if(currentIndex===3||currentIndex===5)dialog.advanced=true
            }
        }
    }
    Txt {
        Layout.fillWidth:true;visible:dialog.inlineView&&!(dialog.nearby.count&&(method.currentIndex===0||method.currentIndex===5))
        color:Theme.dim;wrapMode:Text.Wrap
        text:dialog.busy||dialog.continueSync?"正在查询房间…":method.currentIndex===5?
             (voice.info.connected?"当前频道未发现房间":"尚未连接 Mumble，连接后可查看频道房间"):
             method.currentIndex===0?"未发现可验证的在线房间，可通过邀请加入":"此方式暂不提供在线列表，请使用邀请"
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
                text:channel?(voice.info.connected?"在当前频道同步":voice.info.pending?"已核对指纹，信任并连接":"创建或加入并进入"):(joining?"加入":"创建")
                kind:joining&&dialog.inlineView?"normal":"primary"
                enabled:!dialog.busy&&(!channel||!voice.info.busy||voice.info.connected||!!voice.info.pending)
                onClicked:dialog.start(joining)
            }
            Btn {visible:cancelable;text:"取消";onClicked:if(dialog.busy)screening.leave();else dialog.cancelSync()}
        }
    }
    component Outline:Canvas {
        anchors.fill:parent;visible:dialog.inlineView;enabled:false
        property color line:Theme.stroke
        onLineChanged:requestPaint()
        onWidthChanged:requestPaint()
        onHeightChanged:requestPaint()
        onPaint:{
            const c=getContext("2d");c.reset();c.strokeStyle=line;c.lineWidth=1.5
            c.setLineDash([5,4]);c.beginPath();c.roundedRect(1,1,width-2,height-2,12,12);c.stroke()
        }
    }
    GridLayout {
        Layout.fillWidth:true;columns:dialog.inlineView&&width>=600?2:1
        columnSpacing:14;rowSpacing:14;uniformCellWidths:true
        Card {
            Layout.fillWidth:true;Layout.fillHeight:true
            visible:dialog.inlineView||!dialog.join
            implicitHeight:createBox.implicitHeight+(dialog.inlineView?42:0)
            border.width:0
            Outline {}
            color:dialog.inlineView?Theme.card:"transparent"
            ColumnLayout {
                id:createBox;anchors.fill:parent;anchors.margins:dialog.inlineView?21:0;spacing:12
                Txt {visible:dialog.inlineView;text:"创建房间";font.pixelSize:18;font.bold:true}
                Txt {visible:nickname.visible;text:"昵称";color:Theme.dim;font.pixelSize:Theme.textSmall}
                Field {id:nickname;objectName:"roomNickname";visible:dialog.inlineView||!dialog.viaMumble
                    Layout.fillWidth:true;maximumLength:20;placeholderText:"你的昵称";enabled:!dialog.busy}
                Btn {
                    objectName:"roomAdvanced";visible:dialog.inlineView;Layout.fillWidth:true;alignLeft:true
                    text:"高级设置"+(dialog.advanced?"":"    "+method.currentText+(method.currentIndex<4?"  ·  端口 "+port.text:""))
                    ink:Theme.dim;symbol:dialog.advanced?"down":"right"
                    onClicked:{dialog.join=false;dialog.advanced=!dialog.advanced}
                }
                ColumnLayout {
                    visible:!dialog.inlineView||dialog.advanced
                    Layout.fillWidth:true;enabled:!dialog.busy;spacing:8
                    ColumnLayout {
                        visible:method.currentIndex===5&&!voice.info.connected;Layout.fillWidth:true;spacing:8
                        Combo {visible:voice.profiles.length>0;Layout.fillWidth:true;model:voice.profiles;textRole:"title"
                            currentIndex:voice.profiles.findIndex(p=>p.address===syncHost.text&&p.port===Number(syncPort.text))
                            onActivated:{let p=voice.profiles[currentIndex];syncHost.text=p.address;syncPort.text=String(p.port);syncNick.text=p.nick||shell.nickname;dialog.selectedProfile=p.id;syncPassword.clear()}
                            enabled:!voice.info.busy}
                        RowLayout {
                            Layout.fillWidth:true;enabled:!voice.info.busy
                            Field {id:syncHost;onTextEdited:dialog.selectedProfile="";objectName:"syncHost";Layout.fillWidth:true;placeholderText:"Mumble 服务器地址";maximumLength:253}
                            Field {id:syncPort;onTextEdited:dialog.selectedProfile="";Layout.preferredWidth:86;validator:IntValidator{bottom:1;top:65535}}
                        }
                        Field {id:syncNick;onTextEdited:dialog.selectedProfile="";Layout.fillWidth:true;enabled:!voice.info.busy;placeholderText:"Mumble 昵称";maximumLength:64}
                        Field {id:syncPassword;Layout.fillWidth:true;enabled:!voice.info.busy;echoMode:TextInput.Password;placeholderText:"密码（使用已注册证书时可留空）";onAccepted:dialog.start()}
                        CheckBox {id:rememberSync;text:"在此设备记住密码";enabled:!voice.info.busy;palette.windowText:Theme.ink}
                        Txt {visible:dialog.openedSync&&!!text;Layout.fillWidth:true;color:Theme.dim;wrapMode:Text.WrapAnywhere
                            text:voice.info.pending?"请向管理员核对服务器证书 SHA-256\n"+voice.info.pending:voice.info.notice}
                        Btn {visible:dialog.openedSync&&voice.info.identityRejected;text:"恢复本机 Beta 2.6 身份…";onClicked:voice.recoverIdentity()}
                    }
                    ColumnLayout {
                        visible:method.currentIndex===5&&voice.info.connected;Layout.fillWidth:true
                        Txt {text:voice.info.nick+"   ·   "+voice.info.host;Layout.fillWidth:true;elide:Text.ElideRight}
                        Combo {Layout.fillWidth:true;objectName:"syncChannel"
                            model:StableRows {entries:voice.info.channels;labels:true}
                            textRole:"label";valueRole:"rowKey"
                            currentIndex:voice.info.channels.findIndex(c=>c.id===voice.info.channel)
                            onActivated:if(currentIndex>=0)voice.changeChannel(Number(currentValue))}
                        Btn {visible:dialog.openedSync;text:"更换服务器";onClicked:dialog.cancelSync()}
                    }
                    Combo {id:net;objectName:"roomInterface";visible:method.currentIndex===3;model:dialog.addresses;Layout.fillWidth:true}
                    RowLayout {
                        visible:method.currentIndex<4;Layout.fillWidth:true
                        Txt {text:"房间端口";Layout.fillWidth:true}
                        Field {id:port;objectName:"roomPort";text:"52520";Layout.preferredWidth:100;validator:IntValidator{bottom:1;top:65535}}
                    }
                }
                Item {Layout.fillHeight:true}
                Item {
                    id:createVoice;Layout.fillWidth:true;implicitHeight:joint.implicitHeight+18
                    visible:!dialog.join&&dialog.shell.hasVoice&&!dialog.viaMumble&&(!dialog.inlineView||dialog.advanced||together.checked)
                }
                Action {joining:false}
            }
        }
        Card {
            Layout.fillWidth:true;Layout.fillHeight:true;visible:dialog.inlineView||dialog.join
            implicitHeight:joinBox.implicitHeight+(dialog.inlineView?42:0)
            border.width:0
            Outline {}
            color:dialog.inlineView?Theme.card:"transparent"
            ColumnLayout {
                id:joinBox;anchors.fill:parent;anchors.margins:dialog.inlineView?21:0;spacing:12
                Txt {visible:dialog.inlineView;text:"手动加入";font.pixelSize:18;font.bold:true}
                Field {visible:!dialog.inlineView;Layout.fillWidth:true;maximumLength:20;placeholderText:"你的昵称"
                    text:nickname.text;onTextEdited:nickname.text=text}
                Field {id:invitation;objectName:"roomInvitation";Layout.fillWidth:true;placeholderText:"粘贴房间邀请链接"
                    maximumLength:2800;echoMode:activeFocus?TextInput.Normal:TextInput.Password
                    enabled:!dialog.busy;onAccepted:dialog.start(true);onTextChanged:if(dialog.inlineView)dialog.join=!!text}
                Item {Layout.fillHeight:true}
                Item {
                    id:joinVoiceSlot;Layout.fillWidth:true;implicitHeight:joint.implicitHeight+18
                    visible:dialog.join&&dialog.shell.hasVoice
                }
                Action {joining:true}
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
        Source {ready:dialog.shell.hasLibrary;text:ready?"影视库 · "+(desk.workspace?.movies?.length||0)+" 部":"影视库 未启用"
            onClicked:if(ready)dialog.shell.openPage(0);else dialog.shell.preferences(11)}
    }
}
