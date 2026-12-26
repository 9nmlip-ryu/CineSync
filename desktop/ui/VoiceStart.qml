import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// The voice page without a channel: one server, one line, the last used first.
Flickable {
    id:start
    objectName:"voiceStart"
    property var shell:null
    clip:true
    contentHeight:cards.implicitHeight+48
    boundsBehavior:Flickable.StopAtBounds
    ScrollBar.vertical:Scroll {}
    readonly property var info:voice.info
    // Sorted when the page opens. Nothing changes places while it is in sight.
    property var order:[]
    readonly property var servers:{
        const known=order,rank=id=>{const n=known.indexOf(id);return n<0?known.length:n}
        return voice.profiles.filter(p=>!info.syncOnly||!info.connected||p.address.toLowerCase()!==info.host.toLowerCase()||Number(p.port)!==Number(info.port))
            .map((p,i)=>({p,i})).sort((a,b)=>rank(a.p.id)-rank(b.p.id)||a.i-b.i).map(q=>q.p)
    }
    property var rows:[]
    onServersChanged:{const ids=servers.map(p=>p.id);if(ids.join()!==rows.join())rows=ids}
    function sort(){order=Servers.sorted(voice.profiles,false).map(p=>p.id)}
    Component.onCompleted:sort()
    Connections {
        target:voice
        function onProfilesChanged(){
            // A server that was added stands below the others until the page opens again.
            if(!start.order.length||!start.visible)start.sort()
            else{
                const ids=voice.profiles.map(p=>p.id)
                start.order=start.order.filter(id=>ids.includes(id)).concat(ids.filter(id=>!start.order.includes(id)))
            }
        }
    }
    readonly property bool locked:!info.connected&&info.busy||info.passwordNeeded||!!info.pending
    property bool temporary:false
    property bool opened:false                 // the form of a server that is not saved
    readonly property bool guest:opened||!servers.length||issue&&!target
    readonly property string target:temporary?"":(servers.find(p=>p.address.toLowerCase()===info.host.toLowerCase()&&Number(p.port)===Number(info.port))?.id||"")
    readonly property bool issue:!info.connected&&(locked||!!info.notice&&info.notice!=="已断开")
    function reveal(item){
        if(!visible||!item||!item.visible)return
        const top=item.mapToItem(contentItem,0,0).y
        contentY=Math.max(0,Math.min(top-10,Math.max(contentY,top+item.height-height+12)))
    }
    onVisibleChanged:{
        if(visible){sort();contentY=0}
        else{temporary=false;opened=false}
    }
    component Login:Item {
        id:login
        required property bool current
        required property bool manual
        required property var server
        readonly property bool pending:current&&!!start.info.pending
        readonly property bool verify:current&&start.info.passwordNeeded
        readonly property bool busy:current&&start.info.busy
        // The keys stand in the line itself where they fit, else below.
        property bool inLine:false
        readonly property alias keysWidth:keys.implicitWidth
        readonly property alias keys:keys
        readonly property alias slow:waiting.slow
        readonly property alias patience:waiting.patience
        readonly property bool wordy:verify||pending||!busy&&current&&!!start.info.notice
        readonly property bool asks:manual||wordy
        implicitHeight:asks||!inLine?fields.implicitHeight:0
        function connectNow(){
            if(start.locked&&!current)return
            if(pending)voice.trust(start.info.pending)
            else if(busy)return
            else if(verify){voice.retryPassword(secret.text);voice.credentialChoice(server.id||"",remember.checked)}
            else if(manual){
                if(!nick.text.trim()&&start.shell&&!start.shell.nickname){start.shell.named(n=>{nick.text=n;login.connectNow()});return}
                start.temporary=true
                voice.enter(address.text,Number(port.text),nick.text,secret.text);voice.credentialChoice("",remember.checked)
            }else{
                start.temporary=false
                voice.server("join",server.id)
            }
            secret.clear()
        }
        function giveUp(){
            secret.clear()
            if(current)voice.leave()
            start.temporary=false
            if(manual)start.opened=false
        }
        function begin(){if(address.text)secret.forceActiveFocus();else address.forceActiveFocus()}
        onVerifyChanged:if(verify)Qt.callLater(()=>{if(secret&&secret.visible)secret.forceActiveFocus()})
        onCurrentChanged:if(!current)secret.clear()
        ColumnLayout {
            id:fields;width:parent.width;spacing:9
            RowLayout {
                visible:login.manual;enabled:!login.busy&&!login.verify;Layout.fillWidth:true
                Field {id:address;objectName:login.manual?"temporaryHost":"";Layout.fillWidth:true;Layout.minimumWidth:60;placeholderText:"服务器地址或 mumble:// 频道链接";text:start.info.host}
                Field {id:port;Layout.preferredWidth:76;text:String(start.info.port);placeholderText:"端口";validator:IntValidator{bottom:1;top:65535}}
            }
            Field {id:nick;visible:login.manual;Layout.fillWidth:true;text:start.info.nick||start.shell?.nickname||"";placeholderText:"昵称";enabled:!login.busy&&!login.verify}
            Field {
                id:secret;visible:(login.manual||login.verify)&&!login.pending&&!login.busy
                Layout.fillWidth:true;echoMode:TextInput.Password
                placeholderText:login.verify?(start.info.identityRejected?"用户密码（使用证书时留空）":"服务器密码"):"服务器密码（可选）"
                onAccepted:login.connectNow()
            }
            CheckBox {id:remember;visible:secret.visible;text:"在此设备记住密码";palette.windowText:Theme.ink}
            Txt {
                visible:login.wordy||login.manual&&login.current&&!!text;Layout.fillWidth:true;wrapMode:Text.WrapAnywhere;font.pixelSize:13
                text:login.pending?"请核对服务器证书 SHA-256\n"+start.info.pending:start.info.notice
                color:login.verify?(Theme.day?"#865310":"#e3aa51"):Theme.dim
            }
            Btn {visible:login.verify&&start.info.identityRejected;objectName:visible?"recoverVoiceIdentity":"";text:"恢复本机 Beta 2.6 身份…";kind:"outline";Layout.fillWidth:true
                onClicked:{secret.clear();voice.recoverIdentity()}}
            Item {id:below;visible:!login.inLine;Layout.fillWidth:true;implicitHeight:34}
        }
        property Item place:null
        Row {
            id:keys;spacing:8;parent:login.inLine&&login.place?login.place:below
            anchors.right:parent.right
            LoadingMark {id:waiting;objectName:"loginWaiting";anchors.verticalCenter:parent.verticalCenter;running:login.busy&&!login.pending}
            Btn {visible:login.current&&start.info.retrying;implicitHeight:34;text:"立即重试";onClicked:voice.retryNow()}
            Btn {
                objectName:visible?"loginCancel":"";implicitHeight:34;kind:"normal";text:"取消"
                visible:login.current&&start.locked||login.manual&&start.opened&&start.servers.length>0
                onClicked:login.giveUp()
            }
            Btn {
                objectName:login.manual?"temporaryConnect":"serverConnect"
                implicitHeight:34;implicitWidth:Math.max(64,Math.ceil(keyFace.advanceWidth(text))+24)
                visible:!login.busy||login.pending
                kind:login.current||login.manual||login.server.first?"primary":"normal"
                text:login.pending?"已核对指纹，信任并连接":login.verify?"重新验证密码":login.current&&start.issue&&!start.info.retrying?"重试":"连接"
                enabled:(!start.locked||login.current)&&(!login.manual||port.acceptableInput||login.pending)
                onClicked:login.connectNow()
            }
        }
    }
    FontMetrics {id:keyFace;font.pixelSize:14}
    component ServerRow:Rectangle {
        id:row
        required property var server
        required property int index
        readonly property bool first:index===0
        readonly property bool active:start.issue&&start.target===server.id
        // Something to answer or to read below the line.
        readonly property bool open:active&&(auth.wordy||!auth.inLine)
        readonly property int lead:tile.visible?63:14
        objectName:first?"recentServer":"serverTile"
        Layout.fillWidth:true
        implicitHeight:span.value
        radius:14;border.color:active?Theme.accent:Theme.stroke
        Behavior on border.color {ColorAnimation {duration:Theme.motion}}
        gradient:Gradient {
            orientation:Gradient.Horizontal
            GradientStop {position:0;color:over.hovered&&!row.active?Theme.hover:Theme.card}
            GradientStop {position:1;color:over.hovered&&!row.active?Theme.hover:row.first?Qt.tint(Theme.card,Qt.rgba(Theme.brand.r,Theme.brand.g,Theme.brand.b,.09)):Theme.card}
        }
        clip:unroll.running
        QtObject {
            id:span
            readonly property real goal:row.open?62+2+auth.implicitHeight+14:62
            property real value:goal
            Behavior on value {enabled:start.visible&&!Theme.still;NumberAnimation {id:unroll;duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
        }
        function enter(){if(!start.locked)auth.connectNow()}
        onHeightChanged:if(active)Qt.callLater(start.reveal,row)
        HoverHandler {id:over}
        TapHandler {
            acceptedButtons:Qt.RightButton
            onTapped:point=>actions.popup(row,point.position.x,point.position.y)
        }
        TapHandler {enabled:!row.active;onDoubleTapped:row.enter()}
        ActionMenu {
            id:actions
            MenuItem {text:"编辑";onTriggered:voice.server("edit",row.server.id)}
            MenuItem {text:"复制地址";onTriggered:voice.server("copy",row.server.id)}
            MenuItem {text:"移除";onTriggered:voice.server("remove",row.server.id)}
        }
        Rectangle {
            id:tile;visible:row.width>=300;x:12;y:12;width:38;height:38;radius:11;color:row.first?Theme.selected:Theme.btn
            Txt {anchors.centerIn:parent;text:Servers.initial(row.server);font.bold:true;font.pixelSize:15;color:row.first?Theme.accent:Theme.dim}
        }
        Column {
            readonly property string note:row.active&&auth.busy&&!auth.pending?start.info.notice+(auth.slow?"  ·  "+auth.patience:""):Servers.place(row.server,row.server.lastChannel||"")
            x:row.lead;anchors.verticalCenter:tile.verticalCenter;spacing:2
            width:Math.max(0,(time.visible?time.x:side.x)-x-12)
            Txt {width:parent.width;text:row.server.title;font.bold:true;font.pixelSize:15}
            Txt {width:parent.width;visible:!!text;text:parent.note;color:Theme.dim;font.pixelSize:13}
        }
        Txt {
            id:time;visible:row.width>=430&&!!text&&!row.active
            x:side.x-14-width;height:62;font.pixelSize:13;color:Theme.dim;text:Servers.when(row.server.usedAt)
        }
        Item {id:side;x:row.width-13-width;y:14;height:34;width:auth.inLine?auth.keysWidth:0}
        Login {
            id:auth;x:row.lead;y:64;width:row.width-x-14;manual:false;current:row.active;place:side
            server:Object.assign({},row.server,{first:row.first})
            inLine:keysWidth+row.lead+(row.active?70:90)<=row.width-14
        }
    }
    ColumnLayout {
        id:cards;y:18
        readonly property int edge:start.width<516?14:20
        width:Math.max(1,Math.min(960,start.width-2*edge));x:Math.round((start.width-width)/2);spacing:8
        Card {
            visible:start.info.syncOnly&&start.info.connected
            Layout.fillWidth:true;Layout.bottomMargin:4;implicitHeight:78
            RowLayout {
                anchors.fill:parent;anchors.margins:16
                ColumnLayout {
                    Layout.fillWidth:true
                    Txt {text:"当前同步频道 · 仅观影";color:Theme.dim;font.pixelSize:13}
                    Txt {text:start.info.title+" / "+start.info.room;font.bold:true;Layout.fillWidth:true;elide:Text.ElideRight}
                }
                Btn {text:"闭麦加入语音";kind:"primary";onClicked:voice.setAudioEnabled(true)}
            }
        }
        Repeater {
            model:start.rows
            ServerRow {
                required property string modelData
                server:start.servers.find(p=>p.id===modelData)||({title:"",address:"",port:64738})
            }
        }
        Row {
            spacing:4
            Btn {objectName:"addVoiceServer";implicitHeight:34;symbol:"plus";size:15;ink:Theme.dim;text:"添加服务器";onClicked:desk.shellOptions("addServer")}
            Btn {
                objectName:"temporaryConnection";visible:start.servers.length>0;implicitHeight:34;ink:Theme.dim;text:"临时连接…";checked:start.guest;fill:"transparent"
                enabled:!start.locked
                onClicked:{
                    if(start.guest){fields.giveUp();return}
                    start.opened=true
                    fields.begin();Qt.callLater(start.reveal,form)
                }
            }
        }
        Card {
            id:form;objectName:"temporaryServer"
            readonly property bool selected:start.issue&&!start.target
            visible:start.guest;Layout.fillWidth:true;implicitHeight:fields.implicitHeight+28
            border.color:selected?Theme.accent:Theme.stroke
            onSelectedChanged:if(selected)Qt.callLater(start.reveal,form)
            onHeightChanged:if(selected)Qt.callLater(start.reveal,form)
            Login {id:fields;x:14;y:14;width:parent.width-28;manual:true;current:form.selected;server:({})}
        }
    }
}
