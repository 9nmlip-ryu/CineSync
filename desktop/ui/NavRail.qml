import QtQuick
import QtQuick.Controls.Basic

// Fixed destinations and a separate, scrollable launcher for enabled modules.
Rectangle {
    id:bar
    required property var shell
    readonly property string membership:shell.entryPages.join(",")
    readonly property var pages:membership?membership.split(",").map(Number):[]
    readonly property var people:shell.talk.online?shell.talk.all.filter(u=>u.channel===shell.talk.channel):[]
    readonly property var self:people.find(u=>u.id===shell.talk.session)
    readonly property bool muted:!!shell.talk.online&&(!shell.talk.mic||!!self?.mute||!!shell.talk.blocked)
    readonly property bool roomAttention:!!shell.room.waiting||!!shell.room.members?.some(m=>m.requesting)
    readonly property color busyColor:Theme.day?"#2271d2":"#67b1ff"
    function stamp(seconds){
        let t=Math.max(0,Math.floor(seconds||0))
        return Math.floor(t/3600)+":"+String(Math.floor(t/60)%60).padStart(2,"0")+":"+String(t%60).padStart(2,"0")
    }
    function quick(page,anchor){
        const plugin=row(page)?.plugin
        const service=page===0?desk.workspace:plugin
        if(typeof service?.popupMenu==="function")service.popupMenu()
        else if(typeof plugin?.panel?.trayMenu==="function")plugin.panel.trayMenu()
        else {
            actions.page=page
            actions.y=Math.max(0,Math.min(height-actions.height,anchor.mapToItem(bar,0,0).y))
            actions.open()
        }
    }
    readonly property bool tight:height<510
    readonly property int gap:4
    readonly property int step:(tight?46:58)+gap
    readonly property bool overflow:pages.length*step-gap>Math.max(0,tools.y-track.y-4)
    property int dragTarget:-1
    property int dragFrom:-1
    property real pointerY:0
    property real grabY:0
    readonly property real dragY:Math.max(0,Math.min(track.contentHeight-step+gap,track.contentY+pointerY-grabY))
    function aim(){
        dragTarget=Math.max(0,Math.min(pages.length-1,Math.round(dragY/step)))
    }
    function finish(commit){
        const from=dragFrom,to=dragTarget
        dragFrom=-1;dragTarget=-1
        if(commit&&from>=0&&to>=0&&from!==to)shell.reorder(pages,from,to,true)
    }
    Timer {
        running:bar.dragFrom>=0&&bar.overflow
        interval:32;repeat:true
        onTriggered:{
            const dy=bar.pointerY<18?-8:bar.pointerY>track.height-18?8:0
            if(dy){track.contentY=bar.limit(track.contentY+dy);bar.aim()}
        }
    }
    color:Theme.side
    function limit(y){return Math.max(0,Math.min(y,track.contentHeight-track.height))}
    function reveal(){
        const index=pages.indexOf(shell.mode)
        if(index<0){track.contentY=limit(track.contentY);return}
        const top=index*step,bottom=top+step-gap
        track.contentY=limit(Math.min(top,Math.max(track.contentY,bottom-track.height)))
    }
    // Clicking the entry of the page already shown folds or unfolds the
    // channel column, like an activity bar.
    function go(page){
        if(page===shell.mode&&!shell.settingsShown){shell.toggleChannels();return}
        shell.openPage(page)
    }
    readonly property bool talking:people.some(u=>u.talking&&!u.mute&&!u.deaf&&!u.muted)
    readonly property var speakers:shell.talk.online?shell.talk.all.filter(u=>u.channel===shell.talk.channel&&u.talking).map(u=>u.name):[]
    function row(page){return shell.providers.find(p=>p.page===page)}
    onPagesChanged:{finish(false);Qt.callLater(reveal)}
    onStepChanged:Qt.callLater(reveal)
    onHeightChanged:Qt.callLater(reveal)
    onVisibleChanged:if(visible)Qt.callLater(reveal)
    Connections {
        target:bar.shell
        function onModeChanged(){Qt.callLater(bar.reveal)}
        function onChannelsFoldedChanged(){delay.stop();card.close()}
    }
    Rectangle {anchors.right:parent.right;width:1;height:parent.height;color:Theme.line}

    component Entry:RailEntry {
        property int page:-1
        tight:bar.tight;quiet:card.visible||bar.dragFrom>=0
        width:bar.width-1;height:bar.step-bar.gap
    }

    Entry {
        id:home;objectName:"homeTab";y:10;page:4;title:"首页";glyph:"home"
        selected:bar.shell.mode===4&&!bar.shell.settingsShown
        Accessible.onPressAction:bar.go(4)
        MouseArea {anchors.fill:parent;onClicked:bar.go(4)}
    }
    Column {
        id:core;y:home.y+bar.step;spacing:bar.gap
        Repeater {
            model:bar.shell.railCore
            Entry {
                id:destination
                required property int modelData
                page:modelData
                readonly property bool chat:page===3
                readonly property bool live:chat?!!bar.shell.talk.online:!!bar.shell.room.online
                objectName:chat?"voiceTab":"movieTab"
                title:bar.shell.railName(page)
                glyph:chat?(bar.talking?"talk":"chat"):"film"
                connected:live
                waveform:chat&&live&&bar.talking&&bar.shell.channelsFolded
                pulse:chat?bar.talking&&!waveform:live&&!!screening.timeline.playing
                Connections {
                    target:destination.waveform&&destination.visible&&destination.Window.visibility!==Window.Minimized&&destination.Window.visibility!==Window.Hidden?voice:null
                    function onSpeakerLevel(session,strength){
                        if(bar.people.some(u=>u.id===session&&!u.mute&&!u.muted&&!u.deaf))destination.sample(strength)
                    }
                    function onMeter(){if(!bar.muted)destination.sample(Math.sqrt(voice.inputLevel)*10)}
                }
                tint:live?Theme.green:selected?Theme.accent:Theme.dim
                selected:bar.shell.mode===page&&!bar.shell.settingsShown
                count:chat&&!selected?(bar.shell.talk.unread||0):0
                showTip:!bar.shell.channelsFolded||(!live&&tight)
                onHoveredChanged:if(live){if(hovered)card.offer(destination);else card.later(destination)}
                onLiveChanged:if(!live&&card.page===page)card.close()
                Accessible.onPressAction:bar.go(page)
                Rectangle {
                    objectName:destination.chat?"voiceLamp":"movieLamp"
                    visible:destination.live
                    width:10;height:10;radius:5;border.width:2;border.color:Theme.side
                    color:!destination.chat&&bar.roomAttention?bar.busyColor:Theme.green
                    x:parent.width/2+(destination.count?-16:6);y:bar.tight?(parent.height-22)/2-3:6
                }
                Icon {
                    objectName:"railMicMuted";visible:destination.chat&&bar.muted
                    name:"mute";tint:Theme.red;size:12
                    x:parent.width/2+7;y:bar.tight?parent.height/2+3:22
                }
                MouseArea {
                    anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton
                    onClicked:event=>{
                        if(event.button===Qt.LeftButton)bar.go(destination.page)
                        else if(destination.live)card.show(destination)
                    }
                }
            }
        }
    }
    Rectangle {
        id:rule;y:core.y+core.height+7;width:40;height:1
        anchors.horizontalCenter:parent.horizontalCenter;color:Theme.line
    }
    Txt {
        id:caption;objectName:"railModulesCaption"
        visible:bar.shell.height>=760&&bar.pages.length>0
        y:rule.y+9;height:visible?18:0;anchors.horizontalCenter:parent.horizontalCenter
        text:"模组";font.pixelSize:11;color:Theme.dim
    }

    Flickable {
        id:track;objectName:"tabViewport";clip:true
        anchors {left:parent.left;right:parent.right;top:caption.bottom;topMargin:caption.visible?4:0;bottom:more.top;bottomMargin:4}
        contentHeight:Math.max(0,bar.pages.length*bar.step-bar.gap);contentWidth:width
        boundsBehavior:Flickable.StopAtBounds;interactive:false
        WheelHandler {
            acceptedDevices:PointerDevice.Mouse|PointerDevice.TouchPad
            onWheel:e=>{
                const delta=e.pixelDelta.y||e.angleDelta.y*bar.step/120
                track.contentY=bar.limit(track.contentY-delta)
                e.accepted=true
            }
        }
        Repeater {
            model:bar.pages
            Entry {
                id:tab
                required property int modelData
                required property int index
                readonly property var provider:page>=5?bar.row(page):null
                page:modelData
                title:bar.shell.railName(page)
                readonly property var service:page===0?desk.workspace:provider?.plugin
                readonly property bool sleeping:!!provider?.dormant
                readonly property string stage:sleeping?"":service?.railActivity?.state||""
                readonly property string detail:sleeping?"休眠":service?.railActivity?.detail||
                    (stage==="error"?"运行异常":stage==="busy"?"处理中":stage==="running"?"运行中":"")
                tip:detail?title+" · "+detail:title
                glyph:page===0?"library":Theme.bundledGlyph(provider?.glyph)
                logo:glyph?"":String(provider?.logo||service?.railIcon||service?.panel?.moduleIcon||"")
                tint:sleeping?Theme.dim:selected?Theme.accent:Theme.dim
                opacity:sleeping?.6:1
                selected:bar.shell.mode===page&&!bar.shell.settingsShown
                objectName:page===0?"libraryTab":"addonTab-"+bar.shell.pageKey(page)
                function launch(){bar.go(page)}
                readonly property bool moving:bar.dragFrom===index
                readonly property int offset:bar.dragFrom<0?0:
                    index>bar.dragFrom&&index<=bar.dragTarget?-1:
                    index<bar.dragFrom&&index>=bar.dragTarget?1:0
                z:moving?2:0
                y:moving?bar.dragY:(index+offset)*bar.step
                Behavior on y {enabled:!tab.moving&&bar.dragFrom>=0;NumberAnimation{duration:Theme.fast;easing.type:Easing.OutCubic}}
                Rectangle {
                    z:-1;visible:tab.moving;anchors.fill:parent;anchors.margins:1
                    color:Theme.card;border.color:Theme.accent;radius:Theme.cornerControl
                }
                Accessible.onPressAction:bar.go(page)
                Rectangle {
                    objectName:"activity-"+bar.shell.pageKey(tab.page)
                    visible:["running","busy","error"].includes(tab.stage)
                    width:9;height:9;radius:4.5;border.width:2;border.color:Theme.side
                    color:tab.stage==="error"?Theme.red:tab.stage==="busy"?bar.busyColor:Theme.green
                    x:parent.width/2+6;y:bar.tight?(parent.height-22)/2-3:6
                }
                MouseArea {
                    id:hit;anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton
                    preventStealing:true
                    cursorShape:tab.moving?Qt.ClosedHandCursor:Qt.PointingHandCursor
                    property real origin
                    onPressed:e=>{
                        origin=mapToItem(track,e.x,e.y).y
                        bar.grabY=e.y
                        if(e.button===Qt.RightButton)bar.quick(tab.page,tab)
                    }
                    onPositionChanged:e=>{
                        if(!(e.buttons&Qt.LeftButton))return
                        const y=mapToItem(track,e.x,e.y).y
                        if(!tab.moving&&Math.abs(y-origin)<6)return
                        if(!tab.moving){delay.stop();card.close();bar.dragFrom=tab.index}
                        bar.pointerY=y
                        bar.aim()
                    }
                    onCanceled:if(tab.moving)bar.finish(false)
                    onReleased:e=>{
                        if(e.button!==Qt.LeftButton)return
                        if(tab.moving){
                            bar.pointerY=mapToItem(track,e.x,e.y).y
                            bar.aim();bar.finish(true)
                        }else if(containsMouse)bar.go(tab.page)
                    }
                }
            }
        }
        // Follow the destination slot, not the dragged item's pointer.
        // The leading edge marks an upward move, the trailing edge a downward move.
        Rectangle {
            objectName:"moduleInsertionLine"
            visible:bar.dragFrom>=0&&bar.dragTarget>=0&&bar.dragFrom!==bar.dragTarget
            readonly property int boundary:bar.dragTarget+(bar.dragTarget>bar.dragFrom?1:0)
            z:3;x:9;width:track.width-18;height:3;radius:1.5;color:Theme.accent
            y:Math.round(Math.max(track.contentY+2,Math.min(track.contentY+track.height-height-2,
                boundary*bar.step-(bar.gap+height)/2)))
            Rectangle {
                anchors.verticalCenter:parent.verticalCenter;x:-2
                width:7;height:7;radius:3.5;color:parent.color
            }
        }
    }
    Btn {
        id:more;objectName:"tabListButton"
        visible:bar.overflow
        anchors.horizontalCenter:parent.horizontalCenter;anchors.bottom:tools.top;anchors.bottomMargin:visible?6:0
        width:44;height:visible?28:0;symbol:"more";size:16;tip:"全部模组"
        onClicked:{picker.open();list.positionViewAtIndex(Math.max(0,bar.pages.indexOf(bar.shell.mode)),ListView.Contain)}
    }
    Popup {
        id:actions;objectName:"moduleActions";property int page:-1
        x:bar.width+4;width:164;padding:6
        background:Card{}
        contentItem:Column {
            Btn {width:parent.width;alignLeft:true;text:"打开";onClicked:{actions.close();bar.go(actions.page)}}
            Btn {width:parent.width;alignLeft:true;text:"模组管理";onClicked:{actions.close();bar.shell.preferences(11)}}
        }
    }
    Column {
        id:tools;width:parent.width-1;anchors.bottom:parent.bottom;anchors.bottomMargin:10;spacing:6
        Entry {
            id:settings;objectName:"settingsButton";title:"设置";glyph:"settings"
            selected:!!bar.shell.settingsShown
            Accessible.onPressAction:if(bar.shell.settingsShown)bar.shell.closePreferences();else bar.shell.preferences(updateBadge.visible?11:0)
            Accessible.role:Accessible.Button
            Accessible.name:updateBadge.visible?"设置，模组有更新":"设置"
            MouseArea {anchors.fill:parent;onClicked:if(bar.shell.settingsShown)bar.shell.closePreferences();else bar.shell.preferences(updateBadge.visible?11:0)}
            Rectangle {
                id:updateBadge;objectName:"updatesBadge";width:9;height:9;radius:4.5;color:Theme.brand
                border.width:2;border.color:Theme.side
                visible:!!bar.shell.signedAddons?.updateIds?.length
                x:parent.width/2+6;y:bar.tight?(parent.height-22)/2-3:6
            }
        }
        Rectangle {width:40;height:1;color:Theme.line;anchors.horizontalCenter:parent.horizontalCenter;visible:bar.shell.hasVoice}
        GainButton {
            objectName:"gainInput";shell:bar.shell;input:true;visible:bar.shell.hasVoice
            anchors.horizontalCenter:parent.horizontalCenter
            implicitWidth:Theme.controlLarge;implicitHeight:Theme.controlLarge;size:20
        }
        GainButton {
            objectName:"gainOutput";shell:bar.shell;visible:bar.shell.hasVoice
            anchors.horizontalCenter:parent.horizontalCenter
            implicitWidth:Theme.controlLarge;implicitHeight:Theme.controlLarge;size:20
        }
        Btn {
            objectName:"railAvatar";visible:bar.shell.hasVoice&&bar.shell.height>=760
            width:36;height:36;rounding:18;kind:"normal";anchors.horizontalCenter:parent.horizontalCenter
            text:Theme.avatarText(bar.self||{name:bar.shell.talk.nick||bar.shell.nickname||"我"},bar.shell.talk)
            pixels:text.length>1?11:14
            Image {anchors.fill:parent;visible:status===Image.Ready;source:bar.self?.avatar?"data:image/jpeg;base64,"+bar.self.avatar:"";fillMode:Image.PreserveAspectCrop;sourceSize.width:72;sourceSize.height:72}
            tip:"语音与身份";Accessible.name:tip
            onClicked:bar.shell.preferences(3)
            Rectangle {anchors.fill:parent;radius:18;color:"transparent";border.width:2;border.color:Theme.green;visible:!!bar.self?.talking}
        }
    }
    // Status card for a live voice or room entry: what it is connected to,
    // who is talking, and an exit that names the connection.
    Popup {
        id:card;objectName:"connectionCard"
        // Native video sits above the main Quick scene. Do not hide it for a hover preview.
        popupType:desk.embedding.active?Popup.Window:Popup.Item
        property int page:-1
        property var anchorItem:null
        property var candidate:null
        property real bottomEdge:0
        readonly property bool movie:page===2
        readonly property bool viaChannel:!movie&&!!bar.shell.room.mumble&&!!bar.shell.room.online
        readonly property bool inside:cardHover.hovered||leaveButton.hovered||leaveButton.pressed
        // Crossing a neighbouring live icon on the diagonal must not redirect
        // the exit button to the other connection.
        function offer(item){
            if(!bar.shell.channelsFolded)return
            if(visible&&item===anchorItem){delay.stop();candidate=null;hide.stop();return}
            candidate=item
            delay.restart()
        }
        function show(item){
            if(!item?.live||leaveButton.pressed)return
            delay.stop();hide.stop();candidate=null
            anchorItem=item;page=item.page
            bottomEdge=item.mapToItem(bar,0,0).y-6+height
            if(!visible)open()
        }
        function later(item){
            if(candidate===item){delay.stop();candidate=null}
            if(visible&&!inside)hide.restart()
        }
        onInsideChanged:{
            if(inside){delay.stop();candidate=null;hide.stop()}
            else if(visible)hide.restart()
        }
        onClosed:{delay.stop();hide.stop();candidate=null;anchorItem=null}
        // Preserve the button position when speaker/film details appear or disappear.
        y:Math.max(0,Math.min(bar.height,bottomEdge)-height)
        x:bar.width+6;width:248;padding:14
        background:Card{}
        Timer {id:delay;interval:380;onTriggered:if(bar.shell.channelsFolded&&card.candidate?.hovered&&!card.inside)card.show(card.candidate)}
        Timer {id:hide;interval:460;onTriggered:if(!card.inside&&!card.anchorItem?.hovered&&!delay.running)card.close()}
        contentItem:Column {
            spacing:6
            HoverHandler {id:cardHover;blocking:false;margin:card.padding+6}
            Txt {
                width:parent.width;elide:Text.ElideRight;font.pixelSize:Theme.textBody;font.bold:true
                text:card.movie?(bar.shell.room.demo?"周末放映室":"观影房间"):(bar.shell.talk.title||bar.shell.talk.host||"")+" / "+(bar.shell.talk.room||"")
            }
            Txt {
                width:parent.width;elide:Text.ElideRight;font.pixelSize:Theme.textCaption;color:Theme.dim
                text:card.movie?(bar.shell.room.members?.length||0)+" / 8 人 · "+(bar.shell.room.route||"")+" · "+Math.max(0,bar.shell.room.rtt||0)+" ms"
                    :(bar.shell.talk.udp?"UDP":"TCP")+" · "+Math.max(0,bar.shell.talk.rtt||0)+" ms"
            }
            Txt {
                width:parent.width;font.pixelSize:Theme.textSmall;color:Theme.dim
                text:card.movie?bar.stamp(screening.timeline.position)+" / "+bar.stamp(screening.timeline.duration):
                    "当前频道 "+bar.people.length+" 人 · "+(!bar.shell.talk.mic?"已闭麦":bar.muted?"麦克风已静音":"麦克风已开启")
            }
            Txt {
                visible:!card.movie&&bar.speakers.length>0;width:parent.width;wrapMode:Text.Wrap
                maximumLineCount:2;elide:Text.ElideRight
                font.pixelSize:Theme.textSmall;color:Theme.green
                text:"正在说话：" + bar.speakers.join("、")
            }
            Txt {
                visible:card.movie&&!!bar.shell.room.film;width:parent.width;elide:Text.ElideRight
                font.pixelSize:Theme.textSmall;text:"《"+(bar.shell.room.film||"")+"》"
            }
            Item {width:1;height:4}
            Btn {
                id:leaveButton;objectName:"cardLeave";width:parent.width;implicitHeight:Theme.controlRegular
                kind:"danger";symbol:"leave";size:15;pixels:Theme.textSmall
                ink:down?Theme.ink:hovered?"white":Theme.red
                text:card.movie?(bar.shell.room.host&&bar.shell.room.members.length>1?"结束影厅":"退出观影房间"):card.viaChannel?"关闭语音，保留同步":"退出语音"
                onClicked:{
                    card.close()
                    if(card.movie)desk.roomMenu("leave")
                    else if(card.viaChannel)voice.setAudioEnabled(false)
                    else voice.leave()
                }
            }
        }
    }
    Popup {
        id:picker;objectName:"openedTabs";x:bar.width-4;y:Math.max(0,bar.height-height-6)
        width:218;height:Math.min(340,bar.pages.length*37+12);padding:6;margins:6
        background:Rectangle {radius:Theme.cornerControl;color:Theme.card;border.color:Theme.edge}
        contentItem:ListView {
            id:list;clip:true;model:bar.pages;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:Scroll {interactive:true}
            delegate:Btn {
                required property int modelData
                width:list.width-9;height:37;alignLeft:true;text:bar.shell.railName(modelData)
                checked:modelData===bar.shell.mode
                onClicked:{picker.close();bar.go(modelData)}
            }
        }
    }
}
