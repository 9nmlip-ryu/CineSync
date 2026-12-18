import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
Sheet {
    id:dialog
    objectName:"connectionWindow"
    title:connected?"房间与连接":"进入房间"
    property bool join:false
    property bool switching:false
    readonly property bool connected:state.online&&!switching
    readonly property bool viaMumble:!join&&method.currentIndex===5
    property bool openedSync:false
    function cancelSync(){
        if(openedSync&&voice.info.syncOnly&&!screening.info.mumble)voice.leave()
        openedSync=false
        syncPassword.clear()
    }
    onViaMumbleChanged:if(!viaMumble&&openedSync)cancelSync()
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
        waitReset();close()
        if(!plan&&!state.mumble&&desk.installed("voice"))voice.clearJoint()
        if(plan&&desk.installed("voice"))voice.joinChoice(plan.profile,plan.channel,plan.nick,plan.password)
    }
    onProfileChanged:if(secret){secret.clear();channel.currentIndex=restoreChannel()}
    // viaChannel: preselect "Mumble 频道" to sync inside the current voice channel.
    function openRoom(viaChannel){
        if(viaChannel===true&&!connected){join=false;method.currentIndex=5}
        notice="";switching=false;waitReset();saved=voice.jointPreference()
        server.currentIndex=Qt.binding(()=>restoreServer())
        channel.currentIndex=restoreChannel()
        together.checked=desk.installed("voice")&&!voice.info.online&&!!saved.server&&profile.id===saved.server&&(saved.channel<0||channel.currentIndex>0)
        nickname.text=shell.nickname;addresses=screening.addresses
        syncHost.text=voice.info.host;syncPort.text=String(voice.info.port)
        syncNick.text=voice.info.nick||shell.nickname
        current.text=screening.inviteUrl()
        present()
        if(!state.online)nickname.forceActiveFocus()
    }
    function waitReset(){waiting=false;pendingVoice=null;secret.clear();invitation.clear()}
    function leave(all){
        desk.roomMenu(all?"leaveBoth":"leave")
        if(!screening.info.online)close()
    }
    function start(){
        notice=""
        if(viaMumble&&!voice.info.connected){
            if(voice.info.pending){voice.trust(voice.info.pending);return}
            if(voice.info.busy)return
            if(!syncNick.text.trim()||!syncHost.text.trim()||!syncPort.acceptableInput){
                notice="请填写服务器地址、端口和昵称";return
            }
            openedSync=true
            voice.enterSync(syncHost.text,Number(syncPort.text),syncNick.text,syncPassword.text)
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
        if(together.checked&&!viaMumble&&!profile.address){notice="请选择语音服务器";return}
        const plan=together.checked&&!viaMumble?{profile:profile,channel:channels[channel.currentIndex],nick:name,password:secret.text}:null
        if(!desk.switchRoom(name,invite,addr||"",Number(port.text),false)){
            if(!screening.info.online)notice=screening.info.status
            return
        }
        pendingVoice=plan;secret.clear()
        if(!viaMumble){shell.nickname=name;desk.saveName(name)}
        waiting=true;switching=false
        if(screening.info.online){arrived();return}
        if(!screening.info.connecting&&!screening.info.online){notice=screening.info.status;waiting=false;pendingVoice=null}
    }
    Connections {
        target:screening
        function onChanged(){
            if(!dialog.visible)return
            if(dialog.waiting&&screening.info.online)dialog.arrived()
            else if(dialog.waiting&&!screening.info.connecting){dialog.notice=screening.info.status;dialog.waiting=false;dialog.pendingVoice=null}
        }
    }
    onVisibleChanged:if(!visible){waitReset();cancelSync()}
    onHeightChanged:if(visible)y=Math.max(shell.screen.virtualY,Math.min(y,shell.screen.virtualY+shell.screen.height-height))
    Txt {text:"已加入";color:Theme.accent;visible:dialog.connected}
    Field {id:current;Layout.fillWidth:true;readOnly:true;visible:dialog.connected}
    Btn {visible:dialog.connected&&dialog.state.mumble&&dialog.shell.hasVoice
        Layout.fillWidth:true;kind:"outline";text:voice.info.syncOnly?"加入语音（默认闭麦）":"关闭语音，保留同步"
        onClicked:voice.setAudioEnabled(voice.info.syncOnly)}
    Btn {text:"复制邀请链接";visible:dialog.connected&&!dialog.state.mumble;kind:"outline";Layout.fillWidth:true;onClicked:desk.roomMenu("invite")}
    Btn {
        objectName:"switchRoom";text:"切换房间";visible:dialog.connected;kind:"normal";Layout.fillWidth:true
        onClicked:{dialog.switching=true;dialog.join=true;invitation.forceActiveFocus()}
    }
    Btn {symbol:"leave";text:"退出房间";kind:"danger";visible:dialog.connected;Layout.fillWidth:true;onClicked:dialog.leave(false)}
    Btn {symbol:"leave";text:"断开全部连接";kind:"danger";visible:dialog.connected&&voice.info.online;Layout.fillWidth:true;onClicked:dialog.leave(true)}
    ColumnLayout {
        visible:!dialog.connected&&!dialog.state.connecting;spacing:10;Layout.fillWidth:true
        Rectangle {
            Layout.fillWidth:true;implicitHeight:40;radius:10;color:Theme.segment;border.color:Theme.line
            Row {
                x:4;y:4;spacing:3
                Repeater {
                    model:["创建房间","加入房间"]
                    Btn {
                        required property int index;required property string modelData
                        width:(dialog.width-59)/2;text:modelData;checked:dialog.join===(index===1)
                        fill:checked?Theme.checked:"transparent";ink:checked?Theme.ink:Theme.dim
                        onClicked:{dialog.join=index===1;dialog.notice="";if(dialog.join)invitation.forceActiveFocus()}
                    }
                }
            }
        }
        Btn {visible:dialog.switching;text:"返回当前房间";onClicked:{dialog.switching=false;dialog.waitReset()}}
        Txt {visible:!dialog.viaMumble;text:"昵称";color:Theme.dim}
        Field {id:nickname;visible:!dialog.viaMumble;Layout.fillWidth:true;maximumLength:20;placeholderText:"你的昵称"}
        Field {id:invitation;objectName:"roomInvitation";Layout.fillWidth:true;visible:dialog.join;placeholderText:"粘贴完整的房间邀请链接"
            maximumLength:2800;echoMode:activeFocus?TextInput.Normal:TextInput.Password;onAccepted:dialog.start()}
        RowLayout {
            Layout.fillWidth:true;visible:!dialog.join
            Txt {text:"连接方式";Layout.fillWidth:true}
            Combo {id:method;objectName:"roomMethod";model:["自动选择","Tailscale","局域网","指定网卡","网页房间","Mumble 频道"]}
        }
        ColumnLayout {
            visible:dialog.viaMumble&&!voice.info.connected;Layout.fillWidth:true;spacing:8
            Combo {visible:voice.profiles.length>0;Layout.fillWidth:true;model:voice.profiles;textRole:"title"
                currentIndex:voice.profiles.findIndex(p=>p.address===syncHost.text&&p.port===Number(syncPort.text))
                onActivated:{let p=voice.profiles[currentIndex];syncHost.text=p.address;syncPort.text=String(p.port);syncNick.text=p.nick||shell.nickname;syncPassword.clear()}
                enabled:!voice.info.busy}
            RowLayout {
                Layout.fillWidth:true;enabled:!voice.info.busy
                Field {id:syncHost;objectName:"syncHost";Layout.fillWidth:true;placeholderText:"Mumble 服务器地址";maximumLength:253}
                Field {id:syncPort;Layout.preferredWidth:86;validator:IntValidator{bottom:1;top:65535}}
            }
            Field {id:syncNick;Layout.fillWidth:true;enabled:!voice.info.busy;placeholderText:"Mumble 昵称";maximumLength:64}
            Field {id:syncPassword;Layout.fillWidth:true;enabled:!voice.info.busy;echoMode:TextInput.Password;placeholderText:"密码（使用已注册证书时可留空）";onAccepted:dialog.start()}
            Txt {visible:dialog.openedSync&&!!text;Layout.fillWidth:true;color:Theme.dim;wrapMode:Text.WrapAnywhere
                text:voice.info.pending?"请向管理员核对服务器证书 SHA-256\n"+voice.info.pending:voice.info.notice}
            Btn {visible:dialog.openedSync&&voice.info.identityRejected;text:"恢复本机 Beta 2.6 身份…";onClicked:voice.recoverIdentity()}
        }
        ColumnLayout {
            visible:dialog.viaMumble&&voice.info.connected;Layout.fillWidth:true
            Txt {text:voice.info.nick+"   ·   "+voice.info.host;Layout.fillWidth:true;elide:Text.ElideRight}
            Combo {Layout.fillWidth:true;objectName:"syncChannel"
                model:StableRows {entries:voice.info.channels;labels:true}
                textRole:"label";valueRole:"rowKey"
                currentIndex:voice.info.channels.findIndex(c=>c.id===voice.info.channel)
                onActivated:if(currentIndex>=0)voice.changeChannel(Number(currentValue))}
            Btn {visible:dialog.openedSync;text:"更换服务器";onClicked:dialog.cancelSync()}
        }
        Combo {id:net;visible:!dialog.join&&method.currentIndex===3;model:dialog.addresses;Layout.fillWidth:true}
        Btn {visible:!dialog.join&&method.currentIndex<4;symbol:dialog.advanced?"down":"right";text:"高级设置";ink:Theme.dim;onClicked:dialog.advanced=!dialog.advanced}
        RowLayout {
            visible:!dialog.join&&method.currentIndex<4&&dialog.advanced;Layout.fillWidth:true
            Txt {text:"房间端口";Layout.fillWidth:true}
            Field {id:port;text:"52520";validator:IntValidator{bottom:1;top:65535}}
        }
        Card {
            Layout.fillWidth:true;visible:dialog.shell.hasVoice&&!dialog.viaMumble;implicitHeight:joint.implicitHeight+24
            ColumnLayout {
                id:joint;x:14;y:12;width:parent.width-28;spacing:9
                RowLayout {
                    Layout.fillWidth:true
                    Txt {text:voice.info.online?"更换当前语音":"同时加入语音";Layout.fillWidth:true}
                    SwitchBar {id:together;objectName:"joinVoice"}
                }
                Txt {visible:!!dialog.attached.invited;Layout.fillWidth:true;color:Theme.dim;font.pixelSize:13
                    text:dialog.attached.invited?dialog.attached.title+" / "+dialog.attached.channels[0].name:""}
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
        Txt {
            Layout.fillWidth:true;color:Theme.dim;font.pixelSize:13;wrapMode:Text.Wrap
            text:dialog.viaMumble?(voice.info.online?"沿用当前语音连接。同频道选择同步的成员会自动组房。":"仅同步，不开麦、不收听语音。连接后选择频道，同频道的同步成员会自动组房。"):dialog.join?"只加入你信任的房间，直连消息未经加密":(method.currentIndex===0&&dialog.addresses[0]==="127.0.0.1")?"当前仅可在本机直连":"邀请中包含房间密钥，请勿公开分享"
        }
        Txt {visible:!dialog.join&&method.currentIndex<3&&screening.hostingAddress(method.currentIndex).includes(",");text:"直连  ·  双地址择优";color:Theme.dim}
        Txt {Layout.fillWidth:true;color:Theme.red;visible:!!text;text:dialog.notice;wrapMode:Text.Wrap}
        Btn {text:dialog.viaMumble?(voice.info.connected?"在当前频道同步":voice.info.pending?"已核对指纹，信任并连接":voice.info.busy?"正在连接…":"仅连接同步"):(dialog.join?"加入房间":"创建房间")+(together.checked?(voice.info.online?"并切换语音":"并加入语音"):"")
            enabled:!dialog.viaMumble||!voice.info.busy||voice.info.connected||!!voice.info.pending
            kind:"primary";Layout.fillWidth:true;onClicked:dialog.start()}
    }
    Btn {visible:dialog.state.connecting;text:"正在连接…  取消";Layout.fillWidth:true;kind:"normal";onClicked:screening.leave()}
}
