import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Flickable {
    id:start
    objectName:"voiceStart"
    clip:true;contentHeight:cards.implicitHeight+48
    boundsBehavior:Flickable.StopAtBounds
    ScrollBar.vertical:Scroll {}
    readonly property var info:voice.info
    readonly property var servers:voice.profiles.filter(p=>!info.syncOnly||!info.connected||p.address.toLowerCase()!==info.host.toLowerCase()||Number(p.port)!==Number(info.port)).sort((a,b)=>Number(b.recent)-Number(a.recent))
    readonly property bool locked:!info.connected&&info.busy||info.passwordNeeded||!!info.pending
    property bool temporary:false
    readonly property string target:temporary?"":(servers.find(p=>p.address.toLowerCase()===info.host.toLowerCase()&&Number(p.port)===Number(info.port))?.id||"")
    readonly property bool issue:!info.connected&&(locked||!!info.notice&&info.notice!=="已断开")
    function reveal(item){
        if(!visible||!item.visible)return
        const top=item.mapToItem(contentItem,0,0).y
        contentY=Math.max(0,Math.min(top-10,Math.max(contentY,top+item.height-height+12)))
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
        spacing:9
        function connectNow(){
            if(start.locked&&!current)return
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
        onVerifyChanged:if(verify)Qt.callLater(()=>secret.forceActiveFocus())
        onCurrentChanged:if(!current)secret.clear()
        RowLayout {
            visible:login.manual;enabled:!login.busy&&!login.verify;Layout.fillWidth:true
            Field {id:address;Layout.fillWidth:true;placeholderText:"服务器地址或 mumble:// 频道链接";text:start.info.host}
            Field {id:port;Layout.preferredWidth:86;text:String(start.info.port);placeholderText:"端口";validator:IntValidator{bottom:1;top:65535}}
        }
        Field {id:nick;visible:login.manual;Layout.fillWidth:true;text:start.info.nick;placeholderText:"昵称";enabled:!login.busy&&!login.verify}
        Field {
            id:secret;visible:(login.manual||login.verify)&&!login.pending&&!login.busy
            Layout.fillWidth:true;echoMode:TextInput.Password
            placeholderText:login.verify?(start.info.identityRejected?"用户密码（使用证书时留空）":"服务器密码"):"服务器密码（可选）"
            onAccepted:login.connectNow()
        }
        CheckBox {id:remember;visible:secret.visible;text:"在此设备记住密码";palette.windowText:Theme.ink}
        Txt {
            visible:login.current&&!!text;Layout.fillWidth:true;wrapMode:Text.WrapAnywhere
            text:login.pending?"请核对服务器证书 SHA-256\n"+start.info.pending:start.info.notice
            color:login.verify?(Theme.day?"#865310":"#e3aa51"):Theme.dim
        }
        Btn {visible:login.verify&&start.info.identityRejected;objectName:visible?"recoverVoiceIdentity":"";text:"恢复本机 Beta 2.6 身份…";kind:"outline";Layout.fillWidth:true
            onClicked:{secret.clear();voice.recoverIdentity()}}
        Flow {
            Layout.fillWidth:true;spacing:6;layoutDirection:Qt.RightToLeft
            Btn {visible:!login.busy||login.pending;kind:"primary"
                text:login.pending?"已核对指纹，信任并连接":login.verify?"重新验证密码":"连接"
                enabled:(!start.locked||login.current)&&(!login.manual||port.acceptableInput||login.pending)
                onClicked:login.connectNow()}
            Btn {visible:login.current&&start.locked;text:"取消";onClicked:{secret.clear();voice.leave();start.temporary=false}}
            Btn {visible:login.current&&start.info.retrying;text:"立即重试";onClicked:voice.retryNow()}
            BusyIndicator {width:32;height:32;visible:login.busy&&!login.pending;running:visible}
        }
    }
    component ServerCard:Card {
        id:tile
        required property var server
        property bool hero:false
        readonly property bool wide:hero&&width>=440
        readonly property bool active:start.issue&&start.target===server.id
        objectName:hero?"recentServer":"serverTile"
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
        onActiveChanged:if(active)Qt.callLater(()=>start.reveal(tile))
        onHeightChanged:if(active)Qt.callLater(()=>start.reveal(tile))
        TapHandler {acceptedButtons:Qt.RightButton;onTapped:actions.popup()}
        TapHandler {enabled:!tile.active;onDoubleTapped:tile.enter()}
        Menu {
            id:actions
            MenuItem {text:"编辑";onTriggered:voice.server("edit",tile.server.id)}
            MenuItem {text:"复制地址";onTriggered:voice.server("copy",tile.server.id)}
            MenuItem {text:"移除";onTriggered:voice.server("remove",tile.server.id)}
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
                        text:tile.server.address+":"+tile.server.port+(tile.wide?"  ·  昵称 "+tile.server.nick+(tile.server.lastChannel?"  ·  上次"+tile.server.lastChannel:""):"")}
                    Txt {visible:!tile.wide;text:"昵称 "+tile.server.nick;Layout.fillWidth:true;elide:Text.ElideRight;color:Theme.dim}
                }
                Btn {visible:tile.wide&&!tile.active;text:"连接";kind:"primary";implicitWidth:84;implicitHeight:42;enabled:!start.locked;onClicked:tile.enter()}
            }
            Item {Layout.fillHeight:true;visible:!tile.wide}
            Btn {visible:!tile.wide&&!tile.active;Layout.alignment:Qt.AlignRight;kind:"normal";text:"连接";enabled:!start.locked;onClicked:tile.enter()}
            Login {id:auth;Layout.fillWidth:true;manual:false;server:tile.server;visible:tile.active;current:tile.active}
        }
    }
    Component {
        id:temp
        Card {
            id:form;objectName:"temporaryServer"
            property bool expanded:!start.servers.length||selected
            readonly property bool selected:start.issue&&!start.target
            onSelectedChanged:if(selected)Qt.callLater(()=>start.reveal(form))
            onHeightChanged:if(selected)Qt.callLater(()=>start.reveal(form))
            implicitHeight:fields.implicitHeight+18
            ColumnLayout {
                id:fields;x:14;y:9;width:parent.width-28
                Btn {Layout.fillWidth:true;alignLeft:true;symbol:form.expanded?"down":"right";text:"临时连接…";ink:Theme.dim
                    onClicked:if(!form.selected)form.expanded=!form.expanded}
                Login {Layout.fillWidth:true;manual:true;current:form.selected;server:({});visible:form.expanded}
            }
        }
    }
    ColumnLayout {
        id:cards;y:24;x:width<460?14:28;width:Math.max(1,start.width-(start.width<516?28:56));spacing:18
        Card {
            visible:start.info.syncOnly&&start.info.connected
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
                ServerCard {required property var modelData;server:modelData}
            }
            Btn {
                objectName:"addVoiceServer";Layout.fillWidth:true;Layout.fillHeight:true
                implicitHeight:start.servers.length>1?148:76;ink:Theme.dim;text:"＋ 添加服务器"
                onClicked:desk.shellOptions("addServer")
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
