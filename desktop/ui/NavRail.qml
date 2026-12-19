import QtQuick
import QtQuick.Controls.Basic

// Left navigation rail. It replaces the old header tab strip. Home is fixed
// at the top; voice, room, library and opened module pages follow and can be
// reordered by dragging. Entries are not closed from here.
Rectangle {
    id:bar
    required property var shell
    readonly property var pages:shell.openTabs
    readonly property bool tight:height<440
    readonly property int gap:4
    readonly property int step:(tight?46:58)+gap
    readonly property bool overflow:pages.length*step-gap>Math.max(0,tools.y-rule.y-rule.height-12)
    property int dragTarget:-1
    color:Theme.side
    function limit(y){return Math.max(0,Math.min(y,track.contentHeight-track.height))}
    function reveal(){
        const index=pages.indexOf(shell.mode)
        if(index<0)return
        const top=index*step,bottom=top+step-gap
        track.contentY=limit(Math.min(top,Math.max(track.contentY,bottom-track.height)))
    }
    // An offline room opens the connect dialog, like the side panel's button.
    // Clicking the entry of the page already shown folds or unfolds the
    // channel column, like an activity bar.
    function go(page){
        const room=shell.room
        if(page===shell.mode&&!shell.settingsShown){shell.toggleChannels();return}
        if(page===shell.mode){shell.openPage(page);return}
        if(page===2&&!room.online&&!room.connecting&&shell.mode!==2)shell.connection()
        else shell.openPage(page)
    }
    readonly property bool talking:!!shell.talk.online&&shell.talk.all.some(u=>u.channel===shell.talk.channel&&u.talking&&!u.mute&&!u.deaf)
    readonly property var speakers:shell.talk.online?shell.talk.all.filter(u=>u.channel===shell.talk.channel&&u.talking).map(u=>u.name):[]
    function row(page){return shell.providers.find(p=>p.page===page)}
    onPagesChanged:Qt.callLater(reveal)
    onStepChanged:Qt.callLater(reveal)
    onHeightChanged:Qt.callLater(reveal)
    onVisibleChanged:if(visible)Qt.callLater(reveal)
    Connections {target:bar.shell;function onModeChanged(){Qt.callLater(bar.reveal)}}
    Rectangle {anchors.right:parent.right;width:1;height:parent.height;color:Theme.line}

    component Entry:RailEntry {
        property int page:-1
        tight:bar.tight;quiet:card.visible
        width:bar.width-1;height:bar.step-bar.gap
    }

    Entry {
        id:home;objectName:"homeTab";y:10;page:4;title:"首页";glyph:"home"
        selected:bar.shell.mode===4&&!bar.shell.settingsShown
        MouseArea {anchors.fill:parent;onClicked:bar.go(4)}
    }
    Rectangle {id:rule;y:home.y+home.height+7;width:40;height:1;anchors.horizontalCenter:parent.horizontalCenter;color:Theme.line}

    Flickable {
        id:track;objectName:"tabViewport";clip:true
        anchors {left:parent.left;right:parent.right;top:rule.bottom;topMargin:8;bottom:more.top;bottomMargin:4}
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
                title:bar.shell.pageName(page)
                glyph:page===0?"library":page===2?"film":page===3?(bar.talking?"talk":"chat"):Theme.bundledGlyph(provider?.glyph)
                tint:page===3&&bar.talking?Theme.green:selected?Theme.accent:Theme.dim
                readonly property bool live:page===3?!!bar.shell.talk.online:page===2?!!bar.shell.room.online:false
                onHoveredChanged:if(live){if(hovered)card.offer(tab);else card.later()}
                readonly property var service:page===0?desk.workspace:provider?.plugin
                readonly property string stage:service?.railActivity?.state||""
                logo:glyph?"":provider?.logo||String(service?.railIcon||service?.panel?.moduleIcon||"")
                selected:bar.shell.mode===page&&!bar.shell.settingsShown
                objectName:page===0?"libraryTab":page===2?"movieTab":page===3?"voiceTab":"addonTab-"+bar.shell.pageKey(page)
                y:index*bar.step
                Accessible.onPressAction:bar.go(page)
                Rectangle {
                    // Keep the status visible when the channel column is folded.
                    visible:tab.live||["running","busy","error"].includes(tab.stage)
                    width:9;height:9;radius:4.5;border.width:2;border.color:Theme.side
                    color:tab.stage==="error"?Theme.red:tab.stage==="busy"?(Theme.day?"#2271d2":"#67b1ff"):Theme.green
                    x:parent.width/2+6;y:bar.tight?(parent.height-22)/2-3:6
                }
                MouseArea {
                    id:hit;anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton
                    cursorShape:dragging?Qt.ClosedHandCursor:Qt.PointingHandCursor
                    property real origin
                    property bool dragging:false
                    onPressed:e=>{
                        origin=mapToItem(track,e.x,e.y).y
                        dragging=false
                        if(e.button===Qt.RightButton&&tab.live)card.show(tab)
                    }
                    onPositionChanged:e=>{
                        const y=mapToItem(track,e.x,e.y).y
                        if(!(pressedButtons&Qt.LeftButton)||(!dragging&&Math.abs(y-origin)<7))return
                        dragging=true
                        if(y<16||y>track.height-16)track.contentY=bar.limit(track.contentY+(y<16?-12:12))
                        const to=Math.max(0,Math.min(bar.pages.length-1,Math.floor((track.contentY+y)/bar.step)))
                        bar.dragTarget=to
                    }
                    onCanceled:{dragging=false;bar.dragTarget=-1}
                    onReleased:e=>{
                        const to=bar.dragTarget,dragged=dragging
                        dragging=false;bar.dragTarget=-1
                        if(dragged){if(to>=0)bar.shell.reorder(bar.pages,tab.index,to,false);return}
                        if(!containsMouse||e.button!==Qt.LeftButton)return
                        bar.go(tab.page)
                    }
                }
                Rectangle {
                    visible:bar.dragTarget===tab.index;x:12;width:parent.width-24;height:3;radius:1.5;color:Theme.accent
                    y:bar.dragTarget>=0&&bar.dragTarget<tab.index||!hit.dragging?-3:parent.height
                }
            }
        }
    }
    Btn {
        id:more;objectName:"tabListButton"
        visible:bar.overflow
        anchors.horizontalCenter:parent.horizontalCenter;anchors.bottom:tools.top;anchors.bottomMargin:visible?6:0
        width:44;height:visible?28:0;symbol:"more";size:16;tip:"所有已打开的页面"
        onClicked:{picker.open();list.positionViewAtIndex(Math.max(0,bar.pages.indexOf(bar.shell.mode)),ListView.Contain)}
    }
    Column {
        id:tools;width:parent.width-1;anchors.bottom:parent.bottom;anchors.bottomMargin:10;spacing:6
        Entry {
            id:settings;objectName:"settingsButton";title:"设置";glyph:"settings"
            selected:!!bar.shell.settingsShown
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
    }
    // Status card for a live voice or room entry: what it is connected to,
    // who is talking, and an exit that names the connection.
    Popup {
        id:card;objectName:"connectionCard"
        property int page:-1
        property var anchorItem:null
        readonly property bool movie:page===2
        readonly property bool viaChannel:!movie&&!!bar.shell.room.mumble&&!!bar.shell.room.online
        function offer(item){if(!visible){anchorItem=item;page=item.page;delay.restart()}else if(page===item.page)hide.stop();else show(item)}
        function show(item){delay.stop();anchorItem=item;page=item.page;y=Math.max(0,Math.min(bar.height-height,item.mapToItem(bar,0,0).y-6));open();hide.stop()}
        function later(){delay.stop();hide.restart()}
        x:bar.width+6;width:248;padding:14
        background:Card{}
        Timer {id:delay;interval:380;onTriggered:if(card.anchorItem?.hovered)card.show(card.anchorItem)}
        Timer {id:hide;interval:280;onTriggered:if(cardHover.hovered||card.anchorItem?.hovered)restart();else card.close()}
        contentItem:Column {
            spacing:6
            HoverHandler {id:cardHover}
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
                visible:!card.movie&&bar.speakers.length>0;width:parent.width;wrapMode:Text.Wrap
                font.pixelSize:Theme.textSmall;color:Theme.green
                text:"正在说话：" + bar.speakers.join("、")
            }
            Txt {
                visible:card.movie&&!!bar.shell.room.film;width:parent.width;elide:Text.ElideRight
                font.pixelSize:Theme.textSmall;text:"《"+(bar.shell.room.film||"")+"》"
            }
            Item {width:1;height:4}
            Btn {
                objectName:"cardLeave";width:parent.width;implicitHeight:Theme.controlRegular
                kind:"danger";symbol:"leave";size:15;pixels:Theme.textSmall
                text:card.movie?"退出观影房间":card.viaChannel?"关闭语音，保留同步":"退出语音"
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
                width:list.width-9;height:37;alignLeft:true;text:bar.shell.pageName(modelData)
                checked:modelData===bar.shell.mode
                onClicked:{picker.close();bar.go(modelData)}
            }
        }
    }
}
