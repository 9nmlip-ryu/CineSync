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
        stateInfo.all.filter(u=>u.id!==stateInfo.session&&(u.channel===stateInfo.channel||u.badge||u.id===stateInfo.peer))
                     .map(u=>({name:"私信 · "+u.name+badge(u.badge),id:u.id})))
    B.Card {
        anchors.fill:parent;anchors.margins:16;anchors.topMargin:12
        ColumnLayout {
            anchors.fill:parent;anchors.margins:16;spacing:10
            RowLayout {
                Layout.fillWidth:true
                B.Combo {
                    id:target;objectName:"chatTarget";visible:page.stateInfo.online
                    Layout.preferredWidth:413;Layout.minimumWidth:110;Layout.maximumWidth:413;Layout.fillWidth:true
                    model:page.audience;textRole:"name";valueRole:"id"
                    currentIndex:Math.max(0,page.audience.findIndex(m=>m.id===page.stateInfo.peer))
                    onActivated:voice.privateChat(currentValue)
                }
                B.Txt {text:"语音聊天";visible:!page.stateInfo.online;font.pixelSize:20}
                Item {Layout.fillWidth:true}
                B.Btn {visible:page.stateInfo.online;ink:B.Theme.dim;pixels:13;text:page.stateInfo.demo?"本地演示":(page.stateInfo.udp?"UDP":"TLS")+"    "+Math.max(0,page.stateInfo.rtt)+" ms";onClicked:voice.options("stats")}
                B.Btn {visible:!page.stateInfo.online;text:"服务器";onClicked:voice.options("servers")}
                B.Btn {visible:page.stateInfo.retrying;text:"立即重试";onClicked:voice.retryNow()}
                B.Btn {visible:page.stateInfo.passwordNeeded;text:"取消重试";onClicked:{secret.clear();voice.leave()}}
                B.Btn {visible:!page.stateInfo.connected&&page.stateInfo.busy;text:"取消";onClicked:voice.leave()}
            }
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:B.Theme.line}
            B.Txt {visible:!!text;Layout.fillWidth:true;wrapMode:Text.Wrap;color:B.Theme.dim;text:page.stateInfo.notice}
            B.Btn {visible:page.stateInfo.online&&page.stateInfo.guard;enabled:!page.stateInfo.blocked;kind:"outline";text:"确认当前频道并开麦";onClicked:voice.setMic(true)}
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
                B.Field {id:address;Layout.fillWidth:true;placeholderText:"服务器地址";text:page.stateInfo.host;enabled:!page.stateInfo.busy&&!page.stateInfo.passwordNeeded}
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

            B.Messages {id:msgs;visible:page.stateInfo.online;Layout.fillWidth:true;Layout.fillHeight:true;model:voice.messages}
            B.Composer {
                id:compose;visible:page.stateInfo.online;Layout.fillWidth:true;channel:true
                targetKey:page.stateInfo.online?(page.stateInfo.peer<0?"channel-"+page.stateInfo.channel:"dm-"+page.stateInfo.peer):""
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
