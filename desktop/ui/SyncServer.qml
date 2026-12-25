import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// A Mumble server as one field of the create card: which server, which channel,
// and only when it is asked for a password or the fingerprint to compare.
GridLayout {
    id:pick
    required property var form                 // RoomStart
    property bool flat:false                   // two fields in a row, no labels
    readonly property var info:voice.info
    readonly property bool linked:info.connected
    readonly property bool trying:form.openedSync&&!linked
    readonly property bool pending:trying&&!!info.pending
    readonly property bool verify:trying&&!!info.passwordNeeded
    readonly property bool working:trying&&info.busy&&!pending
    readonly property bool locked:form.busy||info.busy||trying&&info.passwordNeeded
    // Fields that need more room than the card has at rest.
    readonly property bool extra:!linked&&(temporary||verify||pending)||hint.visible
    readonly property bool secretAsked:(temporary||verify)&&!linked&&!pending&&!working
    // What the main button says and does.
    readonly property string actionLabel:linked?"在当前频道同步":pending?"已核对指纹，信任并连接":verify?"重新验证密码":"连接并进入"
    readonly property bool allowed:!form.busy&&(linked||pending||!info.busy)&&(!temporary||pending||port.acceptableInput)
    columns:2;columnSpacing:8;rowSpacing:form.rowGap

    property string picked:""
    property bool other:false                  // the user wants a server that is not saved
    readonly property var servers:Servers.sorted(voice.profiles,true)
    readonly property string running:trying?form.selectedProfile||servers.find(p=>p.address.toLowerCase()===form.syncAddress.toLowerCase()&&Number(p.port)===form.syncPort)?.id||"":""
    readonly property string profile:trying?running:other?"":servers.some(p=>p.id===picked)?picked:servers.find(p=>p.syncRecent)?.id||servers[0]?.id||""
    readonly property bool temporary:!linked&&!profile
    readonly property var current:servers.find(p=>p.id===profile)||null
    readonly property var defaultChannel:({id:-1,label:"服务器默认频道"})
    readonly property var chooseLater:({id:-2,label:"连接后选择频道…"})
    property var choices:[defaultChannel,chooseLater]
    property bool savedPassword:false
    readonly property bool inUse:form.visible&&!linked&&form.viaServer
    onInUseChanged:if(inUse)Qt.callLater(options)
    onProfileChanged:{secret.clear();remember.checked=false;Qt.callLater(options)}
    onLinkedChanged:{secret.clear();other=false}
    // Channels known from earlier and the last choice. The server has the last word.
    function options(){
        if(!inUse||!profile||locked)return
        const p=voice.syncPreference(profile)
        if(!p.id)return
        const cached=p.channels.filter(c=>!c.temporary),names=new Map()
        for(const c of cached)names.set(c.name,(names.get(c.name)||0)+1)
        const list=[defaultChannel]
        for(const c of cached)
            list.push(Object.assign({},c,{label:names.get(c.name)>1?(c.path?decodeURIComponent(c.path):c.name+" · "+c.id):c.name}))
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
        channel.currentIndex=index
        savedPassword=p.hasPassword
    }
    property bool adding:false
    property var before:[]
    Connections {
        target:voice
        function onProfilesChanged(){
            // Added from here: that is the server to connect to.
            const fresh=pick.adding?voice.profiles.find(p=>!pick.before.includes(p.id)):null
            if(fresh){pick.adding=false;pick.other=false;pick.picked=fresh.id}
            Qt.callLater(pick.options)
        }
    }
    function add(){
        before=voice.profiles.map(p=>p.id);adding=true
        voice.editSyncServer("",form.shell.nickname,form)
    }
    function choose(entry){
        if(entry.key==="add"){add();return}
        if(trying)form.cancelSync()
        form.notice="";adding=false
        other=entry.key==="other"
        if(!other)picked=entry.key
        else Qt.callLater(()=>{if(address.visible)(address.text?secret:address).forceActiveFocus()})
    }
    function submit(){
        if(pending){voice.trust(info.pending);return}
        if(linked||form.busy||info.busy)return
        if(!verify&&temporary&&!nick.text.trim()&&!form.shell.nickname&&typeof form.shell.named==="function"){
            form.shell.named(n=>{nick.text=n;submit()});return
        }
        const password=secret.text,keep=remember.checked
        secret.clear()
        if(verify){
            form.connectSync(form.selectedProfile,form.syncAddress,form.syncPort,form.syncName,password,keep,form.syncChoice)
            return
        }
        if(temporary){
            form.connectSync("",address.text,Number(port.text),nick.text,password,keep,defaultChannel)
            return
        }
        const p=voice.syncPreference(profile)
        if(p.id)form.connectSync(p.id,p.address,p.port,p.nick,"",p.hasPassword,choices[channel.currentIndex]||defaultChannel)
    }
    function forget(){secret.clear();remember.checked=false}
    onVerifyChanged:if(verify){
        remember.checked=savedPassword
        Qt.callLater(()=>{if(secret.visible)secret.forceActiveFocus()})
    }
    // Flat: the way to connect stands beside the server.
    readonly property alias first:firstCell
    // It keeps room for its one word.
    ColumnLayout {
        id:firstCell;visible:pick.flat&&!pick.form.methodInHeader
        readonly property real part:Math.max(90,Math.floor((pick.width-pick.columnSpacing)/2))
        Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:part;Layout.maximumWidth:part
    }
    component Label:Txt {Layout.preferredWidth:60;visible:!pick.flat;color:Theme.dim}
    component ServerTip:ToolTip {
        id:tip
        delay:500;padding:9;margins:6
        x:parent.width-width
        width:Math.min(296,Math.ceil(label.implicitWidth)+2*padding)
        contentItem:Txt {id:label;text:tip.text;wrapMode:Text.Wrap;elide:Text.ElideNone}
        background:Rectangle {color:Theme.card;border.color:Theme.edge;radius:8}
    }
    component Line:RowLayout {spacing:8;Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1;Layout.columnSpan:pick.flat&&!pick.form.methodInHeader?1:2}

    Line {
        Label {text:"服务器"}
        Combo {
            id:server;objectName:"syncServer";visible:!pick.linked;enabled:!pick.locked
            Layout.fillWidth:true;Layout.minimumWidth:0;implicitHeight:pick.form.fieldH
            readonly property var entries:pick.servers.map(p=>({key:p.id,text:p.title,note:Servers.when(Servers.used(p,true))}))
                .concat([{key:"add",text:"添加服务器…",line:pick.servers.length>0},{key:"other",text:"临时连接…"}])
            readonly property int here:pick.profile?entries.findIndex(e=>e.key===pick.profile):entries.length-1
            textRole:"text";model:entries;limit:332
            onHereChanged:currentIndex=here
            onModelChanged:currentIndex=here
            Component.onCompleted:currentIndex=here
            displayText:pick.current?.title||"临时连接";tight:width<100
            ServerTip {
                visible:server.visible&&(server.hovered||server.visualFocus)&&!server.popup.visible&&server.contentItem.truncated
                text:server.displayText
            }
            onActivated:index=>{const e=entries[index];currentIndex=here;pick.choose(e)}
            // The arrows open the list. They must not open a window by passing 添加服务器.
            Keys.onPressed:event=>{
                if(!popup.visible&&[Qt.Key_Up,Qt.Key_Down,Qt.Key_Home,Qt.Key_End].includes(event.key)){popup.open();event.accepted=true}
                else event.accepted=false
            }
            delegate:ItemDelegate {
                id:entry
                required property int index
                required property var modelData
                readonly property int over:modelData.line?9:0
                width:server.width-10;height:33+over;topPadding:over;bottomPadding:0;highlighted:server.highlightedIndex===index
                Accessible.name:modelData.text
                ServerTip {visible:server.popup.visible&&entry.highlighted&&serverTitle.truncated;text:entry.modelData.text}
                contentItem:Item {
                    Txt {id:serverTitle;width:parent.width-(when.visible?when.width+10:0);height:parent.height;text:entry.modelData.text
                        color:entry.highlighted||entry.index===server.here?Theme.accent:Theme.ink}
                    Txt {id:when;visible:!!text&&parent.width>=implicitWidth+100;anchors.right:parent.right;height:parent.height;text:entry.modelData.note||"";font.pixelSize:12;color:Theme.dim}
                }
                background:Item {
                    Rectangle {visible:entry.over>0;x:6;y:4;width:parent.width-12;height:1;color:Theme.line}
                    Rectangle {y:entry.over;width:parent.width;height:parent.height-y;radius:6;color:entry.highlighted||entry.index===server.here?Theme.selected:"transparent"}
                }
            }
            TapHandler {
                acceptedButtons:Qt.RightButton;enabled:!!pick.current&&!pick.locked
                onTapped:point=>actions.popup(server,point.position.x,point.position.y)
            }
            ActionMenu {
                id:actions
                MenuItem {text:"编辑";onTriggered:voice.editSyncServer(pick.profile,pick.form.shell.nickname,pick.form)}
                MenuItem {text:"复制地址";onTriggered:voice.server("copy",pick.profile)}
                MenuItem {text:"移除";onTriggered:voice.server("remove",pick.profile)}
            }
        }
        RowLayout {
            visible:pick.linked;spacing:7;Layout.fillWidth:true;Layout.preferredHeight:pick.form.fieldH;Layout.minimumWidth:0
            Txt {
                id:linkedTitle;objectName:"syncLinked";text:pick.info.title||pick.info.host
                Layout.maximumWidth:implicitWidth;Layout.fillWidth:true;Layout.minimumWidth:0
                HoverHandler {id:linkedHover}
                ServerTip {visible:linkedHover.hovered&&linkedTitle.truncated;text:linkedTitle.text}
            }
            Rectangle {implicitWidth:7;implicitHeight:7;radius:4;color:Theme.green}
            Txt {visible:!pick.flat;text:"已连接";color:Theme.dim;font.pixelSize:13}
            Item {Layout.fillWidth:true;Layout.preferredWidth:1}
            Btn {objectName:"changeSyncServer";visible:pick.form.openedSync;text:"更换";ink:Theme.dim;enabled:!pick.form.busy;onClicked:pick.form.cancelSync()}
        }
    }
    Line {
        visible:!pick.temporary;Layout.columnSpan:2
        Label {text:"频道"}
        Combo {
            id:channel;objectName:visible?"savedSyncChannel":"";visible:!pick.linked;enabled:!pick.locked
            Layout.fillWidth:true;Layout.minimumWidth:0;implicitHeight:pick.form.fieldH;textRole:"label";model:pick.choices
        }
        Combo {
            objectName:visible?"syncChannel":"";visible:pick.linked
            Layout.fillWidth:true;Layout.minimumWidth:0;implicitHeight:pick.form.fieldH
            model:StableRows {entries:pick.info.channels;labels:true}
            textRole:"label";valueRole:"rowKey"
            currentIndex:pick.info.channels.findIndex(c=>c.id===pick.info.channel)
            enabled:!pick.info.moving&&!pick.form.busy
            onActivated:if(currentIndex>=0){pick.form.notice="";voice.changeChannel(Number(currentValue))}
        }
    }
    Line {
        visible:pick.temporary;enabled:!pick.locked;Layout.columnSpan:2
        Label {text:"地址"}
        Field {id:address;objectName:"syncHost";implicitHeight:pick.form.fieldH;Layout.fillWidth:true;Layout.minimumWidth:60;placeholderText:"服务器地址或 mumble:// 频道链接";text:pick.info.host;onTextEdited:pick.forget()}
        Field {id:port;objectName:"syncPort";implicitHeight:pick.form.fieldH;Layout.preferredWidth:72;text:String(pick.info.port);placeholderText:"端口";onTextEdited:pick.forget();validator:IntValidator{bottom:1;top:65535}}
    }
    Line {
        visible:pick.temporary;enabled:!pick.locked
        Label {text:"昵称"}
        Field {id:nick;objectName:"syncNick";implicitHeight:pick.form.fieldH;Layout.fillWidth:true;Layout.minimumWidth:0;text:pick.info.nick||pick.form.shell.nickname||"";placeholderText:"昵称";onTextEdited:pick.forget()}
    }
    Line {
        visible:pick.secretAsked
        Label {text:"密码"}
        Field {
            id:secret;objectName:"syncPassword";implicitHeight:pick.form.fieldH;Layout.fillWidth:true;Layout.minimumWidth:0
            echoMode:TextInput.Password
            placeholderText:pick.verify?(pick.info.identityRejected?"用户密码（使用证书时留空）":"服务器密码"):pick.flat?"密码（可选）":"可选"
            onAccepted:pick.submit()
        }
    }
    CheckBox {
        id:remember;objectName:"rememberSync";visible:pick.secretAsked;text:"在此设备记住密码";palette.windowText:Theme.ink
        Layout.columnSpan:2;Layout.leftMargin:pick.flat?0:68;padding:0;implicitHeight:26
    }
    Txt {
        id:hint;visible:pick.trying&&!pick.working&&!!text;Layout.columnSpan:2;Layout.fillWidth:true;Layout.leftMargin:pick.flat?0:68
        wrapMode:Text.WrapAnywhere;font.pixelSize:13
        text:pick.pending?"请核对服务器证书 SHA-256\n"+pick.info.pending:pick.info.notice
        color:pick.verify?(Theme.day?"#865310":"#e3aa51"):pick.pending?Theme.dim:Theme.red
    }
    Btn {
        visible:pick.verify&&!!pick.info.identityRejected;objectName:visible?"recoverVoiceIdentity":"";text:"恢复本机 Beta 2.6 身份…";kind:"outline"
        Layout.fillWidth:true;Layout.columnSpan:2;Layout.leftMargin:pick.flat?0:68
        onClicked:{secret.clear();voice.recoverIdentity()}
    }
}
