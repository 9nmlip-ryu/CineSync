import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "qrc:/ui" as B
Item {
    id:page
    property var shell:null
    readonly property var stateInfo:voice.info
    B.Later {
        id:switcher;owner:page
        B.HomeVoice {
            objectName:"voicePagePicker"
            shell:page.shell||({talk:page.stateInfo,room:screening.info})
        }
    }
    readonly property bool readingNow:visible&&enabled&&Window.active
    // The window reports it together with the card that may show the same conversation.
    function report(){if(!shell)voice.reading(readingNow)}
    onReadingNowChanged:report()
    Component.onCompleted:Qt.callLater(report)
    // Conversations shown as tabs: the channel, read-only offline messages,
    // then private chats with people here or with unread messages.
    readonly property var audience:[{name:"频道",id:-1,badge:stateInfo.channelBadge||0,icon:"users"}].concat(
        stateInfo.offlineDM?[{name:"离线私信",id:-2,badge:stateInfo.offlineBadge||0,icon:"bell"}]:[],
        stateInfo.all.filter(u=>u.id!==stateInfo.session&&(u.channel===stateInfo.channel||u.badge||u.id===stateInfo.peer))
                     .map(u=>({name:u.name,id:u.id,badge:u.badge||0,icon:"chat"})))
    function flag(key,fallback){const v=voice.audio[key];return v===undefined?fallback:v===true||v==="true"}
    readonly property string speech:flag("ptt",false)?"ptt":flag("gate",true)?"gate":"open"
    // 成员 shows member cards with per-member volume; 聊天 the text chat. Remembered.
    property bool cards:desk.setting("voiceCards")
    function typeHere(){compose.input.forceActiveFocus()}
    function showChat(){cards=false;desk.preference("voiceCards",false)}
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
        color:B.Theme.sheet
        radius:18;border.color:B.Theme.line
        Item {
            id:backdrop
            anchors.fill:parent;anchors.margins:2;clip:true
            readonly property bool awake:visible&&!page.shell?.settingsShown&&
                                          Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
            // Use settled layout dimensions only. Neither speaker activity nor
            // a scroll offset should make the background chase the foreground.
            readonly property point framing:{
                if(!awake||height<2||width<2)return Qt.point(.5,.5)
                const view=voiceCards.visible?voiceCards:msgs.visible?msgs:serverCards
                const top=view.y-1, span=view.height
                if(span<1)return Qt.point(.5,.5)
                let x=.5, y=top+span*.49
                if(view===msgs){
                    // Stay within the feed, clear of recipient tabs and the
                    // composer. A short conversation leaves space below it.
                    const used=Math.min(span,msgs.contentHeight)
                    y=top+(msgs.count?span*.48+.15*Math.min(used,span-used):span*.58)
                }else if(view===serverCards){
                    const free=span-serverCards.contentHeight
                    if(free>0)y=Math.min(height*.64,top+span-.55*free)
                }else if(memberTiles.count){
                    const columns=voiceCards.countAcross
                    const fill=((memberTiles.count-1)%columns+1)/columns
                    const used=cardFlow.y+cardFlow.height
                    const end=listenersRow.visible?listenersRow.y+listenersRow.height:used
                    const free=span-end
                    if(free>0){
                        // For a partial last row the space beside the cards
                        // joins the empty band below. Follow its centre of area.
                        const rows=Math.ceil(memberTiles.count/columns)
                        const rowHeight=(cardFlow.height+cardFlow.spacing)/rows-cardFlow.spacing
                        const gap=listenersRow.visible?0:Math.max(0,rowHeight)*(1-fill)
                        const weight=gap/(gap+free)
                        x+=Math.min(.21,.5*fill*weight)
                        y=top+end+.45*free-weight*(rowHeight*.5+.45*free)
                        // With a nearly full viewport use the field behind
                        // the tiles instead of squeezing into the bottom edge.
                        const room=Math.min(1,(gap+free)/Math.max(54,span*.12))
                        y=top+span*.49+(y-top-span*.49)*room
                    }
                }
                return Qt.point(x,Math.max(.38,Math.min(.90,y/height)))
            }
            // The disconnected ribbons and connection impulse need the full
            // vertical envelope. Keep the canvas size stable during glides.
            readonly property bool joined:pageWave.online&&!(pageWave.transitionKind===1&&pageWave.elapsed<.59)
            property real axis:joined?framing.y:Math.min(.62,framing.y)
            property real bias:framing.x
            Behavior on axis {enabled:backdrop.awake&&!B.Theme.still;NumberAnimation {duration:285;easing.type:Easing.OutCubic}}
            Behavior on bias {enabled:backdrop.awake&&!B.Theme.still;NumberAnimation {duration:285;easing.type:Easing.OutCubic}}
            readonly property real mid:axis*height
            // A soft radial wash needs very few texels. Move the texture with
            // the trace and repaint it only on a colour or connection change.
            Canvas {
                id:mist;opacity:pageWave.opacity/.64;visible:opacity>0
                width:320;height:160;smooth:true
                property color leftColor:linked?pageWave.tone:pageWave.warm
                property color rightColor:pageWave.cool
                readonly property bool linked:pageWave.online
                x:linked?(backdrop.bias-.75)*backdrop.width:0
                y:backdrop.mid-backdrop.height*.5
                transform:Scale {
                    xScale:backdrop.width*(mist.linked?1.5:1)/mist.width
                    yScale:backdrop.height/mist.height
                }
                onVisibleChanged:if(visible)requestPaint()
                onLeftColorChanged:if(backdrop.awake&&visible)requestPaint()
                onRightColorChanged:if(backdrop.awake&&visible)requestPaint()
                onLinkedChanged:if(backdrop.awake&&visible)requestPaint()
                Connections {
                    target:backdrop
                    function onAwakeChanged(){if(backdrop.awake&&mist.visible)mist.requestPaint()}
                }
                onPaint:{
                    const ctx=getContext("2d")
                    ctx.reset()
                    function wash(x,radius,depth,ink,strength){
                        const gray=ink.r*.2126+ink.g*.7152+ink.b*.0722
                        const tint=Qt.rgba(gray*.48+ink.r*.52,gray*.48+ink.g*.52,gray*.48+ink.b*.52,1)
                        ctx.save();ctx.translate(x*width,height/2);ctx.scale(radius*width,depth*height)
                        const color=ctx.createRadialGradient(0,0,0,0,0,1)
                        color.addColorStop(0,Qt.alpha(tint,strength))
                        color.addColorStop(1,Qt.alpha(tint,0))
                        ctx.fillStyle=color;ctx.fillRect(-1,-1,2,2);ctx.restore()
                    }
                    if(linked)wash(.5,.5,.39,leftColor,.09)
                    else{wash(.05,.73,.44,leftColor,.07);wash(.95,.73,.38,rightColor,.08)}
                }
            }
            B.VoiceWave {
                id:pageWave
                objectName:"voicePageWave";background:true;info:page.stateInfo
                width:parent.width;height:Math.min(parent.height*.78,Math.min(436,Math.max(242,width*.59)))
                y:backdrop.mid-height*.5;focusX:backdrop.bias;animate:backdrop.awake&&(opacity>0||!online||!msgs.visible)
                layoutGain:Math.min(1,.76*Math.min(backdrop.mid,parent.height-backdrop.mid)/Math.max(1,.37*height))
                // The channel stays connected when changing between chat and members.
                opacity:msgs.visible&&online&&elapsed>=1.21?0:.64
                Behavior on opacity {enabled:pageWave.online;NumberAnimation {duration:B.Theme.layoutMotion;easing.type:Easing.OutCubic}}
            }
        }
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
                B.Btn {visible:page.stateInfo.online&&!page.cards;symbol:"chatFind";tip:"查找聊天记录";onClicked:compose.showHistory()}
                B.Segmented {
                    objectName:"voiceView"
                    model:["成员","聊天"];currentIndex:page.cards?0:1
                    onPicked:i=>{page.cards=i===0;desk.preference("voiceCards",page.cards)}
                }
            }
            RowLayout {
                Layout.fillWidth:true;Layout.fillHeight:false;Layout.leftMargin:12;Layout.rightMargin:12
                Layout.topMargin:page.stateInfo.online?0:10;Layout.bottomMargin:8;spacing:8
                B.Btn {
                    id:memberLayout;objectName:"memberLayout"
                    visible:page.stateInfo.online&&page.cards
                    text:"布局";menu:true;kind:"normal";tip:"成员显示";pixels:B.Theme.textSmall;implicitHeight:34
                    function selectMode(mode:string) {
                        desk.navigation("memberView",mode)
                        page.memberView=mode
                        voiceCards.contentY=0
                    }
                    onClicked:layoutMenu.need().popup(memberLayout,0,height+4)
                    B.Later {
                        id:layoutMenu;owner:memberLayout
                        B.ActionMenu {
                            MenuItem {text:"自动";checkable:true;checked:page.memberView==="auto";onTriggered:memberLayout.selectMode("auto")}
                            MenuItem {text:"卡片";checkable:true;checked:page.memberView==="cards";onTriggered:memberLayout.selectMode("cards")}
                            MenuItem {text:"紧凑";checkable:true;checked:page.memberView==="compact";onTriggered:memberLayout.selectMode("compact")}
                        }
                    }
                }
                Item {Layout.fillWidth:true;visible:page.stateInfo.online&&page.cards}
                Flow {
                    id:target;objectName:"chatTarget";visible:page.stateInfo.online&&!page.cards
                    Layout.fillWidth:true;Layout.minimumWidth:110;spacing:4
                    property B.StableRows model:B.StableRows {id:conversations;entries:target.shown;labels:true}
                    FontMetrics {id:tabMetrics;font.pixelSize:B.Theme.textSmall}
                    readonly property var ordered:page.audience.slice(0,1).concat(page.audience.slice(1).sort((a,b)=>Number(b.id===page.stateInfo.peer)-Number(a.id===page.stateInfo.peer)||Number(!!b.badge)-Number(!!a.badge)))
                    readonly property var shown:{
                        let used=0,list=[]
                        const wide=r=>tabMetrics.advanceWidth(r.name+(r.badge?"      ":""))+52
                        const all=ordered.reduce((n,r)=>n+wide(r)+4,0)
                        for(const r of ordered){used+=wide(r)+4;if(list.length&&used>width-(all>width?112:0))break;list.push(r)}
                        return list
                    }
                    readonly property int rest:page.audience.length-shown.length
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
                            width:Math.min(implicitWidth,target.width)
                            Accessible.role:Accessible.PageTab
                            onClicked:voice.privateChat(row.id)
                            Rectangle {
                                visible:!!parent.row.badge;anchors.right:parent.right;anchors.rightMargin:8;anchors.verticalCenter:parent.verticalCenter
                                height:18;width:Math.max(18,count.implicitWidth+10);radius:9;color:B.Theme.brand
                                B.Txt {id:count;anchors.centerIn:parent;text:parent.parent.row.badge;font.pixelSize:B.Theme.textCaption;font.bold:true;color:B.Theme.onBrand}
                            }
                        }
                    }
                    B.Btn {
                        id:others;objectName:"chatOthers"
                        visible:target.rest>0;menu:true;implicitHeight:34;pixels:B.Theme.textSmall;ink:B.Theme.dim;text:"其他 "+target.rest+" 人"
                        // Frozen while the menu is open, so rows do not change under the pointer.
                        onClicked:{othersMenu.rows=target.ordered.slice(target.shown.length);othersMenu.popup(others,0,height+4)}
                        B.ActionMenu {
                            id:othersMenu
                            property var rows:[]
                            Instantiator {
                                model:othersMenu.rows
                                delegate:MenuItem {
                                    required property var modelData
                                    text:modelData.name+(modelData.badge?"   "+modelData.badge:"")
                                    onTriggered:voice.privateChat(modelData.id)
                                }
                                onObjectAdded:(index,item)=>othersMenu.insertItem(index,item)
                                onObjectRemoved:(index,item)=>othersMenu.removeItem(item)
                            }
                        }
                    }
                }
                B.Txt {visible:!page.stateInfo.online;Layout.leftMargin:12;text:"语音服务器";font.pixelSize:B.Theme.textTitle;font.bold:true}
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
                    enabled:!page.stateInfo.guard&&!page.stateInfo.moving
                    implicitHeight:34;kind:live?"normal":"outline";fill:live?B.Theme.greenSoft:"transparent";ink:live?B.Theme.green:B.Theme.accent
                    symbol:"film";size:15;pixels:B.Theme.textSmall
                    text:live?"加入本频道同步 · "+nearby.count+" 人":"在当前频道同步"
                    tip:live?nearby.host+(nearby.film?"  ·  "+nearby.film:""):""
                    onClicked:{
                        if(live)desk.screeningConnect(page.shell.nickname||voice.info.nick,"","Mumble 频道",0,false)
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
                B.Btn {id:moreKey;objectName:"voicePageMore";visible:page.stateInfo.online;implicitHeight:34;kind:"normal";text:"更多";pixels:B.Theme.textSmall;onClicked:actions.need().popup()
                    B.Later {
                        id:actions;owner:moreKey
                        B.ActionMenu {
                            MenuItem {objectName:"voicePageSwitch";text:"切换频道…";enabled:!page.stateInfo.guard&&!page.stateInfo.moving;onTriggered:switcher.need().open()}
                            MenuSeparator {}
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
                            MenuSeparator {}
                            MenuItem {
                                objectName:"voicePageLeave"
                                readonly property bool together:!!screening.info.mumble
                                text:together?"关闭语音，保留同步":"退出语音"
                                onTriggered:if(together)voice.setAudioEnabled(false);else voice.leave()
                            }
                        }
                    }
                }
                B.Btn {visible:!page.stateInfo.online;text:"语音设置";kind:"normal";implicitHeight:34;pixels:B.Theme.textSmall;onClicked:page.shell.preferences(3)}
                B.Btn {visible:!page.stateInfo.online;text:"管理服务器";kind:"normal";implicitHeight:34;pixels:B.Theme.textSmall;onClicked:voice.options("servers")}
            }
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:B.Theme.line}
            B.Txt {
                visible:page.stateInfo.connected&&!!text
                Layout.fillWidth:true;Layout.margins:12;Layout.leftMargin:22
                wrapMode:Text.Wrap;color:B.Theme.dim
                text:page.stateInfo.guard&&!page.stateInfo.moving?
                    page.stateInfo.notice+"\n"+(page.stateInfo.confirmedChannel?"原频道「"+page.stateInfo.confirmedChannel+"」 · ":"")+
                    "当前「"+(page.stateInfo.room||"未知频道")+"」 · 已闭麦，频道同步暂停":
                    page.stateInfo.notice
            }
            RowLayout {
                Layout.margins:10;Layout.leftMargin:22;Layout.rightMargin:16
                visible:page.stateInfo.online&&!!page.stateInfo.focus
                B.Txt {text:page.stateInfo.focus;Layout.fillWidth:true;color:B.Theme.edge}
                B.Btn {text:"停止并恢复频道";kind:"outline";onClicked:voice.action("normal")}
            }
            Flow {
                Layout.margins:10;Layout.leftMargin:22;Layout.fillWidth:true;spacing:8
                visible:page.stateInfo.online&&page.stateInfo.guard
                B.Btn {
                    enabled:!page.stateInfo.moving;kind:"outline";text:"确认当前频道并保持闭麦"
                    property string selectedChannel:""
                    onPressed:selectedChannel=page.stateInfo.channelTarget
                    onClicked:voice.action("confirm",-1,selectedChannel||page.stateInfo.channelTarget)
                }
                B.Btn {
                    visible:!!page.stateInfo.canReturnChannel;kind:"normal";text:"返回原频道"
                    property string selectedChannel:""
                    onPressed:selectedChannel=page.stateInfo.channelTarget
                    onClicked:voice.action("returnChannel",-1,selectedChannel||page.stateInfo.channelTarget)
                }
            }
            B.VoiceStart {
                id:serverCards;shell:page.shell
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
                Item {id:departures;anchors.fill:parent;z:2;enabled:false}
                Component {
                    id:departing
                    Rectangle {
                        id:echo;required property string label
                        radius:14;color:B.Theme.card;border.color:B.Theme.line
                        B.Txt{anchors.centerIn:parent;text:echo.label;width:echo.width-22;horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight}
                        ParallelAnimation {
                            running:true
                            NumberAnimation {target:echo;property:"opacity";from:1;to:0;duration:205}
                            NumberAnimation {target:echo;property:"scale";from:1;to:.56;duration:220;easing.type:Easing.InBack}
                            onFinished:echo.destroy()
                        }
                    }
                }
                Flow {
                    id:cardFlow;x:16;y:16;width:Math.max(0,voiceCards.width-32);spacing:voiceCards.compact?8:12
                    Repeater {
                        id:memberTiles
                        onItemRemoved:(index,item)=>{
                            if(item&&departures&&voiceCards.visible&&page.stateInfo.online&&!B.Theme.still&&item.label)
                                departing.createObject(departures,{label:item.label,x:item.x+cardFlow.x,y:item.y+cardFlow.y,width:item.width,height:item.height})
                        }
                        model:B.StableRows {id:memberRows;entries:page.here}
                        B.MemberCard {
                            id:memberTile
                            required property string rowKey
                            required property int index
                            // Card by card: each one grows while it fades in. Only a
                            // new card grows, a return to this tab just fades.
                            property bool grown:false
                            SequentialAnimation {
                                running:!B.Theme.still&&voiceCards.visible
                                PropertyAction {target:memberTile;property:"opacity";value:0}
                                PropertyAction {target:memberTile;property:"scale";value:memberTile.grown?1:.74}
                                PauseAnimation {duration:60+Math.min(7,Math.max(0,index))*50}
                                ParallelAnimation {
                                    NumberAnimation {target:memberTile;property:"opacity";to:1;duration:185;easing.type:Easing.OutCubic}
                                    NumberAnimation {target:memberTile;property:"scale";to:1;duration:430;easing.type:Easing.OutBack}
                                }
                                onStopped:{memberTile.opacity=1;memberTile.scale=1;memberTile.grown=true}
                            }
                            person:memberRows.byKey[rowKey]||{name:"",id:-1}
                            info:page.stateInfo;shell:page.shell;compact:voiceCards.compact
                            width:Math.floor((cardFlow.width+cardFlow.spacing)/voiceCards.countAcross)-cardFlow.spacing
                            onChatRequested:{
                                if(page.shell)page.shell.openTalk("private",person.id)
                                else {voice.privateChat(person.id);page.showChat()}
                            }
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
                                readonly property var who:page.stateInfo.all.find(p=>p.id===listenerRows.byKey[parent.rowKey]?.id)||listenerRows.byKey[parent.rowKey]
                                width:26;height:26;radius:13;color:B.Theme.avatarColor(who,page.stateInfo)
                                B.Txt {text:B.Theme.avatarText(parent.who,page.stateInfo);anchors.centerIn:parent;color:"white";font.pixelSize:text.length>1?10:13;font.bold:true}
                                Image {anchors.fill:parent;visible:status===Image.Ready;source:parent.who?.avatar?"data:image/jpeg;base64,"+parent.who.avatar:"";fillMode:Image.PreserveAspectCrop;sourceSize.width:52;sourceSize.height:52}
                            }
                            B.Txt {text:parent.label;color:B.Theme.dim;anchors.verticalCenter:parent.verticalCenter;width:Math.min(implicitWidth,180)}
                        }
                    }
                }
            }
            B.Messages {id:msgs;objectName:"voiceFeed";visible:page.stateInfo.online&&!page.cards;Layout.fillWidth:true;Layout.fillHeight:true
                Layout.leftMargin:22;Layout.rightMargin:18;Layout.topMargin:12
                entries:voice.conversationFeed??voice.messages;conversation:page.stateInfo.destination}
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:B.Theme.line;visible:compose.visible}
            B.Composer {
                id:compose;feed:msgs;visible:page.stateInfo.online&&!page.cards&&page.stateInfo.peer!==-2;enabled:visible;Layout.fillWidth:true;channel:true
                Layout.margins:12;Layout.leftMargin:16;Layout.rightMargin:16
                store:page.shell?.voiceDrafts??null
                targetKey:page.stateInfo.online?(page.stateInfo.peer??-1)<0?page.stateInfo.channelTarget:page.stateInfo.destination:""
                placeholder:page.stateInfo.peer>=0?"写私信给 "+(page.stateInfo.all.find(u=>u.id===page.stateInfo.peer)?.name||""):"发到语音频道"
                onSubmitted:msgs.positionViewAtEnd()
            }
        }
    }
    onVisibleChanged:{
        if(!visible)switcher.item?.close()
        if(visible&&stateInfo.online)Qt.callLater(()=>compose.input.forceActiveFocus())
    }
}
