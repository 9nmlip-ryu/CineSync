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
        if(!plan&&desk.installed("voice"))voice.clearJoint()
        if(plan&&desk.installed("voice"))voice.joinChoice(plan.profile,plan.channel,plan.nick,plan.password)
    }
    onProfileChanged:if(secret){secret.clear();channel.currentIndex=restoreChannel()}
    function openRoom(){
        notice="";switching=false;waitReset();saved=voice.jointPreference()
        server.currentIndex=Qt.binding(()=>restoreServer())
        channel.currentIndex=restoreChannel()
        together.checked=desk.installed("voice")&&!voice.info.online&&!!saved.server&&profile.id===saved.server&&(saved.channel<0||channel.currentIndex>0)
        nickname.text=shell.nickname;addresses=screening.addresses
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
        const name=nickname.text.trim()
        if(!name){notice="请填写昵称";return}
        const invite=join?invitation.text.trim():""
        if(join&&!invite){notice="请粘贴邀请链接";return}
        const addr=method.currentIndex===3?net.currentText:method.currentIndex===4?"网页房间":viaMumble?"Mumble 频道":screening.hostingAddress(method.currentIndex)
        if(viaMumble&&!voice.info.online){notice="请先连接 Mumble 语音并进入频道";return}
        if(!join&&!addr){notice="没有找到可用的网络接口，请选择其他连接方式";return}
        if(!join&&method.currentIndex<4&&!port.acceptableInput){notice="请输入有效端口";return}
        if(together.checked&&!viaMumble&&!profile.address){notice="请选择语音服务器";return}
        const plan=together.checked&&!viaMumble?{profile:profile,channel:channels[channel.currentIndex],nick:name,password:secret.text}:null
        if(!desk.switchRoom(name,invite,addr||"",Number(port.text),false)){
            if(!screening.info.online)notice=screening.info.status
            return
        }
        pendingVoice=plan;secret.clear()
        shell.nickname=name;desk.saveName(name);waiting=true;switching=false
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
    onVisibleChanged:if(!visible)waitReset()
    Txt {text:"已加入";color:Theme.orange;visible:dialog.connected}
    Field {id:current;Layout.fillWidth:true;readOnly:true;visible:dialog.connected}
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
            Layout.fillWidth:true;implicitHeight:40;radius:11;color:Theme.segment;border.color:Theme.line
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
        Txt {text:"昵称";color:Theme.dim}
        Field {id:nickname;Layout.fillWidth:true;maximumLength:20;placeholderText:"你的昵称"}
        Field {id:invitation;objectName:"roomInvitation";Layout.fillWidth:true;visible:dialog.join;placeholderText:"粘贴完整的房间邀请链接"
            maximumLength:2800;echoMode:activeFocus?TextInput.Normal:TextInput.Password;onAccepted:dialog.start()}
        RowLayout {
            Layout.fillWidth:true;visible:!dialog.join
            Txt {text:"连接方式";Layout.fillWidth:true}
            Combo {id:method;model:["自动选择","Tailscale","局域网","指定网卡","网页房间","Mumble 频道"]}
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
            text:dialog.viaMumble?(voice.info.online?"经 Mumble 插件数据同步：同一语音频道里选择此方式的成员自动组成房间，不需要邀请或同步服务器":"请先连接 Mumble 语音并进入频道"):dialog.join?"只加入你信任的房间，直连消息未经加密":(method.currentIndex===0&&dialog.addresses[0]==="127.0.0.1")?"当前仅可在本机直连":"邀请中包含房间密钥，请勿公开分享"
        }
        Txt {visible:!dialog.join&&method.currentIndex<3&&screening.hostingAddress(method.currentIndex).includes(",");text:"直连  ·  双地址择优";color:Theme.dim}
        Txt {Layout.fillWidth:true;color:Theme.red;visible:!!text;text:dialog.notice;wrapMode:Text.Wrap}
        Btn {text:(dialog.join?"加入房间":"创建房间")+(together.checked?(voice.info.online?"并切换语音":"并加入语音"):"")
            kind:"primary";Layout.fillWidth:true;onClicked:dialog.start()}
    }
    Btn {visible:dialog.state.connecting;text:"正在连接…  取消";Layout.fillWidth:true;kind:"normal";onClicked:screening.leave()}
}
