import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Voice owns authentication and the live roster. Picking a destination for
// the ticket only returns metadata, never a connection or a password.
Popup {
    id:panel
    objectName:"homeVoicePicker"
    required property var shell
    signal syncSelected(var profile,var channel)
    parent:Overlay.overlay
    anchors.centerIn:parent
    modal:true
    focus:true
    padding:17
    width:Math.min(398,Math.max(0,(parent?.width??420)-22))
    height:Math.min(Math.max(0,(parent?.height??540)-22),body.implicitHeight+topPadding+bottomPadding)
    background:Rectangle {radius:17;color:Theme.card;border.color:Theme.edge}
    // While it grows, the content is scaled as one picture.
    Binding {target:panel.contentItem;property:"layer.enabled";value:panel.scale!==1}
    Binding {target:panel.contentItem;property:"layer.smooth";value:true}
    closePolicy:authenticating?Popup.NoAutoClose:Popup.CloseOnEscape|Popup.CloseOnPressOutside
    enter:Transition {
        NumberAnimation {property:"opacity";from:0;to:1;duration:panel.simple?0:Theme.fast}
        NumberAnimation {property:"scale";from:.96;to:1;duration:panel.simple?0:Theme.motion;easing.type:Easing.OutBack}
    }
    exit:Transition {NumberAnimation{property:"opacity";to:0;duration:panel.simple?0:Theme.fast}}

    readonly property bool simple:visible&&desk.setting("simpleHome")
    readonly property var info:shell.talk
    readonly property bool live:!!info.connected
    readonly property bool locked:!live&&(!!info.busy||!!info.pending||!!info.passwordNeeded)
    readonly property bool authenticating:locked&&!syncMode&&!info.syncOnly
    readonly property bool checking:authenticating&&!!info.pending
    readonly property bool password:authenticating&&!!info.passwordNeeded
    readonly property bool selecting:!live&&!locked
    readonly property bool entering:selecting&&(manual||!profiles.length)
    readonly property bool dataOnly:live&&!!info.syncOnly
    readonly property bool switchRoom:live&&!!shell.room.mumble&&!!shell.room.online
    readonly property bool canChange:live&&!dataOnly&&!syncMode&&!info.guard&&!info.moving
    readonly property bool moving:live&&!!info.moving
    readonly property bool guard:live&&!moving&&!!info.guard
    readonly property bool pickCached:syncMode&&selecting&&!entering&&!!profile
    readonly property bool showChannels:live||pickCached
    readonly property var profiles:{
        if(!selecting)return []
        const list=voice.profiles.filter(p=>validHost(p.address))
        const key=syncMode&&list.some(p=>p.syncRecent)?"syncRecent":"recent"
        return list.sort((a,b)=>Number(b[key])-Number(a[key]))
    }
    readonly property var profile:profiles.find(p=>p.id===selectedId)
    readonly property var current:rows.find(c=>c.id===chosen)
    readonly property bool change:canChange&&!!current&&chosen!==info.channel
    readonly property bool warn:change&&switchRoom
    property bool nextSync:false
    property bool syncMode:false
    property bool manual:false
    property string selectedId:""
    property string loginId:""
    property string origin:""
    property var rows:[]
    property int chosen:-1
    property string problem:""
    property int changingTo:-1
    property bool quick:false

    function validHost(name){
        if(!name||/[\s\/@?#\\\[\]]/.test(name))return false
        if(!name.includes(":"))return true
        return (name.includes("::")||name.split(":").length===8)&&/^[\da-fA-F:.]+$/.test(name)
    }

    function pickSync(){
        if(visible)return
        nextSync=true
        open()
    }
    function resumeVerification(){
        if(info.syncOnly||!(info.pending||info.passwordNeeded))return
        if(!visible)open()
        else if(syncMode){syncMode=false;clearSecret();problem=""}
    }
    function join(){
        if(visible)return
        if(live){
            if(dataOnly&&!info.guard&&!info.moving)voice.setAudioEnabled(true)
            else open()
            return
        }
        const p=voice.profiles.find(s=>s.recent)||voice.profiles[0]
        if(locked||!p||!validHost(p.address)){open();return}
        loginId=p.id
        quick=true
        voice.server("join",p.id)
    }
    function clearSecret(){
        secret.clear()
        remember.checked=false
    }
    function server(p){
        clearSecret()
        manual=!p;selectedId=p?.id||""
        problem=""
        if(!syncMode||!p)return
        // Only inspect preferences after a selection. Cached channels are
        // offered as targets, not as evidence of a live session.
        const saved=voice.syncPreference(p.id)
        const options=[{id:-1,name:"服务器默认频道",path:""}].concat(
            (saved.channels||[]).filter(c=>!c.temporary&&c.id>=0))
        const last=saved.channel
        chosen=options.find(c=>last&&c.id===last.id&&c.name===last.name&&c.path===last.path)?.id??-1
        rows=options
        list.positionViewAtIndex(Math.max(0,options.findIndex(c=>c.id===chosen)),ListView.Contain)
    }
    function prepare(){
        syncMode=nextSync;nextSync=false
        changingTo=-1;origin="";rows=[];problem=""
        scroll.contentY=0
        host.clear();port.text="64738";nick.text=shell.nickname||info.nick||""
        clearSecret()
        if(selecting)server(profiles[0])
        refresh()
    }
    function refresh(){
        if(!visible)return
        if(!live){
            origin=""
            if(selecting&&!manual&&!profile)server(profiles[0])
            return
        }
        if(changingTo>=0&&!moving){
            const dest=changingTo
            changingTo=-1
            if(!guard&&info.channel===dest){close();return}
        }
        if(quick&&info.online&&!moving&&!guard&&!syncMode){quick=false;close();return}
        const roster=info.channels||[]
        const source=canChange?roster:roster.filter(c=>c.id===info.channel)
        const changed=origin!==info.channelTarget
        const selected=source.find(c=>c.id===chosen)
        const replaced=change&&(!selected||selected.name!==current.name||selected.parent!==current.parent)
        if(changed||!selected||replaced){
            origin=info.channelTarget
            chosen=info.channel
            problem=replaced?"频道已变化，请重新选择":""
        }
        // Speaker meter notifications must not recreate the channel list.
        if(changed||source.length!==rows.length||source.some((c,i)=>{
            const r=rows[i]
            return c.id!==r.id||c.name!==r.name||c.count!==r.count||c.parent!==r.parent
        }))rows=source
        if(changed)list.positionViewAtIndex(Math.max(0,source.findIndex(c=>c.id===chosen)),ListView.Contain)
    }
    function cancel(){
        clearSecret()
        if(authenticating)voice.leave()
        close()
    }
    function manualProfile(){
        let h=host.text.trim()
        if(h.startsWith("[")&&h.endsWith("]"))h=h.slice(1,-1)
        if(!validHost(h)){
            problem="请填写主机名或 IP，端口请单独填写"
            host.forceActiveFocus();return null
        }
        if(!port.acceptableInput){problem="请输入有效端口";port.forceActiveFocus();return null}
        if(!nick.text.trim()){
            if(shell.nickname||typeof shell.named!=="function"){problem="请填写昵称";nick.forceActiveFocus()}
            else shell.named(n=>{nick.text=n;submit()})
            return null
        }
        return {id:"",title:h,address:h,port:Number(port.text),nick:nick.text.trim()}
    }
    function liveProfile(){
        const match=voice.profiles.find(p=>p.address.toLowerCase()===info.host.toLowerCase()&&
                                           Number(p.port)===Number(info.port)&&p.nick===info.nick)
        return {id:match?.id||"",title:info.title,address:info.host,port:info.port,nick:info.nick}
    }
    function pathTo(c){
        const all=info.channels||[],parts=[]
        while(c&&c.id!==0&&parts.length<64){
            parts.unshift(encodeURIComponent(c.name).replace(/[!'()*]/g,ch=>"%"+ch.charCodeAt(0).toString(16).toUpperCase()))
            c=all.find(p=>p.id===c.parent)
        }
        return c&&c.id===0?"/"+parts.join("/"):""
    }
    function submit(){
        problem=""
        if(locked){
            if(!authenticating)return
            if(checking)voice.trust(info.pending)
            else if(password){
                const value=secret.text,save=remember.checked
                clearSecret()
                voice.retryPassword(value)
                voice.credentialChoice(loginId,save)
            }else if(info.retrying)voice.retryNow()
            return
        }
        if(live){
            if(moving||origin!==info.channelTarget)return
            if(guard){voice.action("confirm",-1,voice.info.channelTarget);return}
            if(!syncMode&&dataOnly){voice.setAudioEnabled(true);if(voice.info.online)close();return}
            const c=info.channels.find(item=>item.id===chosen)
            if(!c||!current||c.name!==current.name||c.parent!==current.parent){
                refresh();problem="频道信息已变化，请重新选择";return
            }
            if(syncMode){
                if(c.id!==info.channel)return
                syncSelected(liveProfile(),{id:c.id,name:c.name,path:pathTo(c)})
                close()
            }else if(change){
                changingTo=c.id
                voice.changeChannel(c.id)
                Qt.callLater(refresh)
            }else close()
            return
        }
        const p=entering?manualProfile():profile
        if(!p){if(!entering)problem="请重新选择服务器";return}
        if(syncMode){
            const choice=entering?{id:-1,name:"服务器默认频道",path:""}:current
            if(!choice)return
            if(choice.id>=0&&!(p.channels||[]).some(c=>!c.temporary&&c.id===choice.id&&c.name===choice.name&&c.path===choice.path)){
                server(p);problem="缓存频道已变化，请重新选择";return
            }
            syncSelected(p,{id:choice.id,name:choice.name,path:choice.path||""})
            close()
        }else{
            quick=false
            loginId=p.id
            if(entering){
                const value=secret.text,save=remember.checked
                clearSecret()
                voice.enter(p.address,p.port,p.nick,value)
                voice.credentialChoice("",save)
            }else voice.server("join",p.id)
        }
    }
    onVisibleChanged:if(visible)prepare()
    onClosed:{clearSecret();quick=false;loginId="";syncMode=false;rows=[];origin="";changingTo=-1}
    onPasswordChanged:if(password)Qt.callLater(()=>{if(panel.visible&&panel.password)secret.forceActiveFocus()})
    Connections {
        target:voice
        function onViewChanged(){
            if(panel.quick&&!panel.visible&&panel.info.connected){panel.quick=false;panel.loginId=""}
            if(panel.visible)Qt.callLater(panel.refresh)
        }
        function onProfilesChanged(){if(panel.visible)Qt.callLater(panel.refresh)}
    }

    contentItem:ColumnLayout {
        id:body
        spacing:13
        RowLayout {
            Layout.fillWidth:true
            Txt {
                Layout.fillWidth:true;font.pixelSize:17;font.bold:true
                text:panel.syncMode?"选择同步频道":panel.checking?"核对服务器证书":panel.password?"验证语音服务器":
                     panel.dataOnly?"加入当前频道语音":panel.live?"切换语音频道":panel.entering?"连接语音服务器":"选择语音服务器"
            }
            Btn {symbol:"close";tip:panel.authenticating?"取消连接":"关闭";onClicked:panel.cancel()}
        }
        Flickable {
            id:scroll
            Layout.fillWidth:true;Layout.fillHeight:true
            implicitHeight:contentHeight
            clip:true;boundsBehavior:Flickable.StopAtBounds
            contentHeight:choices.implicitHeight
            ScrollBar.vertical:Scroll{}
            ColumnLayout {
                id:choices
                width:scroll.width-(scroll.contentHeight>scroll.height+1?11:0)
                spacing:8
                RowLayout {
                    Layout.fillWidth:true
                    Txt {text:"服务器";color:Theme.dim;Layout.fillWidth:true;font.pixelSize:13}
                    Btn {
                        visible:panel.selecting&&!panel.syncMode
                        symbol:"plus";size:15;text:"添加服务器";ink:Theme.accent;pixels:13
                        onClicked:desk.shellOptions("addServer")
                    }
                    Btn {
                        visible:panel.selecting&&!!panel.profiles.length
                        text:panel.manual?"已保存":"临时连接";pixels:13;ink:Theme.accent
                        onClicked:panel.server(panel.manual?panel.profiles[0]:null)
                    }
                }
                GridLayout {
                    visible:panel.selecting&&!panel.entering&&panel.profiles.length<=4
                    Layout.fillWidth:true;columns:Math.min(2,Math.max(1,panel.profiles.length))
                    uniformCellWidths:true;columnSpacing:7;rowSpacing:7
                    Repeater {
                        model:parent.visible?panel.profiles:[]
                        Btn {
                            required property var modelData
                            Layout.fillWidth:true;Layout.preferredWidth:1;implicitHeight:37
                            symbol:"voice";size:16;text:modelData.title;pixels:13
                            tip:text+" · "+modelData.address+":"+modelData.port
                            checked:modelData.id===panel.selectedId
                            kind:checked?"outline":"normal"
                            onClicked:panel.server(modelData)
                        }
                    }
                }
                Combo {
                    visible:panel.selecting&&!panel.entering&&panel.profiles.length>4
                    Layout.fillWidth:true
                    model:panel.profiles;textRole:"title"
                    currentIndex:Math.max(0,panel.profiles.findIndex(p=>p.id===panel.selectedId))
                    onActivated:index=>panel.server(panel.profiles[index])
                }
                Txt {
                    visible:!panel.entering;Layout.fillWidth:true
                    text:panel.selecting&&panel.profile?panel.profile.address+":"+panel.profile.port+" · "+panel.profile.nick:
                         [panel.info.title!==panel.info.host?panel.info.title:"",panel.info.host+":"+panel.info.port,panel.info.nick].filter(Boolean).join(" · ")
                    color:panel.selecting?Theme.dim:Theme.ink;font.pixelSize:panel.selecting?12:14
                    wrapMode:Text.WrapAnywhere;elide:Text.ElideNone
                }
                RowLayout {
                    visible:panel.entering;Layout.fillWidth:true
                    Txt {text:"服务器地址";color:Theme.dim;font.pixelSize:13;Layout.fillWidth:true}
                    Txt {text:"端口";color:Theme.dim;font.pixelSize:13;Layout.preferredWidth:80}
                }
                RowLayout {
                    visible:panel.entering;Layout.fillWidth:true
                    Field {
                        id:host;objectName:"homeVoiceHost";Layout.fillWidth:true
                        placeholderText:"服务器地址";maximumLength:255;onTextEdited:panel.clearSecret()
                    }
                    Field {
                        id:port;objectName:"homeVoicePort";Layout.preferredWidth:80;placeholderText:"端口";maximumLength:5
                        validator:IntValidator{bottom:1;top:65535}
                        onTextEdited:panel.clearSecret()
                    }
                }
                Txt {visible:panel.entering;text:"昵称";color:Theme.dim;font.pixelSize:13}
                Field {
                    id:nick;objectName:"homeVoiceNick";visible:panel.entering;Layout.fillWidth:true
                    placeholderText:"昵称";maximumLength:64;onTextEdited:panel.clearSecret()
                }
                Txt {visible:secret.visible;text:secret.placeholderText;color:Theme.dim;font.pixelSize:13}
                Field {
                    id:secret;objectName:"homeVoicePassword"
                    visible:panel.entering&&!panel.syncMode||panel.password
                    Layout.fillWidth:true;echoMode:TextInput.Password;maximumLength:255
                    placeholderText:panel.password?(panel.info.identityRejected?"用户密码（使用证书时留空）":"服务器密码"):"服务器密码（可选）"
                    onAccepted:panel.submit()
                }
                CheckBox {
                    id:remember;visible:secret.visible
                    text:"在此设备记住密码";palette.windowText:Theme.ink
                }
                Btn {
                    visible:panel.password&&!!panel.info.identityRejected
                    Layout.fillWidth:true;kind:"outline";text:"恢复本机 Beta 2.6 身份…"
                    onClicked:{panel.clearSecret();voice.recoverIdentity()}
                }
                RowLayout {
                    visible:panel.showChannels;Layout.fillWidth:true
                    Txt {text:panel.live?"频道":"上次获取的频道";color:Theme.dim;Layout.fillWidth:true;font.pixelSize:13}
                    Txt {visible:panel.live;text:"当前人数";color:Theme.dim;font.pixelSize:12}
                }
                ListView {
                    id:list;objectName:"homeVoiceChannels"
                    visible:panel.showChannels
                    Layout.fillWidth:true;Layout.preferredHeight:Math.max(43,Math.min(220,count*48-5))
                    clip:true;spacing:5;boundsBehavior:Flickable.StopAtBounds
                    model:panel.rows
                    ScrollBar.vertical:Scroll {}
                    delegate:Btn {
                        id:channelButton
                        required property var modelData
                        implicitWidth:1
                        width:Math.max(1,list.width-(list.contentHeight>list.height?11:0));height:43
                        objectName:"homeVoiceChannel"+modelData.id
                        checked:modelData.id===panel.chosen
                        kind:checked?"outline":"normal"
                        text:modelData.name+(panel.rows.some(c=>c.id!==modelData.id&&c.name===modelData.name)?"  #"+modelData.id:"")
                        tip:text
                        contentItem:RowLayout {
                            spacing:7
                            Item {implicitWidth:5}
                            Icon {size:16;name:channelButton.checked?"check":"head";tint:channelButton.ink}
                            Txt {Layout.fillWidth:true;text:channelButton.text;color:channelButton.ink}
                            Txt {
                                color:Theme.dim;font.pixelSize:12
                                readonly property var count:channelButton.modelData.count??
                                    (channelButton.modelData.id===panel.info.channel?panel.info.members?.length:undefined)
                                text:panel.live&&count!==undefined?count+" 人":""
                            }
                            Item {implicitWidth:5}
                        }
                        onClicked:if(panel.canChange||panel.pickCached){panel.chosen=modelData.id;panel.problem=""}
                    }
                }
                Txt {
                    Layout.fillWidth:true
                    visible:!!text;wrapMode:Text.WrapAnywhere;elide:Text.ElideNone
                    font.pixelSize:13;color:panel.warn||panel.guard||!!panel.problem?Theme.dangerInk:Theme.dim
                    text:panel.problem?panel.problem:
                         panel.checking?"请与管理员核对服务器证书 SHA-256\n"+panel.info.pending:
                         panel.locked&&!panel.authenticating?"请先完成当前连接的验证":
                         panel.locked||panel.guard||panel.moving?panel.info.notice:
                         panel.warn?"切换会离开当前影厅，并在新频道重新寻找影厅。":
                         panel.syncMode&&panel.live?"将使用当前 Mumble 频道，不会切换语音。":
                         panel.dataOnly?"当前连接仅用于同步，加入语音后保持闭麦。":
                         panel.pickCached?"连接后将核对频道，选择本身不会发起连接。":
                         panel.selecting&&!panel.syncMode?((panel.info.notice&&panel.info.notice!=="已断开")?panel.info.notice:
                             ((panel.profile?.lastChannel?"上次加入 · "+panel.profile.lastChannel+"\n":"")+"先进入服务器分配的频道，连接后可切换。")):""
                }
            }
        }
        Rectangle {Layout.fillWidth:true;implicitHeight:1;color:Theme.line}
        RowLayout {
            Layout.fillWidth:true;spacing:6
            Btn {
                text:panel.syncMode?"同步设置":"打开语音页";pixels:13;ink:Theme.dim
                onClicked:{
                    if(panel.syncMode)panel.shell.homeTicket("","mumble",true)
                    else panel.shell.openPage(3)
                    panel.close()
                }
            }
            Item {Layout.fillWidth:true}
            LoadingMark {side:22;running:panel.moving}
            Btn {visible:panel.authenticating;text:"取消";onClicked:panel.cancel()}
            Btn {
                objectName:"homeVoiceSubmit"
                visible:!panel.locked||panel.authenticating&&(panel.checking||panel.password||!!panel.info.retrying)
                kind:"primary";implicitHeight:37;pixels:13
                text:panel.checking?"已核对，信任并连接":panel.password?"重新验证":panel.locked?"立即重试":
                     panel.moving?"切换中…":panel.guard?"确认频道并保持闭麦":panel.syncMode?"确认选择":
                     panel.dataOnly?"闭麦加入语音":panel.warn?"离厅并切换":panel.change?"确认切换":panel.live?"完成":"加入语音"
                enabled:!panel.moving&&(!panel.showChannels||!!panel.current)
                onClicked:panel.submit()
            }
        }
    }
}
