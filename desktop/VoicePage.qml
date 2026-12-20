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
    property string memberView:desk.preferenceText("layout/memberView")||"auto"
    readonly property var here:{
        if(!stateInfo.online)return []
        const users=stateInfo.all.filter(u=>u.channel===stateInfo.channel)
        const self=users.findIndex(u=>u.id===stateInfo.session)
        if(self>0)users.unshift(users.splice(self,1)[0])
        return users
    }
    readonly property var listeners:(stateInfo.listeners||[]).filter(l=>!here.some(u=>u.id===l.id))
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
        color:page.stateInfo.online&&page.cards?B.Theme.bg:B.Theme.card
        radius:18;border.color:B.Theme.line
        ColumnLayout {
            anchors.fill:parent;anchors.margins:1;spacing:0
            RowLayout {
                // An empty nested layout can take the entire stretch allocation.
                // Only the server list should stretch when voice is disconnected.
                visible:page.stateInfo.online
                Layout.fillWidth:true;Layout.fillHeight:false;Layout.margins:10;Layout.leftMargin:12;Layout.rightMargin:12;spacing:8
                RowLayout {
                    Layout.fillWidth:true;Layout.leftMargin:8;spacing:0
                    B.Txt {text:page.stateInfo.room||"";font.pixelSize:B.Theme.textTitle;font.bold:true;elide:Text.ElideRight;Layout.maximumWidth:Math.max(50,parent.width-54)}
                    B.Txt {
                        color:B.Theme.dim;elide:Text.ElideRight;Layout.fillWidth:true;Layout.leftMargin:10
                        text:page.here.length+" 人"+(page.stateInfo.jitter>=0?" · 抖动 "+page.stateInfo.jitter+" ms":"")
                    }
                }
                B.Segmented {
                    objectName:"voiceView"
                    model:["成员","聊天"];currentIndex:page.cards?0:1
                    onPicked:i=>{page.cards=i===0;desk.preference("voiceCards",page.cards)}
                }
            }
            RowLayout {
                Layout.fillWidth:true;Layout.fillHeight:false;Layout.leftMargin:12;Layout.rightMargin:12
                Layout.topMargin:page.stateInfo.online?0:10;Layout.bottomMargin:8;spacing:8
                Item {Layout.fillWidth:true;visible:page.stateInfo.online&&page.cards}
                B.Btn {
                    id:memberLayout;objectName:"memberLayout"
                    visible:page.stateInfo.online&&page.cards
                    text:"布局";menu:true;kind:"normal";tip:"成员显示";pixels:B.Theme.textSmall;implicitHeight:34
                    function selectMode(mode:string) {
                        desk.navigation("memberView",mode)
                        page.memberView=mode
                        voiceCards.contentY=0
                    }
                    onClicked:layoutMenu.popup(memberLayout,0,height+4)
                    B.ActionMenu {
                        id:layoutMenu
                        MenuItem {text:"自动";checkable:true;checked:page.memberView==="auto";onTriggered:memberLayout.selectMode("auto")}
                        MenuItem {text:"卡片";checkable:true;checked:page.memberView==="cards";onTriggered:memberLayout.selectMode("cards")}
                        MenuItem {text:"紧凑";checkable:true;checked:page.memberView==="compact";onTriggered:memberLayout.selectMode("compact")}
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
                Item {visible:!page.stateInfo.online;Layout.fillWidth:true}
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
                B.Btn {visible:!page.stateInfo.online;text:"语音设置";onClicked:page.shell.preferences(3)}
                B.Btn {visible:!page.stateInfo.online;text:"服务器";onClicked:voice.options("servers")}
            }
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:B.Theme.line}
            B.Txt {visible:page.stateInfo.connected&&!!text;Layout.fillWidth:true;Layout.margins:12;Layout.leftMargin:22;wrapMode:Text.Wrap;color:B.Theme.dim;text:page.stateInfo.notice}
            RowLayout {
                Layout.margins:10;Layout.leftMargin:22;Layout.rightMargin:16
                visible:page.stateInfo.online&&!!page.stateInfo.focus
                B.Txt {text:page.stateInfo.focus;Layout.fillWidth:true;color:B.Theme.edge}
                B.Btn {text:"停止并恢复频道";kind:"outline";onClicked:voice.action("normal")}
            }
            B.Btn {Layout.margins:10;Layout.leftMargin:22;visible:page.stateInfo.online&&page.stateInfo.guard;enabled:!page.stateInfo.moving;kind:"outline";text:"确认当前频道并保持闭麦";onClicked:voice.action("confirm")}
            B.VoiceStart {
                visible:!page.stateInfo.online
                Layout.fillWidth:true;Layout.fillHeight:true
            }
            // Member cards.
            Flickable {
                id:voiceCards;objectName:"voiceCards";visible:page.stateInfo.online&&page.cards
                Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                readonly property int columns:Math.max(1,Math.floor((width-32+12)/(176+12)))
                readonly property bool compact:page.memberView==="compact"||
                    (page.memberView==="auto"&&Math.ceil(page.here.length/columns)*164>height)
                readonly property int countAcross:compact?Math.max(1,Math.min(4,Math.floor((width-32+8)/228))):columns
                contentHeight:cardFlow.height+32+(listenersRow.visible?listenersRow.height+16:0)
                boundsBehavior:Flickable.StopAtBounds
                ScrollBar.vertical:B.Scroll {}
                Flow {
                    id:cardFlow;x:16;y:16;width:Math.max(0,voiceCards.width-32);spacing:voiceCards.compact?8:12
                    Repeater {
                        model:B.StableRows {id:memberRows;entries:page.here}
                        B.MemberCard {
                            required property string rowKey
                            person:memberRows.byKey[rowKey]||{name:"",id:-1}
                            info:page.stateInfo;shell:page.shell;compact:voiceCards.compact
                            width:Math.floor((cardFlow.width+cardFlow.spacing)/voiceCards.countAcross)-cardFlow.spacing
                            onChatRequested:{page.cards=false;desk.preference("voiceCards",false)}
                        }
                    }
                }
                Flow {
                    id:listenersRow;objectName:"memberListeners";visible:page.listeners.length>0
                    x:16;y:cardFlow.y+cardFlow.height+16;width:cardFlow.width;spacing:12
                    Row {
                        height:26;spacing:7
                        B.Icon {name:"head";size:16;tint:B.Theme.dim;anchors.verticalCenter:parent.verticalCenter}
                        B.Txt {text:"旁听";color:B.Theme.dim;anchors.verticalCenter:parent.verticalCenter}
                    }
                    Repeater {
                        model:B.StableRows {id:listenerRows;entries:page.listeners}
                        Row {
                            required property string rowKey
                            readonly property string label:listenerRows.byKey[rowKey]?.name||""
                            height:26;spacing:8
                            Rectangle {
                                width:26;height:26;radius:13;color:B.Theme.segment
                                B.Txt {text:parent.parent.label.slice(0,1).toUpperCase();anchors.centerIn:parent;color:B.Theme.dim;font.bold:true}
                            }
                            B.Txt {text:parent.label;color:B.Theme.dim;anchors.verticalCenter:parent.verticalCenter;width:Math.min(implicitWidth,180)}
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
    onVisibleChanged:if(visible&&stateInfo.online)Qt.callLater(()=>compose.input.forceActiveFocus())
}
