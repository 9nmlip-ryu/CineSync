import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Item {
    id:root
    required property var shell
    required property bool firstUse
    property string salutation:""
    property bool hiddenByUser:desk.setting("homeSetupHidden")
    property bool simple:desk.setting("simpleHome")
    Connections {target:desk;function onUpdated(){root.simple=desk.setting("simpleHome");root.hiddenByUser=desk.setting("homeSetupHidden")}}
    // Only the two session cards move. Module slots, their providers and
    // homepage preferences remain owned by the home scroll view.
    readonly property Item slot:shell.channelDock || null
    readonly property bool docked:!!slot&&!shell.homeActive&&!shell.compact
    readonly property bool cardMotion:!simple&&!Theme.still&&deck.visible&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    readonly property bool travels:root.slot!==null&&root.shell.initialized&&!root.simple&&!Theme.still&&
                !root.shell.compact&&!root.shell.viewChanging&&!root.shell.theaterOnly&&!root.shell.channelsFolded&&
                !root.shell.settingsShown&&!desk.embedding?.active
    property real dockingBase:docked?1:0
    readonly property real docking:Math.max(0,Math.min(1,dockingBase+dockCarry.extra))
    Carry {id:dockCarry;value:root.dockingBase;goal:root.docked?1:0;span:390}
    Behavior on dockingBase {
        enabled:root.travels
        NumberAnimation {duration:390;easing.type:Easing.InOutCubic}
    }
    readonly property bool cardsHere:deck.home
    component Carry:QtObject {
        id:carry
        required property real value      // the animated number
        required property real goal       // where it is heading
        required property int span        // its duration
        property real from:goal
        property real to:goal
        property real speed:0             // per millisecond, at the turn
        property real shift:0             // what an earlier turn still owed
        property real u:1
        readonly property real extra:(shift*(1+2*u)+speed*120*u)*(1-u)*(1-u)
        property NumberAnimation fade:NumberAnimation {target:carry;property:"u";from:0;to:1;duration:120}
        onGoalChanged:{
            const way=to-from,p=way?Math.max(0,Math.min(1,(value-from)/way)):1
            const s=p<.5?Math.cbrt(p/4):1-Math.cbrt((1-p)/4)
            const base=p>0&&p<1?way/span*12*(s<.5?s*s:(1-s)*(1-s)):0
            const left=extra,more=-shift*6*u*(1-u)/120+speed*(1-u)*(1-3*u)
            fade.stop()
            shift=left;speed=base+more;u=shift||speed?0:1
            from=value;to=goal
            if(u===0)fade.start()
        }
    }
    readonly property bool motion:!simple&&!Theme.still&&visible&&!shell.settingsShown&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    property real viewportTop:0
    property real viewportBottom:height
    readonly property bool waveActive:voiceTrace.live
    readonly property var talk:shell.talk
    readonly property var room:shell.room
    property var time:screening.timeline
    readonly property var recent:voice.profiles.find(p=>p.recent)||voice.profiles[0]||({})
    readonly property bool online:talk.online
    readonly property bool showVoice:shell.hasVoice&&(docked||shell.homeShows("voice"))
    readonly property bool showRoom:shell.hasSync&&(docked||shell.homeShows("sync"))
    readonly property bool merged:!!(showVoice&&showRoom&&online&&room.online&&room.mumble&&talk.channel>=0&&talk.channel===room.mumbleChannel&&!talk.guard)
    property var library:shell.hasLibrary?desk.workspace:null
    readonly property var catalog:library?.homeRows??library?.movies??[]
    // Room statistics change frequently without changing the playing title.
    readonly property string mediaKey:room.online?(room.mediaPath||""):""
    readonly property var now:mediaKey?catalog.find(r=>r.path===mediaKey||r.url===mediaKey||r.parts?.some(p=>p.url===mediaKey)):null
    readonly property var art:now?(library.artwork[now.groupId]||now):({})
    readonly property var modules:shell.homeEntries.filter(e=>e.card&&shell.homeShows(e.key))
    readonly property var cells:modules.concat(shell.homeShows("quick")?[{key:"quick",page:-1}]:[])
    readonly property int count:cells.length
    readonly property bool stacked:width<620
    readonly property int columns:Math.max(1,Math.min(3,count,Math.floor(width/267)))
    readonly property int lowerRows:Math.ceil(count/columns)
    readonly property int gap:14
    readonly property int rowH:simple?210:stacked?274:306
    readonly property int lowerH:simple?202:232
    readonly property real total:Math.max(1,width-gap*(columns-1))
    readonly property real splitWidth:width-gap
    property var saved:desk.preferenceText("layout/homeWidths").split(",").map(Number)
    property real topSize:saved[0]||.436
    property real first:saved[1]||(columns===2?.55:.34)
    property real last:saved[2]||.32
    property real minVoice:Math.min(335,splitWidth*.427)
    property real minRoom:Math.min(406,splitWidth*.55)
    property real leftSize:Math.max(minVoice,Math.min(splitWidth-minRoom,splitWidth*topSize))
    property real lo:Math.max(250,Math.min(total-500,total*first))
    property real hi:Math.max(250,Math.min(total-lo-250,total*last))
    property real blendBase:merged?1:0
    readonly property real blend:Math.max(0,Math.min(1,blendBase+blendCarry.extra))
    Carry {id:blendCarry;value:root.blendBase;goal:root.merged?1:0;span:640}
    Behavior on blendBase {enabled:root.cardMotion&&root.showVoice&&root.showRoom;NumberAnimation{duration:640;easing.type:Easing.InOutCubic}}
    readonly property real topH:!showVoice&&!showRoom?0:rowH+(stacked&&showVoice&&showRoom?(rowH+gap)*(1-blend):0)
    readonly property real secondY:topH+(topH>0&&count?gap:0)
    implicitHeight:secondY+lowerRows*lowerH+Math.max(0,lowerRows-1)*gap
    function restoreWidths(){
        topSize=.436;first=columns===2?.55:.34;last=.32
        desk.navigation("homeWidths","")
    }
    function persist(){desk.navigation("homeWidths",[topSize,first,last].join(","))}
    function verifyVoice(){picker.resumeVerification()}
    function markVoice(){if(typeof shell.homeVoiceStarted!=="undefined")shell.homeVoiceStarted=true}
    function join(){
        if(talk.guard){picker.open();return}
        markVoice()
        if(online||!voice.profiles.length&&!talk.syncOnly){picker.open();return}
        picker.join()
    }
    function chooseVoice(){markVoice();picker.open()}
    function leaveAudio(){if(room.mumble)voice.setAudioEnabled(false);else voice.leave()}
    function leaveHall(){desk.roomMenu("leave")}
    readonly property real controlsBottom:m.y+m.height
    readonly property bool cancelable:m.waitingForResult&&m.pending
    function cancelJoin(){if(cancelable)m.submit()}
    function roomDraft(){return {method:m.chosen,invite:invite.text,nickname:connection.aliasName,
        port:connection.portNumber,address:connection.network}}
    function updateDraft(d){
        if(root.room.online||m.pending)return
        m.chosen=d.method;invite.text=d.invite;connection.aliasName=d.nickname
        if(d.port>0&&d.port<=65535)connection.portNumber=d.port
        connection.network=d.address;m.requestError=""
    }
    function stamp(n){n=Math.max(0,Math.floor(n||0));return [Math.floor(n/3600),Math.floor(n/60)%60,n%60].map(x=>String(x).padStart(2,"0")).join(":")}
    function rowCount(i){return Math.min(columns,count-i+i%columns)}
    function lowerWidth(i){
        const n=rowCount(i), col=i%columns
        if(n<=1)return width
        if(n===2){const w=width-gap,a=Math.max(250,Math.min(w-250,w*first));return col?w-a:a}
        return col===0?lo:col===1?total-lo-hi:hi
    }
    function lowerX(i){return i%columns===0?0:i%columns===1?lowerWidth(i-1)+gap:width-hi}
    component CardContext:TapHandler {
        required property string cardKey
        enabled:!root.docked
        acceptedButtons:Qt.RightButton
        onTapped:point=>{
            cardActions.cardKey=cardKey
            cardActions.combined=cardKey==="sync"&&root.merged
            const pos=parent.mapToItem(root,point.position.x,point.position.y)
            cardActions.popup(root,pos.x,pos.y)
        }
    }
    ActionMenu {
        id:cardActions
        property string cardKey:""
        property bool combined:false
        MenuItem {
            text:cardActions.combined?"从首页移除同步观影":"从首页移除"
            onTriggered:root.shell.setHomeCard(cardActions.cardKey,false)
        }
        MenuItem {
            text:"从首页移除语音频道";visible:cardActions.combined;height:visible?implicitHeight:0
            onTriggered:root.shell.setHomeCard("voice",false)
        }
        MenuItem {text:"管理首页卡片";onTriggered:root.shell.manageHomeCards()}
    }
    component Panel:Rectangle {color:Theme.card;radius:18;border.color:Theme.line;clip:true}
    component Grip:MouseArea {
        required property int pair
        property bool start:false
        width:24;height:26;z:10;anchors.bottom:parent.bottom;x:start?0:parent.width-width
        property int rowSize:root.columns
        visible:pair<0?!root.docked&&!root.stacked&&root.blend===0&&root.showVoice&&root.showRoom:rowSize>1
        cursorShape:Qt.SizeHorCursor;hoverEnabled:true;preventStealing:true
        ToolTip.visible:containsMouse&&!pressed&&!dragged;ToolTip.delay:650;ToolTip.text:"拖动调整相邻卡片宽度"
        property bool dragged:false
        onExited:dragged=false
        property real origin
        property real initial
        onPressed:m=>{origin=mapToItem(root,m.x,m.y).x;initial=pair<0?root.topSize:pair?root.last:root.first}
        onPositionChanged:m=>{
            if(!pressed)return
            let dx=mapToItem(root,m.x,m.y).x-origin,w=rowSize===2?root.width-root.gap:root.total
            if(pair<0)root.topSize=Math.min(1-root.minRoom/root.splitWidth,Math.max(root.minVoice/root.splitWidth,initial+dx/root.splitWidth))
            else if(pair===0)root.first=Math.max(250/w,Math.min(1-(250+(rowSize===3?root.hi:0))/w,initial+dx/w))
            else root.last=Math.max(250/w,Math.min(1-(root.lo+250)/w,initial-dx/w))
        }
        onReleased:{dragged=true;root.persist()}
        onCanceled:{if(pair<0)root.topSize=initial;else if(pair===0)root.first=initial;else root.last=initial}
        Item {anchors.centerIn:parent;width:12;height:12;scale:parent.start?-1:1
            Repeater{model:2;Rectangle{required property int index;x:index*4;y:5+index*2;width:11-index*4;height:1.5;rotation:-45;color:Theme.dim;opacity:.6}}
        }
    }
    component Faces:Row {
        id:faceRow
        required property var entries
        property bool cinema:false
        property int maximum:4
        // The card the row stands on. A departing portrait stays where it was
        // even though the row itself collapses in the same frame.
        required property Item stage
        // Portraits enter when somebody joins or the row itself appears. A card
        // that only travels between the page and the column keeps them.
        property bool shown:true
        visible:shown
        spacing:-5
        Component {
            id:exitFace
            Rectangle {
                id:ghost;required property string letter
                width:28;height:28;radius:14
                Txt {anchors.centerIn:parent;color:"#fff";text:parent.letter}
                ParallelAnimation {
                    running:true
                    NumberAnimation {target:ghost;property:"opacity";from:1;to:0;duration:230}
                    NumberAnimation {target:ghost;property:"scale";from:1;to:.5;duration:240;easing.type:Easing.InBack}
                    onFinished:ghost.destroy()
                }
            }
        }
        Repeater {
            onItemRemoved:(idx,item)=>{
                if(!root.cardMotion||!item||deck.flying||!faceRow.visible||!item.visible||item.opacity<=.5)return
                const at=item.mapToItem(faceRow.stage,0,0)
                exitFace.createObject(faceRow.stage,{x:at.x,y:at.y,z:3,color:item.color,letter:item.letter})
            }
            model:StableRows {id:faces;entries:!root.simple?faceRow.entries.slice(0,4).map(p=>Object.assign({},p,{faceKey:String(p.uid??p.id)})):[];keyField:"faceKey"}
            Rectangle {
                id:portrait
                required property string rowKey
                required property int index
                property var person:faces.byKey[rowKey]||({})
                property var member:faceRow.cinema?Theme.roomIdentity(person,root.room,root.talk):person
                property string letter:Theme.avatarText(member,root.talk)
                // Hidden, not removed, where the row is too narrow for everybody.
                visible:index<faceRow.maximum
                width:28;height:28;radius:14;color:Theme.avatarColor(member,root.talk)
                property real glow:member.talking?1:0
                Behavior on glow {enabled:root.cardMotion&&faceRow.visible;NumberAnimation{duration:portrait.member.talking?65:300}}
                readonly property color ring:member.id!==undefined?Theme.speakerInk(member.id,root.talk.session):
                    Theme.day?color:Qt.lighter(color,1.95)
                border.width:1+glow*2;border.color:Theme.mix(Theme.card,ring,glow)
                Txt {anchors.centerIn:parent;color:"#fff";text:portrait.letter;font.pixelSize:text.length>1?11:14;visible:portraitPhoto.status!==Image.Ready}
                Image {id:portraitPhoto;anchors.centerIn:parent;width:20;height:20;visible:status===Image.Ready;sourceSize.width:48
                    source:portrait.member.avatar?"data:image/jpeg;base64,"+portrait.member.avatar:""}
                function enter(){if(root.cardMotion&&faceRow.shown)entrance.restart()}
                Component.onCompleted:enter()
                Connections {target:faceRow;function onShownChanged(){if(faceRow.shown)portrait.enter();else entrance.stop()}}
                SequentialAnimation {
                    id:entrance
                    PropertyAction {target:portrait;property:"opacity";value:0}
                    PauseAnimation{duration:180+index*50}
                    ParallelAnimation {
                        NumberAnimation {target:portrait;property:"opacity";to:1;duration:140}
                        NumberAnimation {target:portrait;property:"scale";from:.6;to:1;duration:500;easing.type:Easing.BezierSpline;easing.bezierCurve:[.3,1.5,.5,1,1,1]}
                    }
                    onStopped:{portrait.opacity=1;portrait.scale=1}
                }
            }
        }
    }
    component AudioControls:Row {
        id:audioRow;property bool quiet:false
        spacing:5
        Btn {quiet:audioRow.quiet;kind:"normal";symbol:root.talk.mic?"mic":"mute";tip:root.talk.guard?"请先确认当前频道":root.talk.mic?"关闭麦克风":"打开麦克风";onClicked:if(root.talk.guard)root.shell.openPage(3);else voice.setMic(!root.talk.mic)}
        Btn {quiet:audioRow.quiet;kind:"normal";symbol:root.talk.deaf?"deaf":"head";tip:root.talk.deaf?"开启耳机":"关闭耳机";checked:root.talk.deaf;onClicked:voice.setDeaf(!root.talk.deaf)}
    }
    HomeVoice {
        id:picker;shell:root.shell;popupType:desk.embedding.active?Popup.Window:Popup.Item
        onSyncSelected:(profile,channel)=>connection.picked(profile,channel)
    }
    HomeSource {
        id:source;popupType:desk.embedding.active?Popup.Window:Popup.Item;provider:root.library;rows:root.catalog;room:root.room
        onOpenLibrary:root.shell.openPage(0)
    }
    HomeConnect {
        id:connection;shell:root.shell;popupType:desk.embedding.active?Popup.Window:Popup.Item;names:m.methodNames;method:m.method;previous:m.previous
        onApplied:chosen=>{m.chosen=chosen;m.requestError=""}
        onChooseServer:picker.pickSync()
        onReady:m.admit()
        onFailed:message=>m.requestError=message
    }
    component PageLink:Btn {
        implicitHeight:24;pixels:14;implicitWidth:text.length*pixels+1
        ink:hovered||visualFocus?Theme.accent:Theme.dim
    }
    component ExitButton:Btn {
        kind:"danger";symbol:"leave";size:17
        implicitWidth:menu?58:38;implicitHeight:38;rounding:10
        ink:hovered?"white":Theme.red
    }
    // The top row changes visual parent, not data model. During a transfer
    // it lives above both viewports to avoid clipping by either scroll view.
    Item {
        id:deck;objectName:"sessionDeck"
        readonly property real t:root.docking
        readonly property bool flying:root.travels?(root.docked?t<1:t>0):t>0&&t<1
        readonly property bool side:t>=.5
        readonly property bool gliding:flying||root.blend>0&&root.blend<1
        readonly property bool home:parent===root
        readonly property real inset:root.slot?.width<240?7:11
        parent:flying?root.shell.flightLayer:root.docked?root.slot:root
        x:flying?root.shell.navSize+mix(16,inset):0
        y:flying?61+mix(16-root.shell.homeScroll,inset-root.slot.scroll):0
        readonly property real wide:flying?root.shell.width-root.shell.navSize-32:root.width
        readonly property real slim:Math.max(164,root.slot?.width||300)
        function mix(a,b){return a+(b-a)*t}
        readonly property bool pair:root.showVoice&&root.showRoom
        readonly property real gap:root.gap
        readonly property real pageH:root.simple?210:wide<620?274:306
        readonly property real dockH:Math.max(root.simple?210:252,root.slot?.height||0)
        readonly property real half:Math.max(root.simple?210:252,(dockH-gap)/2)
        readonly property real split:pair?half:dockH
        readonly property real full:Math.max(root.simple?240:494,dockH)
        readonly property real homeLeft:flying?Math.max(Math.min(335,(wide-gap)*.427),
            Math.min(wide-gap-Math.min(406,(wide-gap)*.55),(wide-gap)*root.topSize)):root.leftSize
        width:mix(wide,slim)
        height:root.showRoom?m.y+m.height:root.showVoice?v.height:0
        readonly property var speaker:root.online?(root.talk.members||[]).find(p=>p.talking&&!p.mute&&!p.deaf&&!p.muted):null
        readonly property bool speaking:!!speaker&&!root.simple
        readonly property color tone:speaker?Theme.speakerInk(speaker.id,root.talk.session):Theme.dim
    Panel {
        id:v;objectName:"homeVoiceCard";height:deck.mix(deck.pageH,deck.split)
        width:deck.mix(!deck.pair||deck.wide<620?deck.wide:deck.homeLeft,deck.slim)
        visible:root.showVoice&&root.blend<1;enabled:!root.merged&&root.blend<.12
        CardContext {cardKey:"voice"}
        opacity:1-Math.min(1,Math.pow(root.blend,1.4)*1.45)
        scale:1-.035*Math.sin(Math.PI*root.blend)
        readonly property bool guard:root.online&&!!root.talk.guard
        readonly property bool waiting:!root.online&&!!root.talk.busy&&!root.talk.syncOnly
        readonly property int pad:width<245?9:width<360?14:21
        readonly property bool brief:deck.side&&root.online
        readonly property bool quiet:root.merged||root.blend>=.12
        Rectangle {
            anchors.fill:parent;radius:parent.radius
            gradient:Gradient {
                orientation:Gradient.Horizontal
                GradientStop{position:0;color:Theme.card}
                GradientStop{position:1;color:root.simple?Theme.card:Theme.mix(Theme.card,root.online?Theme.green:Theme.accent,.085)
                    Behavior on color{enabled:root.cardMotion;ColorAnimation{duration:340}}}
            }
            border.color:Theme.line
        }
        RowLayout {
            x:v.pad;y:14;width:v.width-v.pad*2;spacing:5
            Icon {visible:v.brief&&v.width>220;name:"network";size:15;tint:Theme.dim}
            Txt {visible:v.brief;Layout.fillWidth:true;Layout.minimumWidth:0;elide:Text.ElideRight;color:Theme.dim
                font.pixelSize:12;text:root.talk.title||""}
            PageLink {objectName:"homeVoicePage";quiet:v.quiet;text:v.width<232?"语音 ↗":"语音频道 ↗";pixels:deck.side?12:14;tip:"打开语音频道";onClicked:root.shell.openPage(3)}
            Item {Layout.fillWidth:true;visible:!v.brief}
            Rectangle {visible:!v.brief;width:6;height:6;radius:3;color:stateText.color}
            Txt {id:stateText;layer.enabled:deck.gliding;layer.smooth:true;visible:!v.brief;color:v.guard?Theme.dangerInk:root.online?Theme.green:Theme.dim;font.pixelSize:13
                text:v.guard?"待确认":root.online?(root.simple&&root.talk.members?.some(p=>p.talking)?"发言中":"已连接"):root.talk.retrying?"重新连接中":v.waiting?"连接中":"未连接"}
        }
        Txt {
            x:v.pad;y:49;width:v.width-v.pad*2;visible:!root.online
            text:"未加入语音频道";font.bold:true;font.pixelSize:v.width<365?19:22;elide:Text.ElideRight
        }
        Row {
            x:v.pad;y:44;visible:root.online&&!v.brief;spacing:6
            Icon {name:"network";size:15;tint:Theme.dim}
            Txt {width:v.width-v.pad*2-22;elide:Text.ElideRight;font.pixelSize:13;color:Theme.dim;text:root.talk.title||""}
        }
        RowLayout {
            x:v.pad;y:root.online?(v.brief?42:65):80;width:v.width-v.pad*2;spacing:6
            Behavior on y {enabled:root.cardMotion;NumberAnimation{duration:290;easing.type:Easing.OutCubic}}
            // The row moves down over the title it came from. Its new text waits
            // until it is clear of that title.
            Txt {id:lastVisit;visible:!root.online;text:root.recent.lastChannel?("上次加入 · "+[root.recent.title,root.recent.lastChannel].filter(Boolean).join(" / ")):(root.recent.title||"尚未选择服务器")
                font.pixelSize:14;color:Theme.dim;Layout.fillWidth:true;elide:Text.ElideRight
                SequentialAnimation {
                    id:lateText
                    PropertyAction {target:lastVisit;property:"opacity";value:0}
                    PauseAnimation {duration:130}
                    NumberAnimation {target:lastVisit;property:"opacity";to:1;duration:160;easing.type:Easing.BezierSpline;easing.bezierCurve:[1/3,0,2/3,1,1,1]}
                    onStopped:lastVisit.opacity=1
                }
                Connections {target:root;function onOnlineChanged(){if(!root.online&&root.cardMotion)lateText.restart();else lateText.stop()}}
            }
            ChannelPicker {id:channelButton;visible:root.online;shell:root.shell;pixels:v.width<365?19:24
                Layout.minimumWidth:0;Layout.maximumWidth:Math.max(58,parent.width-61-(speakers.visible?speakers.implicitWidth:0))}
            Item {visible:root.online;Layout.fillWidth:true}
            Faces {
                id:speakers;stage:v;shown:!root.simple&&v.width>215&&root.blend<1&&(root.online||linger.running)
                maximum:v.width<263?2:v.width<345?3:4
                entries:root.online?(root.talk.members||[]):[]
                Timer {id:linger;interval:260}
                Connections {target:root;function onOnlineChanged(){if(!root.online&&root.cardMotion)linger.restart();else linger.stop()}}
            }
            Txt {id:onlineLabel;visible:root.online;color:Theme.dim;text:(root.talk.members?.length||0)+" 人在线";font.pixelSize:v.width<320?12:13
                SequentialAnimation on opacity {
                    running:root.cardMotion&&root.online&&v.visible
                    PropertyAction{value:0}
                    PauseAnimation{duration:450}
                    NumberAnimation{to:1;duration:220}
                    onStopped:onlineLabel.opacity=1
                }
            }
        }
        RowLayout {
            x:v.pad;y:parent.height-54;width:parent.width-2*v.pad;spacing:v.width<265?3:7
            Btn {objectName:"homeOpenVoice";quiet:v.quiet;kind:"primary";implicitHeight:38
                tip:!root.online&&!v.waiting&&!root.talk.syncOnly?"先连接服务器分配的频道，再从实时列表切换":""
                Layout.minimumWidth:0;Layout.maximumWidth:Math.max(48,parent.width-(root.online?(v.guard?44:127):0))
                text:v.guard?"确认频道并保持闭麦":root.online?(v.width<226?"切换":"切换频道"):root.talk.pending||root.talk.passwordNeeded?"继续验证":v.waiting?"取消连接":root.talk.syncOnly&&root.talk.connected?"加入语音":!voice.profiles.length?"选择服务器":"加入语音"
                enabled:!v.guard||!root.talk.moving
                onClicked:if(v.guard)voice.action("confirm",-1,root.talk.channelTarget);else if(!root.online&&(root.talk.pending||root.talk.passwordNeeded))root.chooseVoice();else if(v.waiting)voice.leave();else root.join()}
            Item {Layout.fillWidth:true}
            AudioControls{quiet:v.quiet;visible:root.online&&!v.guard}
            ExitButton {objectName:"homeLeaveVoice";quiet:v.quiet;visible:root.online;tip:"退出语音";onClicked:root.leaveAudio()}
            Btn {objectName:"homeServers";visible:!root.online&&voice.profiles.length>0&&!v.waiting;kind:"flat";fill:Theme.bubble;implicitHeight:38;text:v.width<221?"服务器":"选择服务器";onClicked:root.chooseVoice()}
        }
        Txt {
            visible:v.guard||(!root.online&&!!root.talk.notice&&root.talk.notice!=="已断开"&&!root.talk.busy)
            x:v.pad;y:parent.height-83;width:parent.width-2*v.pad;elide:Text.ElideRight;font.pixelSize:13
            text:v.guard?"频道已变更，已闭麦，请确认当前频道":root.talk.notice||"";color:v.guard?Theme.dangerInk:Theme.dim
        }
        Grip {objectName:"homeDivider";pair:-1}
    }
    Panel {
        id:m;objectName:"homeRoomCard";visible:root.showRoom
        height:deck.mix(deck.pageH,deck.split+(deck.full-deck.split)*root.blend)
        CardContext {cardKey:"sync"}
        x:deck.mix(deck.wide<620||!root.showVoice?0:deck.homeLeft+deck.gap,0)*(1-root.blend)
        y:root.showVoice?deck.mix(deck.wide<620?deck.pageH+deck.gap:0,deck.split+deck.gap)*(1-root.blend):0
        width:deck.width-x
        z:1
        readonly property bool joined:root.blend>.45
        readonly property bool combined:root.merged&&joined
        readonly property bool tall:deck.side&&joined&&!root.simple
        readonly property bool tight:width<420
        function cardPadding(w) {return w<239?9:w<400?14:21}
        readonly property int pad:cardPadding(width)
        readonly property int space:root.simple||tall?pad:foyer.occupied+10
        readonly property real copyWidth:Math.max(70,width-space-pad)
        readonly property real lineWidth:Math.max(0,width-2*pad)
        readonly property bool tiny:width<255
        readonly property bool narrowJoined:combined&&lineWidth<335
        readonly property bool pending:!!root.room.connecting||connection.working
        readonly property var offered:hasInvite?voice.offer(invite.text.trim()):({})
        readonly property bool directLink:invite.text.trim().startsWith("cinesync://")
        readonly property bool webLink:invite.text.trim().startsWith("https://")
        readonly property string linkKind:directLink?"直连邀请":webLink?"网页邀请":"房间邀请"
        readonly property bool throughVoice:!hasInvite&&method==="mumble"
        readonly property string heading:hasInvite?linkKind:throughVoice?"MUMBLE":methodNames[method]
        readonly property string subject:hasInvite?(directLink||webLink?"受邀影厅":"待验证"):throughVoice?connection.displayChannel:"我的影厅"
        readonly property string detail:hasInvite?(offered.invited?"附语音邀请":"入厅后核实"):throughVoice?connection.displayServer:
            method==="interface"?(connection.selectedAddress||"选择网卡"):method==="lan"?"同一局域网":connection.aliasName||root.shell.nickname||"我"
        readonly property var methodNames:({"auto":"自动选择","mumble":"Mumble 频道","tailscale":"Tailscale","lan":"局域网","interface":"指定网卡","web":"网页房间"})
        property string previous:desk.preferenceText("layout/roomMethod")
        property string chosen:""
        readonly property string method:chosen||(methodNames[previous]?previous:"auto")
        readonly property bool hasInvite:!!invite.text.trim()
        readonly property bool invalid:hasInvite&&!desk.validInvitation(invite.text)
        readonly property bool allowed:!sending&&(pending?waitingForResult:!invalid)
        readonly property string actionLabel:pending?(waitingForResult?"取消加入":"连接中…"):hasInvite?"加入影厅":
            throughVoice?(!root.talk.connected&&!connection.selection&&!connection.recent?"选择频道":"进入频道同步"):"创建影厅"
        readonly property string leaveLabel:root.room.host&&root.room.members?.length>1?"结束影厅":"退出影厅"
        property string requestError:""
        property bool sending:false
        property bool waitingForResult:false
        Connections {
            target:screening
            function onChanged(){
                if(screening.info.online){
                    m.previous=desk.preferenceText("layout/roomMethod")
                    m.chosen="";m.waitingForResult=false;m.requestError="";invite.clear();connection.resetChoice()
                }else if(m.waitingForResult&&!screening.info.connecting&&!m.sending){
                    m.waitingForResult=false;m.requestError=screening.info.status||"请检查连接设置"
                }
            }
        }
        function submit(){
            if(root.room.online||!allowed)return
            if(pending){
                waitingForResult=false
                screening.leave()
                requestError="已取消加入"
                return
            }
            connection.lastAddress=desk.preferenceText("layout/roomAddress")
            requestError=""
            if(throughVoice){
                if(connection.stale){
                    connection.edit();connection.problem="频道已变化，请核对服务器与频道后更新票面";return
                }
                if(!root.talk.connected){
                    if(root.talk.busy){requestError="请先完成服务器连接";return}
                    connection.startLink();return
                }
                if(root.talk.guard||root.talk.moving||root.talk.channel<0){requestError="请先确认当前频道";return}
            }
            if(!hasInvite&&method==="interface"&&!screening.addresses.includes(connection.selectedAddress)){
                connection.edit();connection.problem="请选择可用的网卡";return
            }
            admit()
        }
        function admit(){
            if(root.room.online||root.room.connecting||sending)return
            sending=true
            try{
                requestError=root.shell.homeTicket(invite.text.trim(),method,false,{
                    nickname:connection.aliasName,address:connection.selectedAddress,port:connection.portNumber})||""
                waitingForResult=!!root.room.connecting
            }finally{sending=false}
        }
        // Size the paper once for each layout, independent of the room state.
        // The two sides share a frame. Only a real change of layout (docking
        // or merging the cards) interpolates between different frames.
        function titleClearance(w) {return Math.min(1,Math.max(0,(470-w)/50))}
        function sidePrint(w,h,available) {
            const preferred=w<302?Math.max(70,Math.min(87,w*.30)):
                Math.min(132,Math.max(w<370?86:105,w*.245))
            return Math.min(preferred,(h-104-38*titleClearance(available))/1.5)
        }
        readonly property real middle:deck.t*root.blend
        readonly property bool spansHome:deck.wide<620||!root.showVoice
        readonly property real homeWidth:spansHome?deck.wide:deck.wide-deck.homeLeft-deck.gap
        readonly property real homeRoom:foyer.ramp(420,550,homeWidth)
        readonly property real homePrint:sidePrint(spansHome?deck.wide:(deck.wide-deck.gap)*.565,deck.pageH,homeWidth)
        readonly property real dockPrint:sidePrint(deck.slim,deck.split,deck.slim)
        readonly property real fullPrint:Math.max(72,Math.min(deck.slim*.48,190,(deck.full-378)/1.5))
        readonly property real ticketPrint:homePrint*(1+.06*homeRoom)
        readonly property real mergedPrint:ticketPrint+(homePrint*1.12-ticketPrint)*root.blend*foyer.ramp(640,800,deck.wide)
        readonly property real printSize:deck.mix(mergedPrint,dockPrint+(fullPrint-dockPrint)*root.blend)
        // Whole pixels where the cards rest, exact in between: the rounding of
        // the four rest states is spread over the way instead of being applied
        // to every frame.
        function settled(raw,home,merged,docked,full){
            const t=deck.t,u=root.blend,fix=x=>Math.round(x)-x
            return raw+(1-t)*((1-u)*fix(home)+u*fix(merged))+t*((1-u)*fix(docked)+u*fix(full))
        }
        readonly property real mergedEnd:ticketPrint+(homePrint*1.12-ticketPrint)*foyer.ramp(640,800,deck.wide)
        readonly property real paperWidth:settled(printSize,ticketPrint,mergedEnd,dockPrint,fullPrint)
        readonly property real paperHeight:settled(paperWidth*1.5,Math.round(ticketPrint)*1.5,Math.round(mergedEnd)*1.5,
            Math.round(dockPrint)*1.5,Math.round(fullPrint)*1.5)
        readonly property real homeEdge:cardPadding(homeWidth)+20*homeRoom
        // The right edge of the deck stays fixed through a merge. Keep the
        // ticket and both faces centred on one axis, independent of the tear.
        readonly property real homeInset:cardPadding(homeWidth)+20*homeRoom+(ticketPrint-mergedPrint)/2
        readonly property real homeArt:(1-deck.t)*foyer.ramp(420,550,width)*foyer.shift*
            (foyer.retiring?1-foyer.ramp(0,1,foyer.replacement):1)
        readonly property bool arranged:!root.simple&&!deck.side&&width>=420&&(!joined||width>=640)
        readonly property int titleCenterY:76
        // Align the top of the print with the 28 px portraits in the title row.
        readonly property real passCenter:arranged?titleCenterY-14+foyer.paperH/2:
            height/2+(17*titleClearance(width)-12)*(1-middle)-38*middle+homeArt*(5+17*root.blend)
        // Align the header, title and transport to one content column.
        readonly property real contentLeft:arranged?24:pad
        readonly property real actionWidth:arranged?Math.max(180,width-foyer.occupied-contentLeft-10-(22-14*root.blend)*homeArt):lineWidth
        readonly property bool besideClock:!root.simple&&!tall&&passCenter+printSize*.75>height-101
        readonly property bool squeeze:width<280
        readonly property var localPeer:(root.room.members||[]).find(p=>p.uid===root.room.me)
        readonly property string accuracy:{
            if(!root.time.ready||!root.room.online)return ""
            if(root.room.leading)return "主控"
            if(root.room.waiting||root.room.calibrating)return "校准中"
            const d=localPeer?.skewMs
            if(!Number.isFinite(d))return ""
            return d===0?"已对齐":(d>0?"领先 ":"落后 ")+Math.abs(d)+" ms"
        }
        readonly property string titleText:(root.now?.homeTitle||root.now?.displayTitle||root.room.local||
            root.room.film||(root.time.ready?"正在观影":"暂无排片"))+(root.room.ep?"  "+root.room.ep:"")
        readonly property string statusText:root.time.ready?(root.time.playing?"正在放映":"已暂停"):
            root.room.film?"等待片源":"已入厅"
        Foyer {
            id:foyer;anchors.fill:parent;visible:!root.simple;active:root.cardMotion&&root.showRoom
            webSource:!!root.now?.web||/^https?:/i.test(root.room.mediaPath||"");available:m.allowed;ticketAction:m.actionLabel
            ticketKind:m.heading;ticketName:m.subject;ticketDetail:m.detail
            ticketIcon:m.hasInvite?"film":m.throughVoice?"head":m.method==="web"?"browser":m.method==="interface"||m.method==="tailscale"?"route":"network"
            inside:root.room.online;showing:root.room.online&&(!!root.room.film||!!root.room.local||root.time.ready)
            art:root.art;sourceName:root.room.mediaPath||"";pending:m.pending||m.sending;hasInvite:m.hasInvite
            posterWidth:m.paperWidth;posterHeight:m.paperHeight
            rightInset:m.settled(deck.mix(m.homeInset,m.pad)+((width-m.printSize)/2-m.pad)*m.middle,
                m.homeEdge,m.homeEdge+(m.ticketPrint-m.mergedEnd)/2,m.cardPadding(deck.slim),(deck.slim-m.fullPrint)/2)
            posterCenterY:m.passCenter
            // Clear the invite (second line below 280 px) before switching
            // to the merged header. Use the same path going back to the side.
            headerClearance:(149+30*(1-ramp(280,310,width)))*
                ramp(.08,.45,root.blend)*ramp(.05,.5,deck.t)
            onJoinRequested:m.submit()
        }
        Column {
            x:m.pad;y:root.simple?12:16;width:m.copyWidth;spacing:root.simple?4:7;visible:!root.room.online
            Row {spacing:5
                Icon {visible:m.copyWidth>116;name:"film";size:16;tint:Theme.dim;anchors.verticalCenter:parent.verticalCenter}
                PageLink {objectName:"homeScreenPage";text:m.copyWidth<110?"观影 ↗":"同步观影 ↗";tip:"打开同步观影";onClicked:root.shell.openPage(2)}
            }
            Txt {width:parent.width;font.pixelSize:m.copyWidth<159?16:m.copyWidth<201?18:m.copyWidth<248?20:root.simple?21:26;font.bold:true;elide:Text.ElideRight
                text:m.pending?(m.hasInvite?"正在联系影厅":"正在创建影厅"):"尚未加入影厅"}
            Txt {width:parent.width;color:m.requestError||m.invalid?Theme.dangerInk:Theme.dim;font.pixelSize:m.copyWidth<205?12:13;elide:Text.ElideRight
                wrapMode:Text.Wrap;maximumLineCount:root.simple?1:2
                text:m.pending&&m.waitingForResult?"正在尝试连接 · "+(root.room.attempt||1)+" / 4":m.invalid?"请粘贴完整的房间邀请链接":m.requestError||(m.hasInvite?(m.offered.invited?"仅加入影厅，不会自动加入语音":"使用邀请中的连接方式"):m.throughVoice?(root.talk.connected?"与当前频道同步 · ":"")+[connection.displayServer,connection.displayChannel].join(" / "):"留空创建，填入邀请后加入")}
        }
        Item {
            id:admitted;anchors.fill:parent;visible:root.room.online
            readonly property bool headingStack:m.joined&&m.width<605&&!root.simple
            readonly property bool oneLine:m.joined&&m.width>=760
            readonly property real titleRoom:m.copyWidth-(m.contentLeft-m.pad)-(m.arranged&&m.joined?copyInvite.width+16:0)
            readonly property int titleY:m.arranged?Math.round(m.titleCenterY-filmRow.height/2):headingStack?76:oneLine?59:45
            readonly property int badgeY:m.arranged?14:oneLine?16:headingStack?114:82
            readonly property real statusX:m.arranged?m.width-m.contentLeft-statusLine.implicitWidth:
                oneLine?Math.min(365,m.width*.405):m.pad
            readonly property bool lineInvite:m.tall&&!m.squeeze||oneLine||root.simple||(!m.tight&&m.copyWidth>310)
            RowLayout {
                x:m.contentLeft;y:m.arranged?Math.round(27-height/2):12
                width:m.arranged?Math.min(m.actionWidth,admitted.statusX-x-24):m.lineWidth
                spacing:m.arranged?8:m.tiny?3:6
                Icon {visible:!m.tiny;name:m.joined?"network":"film";size:15;tint:Theme.dim}
                Txt {visible:m.joined;Layout.maximumWidth:m.width>670?125:parent.width*.49;id:serverLabel;Layout.minimumWidth:0
                    Layout.preferredWidth:m.arranged?Math.max(63,implicitWidth):implicitWidth
                    font.pixelSize:12;text:root.talk.title||"";color:Theme.dim;elide:Text.ElideRight}
                ChannelPicker {id:fusedPicker;objectName:"mergedChannelPicker";visible:m.joined&&!admitted.headingStack
                    Layout.maximumWidth:Math.min(190,parent.width*.28,admitted.oneLine?Math.max(52,admitted.statusX-Math.min(125,serverLabel.implicitWidth)-m.pad-48):190);Layout.minimumWidth:0;shell:root.shell;pixels:15}
                PageLink {visible:!m.joined;objectName:"cardScreenPage";text:"同步观影 ↗";pixels:13;tip:"打开同步观影";onClicked:root.shell.openPage(2)}
                Item {Layout.fillWidth:true}
                PageLink {visible:m.joined;text:"语音 ↗";pixels:12;tip:"打开语音频道";onClicked:root.shell.openPage(3)}
                PageLink {visible:m.joined;text:"影厅 ↗";pixels:12;tip:"打开同步观影";onClicked:root.shell.openPage(2)}
            }
            ChannelPicker {visible:admitted.headingStack;objectName:visible?"mergedChannelPicker":"compactPicker"
                shell:root.shell;x:m.pad;y:37;width:Math.min(implicitWidth,m.lineWidth);pixels:20}
            RowLayout {
                id:filmRow;objectName:"cardTitleRow";x:m.contentLeft;y:admitted.titleY
                width:m.arranged?Math.min(admitted.titleRoom,Math.max(m.joined?192:184,filmLabel.implicitWidth+20)
                    +filmFaces.implicitWidth+spacing+countBadge.implicitWidth):
                    Math.min(m.tight||m.tall?m.lineWidth:m.copyWidth,Math.max(440,filmLabel.implicitWidth+184))
                spacing:m.arranged?8:m.tiny?3:6
                Txt {id:filmLabel;layer.enabled:deck.gliding;layer.smooth:true;objectName:"cardFilmTitle";Layout.fillWidth:true;Layout.minimumWidth:0;text:m.titleText;elide:Text.ElideRight
                    Layout.rightMargin:m.arranged?12:0
                    font.bold:true;font.pixelSize:m.tiny?16:m.tight?19:m.width<575?21:26
                    ToolTip.visible:titlePoint.hovered&&truncated;ToolTip.text:text;ToolTip.delay:350
                    HoverHandler {id:titlePoint}
                }
                Faces {id:filmFaces;stage:m;objectName:"cardFilmFaces";cinema:true;shown:!root.simple&&root.room.online
                    maximum:m.arranged?(admitted.titleRoom<270?2:admitted.titleRoom<320?3:4):
                        parent.width<194?1:parent.width<230?2:parent.width<332?3:4
                    entries:root.room.members||[]}
                Rectangle {
                    id:countBadge;implicitWidth:visitorCount.implicitWidth+10;implicitHeight:22;radius:7
                    color:foyer.backdrop>0?Qt.alpha(Theme.card,.72):"transparent"
                    Txt {id:visitorCount;anchors.centerIn:parent;font.pixelSize:m.width<340?12:13;color:foyer.backdrop>0?Theme.ink:Theme.dim
                        text:(root.room.members?.length||0)+(m.tiny?" 人":" 人在厅")}
                }
            }
            Row {
                id:statusLine;x:admitted.statusX;y:admitted.badgeY;spacing:5;height:26
                Rectangle {visible:!m.tiny;anchors.verticalCenter:parent.verticalCenter;width:6;height:6;radius:3;color:Theme.green}
                Txt {objectName:"cardSyncStatus";text:m.statusText+(m.accuracy?" · "+m.accuracy:"");font.pixelSize:m.width<350?12:13
                    anchors.verticalCenter:parent.verticalCenter;color:Theme.green;font.bold:true}
            }
            Btn {
                id:copyInvite;objectName:"homeInvite";kind:"flat";fill:Qt.alpha(Theme.bubble,.94)
                implicitHeight:m.arranged?30:29;pixels:12;ink:copied.running?Theme.green:Theme.accent;symbol:copied.running?"check":"copy";size:14
                width:m.arranged?Math.max(viaChannel?96:118,implicitWidth):implicitWidth
                readonly property bool viaChannel:!!root.room.mumble
                readonly property bool shortLabel:m.copyWidth<148&&!m.tall||m.width<355&&admitted.lineInvite
                text:root.simple&&m.squeeze?"":copied.running?"已复制":viaChannel?(shortLabel?"复制频道":"频道邀请"):
                    root.room.inviteMark&&!shortLabel?"邀请码 ··"+root.room.inviteMark:"邀请"
                x:m.arranged?(m.joined?filmRow.x+filmRow.width+16:filmRow.x):
                    admitted.oneLine?Math.min(m.width-width-141,admitted.statusX+168):
                    admitted.lineInvite?(m.tall||root.simple?m.width-m.pad-width:m.pad+169):m.pad
                y:m.arranged?(m.joined?Math.round(m.titleCenterY-height/2):Math.round(filmRow.y+filmRow.height+16)):admitted.badgeY+(admitted.lineInvite?-2:29)
                enabled:!viaChannel||(!root.talk.guard&&!root.talk.moving&&!!root.talk.channels?.some(c=>c.id===root.room.mumbleChannel))
                tip:viaChannel?"复制 Mumble 频道链接，朋友进入同一频道后选择 Mumble 同步":"复制完整房间邀请链接，仅分享给受邀成员"
                onClicked:{
                    if(viaChannel){
                        if(!voice.copyChannelInvite(root.room.mumbleChannel))return
                    }else screening.copyInvite()
                    copied.restart()
                }
                Timer {id:copied;interval:1550}
                onVisibleChanged:if(!visible)copied.stop()
            }
        }
        Column {
            x:m.pad;spacing:10;visible:!root.room.online
            // The outgoing full-height poster falls through this area.
            opacity:foyer.replacing?foyer.ramp(.86,1.57,foyer.replacement):1
            enabled:opacity>.5
            width:Math.min(m.copyWidth,root.simple?420:Math.max(218,Math.min(310,m.width*.46)))
            y:root.simple?m.height-height-13:Math.max(131,Math.min(m.height-height-15,foyer.ticketMidY-height+20))
            Btn {
                id:methodButton;objectName:"homeRoomMethod";width:parent.width
                implicitHeight:root.simple?32:38;alignLeft:true;kind:"flat";fill:Qt.alpha(Theme.bubble,.80)
                symbol:width<132?"":"settings";size:16;menu:width>115;pixels:width<202?12:13
                enabled:!m.sending&&!m.pending&&!m.hasInvite
                text:m.hasInvite?m.linkKind:m.methodNames[m.method]+(m.chosen||!m.previous||width<199?"":" · 上次使用")
                onClicked:connection.edit()
            }
            RowLayout {width:parent.width;spacing:6
                Field {
                    id:invite;objectName:"homeInviteInput";placeholderText:width<155?"邀请链接":"房间邀请链接（可选）"
                    maximumLength:2800;echoMode:activeFocus?TextInput.Normal:TextInput.Password
                    Layout.fillWidth:true;Layout.minimumWidth:50;Layout.preferredHeight:40;font.pixelSize:width<195?12:13
                    enabled:!m.pending;leftPadding:32
                    Txt {x:11;anchors.verticalCenter:parent.verticalCenter;font.pixelSize:19;color:Theme.dim;text:"#"}
                    onTextChanged:m.requestError=""
                    onAccepted:if(m.hasInvite)m.submit();else if(!root.simple)foyer.focusAction();else simpleJoin.forceActiveFocus()
                }
                Btn {id:simpleJoin;visible:root.simple;kind:"primary";text:m.actionLabel;enabled:m.allowed;onClicked:m.submit()}
            }
        }
        RowLayout {
            x:m.contentLeft;y:parent.height-54;width:m.actionWidth;spacing:m.arranged?8:m.squeeze?3:7;visible:root.room.online
            Btn {objectName:"homeChooseSource";visible:!root.time.ready||!root.room.canControl
                text:m.squeeze||m.narrowJoined?"选片":root.room.leading?"选片放映":m.copyWidth<218?"选片":"选择本机片源"
                symbol:m.lineWidth>304?"play":"";Layout.maximumWidth:Math.max(48,m.lineWidth-(m.combined?146:49));Layout.minimumWidth:0
                kind:"primary";implicitHeight:38;onClicked:source.open()}
            Btn {visible:root.time.ready&&!!root.room.canControl;kind:"primary";implicitHeight:38
                symbol:root.time.playing?"pause":"play";size:16
                text:m.combined&&m.lineWidth<252?"":root.time.playing?"暂停":"播放";tip:"同步给全厅";onClicked:screening.toggle()}
            Btn {visible:root.time.ready&&!!root.room.canControl;symbol:"film";kind:"normal";tip:"更换片源";onClicked:source.open()}
            Item {Layout.fillWidth:true}
            AudioControls {visible:m.combined&&m.lineWidth>=210;spacing:m.arranged?8:5}
            ExitButton {objectName:"homeLeaveHall";tip:m.combined?"退出选项":m.leaveLabel;menu:m.combined
                onClicked:if(m.combined)exitMenu.popup();else root.leaveHall()
                ActionMenu{id:exitMenu;popupType:desk.embedding.active?Popup.Window:Popup.Item
                    MenuItem {text:"切换频道";onTriggered:root.chooseVoice()}
                    MenuItem {text:root.talk.mic?"关闭麦克风":"打开麦克风";visible:m.lineWidth<210;height:visible?implicitHeight:0;onTriggered:if(!root.talk.guard)voice.setMic(!root.talk.mic)}
                    MenuItem {text:root.talk.deaf?"开启耳机":"关闭耳机";visible:m.lineWidth<210;height:visible?implicitHeight:0;onTriggered:voice.setDeaf(!root.talk.deaf)}
                    MenuItem{text:"只退出语音";onTriggered:root.leaveAudio()}
                    MenuItem{text:root.room.host&&root.room.members?.length>1?"结束影厅，保留语音":"只退出影厅";onTriggered:root.leaveHall()}
                    MenuItem{text:"同时退出";onTriggered:desk.roomMenu("leaveBoth")}
                }
            }
        }
        Column {
            id:progress;objectName:"cardProgress";visible:root.room.online&&root.time.ready
            readonly property bool stackTimes:width<110
            x:m.contentLeft;y:parent.height-(stackTimes?110:m.arranged?104:98)
            width:m.arranged?m.actionWidth:m.besideClock?m.copyWidth:m.lineWidth;spacing:m.arranged?6:5
            GridLayout {
                width:parent.width;columns:progress.stackTimes?1:2;rowSpacing:0
                Txt {text:root.stamp(root.time.position);font.pixelSize:12;color:Theme.dim;Layout.fillWidth:true}
                Txt {
                    text:root.stamp(root.time.duration);font.pixelSize:12
                    color:foyer.backdrop>0?Theme.ink:Theme.dim
                    Rectangle {
                        anchors.fill:parent;anchors.margins:-2;z:-1;radius:4
                        color:Qt.alpha(Theme.card,.70*foyer.backdrop)
                    }
                }
            }
            Rectangle {height:4;radius:2;color:Theme.line;width:parent.width
                Rectangle{radius:2;color:Theme.accent;height:4;width:parent.width*Math.max(0,Math.min(1,root.time.position/Math.max(1,root.time.duration)))}}
        }
        Grip {pair:-1;start:true}
    }
    VoiceWave {
        id:voiceTrace;objectName:"homeVoiceWave"
        info:root.talk;visible:root.showVoice&&!root.simple
        animate:root.cardMotion&&root.showVoice&&(root.docked||root.viewportBottom>y&&root.viewportTop<y+height)
        readonly property real unison:root.blend
        readonly property real centre:m.tall?m.height-187:Math.max(110,m.height*.49-3*m.homeArt)
        readonly property real idleY:v.height*.5+(v.brief?-6:14)
        width:Math.max(0,v.width+(deck.width-v.width-(m.tall?0:m.space))*unison)
        height:Math.min(136,v.height*.44)*(1-unison)+(m.tall?92:64)*unison
        y:idleY*(1-unison)+centre*unison-height/2
        z:unison>.42?2:0
        opacity:(root.merged||root.room.online?1:1-unison)*Math.max(.08,1-Math.sin(Math.PI*unison))
    }
    Txt {
        objectName:"cardSpeaker";z:3;visible:deck.speaking&&!v.guard&&(root.merged||root.blend<.1)
        x:voiceTrace.x+12;width:Math.max(0,voiceTrace.width-24)
        y:voiceTrace.y+voiceTrace.height/2+(m.tall?39:m.joined?22:Math.min(56,v.height*.12))
        color:deck.tone;font.pixelSize:12;font.bold:true;elide:Text.ElideRight;horizontalAlignment:Text.AlignHCenter
        text:deck.speaker?"● "+deck.speaker.name+" 正在说话":""
        opacity:voiceTrace.opacity
    }
    }
    Repeater {
        model:StableRows {id:cardRows;keyField:"key";entries:root.cells}
        Panel {
            id:moduleCard
            required property string rowKey
            required property int index
            readonly property var entry:cardRows.byKey[rowKey]
            readonly property int page:entry?.page??-1
            readonly property int col:index%root.columns
            readonly property int rowSize:root.rowCount(index)
            readonly property bool awake:root.motion&&visible&&root.viewportBottom>y&&root.viewportTop<y+height
            objectName:"homeCell-"+rowKey
            CardContext {cardKey:moduleCard.rowKey}
            x:root.lowerX(index);width:root.lowerWidth(index);height:root.lowerH
            y:root.secondY+Math.floor(index/root.columns)*(height+root.gap)
            Loader {
                anchors.fill:parent
                sourceComponent:!moduleCard.entry?null:moduleCard.rowKey==="quick"?quick:moduleCard.entry.legacy?network:provided
                Component {
                    id:provided
                    HomeCardSlot {
                        entry:moduleCard.entry;simple:root.simple;awake:moduleCard.awake
                        onOpen:if(moduleCard.page>=0)root.shell.openPage(moduleCard.page)
                    }
                }
                Component{id:network;SignalGlobe {simple:root.simple;awake:moduleCard.awake;provider:moduleCard.entry?.source;onOpen:root.shell.openPage(moduleCard.page)}}
                Component {id:quick
                    Item {
                        id:shortcuts
                        readonly property bool setup:root.firstUse
                        objectName:setup?"homeSetup":"homeQuick"
                        readonly property int pad:width<300?15:20
                        Row {
                            visible:!root.simple&&!shortcuts.setup;anchors.right:parent.right;anchors.rightMargin:shortcuts.pad-5;y:14;spacing:-17
                            Repeater {model:3
                                Icon {required property int index;name:"right";size:34;tint:Theme.accent;opacity:.6-index*.13}
                            }
                            property double began:0
                            // The same triangle wave, 24 steps a second: an idle
                            // page is not redrawn at the full refresh rate.
                            Timer {
                                interval:42;repeat:true
                                running:root.motion&&!shortcuts.setup&&root.viewportBottom>moduleCard.y+parent.y&&root.viewportTop<moduleCard.y+parent.y+parent.height
                                onRunningChanged:if(running)parent.began=Date.now()
                                onTriggered:{const c=((Date.now()-parent.began)%2900)/1450;parent.opacity=.55+.45*(c<1?c:2-c)}
                            }
                        }
                        Row {
                            x:shortcuts.pad;y:19;spacing:9
                            Txt {text:shortcuts.setup?"快速开始":"快速访问";font.pixelSize:14}
                            Txt {objectName:"homeGreeting";visible:shortcuts.width>(shortcuts.setup?338:255)
                                text:root.salutation;color:Theme.dim;font.pixelSize:12;anchors.verticalCenter:parent.verticalCenter}
                        }
                        Btn {visible:shortcuts.setup&&root.shell.hasLibrary&&Qt.platform.os==="windows";text:"添加目录";pixels:12;ink:Theme.accent;y:11;anchors.right:hideSetup.left;onClicked:desk.workspace.action("add",0)}
                        Btn {id:hideSetup;visible:shortcuts.setup;text:"不再显示";pixels:12;ink:Theme.dim;y:11;anchors.right:parent.right;anchors.rightMargin:shortcuts.pad-8
                            onClicked:{desk.preference("homeSetupHidden",true);root.hiddenByUser=true}}
                        Grid {
                            x:shortcuts.pad;y:54;width:parent.width-2*x;height:parent.height-y-shortcuts.pad
                            columns:2;spacing:9
                            Repeater {
                                model:shortcuts.setup?["添加服务器","导入 Mumble",Qt.platform.os==="windows"?"设置播放器":"打开影视库","浏览器扩展"]:[v.guard?"确认频道并保持闭麦":root.online?"切换频道":"加入语音","观看记录","管理追番","下载管理"]
                                AbstractButton {
                                    id:shortcut
                                    required property string modelData
                                    required property int index
                                    width:(parent.width-parent.spacing)/2;height:(parent.height-parent.spacing)/2
                                    text:modelData;hoverEnabled:true
                                    enabled:shortcuts.setup?(index<2?root.shell.hasVoice:index===2&&Qt.platform.os!=="windows"?root.shell.hasLibrary:root.shell.hasSync):(!index?root.shell.hasVoice:root.shell.hasLibrary)
                                    opacity:enabled?1:.46
                                    background:Rectangle {radius:10;color:shortcut.down?Theme.selected:shortcut.hovered?Theme.hover:Theme.bubble;border.color:shortcut.visualFocus?Theme.accent:"transparent"}
                                    contentItem:Column {
                                        spacing:5;topPadding:(height-(root.simple?0:26)-nameLabel.implicitHeight)/2
                                        Icon {visible:!root.simple;anchors.horizontalCenter:parent.horizontalCenter
                                            name:(shortcuts.setup?["plus","importFile","play","network"]:["head","clock","calendar","importFile"])[shortcut.index];size:21;tint:Theme.accent}
                                        Txt {id:nameLabel;width:parent.width;horizontalAlignment:Text.AlignHCenter;font.pixelSize:shortcut.width<115?12:14;text:shortcut.text;elide:Text.ElideRight}
                                    }
                                    onClicked:{
                                        if(shortcuts.setup){
                                            if(!index)desk.shellOptions("addServer")
                                            else if(index===1)voice.importMumble()
                                            else if(index===2){if(Qt.platform.os==="windows")Qt.callLater(desk.action,"player",0);else root.shell.openPage(0)}
                                            else root.shell.preferences(13)
                                        }else if(!index){if(v.guard)voice.action("confirm",-1,root.talk.channelTarget);else root.join()}
                                        else root.shell.homeLibrary(["","history","track","downloads"][index])
                                    }
                                }
                            }
                        }
                    }
                }
            }
            TapHandler {id:hold;acceptedButtons:Qt.LeftButton;gesturePolicy:TapHandler.WithinBounds}
            DragHandler {
                id:shift;enabled:moduleCard.page>=0&&root.modules.length>1
                target:null;yAxis.enabled:root.lowerRows>1
                dragThreshold:hold.timeHeld>.42?10:10000
                acceptedButtons:Qt.LeftButton
                onActiveChanged:if(!active){
                    const dx=Math.abs(translation.x)>.65*moduleCard.width?Math.sign(translation.x):0
                    const dy=Math.abs(translation.y)>.65*moduleCard.height?Math.sign(translation.y):0
                    const to=moduleCard.index+dy*root.columns+dx
                    if(to<0||to>=root.modules.length||moduleCard.col+dx<0||moduleCard.col+dx>=root.columns)return
                    const i=root.shell.entryPages.indexOf(moduleCard.page),j=root.shell.entryPages.indexOf(root.modules[to].page)
                    if(i>=0&&j>=0)root.shell.reorder(root.shell.entryPages,i,j,true)
                }
            }
            Grip {visible:moduleCard.col>0;pair:moduleCard.col-1;rowSize:moduleCard.rowSize;start:true}
            Grip {visible:moduleCard.col<moduleCard.rowSize-1;pair:moduleCard.col;rowSize:moduleCard.rowSize}
        }
    }
}
