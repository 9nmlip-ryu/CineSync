import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Flickable {
    id:start
    property var syncForm:null
    readonly property bool forSync:syncForm!==null
    objectName:forSync?"syncServers":"voiceStart"
    implicitHeight:forSync?cards.implicitHeight:0
    clip:!forSync;interactive:!forSync
    contentHeight:cards.implicitHeight+(forSync?0:48)
    boundsBehavior:Flickable.StopAtBounds
    ScrollBar.vertical:Scroll {visible:!start.forSync}
    readonly property var info:voice.info
    readonly property var servers:{
        if(forSync){
            const list=voice.profiles.slice()
            const key=list.some(p=>p.syncRecent)?"syncRecent":"recent"
            return list.sort((a,b)=>Number(b[key])-Number(a[key]))
        }
        return voice.profiles.filter(p=>!info.syncOnly||!info.connected||p.address.toLowerCase()!==info.host.toLowerCase()||Number(p.port)!==Number(info.port)).sort((a,b)=>Number(b.recent)-Number(a.recent))
    }
    readonly property bool locked:forSync?(syncForm.busy||info.busy||syncForm.openedSync&&info.passwordNeeded):
                                   !info.connected&&info.busy||info.passwordNeeded||!!info.pending
    property bool temporary:false
    readonly property string target:forSync?syncForm.selectedProfile:temporary?"":(servers.find(p=>p.address.toLowerCase()===info.host.toLowerCase()&&Number(p.port)===Number(info.port))?.id||"")
    readonly property bool issue:forSync?syncForm.openedSync&&!info.connected:
                                  !info.connected&&(locked||!!info.notice&&info.notice!=="已断开")
    property string optionsId:""
    Connections {
        target:start.forSync?voice:null
        function onProfilesChanged(){start.optionsId=""}
    }
    readonly property var defaultChannel:({id:-1,label:"服务器默认频道"})
    readonly property var chooseLater:({id:-2,label:"连接后选择频道…"})
    property var choices:[defaultChannel,chooseLater]
    property int chosenIndex:0
    property bool savedPassword:false
    // Only inspect the profile that the user has explicitly selected.
    function options(id){
        if(locked)return
        const p=voice.syncPreference(id)
        if(!p.id)return
        if(issue)syncForm.cancelSync()
        optionsId=""
        const cached=p.channels.filter(c=>!c.temporary)
        const names=new Map()
        for(const c of cached)names.set(c.name,(names.get(c.name)||0)+1)
        const list=[defaultChannel]
        for(const c of cached){
            const label=names.get(c.name)>1?(c.path?decodeURIComponent(c.path):c.name+" · "+c.id):c.name
            list.push(Object.assign({},c,{label:label}))
        }
        let index=0
        if(p.channel.id>=0){
            index=list.findIndex(c=>c.id===p.channel.id&&c.name===p.channel.name&&c.path===p.channel.path)
            if(index<0){
                index=list.length
                list.push(Object.assign({},p.channel,{label:p.channel.name+"（上次选择，待核对）"}))
            }
        }
        list.push(chooseLater)
        choices=list
        chosenIndex=index
        savedPassword=p.hasPassword
        optionsId=id
    }
    function reveal(item){
        if(!visible||!item||!item.visible)return
        let view=start
        if(forSync){
            view=syncForm.parent
            while(view&&!(view instanceof Flickable))view=view.parent
            if(!view)return
        }
        const top=item.mapToItem(view.contentItem,0,0).y
        view.contentY=Math.max(0,Math.min(top-10,Math.max(view.contentY,top+item.height-view.height+12)))
    }
    onVisibleChanged:if(!visible)temporary=false
    component Login:ColumnLayout {
        id:login
        required property bool current
        required property bool manual
        required property var server
        readonly property bool pending:current&&!!start.info.pending
        readonly property bool verify:current&&start.info.passwordNeeded
        readonly property bool busy:current&&start.info.busy
        readonly property bool editing:start.forSync&&!manual&&!!server.id&&server.id===start.optionsId
        onEditingChanged:if(editing){
            secret.clear()
            remember.checked=start.savedPassword
            channel.currentIndex=start.chosenIndex
        }
        spacing:9
        function connectNow(){
            if(start.locked&&!current)return
            if(start.forSync){
                if(pending){voice.trust(start.info.pending);return}
                if(busy)return
                const form=start.syncForm
                const id=manual?"":server.id
                const p=manual?null:voice.syncPreference(id)
                if(!manual&&!p?.id)return
                const choice=verify?form.syncChoice:editing?start.choices[channel.currentIndex]:
                             manual?(channel.currentIndex===1?start.chooseLater:start.defaultChannel):p.channel
                const save=manual||editing||verify?remember.checked:p.hasPassword
                const password=secret.text
                secret.clear()
                form.connectSync(id,manual?address.text:p.address,manual?Number(port.text):p.port,
                                 manual?nick.text:p.nick,password,save,choice||start.defaultChannel)
                return
            }
            if(pending)voice.trust(start.info.pending)
            else if(busy)return
            else if(verify){voice.retryPassword(secret.text);voice.credentialChoice(server.id||"",remember.checked)}
            else if(manual){
                start.temporary=true
                voice.enter(address.text,Number(port.text),nick.text,secret.text);voice.credentialChoice("",remember.checked)
            }else{
                start.temporary=false
                voice.server("join",server.id)
            }
            secret.clear()
        }
        onVerifyChanged:if(verify)Qt.callLater(()=>{if(secret&&secret.visible)secret.forceActiveFocus()})
        onVisibleChanged:if(!visible&&manual&&start.forSync&&secret&&remember)clearManualSecret()
        onCurrentChanged:if(!current)secret.clear()
        RowLayout {
            visible:login.manual;enabled:!login.busy&&!login.verify;Layout.fillWidth:true
            Field {id:address;objectName:start.forSync&&login.manual?"syncHost":"";Layout.fillWidth:true;placeholderText:"服务器地址或 mumble:// 频道链接";text:start.info.host;onTextEdited:login.clearManualSecret()}
            Field {id:port;objectName:start.forSync&&login.manual?"syncPort":"";Layout.preferredWidth:86;text:String(start.info.port);placeholderText:"端口";onTextEdited:login.clearManualSecret();validator:IntValidator{bottom:1;top:65535}}
        }
        Field {id:nick;objectName:start.forSync&&login.manual?"syncNick":"";visible:login.manual;Layout.fillWidth:true;text:start.info.nick;onTextEdited:login.clearManualSecret();placeholderText:"昵称";enabled:!login.busy&&!login.verify}
        function clearManualSecret(){
            if(start.forSync){secret.clear();remember.checked=false}
        }
        Combo {
            id:channel;objectName:visible?"savedSyncChannel":""
            visible:start.forSync&&(login.manual||login.editing)&&!login.pending&&!login.busy&&!login.verify
            Layout.fillWidth:true;textRole:"label"
            model:login.manual?[start.defaultChannel,start.chooseLater]:start.choices
        }
        Field {
            id:secret;objectName:start.forSync&&visible?"syncPassword":""
            visible:(login.manual||login.verify||login.editing)&&!login.pending&&!login.busy
            Layout.fillWidth:true;echoMode:TextInput.Password
            placeholderText:login.editing&&start.savedPassword&&remember.checked&&!login.verify?"密码已保存，留空使用":login.verify?(start.info.identityRejected?"用户密码（使用证书时留空）":"服务器密码"):"服务器密码（可选）"
            onAccepted:login.connectNow()
        }
        CheckBox {id:remember;objectName:start.forSync&&visible?"rememberSync":"";visible:secret.visible;text:"在此设备记住密码";palette.windowText:Theme.ink}
        Txt {
            visible:login.current&&(!start.forSync||start.issue)&&!!text;Layout.fillWidth:true;wrapMode:Text.WrapAnywhere
            text:login.pending?"请核对服务器证书 SHA-256\n"+start.info.pending:start.info.notice
            color:login.verify?(Theme.day?"#865310":"#e3aa51"):Theme.dim
        }
        Btn {visible:login.verify&&start.info.identityRejected;objectName:visible?"recoverVoiceIdentity":"";text:"恢复本机 Beta 2.6 身份…";kind:"outline";Layout.fillWidth:true
            onClicked:{secret.clear();voice.recoverIdentity()}}
        Flow {
            Layout.fillWidth:true;spacing:6;layoutDirection:Qt.RightToLeft
            Btn {objectName:start.forSync?"syncLogin":"";visible:!login.busy||login.pending;kind:"primary"
                text:login.pending?"已核对指纹，信任并连接":login.verify?"重新验证密码":"连接"
                enabled:(!start.locked||login.current)&&(!login.manual||port.acceptableInput||login.pending)
                onClicked:login.connectNow()}
            Btn {visible:login.current&&(start.locked||start.forSync);text:"取消"
                onClicked:{
                    secret.clear()
                    if(start.forSync){start.optionsId="";start.syncForm.cancelSync()}
                    else{voice.leave();start.temporary=false}
                }}
            Btn {visible:login.current&&start.info.retrying;text:"立即重试";onClicked:voice.retryNow()}
            BusyIndicator {width:32;height:32;visible:login.busy&&!login.pending;running:visible}
        }
    }
    component ServerCard:Card {
        id:tile
        property int sequence:0
        SequentialAnimation on opacity {
            PropertyAction{value:0}
            PauseAnimation{duration:Theme.still?0:Math.min(7,tile.sequence)*45}
            NumberAnimation {to:1;duration:Theme.still?0:245}
        }
        transform:Translate {NumberAnimation on y {from:8;to:0;duration:Theme.still?0:245;easing.type:Easing.OutCubic}}
        required property var server
        property bool hero:false
        readonly property bool wide:hero&&width>=440
        readonly property bool active:start.issue?start.target===server.id:start.forSync&&start.optionsId===server.id
        readonly property string lastChannel:(start.forSync?server.syncLastChannel:server.lastChannel)||""
        objectName:start.forSync?(hero?"recentSyncServer":"syncServerTile"):(hero?"recentServer":"serverTile")
        Layout.fillWidth:true;Layout.fillHeight:true
        implicitHeight:Math.max(hero?100:148,box.implicitHeight+34)
        border.color:active?Theme.accent:Theme.stroke
        Behavior on border.color {ColorAnimation {duration:Theme.motion}}
        gradient:Gradient {
            orientation:Gradient.Horizontal
            GradientStop {position:0;color:Theme.card}
            GradientStop {position:1;color:tile.hero?Qt.tint(Theme.card,Qt.rgba(Theme.brand.r,Theme.brand.g,Theme.brand.b,.09)):Theme.card}
        }
        function enter(){if(!start.locked)auth.connectNow()}
        onActiveChanged:if(active)Qt.callLater(start.reveal,tile)
        onHeightChanged:if(active)Qt.callLater(start.reveal,tile)
        TapHandler {
            acceptedButtons:Qt.RightButton
            onTapped:point=>actions.popup(tile,point.position.x,point.position.y)
        }
        TapHandler {enabled:!tile.active;onDoubleTapped:tile.enter()}
        Menu {
            id:actions
            MenuItem {text:"编辑";enabled:!start.forSync||!start.locked
                onTriggered:if(start.forSync)voice.editSyncServer(tile.server.id,start.syncForm.shell.nickname,start.syncForm)
                            else voice.server("edit",tile.server.id)}
            MenuItem {text:"频道与密码…";visible:start.forSync;height:visible?implicitHeight:0;enabled:!start.locked
                onTriggered:start.options(tile.server.id)}
            MenuItem {text:"复制地址";onTriggered:voice.server("copy",tile.server.id)}
            MenuItem {text:"移除";enabled:!start.forSync||!start.locked;onTriggered:voice.server("remove",tile.server.id)}
        }
        ColumnLayout {
            id:box;anchors.fill:parent;anchors.margins:17;spacing:10
            RowLayout {
                Layout.fillWidth:true;spacing:16
                Rectangle {
                    visible:tile.wide;implicitWidth:56;implicitHeight:56;radius:14;color:Theme.selected
                    Txt {anchors.centerIn:parent;text:Array.from(tile.server.title)[0]||"";font.bold:true;font.pixelSize:22;color:Theme.accent}
                }
                ColumnLayout {
                    Layout.fillWidth:true;spacing:6
                    Txt {text:tile.server.title;Layout.fillWidth:true;elide:Text.ElideRight;font.bold:true;font.pixelSize:tile.hero?20:15}
                    Txt {Layout.fillWidth:true;color:Theme.dim;elide:Text.ElideRight
                        text:tile.server.address+":"+tile.server.port+(tile.wide?"  ·  昵称 "+tile.server.nick+(tile.lastChannel?"  ·  上次"+(start.forSync?" ":"")+tile.lastChannel:""):"")}
                    Txt {visible:!tile.wide;text:"昵称 "+tile.server.nick+(start.forSync&&tile.lastChannel?"  ·  上次 "+tile.lastChannel:"");Layout.fillWidth:true;elide:Text.ElideRight;color:Theme.dim}
                }
                Btn {objectName:start.forSync&&visible?"connectSyncCard":"";visible:tile.wide&&!tile.active;text:"连接";kind:"primary";implicitWidth:84;implicitHeight:42;enabled:!start.locked;onClicked:tile.enter()}
            }
            Item {Layout.fillHeight:true;visible:!tile.wide}
            Btn {objectName:start.forSync&&visible?"connectSyncCard":"";visible:!tile.wide&&!tile.active;Layout.alignment:Qt.AlignRight;kind:"normal";text:"连接";enabled:!start.locked;onClicked:tile.enter()}
            Login {id:auth;Layout.fillWidth:true;manual:false;server:tile.server;visible:tile.active;current:tile.active}
        }
    }
    Component {
        id:temp
        Card {
            id:form;objectName:start.forSync?"temporarySyncServer":"temporaryServer"
            property bool expanded:!start.servers.length||selected
            readonly property bool selected:start.issue&&!start.target
            onSelectedChanged:if(selected){if(start.forSync)expanded=true;Qt.callLater(start.reveal,form)}
            onHeightChanged:if(selected)Qt.callLater(start.reveal,form)
            implicitHeight:fields.implicitHeight+18
            ColumnLayout {
                id:fields;x:14;y:9;width:parent.width-28
                Btn {Layout.fillWidth:true;alignLeft:true;symbol:form.expanded?"down":"right";text:"临时连接…";ink:Theme.dim
                    onClicked:if(!form.selected){
                        form.expanded=!form.expanded
                        if(start.forSync&&form.expanded){start.optionsId="";Qt.callLater(start.reveal,form)}
                    }}
                Login {Layout.fillWidth:true;manual:true;current:form.selected;server:({});visible:form.expanded}
            }
        }
    }
    ColumnLayout {
        id:cards;y:start.forSync?0:24;x:start.forSync?0:width<460?14:28;width:Math.max(1,start.width-(start.forSync?0:start.width<516?28:56));spacing:18
        Card {
            visible:!start.forSync&&start.info.syncOnly&&start.info.connected
            Layout.fillWidth:true;implicitHeight:96
            RowLayout {
                anchors.fill:parent;anchors.margins:18
                ColumnLayout {
                    Layout.fillWidth:true
                    Txt {text:"当前同步频道 · 仅观影";color:Theme.dim}
                    Txt {text:start.info.title+" / "+start.info.room;font.bold:true;Layout.fillWidth:true;elide:Text.ElideRight}
                }
                Btn {text:"闭麦加入语音";kind:"primary";onClicked:voice.setAudioEnabled(true)}
            }
        }
        Loader {active:!start.servers.length&&!start.info.connected;visible:active;Layout.fillWidth:true;sourceComponent:temp}
        Repeater {
            model:start.servers.slice(0,1)
            ServerCard {required property var modelData;server:modelData;hero:true}
        }
        GridLayout {
            Layout.fillWidth:true;columns:Math.max(1,Math.min(3,Math.floor((width+14)/256)))
            uniformCellWidths:true;rowSpacing:14;columnSpacing:14
            Repeater {
                model:start.servers.slice(1)
                ServerCard {required property int index;required property var modelData;server:modelData;sequence:index+1}
            }
            Btn {
                objectName:start.forSync?"addSyncServer":"addVoiceServer";Layout.fillWidth:true;Layout.fillHeight:true
                implicitHeight:start.servers.length>1?148:76;ink:Theme.dim;text:"＋ 添加服务器"
                enabled:!start.forSync||!start.locked
                onClicked:if(start.forSync)voice.editSyncServer("",start.syncForm.shell.nickname,start.syncForm)
                          else desk.shellOptions("addServer")
                background:Canvas {
                    property color stroke:parent.hovered?Theme.accent:Theme.edge
                    onStrokeChanged:requestPaint()
                    onPaint:{
                        const ctx=getContext("2d")
                        ctx.reset();ctx.strokeStyle=stroke;ctx.setLineDash([5,4])
                        ctx.beginPath();ctx.roundedRect(1,1,width-2,height-2,14,14);ctx.stroke()
                    }
                }
            }
        }
        Loader {active:!!start.servers.length;visible:active;Layout.fillWidth:true;sourceComponent:temp}
    }
}
