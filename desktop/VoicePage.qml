import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "qrc:/ui" as B
Item {
    id:page
    property var shell:null
    readonly property var stateInfo:voice.info
    readonly property bool readingNow:visible&&enabled&&Window.active
    onReadingNowChanged:voice.reading(readingNow)
    Component.onCompleted:voice.reading(readingNow)
    // Conversations shown as tabs: the channel, read-only offline messages,
    // then private chats with people here or with unread messages.
    readonly property var audience:[{name:stateInfo.room||"频道",id:-1,badge:stateInfo.channelBadge||0,icon:"users"}].concat(
        stateInfo.offlineDM?[{name:"离线私信",id:-2,badge:stateInfo.offlineBadge||0,icon:"bell"}]:[],
        stateInfo.all.filter(u=>u.id!==stateInfo.session&&(u.channel===stateInfo.channel||u.badge||u.id===stateInfo.peer))
                     .map(u=>({name:u.name,id:u.id,badge:u.badge||0,icon:"chat"})))
    function flag(key,fallback){const v=voice.audio[key];return v===undefined?fallback:v===true||v==="true"}
    readonly property string speech:flag("ptt",false)?"ptt":flag("gate",true)?"gate":"open"
    // 成员 shows member cards with per-member volume; 聊天 the text chat. Remembered.
    property bool cards:desk.setting("voiceCards")
    readonly property int cardColumns:Math.max(1,Math.floor((width-72+14)/254))
    readonly property var here:stateInfo.online?stateInfo.all.filter(u=>u.channel===stateInfo.channel):[]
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
        anchors.fill:parent;anchors.margins:16;anchors.leftMargin:20;anchors.rightMargin:20;anchors.bottomMargin:20
        radius:18;border.color:B.Theme.line
        ColumnLayout {
            anchors.fill:parent;anchors.margins:1;spacing:0
            RowLayout {
                Layout.fillWidth:true;Layout.margins:10;Layout.leftMargin:12;Layout.rightMargin:12;spacing:8
                B.Segmented {
                    objectName:"voiceView";visible:page.stateInfo.online
                    model:["成员","聊天"];currentIndex:page.cards?0:1
                    onPicked:i=>{page.cards=i===0;desk.preference("voiceCards",page.cards)}
                }
                ColumnLayout {
                    visible:page.stateInfo.online&&page.cards;Layout.fillWidth:true;Layout.leftMargin:8;spacing:0
                    B.Txt {text:page.stateInfo.room||"";font.pixelSize:B.Theme.textTitle;font.bold:true;elide:Text.ElideRight;Layout.fillWidth:true}
                    B.Txt {
                        font.pixelSize:B.Theme.textCaption;color:B.Theme.dim;elide:Text.ElideRight;Layout.fillWidth:true
                        text:page.here.length+" 人在频道"+(page.stateInfo.jitter>=0?" · 抖动 "+page.stateInfo.jitter+" ms":"")
                            +(page.stateInfo.listeners?.length?" · 旁听 "+page.stateInfo.listeners.map(u=>u.name).join("、"):"")
                    }
                }
                Flow {
                    id:target;objectName:"chatTarget";visible:page.stateInfo.online&&!page.cards
                    Layout.fillWidth:true;Layout.minimumWidth:110;spacing:4
                    property B.StableRows model:B.StableRows {id:conversations;entries:page.audience;labels:true}
                    readonly property int currentValue:page.audience.some(m=>m.id===page.stateInfo.peer)?page.stateInfo.peer:-1
                    Accessible.role:Accessible.PageTabList;Accessible.name:"聊天对象"
                    Repeater {
                        model:target.model
                        B.Btn {
                            required property string rowKey
                            readonly property var row:conversations.byKey[rowKey]||{name:"",id:-1,badge:0}
                            objectName:"chatTab"+row.id
                            checked:row.id===target.currentValue
                            implicitHeight:34;pixels:B.Theme.textSmall;symbol:row.icon||"";size:15
                            text:row.name+(row.badge?"      ":"")
                            Accessible.role:Accessible.PageTab
                            onClicked:voice.privateChat(row.id)
                            Rectangle {
                                visible:!!parent.row.badge;anchors.right:parent.right;anchors.rightMargin:8;anchors.verticalCenter:parent.verticalCenter
                                height:18;width:Math.max(18,count.implicitWidth+10);radius:9;color:B.Theme.brand
                                B.Txt {id:count;anchors.centerIn:parent;text:parent.parent.row.badge;font.pixelSize:B.Theme.textCaption;font.bold:true;color:B.Theme.onBrand}
                            }
                        }
                    }
                }
                B.Txt {text:"语音聊天";visible:!page.stateInfo.online;font.pixelSize:B.Theme.textHeading;Layout.fillWidth:true}
                B.Btn {
                    objectName:"listenChip"
                    visible:page.stateInfo.online&&!page.cards&&(page.stateInfo.listeners.length>0||page.stateInfo.listenCount>0)
                    implicitHeight:30;rounding:15;kind:"normal";ink:B.Theme.dim;pixels:B.Theme.textCaption
                    text:[page.stateInfo.listeners.length?"旁听 "+page.stateInfo.listeners.length:"",page.stateInfo.listenCount?"监听 "+page.stateInfo.listenCount:""].filter(t=>t).join(" · ")
                    tip:(page.stateInfo.listeners.length?"旁听本频道  "+page.stateInfo.listeners.map(u=>u.name).join("、"):"")
                        +(page.stateInfo.listenCount?"\n正在监听  "+page.stateInfo.channels.filter(c=>c.listening).map(c=>c.name).join("、"):"")
                }
                B.Btn {
                    id:syncHere
                    // A room already runs in this channel (learned silently): offer to join it directly.
                    readonly property var nearby:screening.info.channelRoom||({})
                    readonly property bool live:!!nearby.count
                    objectName:"voiceSyncHere";visible:page.stateInfo.online&&!!page.shell&&page.shell.hasSync&&!page.shell.room.online
                    implicitHeight:34;kind:live?"normal":"outline";fill:live?B.Theme.greenSoft:"transparent";ink:live?B.Theme.green:B.Theme.accent
                    symbol:"film";size:15;pixels:B.Theme.textSmall
                    text:live?"加入本频道同步 · "+nearby.count+" 人":"在当前频道同步"
                    tip:live?nearby.host+(nearby.film?"  ·  "+nearby.film:""):""
                    onClicked:{
                        if(live)desk.screeningConnect(page.shell.nickname||voice.info.nick||"我","","Mumble 频道",0,false)
                        else page.shell.connection(true)
                    }
                    Rectangle {
                        visible:syncHere.live
                        width:9;height:9;radius:4.5;color:B.Theme.green;border.width:2;border.color:B.Theme.bg
                        x:parent.width-6;y:-3
                    }
                }
                B.Btn {
                    visible:page.stateInfo.online&&!!page.shell&&page.shell.room.online
                    implicitHeight:34;kind:"normal";symbol:"film";size:15;pixels:B.Theme.textSmall;text:"打开同步观影"
                    onClicked:page.shell.openPage(2)
                }
                B.Btn {
                    visible:page.stateInfo.online;implicitHeight:34;kind:"normal";ink:B.Theme.dim;pixels:B.Theme.textCaption
                    text:page.stateInfo.demo?"本地演示":(page.stateInfo.udp?"UDP":"TLS")+" · "+Math.max(0,page.stateInfo.rtt)+" ms"
                    tip:"连接统计";onClicked:voice.options("stats")
                }
                B.Btn {visible:page.stateInfo.online;implicitHeight:34;kind:"normal";text:"更多";pixels:B.Theme.textSmall;onClicked:actions.popup()
                    B.ActionMenu {
                        id:actions
                        MenuItem {text:"说话方式";enabled:false}
                        MenuItem {text:(page.speech==="gate"?"✓  ":"     ")+"语音激活";onTriggered:{voice.option("ptt",false);voice.option("gate",true)}}
                        MenuItem {text:(page.speech==="ptt"?"✓  ":"     ")+"按键说话";onTriggered:voice.option("ptt",true)}
                        MenuItem {text:(page.speech==="open"?"✓  ":"     ")+"持续发言";onTriggered:{voice.option("ptt",false);voice.option("gate",false)}}
                        MenuSeparator {}
                        MenuItem {text:"服务器与个人资料…";onTriggered:voice.action("server")}
                        MenuItem {text:"当前频道详情…";onTriggered:voice.action("channel",page.stateInfo.channel)}
                        MenuItem {text:"访问令牌…";onTriggered:voice.action("token")}
                        MenuItem {text:page.stateInfo.monitoring?"关闭耳返":"本地耳返（请佩戴耳机）";enabled:!page.stateInfo.deaf&&!page.stateInfo.demo;onTriggered:voice.action("monitor")}
                        MenuItem {text:"服务器回环试音";enabled:!page.stateInfo.guard;onTriggered:voice.action("loop")}
                    }
                }
                B.Btn {visible:!page.stateInfo.online;text:"服务器";onClicked:voice.options("servers")}
                B.Btn {visible:page.stateInfo.retrying;text:"立即重试";onClicked:voice.retryNow()}
                B.Btn {visible:page.stateInfo.passwordNeeded;text:"取消重试";onClicked:{secret.clear();voice.leave()}}
                B.Btn {visible:!page.stateInfo.connected&&page.stateInfo.busy;text:"取消";onClicked:voice.leave()}
            }
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:B.Theme.line}
            B.Txt {visible:!!text;Layout.fillWidth:true;Layout.margins:12;Layout.leftMargin:22;wrapMode:Text.Wrap;color:B.Theme.dim;text:page.stateInfo.notice}
            RowLayout {
                Layout.margins:10;Layout.leftMargin:22;Layout.rightMargin:16
                visible:page.stateInfo.online&&!!page.stateInfo.focus
                B.Txt {text:page.stateInfo.focus;Layout.fillWidth:true;color:B.Theme.edge}
                B.Btn {text:"停止并恢复频道";kind:"outline";onClicked:voice.action("normal")}
            }
            B.Btn {Layout.margins:10;Layout.leftMargin:22;visible:page.stateInfo.online&&page.stateInfo.guard;enabled:!page.stateInfo.moving;kind:"outline";text:"确认当前频道并保持闭麦";onClicked:voice.action("confirm")}
        B.Btn {visible:page.stateInfo.connected&&page.stateInfo.syncOnly;kind:"primary";Layout.fillWidth:true;Layout.margins:12
            text:"在当前同步频道加入语音（默认闭麦）";onClicked:voice.setAudioEnabled(true)}
        ColumnLayout {
            Layout.alignment:Qt.AlignHCenter|Qt.AlignVCenter
            Layout.preferredWidth:460;Layout.maximumWidth:460;Layout.fillHeight:true;spacing:12
            visible:!page.stateInfo.connected
            Item {Layout.fillHeight:true}
            B.Txt {text:"连接语音服务器";font.pixelSize:B.Theme.textTitle;font.bold:true}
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
            B.Txt {text:"可在语音设置中选择设备、开麦方式与降噪";color:B.Theme.dim;font.pixelSize:B.Theme.textCaption}
            Item {Layout.fillHeight:true}
        }

            // Member cards.
            Flickable {
                objectName:"voiceCards";visible:page.stateInfo.online&&page.cards
                Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                contentHeight:cardFlow.height+32;boundsBehavior:Flickable.StopAtBounds
                ScrollBar.vertical:B.Scroll {}
                Flow {
                    id:cardFlow;x:16;y:16;width:parent.width-32;spacing:14
                    Repeater {
                        model:B.StableRows {id:memberRows;entries:page.here}
                        B.MemberCard {
                            required property string rowKey
                            person:memberRows.byKey[rowKey]||{name:"",id:-1}
                            info:page.stateInfo;speech:page.speech;shell:page.shell
                            width:(cardFlow.width-(page.cardColumns-1)*cardFlow.spacing)/page.cardColumns
                            onChatRequested:{page.cards=false;desk.preference("voiceCards",false)}
                        }
                    }
                }
            }
            B.Messages {id:msgs;objectName:"voiceFeed";visible:page.stateInfo.online&&!page.cards;Layout.fillWidth:true;Layout.fillHeight:true
                Layout.leftMargin:22;Layout.rightMargin:18;Layout.topMargin:12
                entries:voice.messages;conversation:page.stateInfo.destination}
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:B.Theme.line;visible:compose.visible}
            B.Composer {
                id:compose;visible:page.stateInfo.online&&!page.cards&&page.stateInfo.peer!==-2;enabled:visible;Layout.fillWidth:true;channel:true
                Layout.margins:12;Layout.leftMargin:16;Layout.rightMargin:16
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
