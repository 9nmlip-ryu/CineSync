import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "qrc:/ui" as B
Item {
    id:page
    readonly property var stateInfo:voice.info
    readonly property bool readingNow:visible&&enabled&&Window.active
    onReadingNowChanged:voice.reading(readingNow)
    Component.onCompleted:voice.reading(readingNow)
    function badge(n){return n?"   ("+n+")":""}
    readonly property var audience:[{name:"频道 · "+stateInfo.room+badge(stateInfo.channelBadge),id:-1}].concat(
        stateInfo.offlineDM?[{name:"离线私信 · 只读"+badge(stateInfo.offlineBadge),id:-2}]:[],
        stateInfo.all.filter(u=>u.id!==stateInfo.session&&(u.channel===stateInfo.channel||u.badge||u.id===stateInfo.peer))
                     .map(u=>({name:"私信 · "+u.name+badge(u.badge),id:u.id})))
    Window {
        id:talkers
        readonly property var activeNames:page.stateInfo.all.filter(m=>m.talking&&!m.muted).slice(0,8)
        visible:page.stateInfo.online&&activeNames.length>0&&(voice.audio.speakersPanel===true||voice.audio.speakersPanel==="true")
        flags:Qt.Tool|Qt.FramelessWindowHint|Qt.WindowStaysOnTopHint|Qt.WindowDoesNotAcceptFocus
        color:"transparent";width:216;height:speakers.implicitHeight+20
        Rectangle {
            anchors.fill:parent;radius:12;color:B.Theme.card;border.color:B.Theme.line
            ColumnLayout {
                id:speakers;anchors.fill:parent;anchors.margins:10;spacing:5
                RowLayout {
                    Layout.fillWidth:true
                    B.Txt {text:"正在发言";color:B.Theme.dim;Layout.fillWidth:true
                        MouseArea {anchors.fill:parent;onPressed:talkers.startSystemMove()}}
                    B.Btn {text:"×";onClicked:voice.option("speakersPanel",false)}
                }
                Repeater {
                    model:B.StableRows {id:activeRows;entries:talkers.activeNames}
                    B.Txt {required property string rowKey;Layout.fillWidth:true;color:B.Theme.green
                        readonly property var modelData:activeRows.byKey[rowKey]||{name:""}
                        text:(modelData.directed?"定向 · ":"")+(modelData.note||modelData.name)}
                }
            }
        }
    }
    B.Card {
        anchors.fill:parent;anchors.margins:16;anchors.topMargin:12
        ColumnLayout {
            anchors.fill:parent;anchors.margins:16;spacing:10
            RowLayout {
                Layout.fillWidth:true
                B.Combo {
                    id:target;objectName:"chatTarget";visible:page.stateInfo.online
                    Layout.preferredWidth:270;Layout.minimumWidth:110;Layout.maximumWidth:413;Layout.fillWidth:true
                    model:B.StableRows {entries:page.audience;labels:true}
                    textRole:"label";valueRole:"rowKey"
                    currentIndex:Math.max(0,page.audience.findIndex(m=>m.id===page.stateInfo.peer))
                    onActivated:if(currentIndex>=0)voice.privateChat(Number(currentValue))
                }
                B.Txt {text:"语音聊天";visible:!page.stateInfo.online;font.pixelSize:20}
                Item {Layout.fillWidth:true}
                B.Btn {visible:page.stateInfo.online;text:"更多";onClicked:actions.popup()
                    B.ActionMenu {
                        id:actions
                        MenuItem {text:"服务器与个人资料…";onTriggered:voice.action("server")}
                        MenuItem {text:"当前频道详情…";onTriggered:voice.action("channel",page.stateInfo.channel)}
                        MenuItem {text:"访问令牌…";onTriggered:voice.action("token")}
                        MenuItem {text:page.stateInfo.monitoring?"关闭耳返":"本地耳返（请佩戴耳机）";enabled:!page.stateInfo.deaf&&!page.stateInfo.demo;onTriggered:voice.action("monitor")}
                        MenuItem {text:"服务器回环试音";enabled:!page.stateInfo.guard;onTriggered:voice.action("loop")}
                        MenuItem {text:"语音激活";onTriggered:{voice.option("ptt",false);voice.option("gate",true)}}
                        MenuItem {text:"按键说话";onTriggered:voice.option("ptt",true)}
                        MenuItem {text:"持续发言";onTriggered:{voice.option("ptt",false);voice.option("gate",false)}}
                    }
                }
                B.Btn {visible:page.stateInfo.online;ink:B.Theme.dim;pixels:13;text:page.stateInfo.demo?"本地演示":(page.stateInfo.udp?"UDP":"TLS")+"    "+Math.max(0,page.stateInfo.rtt)+" ms";onClicked:voice.options("stats")}
                B.Btn {visible:!page.stateInfo.online;text:"服务器";onClicked:voice.options("servers")}
                B.Btn {visible:page.stateInfo.retrying;text:"立即重试";onClicked:voice.retryNow()}
                B.Btn {visible:page.stateInfo.passwordNeeded;text:"取消重试";onClicked:{secret.clear();voice.leave()}}
                B.Btn {visible:!page.stateInfo.connected&&page.stateInfo.busy;text:"取消";onClicked:voice.leave()}
            }
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:B.Theme.line}
            B.Txt {visible:!!text;Layout.fillWidth:true;wrapMode:Text.Wrap;color:B.Theme.dim;text:page.stateInfo.notice}
            B.Txt {
                visible:page.stateInfo.online;Layout.fillWidth:true;color:B.Theme.dim;font.pixelSize:13
                text:(!page.stateInfo.canListen?"服务器未确认监听名单":page.stateInfo.listeners.length?"旁听本频道  "+page.stateInfo.listeners.map(u=>u.name).join("、"):"暂无旁听者")
                    +(page.stateInfo.listenCount?"    正在监听  "+page.stateInfo.channels.filter(c=>c.listening).map(c=>c.name).join("、"):"")
            }
            RowLayout {
                visible:page.stateInfo.online&&!!page.stateInfo.focus
                B.Txt {text:page.stateInfo.focus;Layout.fillWidth:true;color:B.Theme.edge}
                B.Btn {text:"停止并恢复频道";kind:"outline";onClicked:voice.action("normal")}
            }
            B.Btn {visible:page.stateInfo.online&&page.stateInfo.guard;enabled:!page.stateInfo.moving;kind:"outline";text:"确认当前频道并保持闭麦";onClicked:voice.action("confirm")}
        B.Btn {visible:page.stateInfo.connected&&page.stateInfo.syncOnly;kind:"primary";Layout.fillWidth:true
            text:"在当前同步频道加入语音（默认闭麦）";onClicked:voice.setAudioEnabled(true)}
        ColumnLayout {
            Layout.alignment:Qt.AlignHCenter|Qt.AlignVCenter
            Layout.preferredWidth:460;Layout.maximumWidth:460;Layout.fillHeight:true;spacing:12
            visible:!page.stateInfo.connected
            Item {Layout.fillHeight:true}
            B.Txt {text:"连接语音服务器";font.pixelSize:18;font.bold:true}
            RowLayout {
                Layout.fillWidth:true
                B.Field {id:address;Layout.fillWidth:true;placeholderText:"服务器地址或 mumble:// 频道链接";text:page.stateInfo.host;enabled:!page.stateInfo.busy&&!page.stateInfo.passwordNeeded}
                B.Field {id:port;Layout.preferredWidth:90;text:String(page.stateInfo.port);placeholderText:"端口";validator:IntValidator{bottom:1;top:65535} enabled:!page.stateInfo.busy&&!page.stateInfo.passwordNeeded}
            }
            B.Field {id:nick;Layout.fillWidth:true;text:page.stateInfo.nick;placeholderText:"昵称";enabled:!page.stateInfo.busy&&!page.stateInfo.passwordNeeded}
            B.Field {id:secret;Layout.fillWidth:true;echoMode:TextInput.Password;placeholderText:page.stateInfo.identityRejected?"用户密码（使用证书时留空）":"服务器密码（可选，不保存）";enabled:!page.stateInfo.busy}
            B.Btn {visible:page.stateInfo.identityRejected;objectName:"recoverVoiceIdentity";text:"恢复本机 Beta 2.6 身份…";kind:"outline";Layout.fillWidth:true
                onClicked:{secret.clear();voice.recoverIdentity()}}
            B.Btn {visible:!page.stateInfo.busy;text:page.stateInfo.identityRejected?"重新连接":page.stateInfo.passwordNeeded?"重新验证密码":"连接";kind:"primary";Layout.fillWidth:true
                onClicked:{if(page.stateInfo.passwordNeeded)voice.retryPassword(secret.text);else voice.enter(address.text,Number(port.text),nick.text,secret.text);secret.clear()}}
            B.Txt {visible:!!page.stateInfo.pending;Layout.fillWidth:true;text:"服务器证书 SHA-256\n"+page.stateInfo.pending;wrapMode:Text.WrapAnywhere}
            B.Btn {visible:!!page.stateInfo.pending;text:"已核对指纹，信任并连接";kind:"primary";onClicked:voice.trust(page.stateInfo.pending)}
            B.Txt {text:"可在语音设置中选择设备、开麦方式与降噪";color:B.Theme.dim;font.pixelSize:12}
            Item {Layout.fillHeight:true}
        }

            B.Messages {id:msgs;objectName:"voiceFeed";visible:page.stateInfo.online;Layout.fillWidth:true;Layout.fillHeight:true
                entries:voice.messages;conversation:page.stateInfo.destination}
            B.Composer {
                id:compose;visible:page.stateInfo.online&&page.stateInfo.peer!==-2;enabled:visible;Layout.fillWidth:true;channel:true
                targetKey:page.stateInfo.online?page.stateInfo.destination:""
                placeholder:"发送到"+page.stateInfo.recipient
                onSubmitted:msgs.positionViewAtEnd()
            }
        }
    }
    Connections {
        target:voice
        function onChanged(){
            if(!page.stateInfo.passwordNeeded)return
            address.text=page.stateInfo.host;port.text=String(page.stateInfo.port);nick.text=page.stateInfo.nick
            secret.forceActiveFocus()
        }
    }
    onVisibleChanged:if(visible&&stateInfo.online)Qt.callLater(()=>compose.input.forceActiveFocus())
}
