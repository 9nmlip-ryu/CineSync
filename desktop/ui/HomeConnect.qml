import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

// An edit is a draft until the user applies it. Only the ticket can start a session.
Popup {
    id:dialog
    objectName:"homeConnect"
    required property var shell
    required property string method
    required property string previous
    required property var names
    signal applied(string chosen)
    signal chooseServer()
    signal ready()
    signal failed(string message)
    readonly property var info:voice.info
    readonly property var recent:voice.profiles.find(p=>p.syncRecent&&!/[@/?#]/.test(p.address))
    property var selection:null
    property string network:""
    property string aliasName:""
    property int portNumber:52520
    property string lastAddress:desk.preferenceText("layout/roomAddress")
    readonly property string selectedAddress:network||lastAddress
    onPreviousChanged:lastAddress=desk.preferenceText("layout/roomAddress")
    readonly property string displayServer:selection?selection.server.title:info.connected?info.title:recent?.title||"选择服务器"
    readonly property string displayChannel:selection?selection.channel.name:info.connected?info.room:recent?.syncLastChannel||(recent?"默认频道":"选择频道")
    readonly property bool stale:!!selection&&!working&&(selection.target?
        !info.connected||info.channelTarget!==selection.target||info.room!==selection.channel.name:
        info.connected)
    readonly property bool working:attempt!==null
    property var attempt:null
    property string problem:""
    property bool ownLink:false
    property int remaining:0
    property string draft:method
    property var candidate:null
    property var interfaces:[]
    property bool choosing:false
    property bool restoring:false
    parent:Overlay.overlay
    anchors.centerIn:parent
    modal:true;focus:true;padding:18
    width:Math.min(410,parent?parent.width-24:410)
    height:Math.min(body.implicitHeight+36,parent?parent.height-26:520)
    closePolicy:working?Popup.CloseOnEscape:Popup.CloseOnEscape|Popup.CloseOnPressOutside
    onClosed:if(working)stopLink("")
    background:Rectangle {color:Theme.card;radius:16;border.color:Theme.line}
    function edit(){
        if(working)return
        lastAddress=desk.preferenceText("layout/roomAddress")
        draft=method
        candidate=stale?null:selection
        restoring=false
        interfaces=screening.addresses
        net.currentIndex=interfaces.indexOf(selectedAddress)
        nickname.text=aliasName||shell.nickname||"我"
        port.text=String(portNumber)
        problem=""
        open()
    }
    function choose(){
        choosing=true
        close()
        chooseServer()
    }
    function picked(server,channel){
        if(!choosing)edit()
        choosing=false
        candidate={server:server,channel:channel,target:info.connected?info.channelTarget:""}
        draft="mumble";problem="";restoring=false
        open()
    }
    function applyDraft(){
        if(draft==="interface"&&net.currentIndex<0){problem="请选择可用网卡";return}
        if(draft!=="mumble"&&!nickname.text.trim()){problem="请填写昵称";return}
        if(draft!=="mumble"&&draft!=="web"&&!port.acceptableInput){problem="端口范围为 1 至 65535";return}
        if(draft==="interface")network=net.currentText
        if(draft!=="mumble")aliasName=nickname.text.trim()
        if(port.acceptableInput)portNumber=Number(port.text)
        selection=candidate
        applied(restoring?"":draft)
        close()
    }
    function resetChoice(){
        lastAddress=desk.preferenceText("layout/roomAddress")
        selection=null;candidate=null;network="";aliasName="";portNumber=52520
    }
    function startLink(){
        if(info.connected||info.busy||working)return
        let s=selection?.server||recent
        if(!s){choosing=false;chooseServer();return}
        const p=s.id?voice.syncPreference(s.id):s
        if(!p||!p.address||/[@/?#]/.test(p.address)||p.address!==s.address||Number(p.port)!==Number(s.port)||p.nick!==s.nick){
            failed("服务器资料已变化，请重新选择");return
        }
        const c=selection?.channel||(p.channel?.id>=0?p.channel:{id:-1,name:"服务器默认频道"})
        if(c.id>=0&&!p.channels?.some(x=>x.id===c.id&&x.name===c.name&&x.path===c.path&&!x.temporary)){
            failed("上次频道已变化，请重新选择");return
        }
        attempt={id:p.id||"",address:p.address,port:Number(p.port),nick:p.nick,title:s.title||p.address,channel:c}
        remember.checked=!!p.hasPassword;secret.clear();problem=""
        open();dial()
    }
    function dial(){
        const a=attempt
        if(!a||info.connected||info.busy)return
        remaining=30000;problem=""
        const password=secret.text;secret.clear()
        voice.enterSync(a.address,a.port,a.nick,password,a.id,remember.checked,a.channel)
        ownLink=true
        monitor.start()
    }
    function matches(){
        return !!attempt&&info.syncOnly&&info.host.toLowerCase()===attempt.address.toLowerCase()&&
               info.port===attempt.port&&info.nick===attempt.nick
    }
    function stopLink(error){
        monitor.stop()
        const detach=ownLink&&matches()&&!screening.info.mumble
        ownLink=false;attempt=null;secret.clear();close()
        if(detach)voice.leave()
        if(error)failed(error)
    }
    Timer {
        id:monitor;interval:100;repeat:true
        onTriggered:{
            if(!dialog.working){stop();return}
            const v=dialog.info
            if(!dialog.shell.sessionCardsVisible||screening.info.online||screening.info.connecting){dialog.stopLink("");return}
            if(!v.connected&&!v.busy){
                if(v.passwordNeeded){stop();secret.forceActiveFocus();return}
                dialog.stopLink(v.notice||"无法连接服务器，请重试");return
            }
            if(!dialog.matches()){dialog.stopLink("连接目标已变更，请重新选择");return}
            if(v.pending)return
            dialog.remaining-=interval
            if(dialog.remaining<=0){dialog.stopLink("连接超时，请重试");return}
            if(!v.connected||v.moving||v.channel<0)return
            const c=dialog.attempt.channel
            if(v.guard||(c.id>=0&&(v.channel!==c.id||v.room!==c.name))){
                dialog.stopLink("未到达所选频道，未进入影厅");return
            }
            stop()
            dialog.ready()
            if(!screening.info.online&&!screening.info.connecting){dialog.stopLink("未能加入当前频道影厅");return}
            dialog.ownLink=false;dialog.attempt=null;dialog.close()
        }
    }
    contentItem:Flickable {
        clip:true;boundsBehavior:Flickable.StopAtBounds;contentHeight:body.implicitHeight
        ScrollBar.vertical:Scroll {}
        ColumnLayout {
            id:body;width:parent.width;spacing:12
            RowLayout {
                Layout.fillWidth:true
                Txt {Layout.fillWidth:true;text:dialog.working?"连接 Mumble 频道":"影厅连接方式";font.pixelSize:17;font.bold:true}
                Btn {text:dialog.working?"取消":"关闭";onClicked:if(dialog.working)dialog.stopLink("");else dialog.close()}
            }
            GridLayout {
                columns:3;rowSpacing:6;columnSpacing:6
                visible:!dialog.working;Layout.fillWidth:true
                Repeater {
                    model:["mumble","lan","tailscale","interface","web"]
                    Btn {
                        required property string modelData
                        objectName:"homeMethod_"+modelData
                        text:modelData==="mumble"?"Mumble":dialog.names[modelData]
                        checked:dialog.draft===modelData;kind:"normal";pixels:13
                        Layout.fillWidth:true;Layout.preferredWidth:1;Layout.minimumWidth:0
                        onClicked:{dialog.draft=modelData;dialog.problem="";dialog.restoring=false}
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth:true;visible:!dialog.working&&dialog.draft==="mumble"
                Txt {text:dialog.info.connected?"使用当前已连接的频道":"服务器与频道";color:Theme.dim}
                Btn {
                    Layout.fillWidth:true;objectName:"homePickChannel";alignLeft:true;symbol:"head";kind:"normal";menu:true
                    text:dialog.info.connected?[dialog.info.title,dialog.info.room].join(" / "):
                        dialog.candidate?[dialog.candidate.server.title,dialog.candidate.channel.name].join(" / "):
                        dialog.recent?[dialog.recent.title,dialog.recent.syncLastChannel||"默认频道"].join(" / "):"选择服务器与频道"
                    onClicked:dialog.choose()
                }
                Txt {text:dialog.info.connected?"与当前频道同步，不改变麦克风状态":"检票时只连接同步，不自动加入语音";color:Theme.dim;font.pixelSize:12;wrapMode:Text.Wrap;Layout.fillWidth:true}
            }
            ColumnLayout {
                Layout.fillWidth:true;visible:!dialog.working&&dialog.draft!=="mumble"
                RowLayout {
                    Txt {text:"昵称"}
                    Field {id:nickname;maximumLength:20;Layout.fillWidth:true;placeholderText:"你的昵称"}
                    Txt {text:"端口";visible:dialog.draft!=="web"}
                    Field {id:port;visible:dialog.draft!=="web";Layout.preferredWidth:79;validator:IntValidator{bottom:1;top:65535}}
                }
                Combo {id:net;objectName:"homeNet";visible:dialog.draft==="interface";model:dialog.interfaces;Layout.fillWidth:true}
                Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;font.pixelSize:12;color:Theme.dim
                    text:dialog.draft==="web"?"使用已设置的网页影厅服务器":dialog.draft==="interface"?"使用所选网卡创建直连影厅":"邀请框留空时使用此方式创建影厅"}
            }
            ColumnLayout {
                visible:dialog.working;Layout.fillWidth:true
                Txt {text:[dialog.attempt?.title,dialog.attempt?.channel.name].filter(Boolean).join(" / ");elide:Text.ElideRight;Layout.fillWidth:true;font.bold:true}
                LoadingMark {side:26;running:dialog.working&&!dialog.info.pending&&!dialog.info.passwordNeeded}
                Txt {Layout.fillWidth:true;wrapMode:Text.WrapAnywhere;color:Theme.dim;text:dialog.info.pending?"请核对服务器证书 SHA-256\n"+dialog.info.pending:dialog.info.notice||"正在连接…"}
                Field {id:secret;Layout.fillWidth:true;visible:dialog.info.passwordNeeded&&!dialog.info.busy;echoMode:TextInput.Password;placeholderText:"服务器密码";onAccepted:dialog.dial()}
                CheckBox {id:remember;visible:secret.visible;text:"在此设备记住密码";palette.windowText:Theme.ink}
                Btn {visible:!!dialog.info.pending;kind:"primary";text:"已核对指纹，信任并连接";objectName:"homeTrustSync"
                    onClicked:if(dialog.matches()&&dialog.info.pending)voice.trust(dialog.info.pending)}
                Btn {visible:secret.visible;kind:"primary";text:"重新验证密码";onClicked:dialog.dial()}
            }
            Txt {Layout.fillWidth:true;visible:!!text;wrapMode:Text.Wrap;text:dialog.problem;color:Theme.dangerInk}
            Flow {
                visible:!dialog.working;Layout.fillWidth:true;spacing:6;layoutDirection:Qt.RightToLeft
                Btn {text:"更新票面";objectName:"homeApplyTicket";kind:"primary";onClicked:dialog.applyDraft()}
                Btn {text:"沿用上次设置";visible:!!dialog.previous;onClicked:{
                    dialog.draft=dialog.previous;dialog.candidate=null;dialog.restoring=true;dialog.problem=""
                    nickname.text=dialog.shell.nickname;port.text="52520"
                    net.currentIndex=dialog.interfaces.indexOf(desk.preferenceText("layout/roomAddress"))
                }}
                Btn {text:"同步设置";onClicked:{dialog.close();dialog.shell.homeTicket("",dialog.draft,true)}}
            }
        }
    }
}
