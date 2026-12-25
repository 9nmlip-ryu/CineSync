import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
Rectangle {
    id: rail
    property bool directory:false
    readonly property bool useCards:!directory&&!!(shell.hasVoice||shell.hasSync)
    readonly property bool cardsVisible:useCards&&visible&&shell.channelsShown
    readonly property alias cardSlot:slot
    // Cards and list change places sideways: the old one steps out first.
    property real age:230
    NumberAnimation {id:swapMove;target:rail;property:"age";from:0;to:230;duration:230}
    onDirectoryChanged:{
        if(visible&&shell.initialized&&!Theme.still&&!shell.viewChanging)swapMove.restart()
        else{swapMove.stop();age=230}
    }
    readonly property bool parting:age<95
    readonly property real partShare:{const x=1-Math.min(1,age/95);return x*x*(3-2*x)}
    readonly property real comeShare:1-Math.pow(1-Math.max(0,Math.min(1,(age-45)/185)),3)
    readonly property int way:directory?1:-1
    function slideX(leaving){return leaving?-way*12*Math.min(1,age/95):way*18*(1-comeShare)}
    // Two pages of cards: voice and film, then the modules of the home page. The wheel
    // turns them, or the two dots that come up in the left margin.
    // The library brings a list of its own. It fills this page beside the page of the
    // library. Beside the other ones the modules take turns: one is open, the rest are rows.
    function hasList(e){return e?.page===0&&!!e.provider?.sideList}
    readonly property var entries:useCards?(shell.homeEntries||[]).filter(e=>hasList(e)||e.card&&shell.homeShows(e.key)):[]
    readonly property int modules:entries.length
    readonly property var library:entries.find(hasList)||null
    readonly property bool filled:!!library&&!!shell.besideLibrary
    property string opened:desk.preferenceText("layout/sideOpen")||"addon:library"
    function unfold(key){opened=key;desk.navigation("sideOpen",key)}
    function foldAway(key){unfold(entries.find(e=>e.key!==key)?.key||"-")}
    readonly property bool listSeen:!!library&&cardsVisible&&leaf===1
    function placeOf(key){
        const n=modules,i=entries.findIndex(e=>e.key===key),H=second.height,equal=cellSlot.one
        if(i<0)return {y:0,h:equal,shut:false,gone:true}
        if(!library)return {y:i*(equal+14),h:equal,shut:false,gone:false}
        if(filled)return key===library.key?{y:0,h:H,shut:false,gone:false}:{y:H+14,h:64,shut:true,gone:true}
        const at=entries.findIndex(e=>e.key===opened),large=Math.max(320,H-(n-1)*78)
        return {y:i*78+(at>=0&&i>at?large-64:0),h:i===at?large:64,shut:i!==at,gone:false}
    }
    readonly property real spread:!library?modules*(cellSlot.one+14)-14:filled?second.height:entries.reduce((s,e)=>{const p=placeOf(e.key);return Math.max(s,p.y+p.h)},0)
    readonly property bool paged:modules>0
    readonly property real leafHeight:height-(foot.tools?foot.height:0)
    property int leaf:0
    property real turn:leaf
    Behavior on turn {id:turning;enabled:!Theme.still&&rail.visible&&rail.shell.initialized!==false&&!rail.jumping;NumberAnimation {duration:380;easing.type:Easing.BezierSpline;easing.bezierCurve:[.3,0,.1,1,1,1]}}
    property bool jumping:false
    onPagedChanged:if(!paged)turnTo(0,true)
    function turnTo(n,atOnce){jumping=!!atOnce;leaf=paged?n:0;jumping=false}
    // A list under the pointer scrolls first. At its end the wheel has to rest for a
    // moment before the page turns. A step the lists did not take arrives at `last`.
    QtObject {
        id:wheel
        property bool open:false        // a step has been seen and nobody refused it yet
        property double heldUntil:0
        property bool inList:false
        property real sum:0
        function came(){
            const now=Date.now()
            if(open){heldUntil=now+350;inList=true}
            open=true
        }
        function refused(event){
            open=false
            const now=Date.now(),dy=event.pixelDelta.y||event.angleDelta.y
            if(!rail.paged||rail.directory||event.modifiers&Qt.ControlModifier||!dy)return
            if(now<heldUntil){if(inList)heldUntil=Math.max(heldUntil,now+120);return}
            inList=false
            sum=Math.sign(sum)===Math.sign(dy)?sum+dy:dy
            if(Math.abs(sum)<24)return
            const down=sum<0;sum=0
            if(down===!rail.leaf){heldUntil=now+450;rail.turnTo(down?1:0)}
        }
    }
    WheelHandler {acceptedDevices:PointerDevice.Mouse|PointerDevice.TouchPad;enabled:rail.useCards;onWheel:event=>wheel.refused(event)}
    Item {
        anchors.fill:parent;z:30;visible:rail.useCards
        WheelHandler {acceptedDevices:PointerDevice.Mouse|PointerDevice.TouchPad;blocking:false;onWheel:wheel.came()}
    }
    Item {
        id:leaves;width:parent.width;height:rail.leafHeight;clip:rail.turn>0||second.contentHeight>second.height
        visible:rail.useCards||rail.directory&&rail.parting;enabled:rail.useCards
        opacity:rail.directory?rail.partShare:rail.comeShare
        transform:Translate {x:rail.slideX(rail.directory)}
        readonly property int edge:rail.width<260?7:11
        // Alike at both sides. The dots stand in the left one.
        readonly property int margin:rail.width<260?12:15
        Flickable {
            id:stack;objectName:"channelCards"
            x:leaves.margin;y:leaves.edge-rail.turn*rail.leafHeight
            width:leaves.width-2*x+(x>12?1:0);height:leaves.height-2*leaves.edge+(foot.tools?6:0)
            visible:rail.turn<1;enabled:rail.leaf===0;boundsBehavior:Flickable.StopAtBounds
            contentHeight:Math.max(height,slot.childrenRect.height);clip:contentHeight>height
            ScrollBar.vertical:Scroll {}
            Item {
                id:slot;width:stack.width;height:stack.height
                readonly property real scroll:stack.contentY
                readonly property real edgeX:stack.x
                readonly property real edgeY:leaves.edge
                readonly property real turn:rail.turn
                readonly property real leafHeight:rail.leafHeight
                readonly property Item modules:rail.paged?cellSlot:null
                function placeOf(key){return rail.placeOf(key)}
                function unfold(key){rail.unfold(key)}
                function foldAway(key){rail.foldAway(key)}
                readonly property bool listed:!!rail.library
                function turnTo(n){rail.turnTo(n,true)}
            }
        }
        Flickable {
            id:second;objectName:"moduleCards"
            x:stack.x;y:leaves.edge+(1-rail.turn)*rail.leafHeight;width:stack.width;height:stack.height
            visible:rail.paged&&rail.turn>0;enabled:rail.leaf===1;boundsBehavior:Flickable.StopAtBounds
            contentHeight:Math.max(height,rail.spread);clip:contentHeight>height
            ScrollBar.vertical:Scroll {}
            Item {
                id:cellSlot;width:second.width;height:second.contentHeight
                readonly property real one:Math.max(210,(second.height-14*(Math.max(2,rail.modules)-1))/Math.max(2,rail.modules))
                Rectangle {
                    id:shelfCard;objectName:"libraryCard"
                    readonly property var spot:rail.library?rail.placeOf(rail.library.key):({y:0,h:64,shut:true})
                    visible:!!rail.library;width:parent.width;y:spot.y;height:spot.h
                    color:Theme.sheet;radius:18;border.color:Theme.line;clip:true
                    // The card of the home page hands over to the list on the last part of its way.
                    opacity:Math.max(0,Math.min(1,((rail.shell.homeShare??1)-.6)/.35))
                    Behavior on y {enabled:!Theme.still&&second.visible;NumberAnimation {duration:380;easing.type:Easing.OutCubic}}
                    Behavior on height {enabled:!Theme.still&&second.visible;NumberAnimation {duration:380;easing.type:Easing.OutCubic}}
                    Loader {
                        id:shelfList;anchors.fill:parent
                        source:rail.library?.provider.sideList||""
                        Binding {target:shelfList.item;property:"provider";value:rail.library?.provider??null}
                        Binding {target:shelfList.item;property:"folded";value:shelfCard.spot.shut}
                        Binding {target:shelfList.item;property:"onPage";value:rail.filled}
                        Binding {target:shelfList.item;property:"quiet";value:!!rail.shell.compact||rail.shell.mode===2&&!rail.shell.settingsShown}
                        Binding {target:shelfList.item;property:"awake";value:rail.cardsVisible&&rail.leaf===1}
                        Connections {
                            target:shelfList.item;ignoreUnknownSignals:true
                            function onOpen(id){rail.shell.openWork(id)}
                            function onSection(){rail.shell.openPage(1);rail.shell.shutOver()}
                            function onFold(on){if(on)rail.foldAway(rail.library.key);else rail.unfold(rail.library.key)}
                        }
                    }
                }
            }
        }
        Column {
            id:dots;objectName:"sidePages";x:Math.round((stack.x-width)/2);anchors.verticalCenter:parent.verticalCenter
            visible:rail.paged&&!rail.directory
            // Only when they are of use. The cards never move for them.
            readonly property bool wanted:nearDots.hovered||turning.running||rail.leaf>0||pageDots.count>0&&(pageDots.itemAt(0).visualFocus||pageDots.itemAt(1).visualFocus)
            opacity:wanted&&!rail.shell.pageMoving?1:0
            // They stay a moment longer than the pointer.
            Behavior on opacity {
                enabled:!Theme.still
                SequentialAnimation {
                    PauseAnimation {duration:dots.wanted||rail.shell.pageMoving?0:500}
                    NumberAnimation {duration:200}
                }
            }
            HoverHandler {id:nearDots;target:null;parent:leaves}
            Repeater {
                id:pageDots;model:["语音和观影","模组"]
                AbstractButton {
                    id:dot
                    required property int index
                    required property string modelData
                    readonly property bool now:rail.leaf===index
                    // Something new stands on the page that is turned away.
                    readonly property bool news:!index&&!now&&(rail.talk.unread>0||rail.shell.news?.roomNews.count>0)
                    objectName:"sidePage"+index;width:11;height:20;hoverEnabled:true
                    Accessible.name:modelData;Accessible.checked:now
                    ToolTip.visible:hovered;ToolTip.delay:650;ToolTip.text:modelData
                    onClicked:rail.turnTo(index)
                    HoverHandler {cursorShape:Qt.PointingHandCursor}
                    background:Rectangle {visible:dot.visualFocus;radius:5;color:"transparent";border.color:Theme.accent}
                    contentItem:Item {
                        Rectangle {
                            anchors.centerIn:parent;width:5;height:dot.now?18:5;radius:2.5
                            color:dot.news?Theme.brand:dot.now&&nearDots.hovered?Theme.ink:dot.now||nearDots.hovered?Theme.bareDim:Theme.bareOff
                            opacity:dot.news||nearDots.hovered?1:dot.now?.8:.75
                            Behavior on height {enabled:!Theme.still;NumberAnimation {duration:200;easing.type:Easing.OutCubic}}
                            Behavior on color {ColorAnimation {duration:Theme.fast}}
                        }
                    }
                }
            }
        }
    }
    function focusSearch(){
        directory=true
        if(search.visible){search.forceActiveFocus();search.selectAll()}
        else focusDelay.restart()
    }
    Timer {id:focusDelay;interval:260;onTriggered:if(search.visible){search.forceActiveFocus();search.selectAll()}}
    required property var shell
    readonly property var talk:shell.talk
    readonly property var room:shell.room
    readonly property bool connected:talk.online||room.online
    // Folding every card brings the list of channels up below them.
    readonly property bool treeBelow:useCards&&shell.cardsFolded&&talk.online
    readonly property bool both:shell.hasVoice&&shell.hasSync&&!treeBelow
    readonly property bool treeShut:!treeBelow&&!!shell.voiceFold
    readonly property int available:sections.height-(both?16:0)
    property bool serverFold:false
    property var hiddenChannels:({})
    property bool revealFiltered:false
    property string profile:""
    property int selectedChannel:-1
    readonly property var channelInfo:talk.channels.find(c=>c.id===selectedChannel)||({})
    function roomAction(op){
        if(channelInfo.id!==undefined)voice.action(op,channelInfo.id)
    }
    Later {
        id:channelMenu;owner:rail
        ActionMenu {
            objectName:"voiceChannelMenu"
            MenuItem {text:rail.channelInfo.listening?"停止监听":"监听频道"
                enabled:!!rail.channelInfo.listening||(rail.talk.canListen&&rail.selectedChannel!==rail.talk.channel)
                onTriggered:rail.roomAction("listen")}
            MenuItem {text:"监听音量…";enabled:!!rail.channelInfo.listening;onTriggered:levelPopup.need().open()}
            MenuItem {text:"频道详情与管理…";onTriggered:rail.roomAction("channel")}
            MenuItem {text:"复制频道链接";onTriggered:rail.roomAction("link")}
            MenuItem {text:rail.channelInfo.pinned?"取消置顶":"同级置顶";onTriggered:rail.roomAction("pin")}
            MenuItem {
                text:rail.channelInfo.hidden?"取消隐藏":"隐藏频道"
                enabled:rail.selectedChannel!==rail.talk.channel&&!rail.channelInfo.listening
                onTriggered:rail.roomAction("hide")
            }
            MenuItem {text:"切换到频道喊话";enabled:!rail.talk.guard;onTriggered:{rail.roomAction("shout");rail.shell.openPage(3)}}
            MenuItem {text:"加入频道";enabled:!rail.talk.guard;onTriggered:{voice.changeChannel(rail.selectedChannel);voice.privateChat(-1);rail.shell.openPage(3)}}
        }
    }
    Later {
        id:levelPopup;owner:rail
        Popup {
            id:level
            parent:Overlay.overlay;anchors.centerIn:parent
            modal:true;width:320;padding:18
            background:Rectangle {color:Theme.card;radius:12;border.color:Theme.edge}
            onOpened:listenBar.value=rail.channelInfo.factor||0
            contentItem:ColumnLayout {
                Txt {text:"监听音量 · "+(rail.channelInfo.name||"");Layout.fillWidth:true}
                RowLayout {
                    RangeBar {id:listenBar;Layout.fillWidth:true;from:0;to:200;stepSize:1}
                    Txt {text:Math.round(listenBar.value)+"%"}
                }
                Btn {Layout.fillWidth:true;text:"完成";kind:"primary"
                    onClicked:{voice.action("factor",rail.selectedChannel,String(Math.round(listenBar.value)));level.close()}}
            }
        }
    }
    property real ground:1
    color:Qt.rgba(Theme.veil.r,Theme.veil.g,Theme.veil.b,Theme.veil.a*ground)
    function fold(chat){
        if(chat){
            shell.voiceFold=!shell.voiceFold
            desk.preference("voiceFold",shell.voiceFold)
            if(!shell.voiceFold&&talk.online&&!shell.compact)shell.openPage(3)
        }else{
            shell.roomFold=!shell.roomFold
            desk.preference("roomFold",shell.roomFold)
            if(!shell.roomFold&&room.online&&!shell.compact)shell.openPage(2)
        }
    }
    // Construct the animation with the section. A deferred Behavior can otherwise
    // instantiate its animation for the first time inside the button release.
    component FoldMotion:NumberAnimation {
        id:motion
        required property real goal
        property real value:goal
        property bool immediate:false
        property bool ready:false
        target:motion;property:"value";easing.type:Easing.OutCubic
        Component.onCompleted:{value=goal;ready=true}
        onGoalChanged:{
            if(!ready)return
            stop()
            if(immediate)value=goal
            else {to=goal;start()}
        }
    }
    component Section:RowLayout {
        id:section
        property bool chat:false
        readonly property bool closed:chat?rail.shell.voiceFold:rail.shell.roomFold
        height:36;spacing:4
        Btn {
            id:heading
            objectName:section.chat?"voiceSection":"movieSection"
            Layout.fillWidth:true;implicitHeight:36;alignLeft:true
            readonly property string title:section.chat?"语音频道"+(rail.talk.unread?"  ("+rail.talk.unread+")":""):"同步观影"
            Accessible.name:title
            onClicked:rail.fold(section.chat)
            Txt {
                x:28;width:parent.width-34;anchors.verticalCenter:parent.verticalCenter;elide:Text.ElideRight
                text:heading.title;font.pixelSize:Theme.textSubtitle;font.bold:true
            }
            Icon {
                objectName:section.chat?"voiceFoldArrow":"movieFoldArrow"
                name:"right";size:14;tint:Theme.dim;x:8;anchors.verticalCenter:parent.verticalCenter
                rotation:arrow.value
                FoldMotion {id:arrow;goal:section.closed?0:90;duration:Theme.motion}
            }
        }
        Btn {
            visible:!section.closed;symbol:section.chat?"plus":"network";size:17
            implicitWidth:34;implicitHeight:34;ink:Theme.dim
            tip:section.chat?"添加语音服务器":"影厅与连接"
            onClicked:{
                if(section.chat)desk.shellOptions("addServer")
                else rail.shell.connection()
            }
            TapHandler {acceptedButtons:Qt.RightButton;onTapped:if(section.chat)voice.options("servers");else desk.roomMenu("server")}
        }
    }
    function tree(){
        let list=[],seen={},people={},children={},bySession=new Map()
        for(let u of talk.all){if(!people[u.channel])people[u.channel]=[];people[u.channel].push(u);bySession.set(u.id,u)}
        const channels=talk.channels
        const query=search.text.trim().toLowerCase()
        const matched=new Set(),byId=new Map(channels.map(c=>[c.id,c]))
        if(query)for(let c of channels){
            if(!c.name.toLowerCase().includes(query)&&!(people[c.id]||[]).some(u=>(u.name+u.note).toLowerCase().includes(query)))continue
            let node=c
            while(node&&!matched.has(node.id)){matched.add(node.id);node=byId.get(node.parent)}
        }
        const ids=new Set(channels.map(c=>c.id))
        for(let c of channels){
            if(!children[c.parent])children[c.parent]=[]
            children[c.parent].push(c)
        }
        function branch(c,level){
            if(seen[c.id]||level>48||(query&&!matched.has(c.id)))return
            seen[c.id]=true
            if(!query&&!revealFiltered&&c.hidden&&c.id!==talk.channel&&!c.listening){
                for(let sub of children[c.id]||[])branch(sub,level)
                return
            }
            list.push({channel:true,id:c.id,listening:c.listening,name:(c.pinned?"★ ":"")+(c.listening?"监听中 · ":"")+c.name+(c.temporary?" · 临时":"")+(c.linked?" · 关联":"")+(c.allowed?"":" · 受限")+(c.max?"  "+c.count+"/"+c.max:""),level:level,badge:c.id===talk.channel?talk.channelBadge:0})
            if(!query&&hiddenChannels[c.id])return
            for(let u of people[c.id]||[])list.push(Object.assign({},u,{level:level+1,person:true,channel:false}))
            for(let l of c.listeners){
                const p=bySession.get(l.id)
                list.push({level:level+1,listener:true,roomId:c.id,person:true,id:l.id,name:"旁听 · "+l.name,
                           avatar:p?.avatar||"",avatarText:Theme.avatarText(p||l,talk)})
            }
            for(let sub of children[c.id]||[])branch(sub,level+1)
        }
        if(talk.online){
            list.push({active:true,name:talk.title,level:0})
            if(!serverFold||query)for(let c of channels)if(!ids.has(c.parent)||c.parent===c.id)branch(c,1)
        }
        for(let p of voice.profiles){
            if(talk.online&&p.address===talk.host&&p.port===talk.port)continue
            list.push({profile:p.id,name:p.title,level:0})
        }
        for(const row of list){
            row.key=row.active?"active":row.channel?"channel:"+row.id:
                row.listener?"listener:"+row.roomId+":"+row.id:
                row.person?"member:"+row.id+":"+row.serial:"profile:"+row.profile
        }
        return list
    }
    Later {
        id:serverMenu;owner:rail
        ActionMenu {
            MenuItem {text:"连接";onTriggered:voice.server("join",rail.profile)}
            MenuItem {text:"编辑服务器";onTriggered:voice.server("edit",rail.profile)}
            MenuItem {text:"身份与证书";onTriggered:voice.server("identity",rail.profile)}
            MenuItem {visible:Qt.platform.os==="windows";text:"从 Mumble 导入…";onTriggered:voice.importMumble()}
            MenuItem {text:"移除";onTriggered:voice.server("remove",rail.profile)}
        }
    }
    Item {
        id:sections;visible:!rail.useCards||rail.treeBelow||!rail.directory&&rail.parting
        readonly property bool leaving:!rail.directory&&!rail.treeBelow
        opacity:leaving?rail.partShare:rail.comeShare*(rail.treeBelow?rail.shell.foldShare:1)
        transform:Translate {x:rail.slideX(sections.leaving);y:rail.treeBelow?-rail.turn*rail.leafHeight:0}
        enabled:!rail.treeBelow||rail.leaf===0
        anchors {top:parent.top;topMargin:rail.treeBelow?rail.shell.cardsEnd+24:10;left:parent.left;right:parent.right;margins:12;bottom:foot.top;bottomMargin:3}
        Item {
            id:voices
            width:parent.width;visible:rail.shell.hasVoice;clip:true
            height:sectionSize.value
            FoldMotion {
                id:sectionSize
                goal:!rail.shell.hasVoice?0:rail.treeShut?36:!rail.both?rail.available:rail.shell.roomFold?rail.available-36:
                     Math.max(84,Math.min(rail.available-(rail.room.online?96:88),rail.available*rail.shell.split))
                immediate:divider.pressed
                duration:Theme.layoutMotion
            }
            Section {id:voiceHeading;width:parent.width;chat:true;visible:!rail.treeBelow;height:visible?36:0}
            Field {
                id:search;objectName:"voiceTreeSearch";anchors.top:voiceHeading.bottom;width:parent.width-(showHidden.visible?45:0)
                visible:rail.talk.online&&!rail.treeShut&&voices.height>136
                height:visible?32:0;placeholderText:"查找频道或成员"
                onVisibleChanged:if(!visible)clear()
            }
            Btn {
                id:showHidden;anchors.right:parent.right;anchors.top:search.top;width:44;height:32
                visible:search.visible&&rail.talk.channels.some(c=>c.hidden)
                text:rail.revealFiltered?"收起":"全部";pixels:Theme.textCaption
                onClicked:rail.revealFiltered=!rail.revealFiltered
            }
            ListView {
                id:treeView;objectName:"voiceTree"
                anchors {top:search.bottom;topMargin:7;bottom:parent.bottom;left:parent.left;right:parent.right}
                visible:!rail.treeShut;clip:true
                // Never replace the ListView model on a ping or a speaking change.
                // Only structural edits touch the keys, preserving delegates and the viewport.
                model:StableRows {id:treeKeys;entries:rail.tree();keyField:"key"}
                // When each row joined the list. Rows that only scroll into view
                // are there at once.
                property var births:new Map()
                property double shownAt:Date.now()
                onVisibleChanged:if(visible)shownAt=Date.now()
                function fresh(key){return !Theme.still&&Date.now()-Math.max(shownAt,births.get(key)||0)<250}
                Connections {
                    target:treeKeys
                    function onRowsInserted(parent,first,last){
                        const now=Date.now()
                        for(let i=first;i<=last;i++)treeView.births.set(treeKeys.get(i).rowKey,now)
                    }
                    function onRowsAboutToBeRemoved(parent,first,last){
                        for(let i=first;i<=last;i++)treeView.births.delete(treeKeys.get(i).rowKey)
                    }
                }
                ScrollBar.vertical:Scroll {interactive:true}
                delegate:Rectangle {
                    required property string rowKey
                    required property int index
                    property bool arriving:false
                    Component.onCompleted:arriving=treeView.fresh(rowKey)
                    SequentialAnimation on opacity {
                        running:arriving
                        PropertyAction {value:0}
                        PauseAnimation {duration:Math.max(0,Math.min(9,index))*45}
                        NumberAnimation {from:0;to:1;duration:230}
                    }
                    NumberAnimation on scale {running:arriving;from:row.person?.65:1;to:1;duration:430;easing.type:Easing.OutBack}
                    readonly property var row:treeKeys.byKey[rowKey]||{level:0,name:""}
                    objectName:row.channel?"voiceChannelRow"+row.id:row.person?"voiceMemberRow"+row.id:""
                    readonly property bool current:!!row.channel&&row.id===rail.talk.channel
                    width:treeView.width;height:row.person?32:row.active?30:34;radius:Theme.cornerControl
                    color:current?Theme.selected:mouse.containsMouse?Theme.hover:"transparent"
                    RowLayout {
                        anchors.fill:parent;anchors.leftMargin:Math.min(90,row.level*15)
                        anchors.rightMargin:6;spacing:6
                        Icon {
                            visible:!row.person;name:row.active?(rail.serverFold?"right":"down"):row.channel&&!rail.hiddenChannels[row.id]?"down":"right"
                            size:13;tint:Theme.dim;Layout.preferredWidth:15
                        }
                        Icon {visible:!!row.channel;name:"speaker";size:18;tint:current?Theme.accent:Theme.dim}
                        Rectangle {visible:!!row.active||!!row.profile;implicitWidth:8;implicitHeight:8;radius:4;color:row.active?Theme.green:Theme.dim}
                        Item {visible:!!row.person;implicitWidth:15}
                        Rectangle {
                            visible:!!row.person;implicitWidth:22;implicitHeight:22;radius:11
                            color:Theme.avatarColor(row,rail.talk)
                            Txt {anchors.centerIn:parent;text:Theme.avatarText(row,rail.talk);color:"#eef2f6";font.pixelSize:text.length>1?9:Theme.textCaption}
                            Image {anchors.fill:parent;visible:status===Image.Ready;source:row.avatar?"data:image/jpeg;base64,"+row.avatar:"";fillMode:Image.PreserveAspectCrop;sourceSize.width:44;sourceSize.height:44}
                        }
                        Txt {text:(row.recording?"录音 · ":"")+(row.directed?"定向 · ":"")+(row.priority?"优先 · ":"")+(row.friendMark?"★ ":"")+(row.muted?"静音 · ":"")+(row.note||row.name)+(row.badge?"  ("+row.badge+")":"");Layout.fillWidth:true;elide:Text.ElideRight
                            font.pixelSize:row.person||row.active?Theme.textSmall:Theme.textBody;font.bold:!!row.active
                            color:row.talking?Theme.green:current?Theme.accent:row.profile?Theme.dim:Theme.ink}
                        Txt {
                            visible:!!row.active;text:(rail.talk.udp?"UDP":"TCP")+" · "+Math.max(0,rail.talk.rtt||0)+" ms"
                            font.pixelSize:Theme.textCaption;color:Theme.dim
                        }
                        Icon {visible:!!row.channel&&row.id!==rail.talk.channel&&rail.talk.canListen;name:"head";size:18;tint:row.listening?Theme.green:Theme.dim}
                        Icon {visible:!!row.person&&(!!row.deaf||!!row.mute);size:16
                            name:row.deaf?"deaf":"mute";tint:Theme.dim}
                        Item {
                            id:wave
                            objectName:row.person?"speakerWave"+row.id:""
                            visible:!!row.person&&!!row.talking&&!row.deaf&&!row.mute&&!row.muted
                            implicitWidth:24;implicitHeight:24
                            property var levels:[0,0,row.amplitude||0,0,0]
                            Component.onCompleted:if(visible&&row.amplitude)fade.restart()
                            function sample(value){
                                levels=[levels[1],levels[2],levels[3],levels[4],Math.min(100,value)]
                                fade.restart()
                            }
                            onVisibleChanged:{
                                if(!visible){fade.stop();levels=[0,0,0,0,0]}
                                else if(row.amplitude)sample(row.amplitude)
                            }
                            Timer {id:fade;interval:155;onTriggered:wave.levels=[0,0,0,0,0]}
                            Connections {
                                target:wave.visible&&wave.Window.visibility!==Window.Minimized&&wave.Window.visibility!==Window.Hidden?voice:null
                                function onSpeakerLevel(session,strength){if(row.id===session)wave.sample(strength)}
                                function onMeter(){if(row.id===rail.talk.session)wave.sample(Math.sqrt(voice.inputLevel)*10)}
                            }
                            Repeater {
                                model:wave.visible?5:0
                                Rectangle {
                                    required property int index
                                    anchors.verticalCenter:parent.verticalCenter
                                    x:1+index*5;width:3;radius:1.5;color:Theme.green
                                    height:3+wave.levels[index]*(.20-.035*Math.abs(index-2))
                                    Behavior on height {NumberAnimation{duration:92;easing.type:Easing.OutCubic}}
                                }
                            }
                        }
                    }
                    MouseArea {
                        id:mouse;anchors.fill:parent;hoverEnabled:true;acceptedButtons:Qt.LeftButton|Qt.RightButton
                        cursorShape:Qt.PointingHandCursor
                        onClicked:m=>{
                            if(m.button===Qt.RightButton){
                                if(row.person&&row.id===rail.talk.session)rail.shell.preferences(3)
                                else if(row.person)rail.shell.memberMenu(row.id)
                                else if(row.channel){rail.selectedChannel=row.id;voice.action("permissions",row.id);channelMenu.need().popup()}
                                else if(row.profile){rail.profile=row.profile;serverMenu.need().popup()}
                                else voice.options("servers")
                            }else if(row.channel&&row.id!==rail.talk.channel&&rail.talk.canListen&&m.x>width-35)voice.action("listen",row.id)
                            else if(row.active)rail.serverFold=!rail.serverFold
                            else if(row.channel&&m.x<row.level*15+20){
                                let next=Object.assign({},rail.hiddenChannels)
                                next[row.id]=!next[row.id];rail.hiddenChannels=next
                            }else if(row.channel&&row.id===rail.talk.channel){voice.privateChat(-1);rail.shell.openPage(3)}
                        }
                        onDoubleClicked:m=>{
                            if(m.button!==Qt.LeftButton)return
                            if(row.active)rail.shell.openPage(3)
                            else if(row.profile)voice.server("join",row.profile)
                            else if(row.person&&row.id!==rail.talk.session)rail.shell.openTalk("private",row.id)
                            else if(row.person)rail.shell.openPage(3)
                            else if(row.channel&&(!rail.talk.canListen||m.x<=width-35)){voice.changeChannel(row.id);voice.privateChat(-1);rail.shell.openPage(3)}
                        }
                    }
                }
            }
            // No server yet: one clear start in the middle of the empty column.
            Column {
                visible:!rail.shell.voiceFold&&!rail.talk.online&&!treeView.count
                anchors.top:voiceHeading.bottom;anchors.topMargin:Math.max(8,(voices.height-voiceHeading.height-height)/2-24)
                width:parent.width;spacing:12
                Icon {name:"talk";size:28;tint:Theme.dim;anchors.horizontalCenter:parent.horizontalCenter;visible:!rail.talk.busy}
                LoadingMark {objectName:"sideVoiceWaiting";side:34;running:rail.talk.busy;anchors.horizontalCenter:parent.horizontalCenter}
                Btn {
                    anchors.horizontalCenter:parent.horizontalCenter
                    kind:rail.talk.busy?"flat":"primary";symbol:rail.talk.busy?"":"plus";size:16;pixels:Theme.textSmall
                    text:rail.talk.busy?"连接中…":"添加语音服务器"
                    onClicked:if(rail.talk.busy)rail.shell.openPage(3);else desk.shellOptions("addServer")
                }
            }
        }
        Split {
            id:divider;objectName:"sectionDivider";y:voices.height;width:parent.width;height:rail.both?16:0
            enabled:rail.both&&!rail.shell.voiceFold&&!rail.shell.roomFold
            visible:enabled
            onMoved:delta=>rail.shell.split=Math.max(.12,Math.min(.88,(voices.height+delta)/rail.available))
            onFinished:desk.layoutValue("split",Math.round(rail.shell.split*100))
            onReset:{rail.shell.split=2/3;desk.layoutValue("split",67)}
        }
        Column {
            y:divider.y+divider.height;width:parent.width;spacing:8;visible:rail.shell.hasSync&&!rail.treeBelow
            Section {width:parent.width}
            Btn {
                id:roomCard;objectName:"roomCard"
                visible:!rail.shell.roomFold;width:parent.width
                readonly property bool live:rail.room.online
                readonly property string title:live?(rail.room.demo?"周末放映室":"影厅"):rail.room.connecting?"正在连接…":"创建或加入影厅"
                implicitHeight:live?52:44;rounding:12
                kind:live?"outline":"normal";ink:live?Theme.accent:Theme.dim
                fill:live?Theme.selected:"transparent"
                Accessible.name:title
                onClicked:if(live)rail.shell.openPage(2);else rail.shell.connection()
                TapHandler {acceptedButtons:Qt.RightButton;onTapped:if(rail.room.online)desk.roomMenu("tools");else desk.roomMenu("server")}
                Row {
                    visible:!roomCard.live;anchors.centerIn:parent;spacing:8*reaching.strength
                    LoadingMark {id:reaching;objectName:"sideRoomWaiting";side:22;running:!!rail.room.connecting&&!roomCard.live;anchors.verticalCenter:parent.verticalCenter}
                    Txt {text:roomCard.title;font.pixelSize:Theme.textBody;color:Theme.dim;anchors.verticalCenter:parent.verticalCenter}
                }
                RowLayout {
                    visible:roomCard.live;anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:12;spacing:10
                    Icon {name:"film";size:20;tint:Theme.accent}
                    Column {
                        Layout.fillWidth:true;spacing:1
                        Txt {width:parent.width;text:roomCard.title;font.pixelSize:Theme.textBody;font.bold:true;color:Theme.accent;elide:Text.ElideRight}
                        Txt {
                            width:parent.width;elide:Text.ElideRight;font.pixelSize:Theme.textCaption;color:Theme.dim
                            text:rail.room.film?rail.room.film+(rail.room.ep?" · "+rail.room.ep:""):(webPlayer.selected?"浏览器":(Qt.platform.os==="osx"?"本地播放":"PotPlayer"))
                        }
                    }
                    Txt {text:rail.room.members.length+" / 8";font.pixelSize:Theme.textCaption;color:Theme.dim}
                }
            }
        }
    }
    // One row per live connection, each with its own exit that names it.
    component Link:RowLayout {
        id:link
        property bool movie:false
        readonly property bool viaChannel:!movie&&rail.room.online&&!!rail.room.mumble
        width:parent.width;height:46;spacing:10
        Rectangle {
            implicitWidth:30;implicitHeight:30;radius:9;color:Theme.greenSoft
            Icon {anchors.centerIn:parent;name:link.movie?"film":"talk";size:17;tint:Theme.green}
        }
        Column {
            Layout.fillWidth:true;spacing:1
            Txt {
                width:parent.width;elide:Text.ElideRight;font.pixelSize:Theme.textSmall;font.bold:true
                text:link.movie?"观影 · "+(rail.room.demo?"周末放映室":"影厅"):"语音 · "+(rail.talk.room||rail.talk.title||"")
            }
            Txt {
                width:parent.width;elide:Text.ElideRight;font.pixelSize:Theme.textCaption;color:Theme.dim
                text:link.movie?rail.room.members.length+" / 8 人 · "+(rail.room.route||"")+" · "+Math.max(0,rail.room.rtt||0)+" ms"
                    :(rail.talk.title||rail.talk.host||"")+" · "+Math.max(0,rail.talk.rtt||0)+" ms"
            }
        }
        Btn {
            objectName:link.movie?"leaveRoom":"leaveVoice"
            readonly property bool ending:link.movie&&!!rail.room.host&&rail.room.members.length>1
            text:ending?"结束影厅":link.viaChannel?"关闭语音":"退出";pixels:Theme.textCaption;ink:Theme.red
            implicitHeight:28;implicitWidth:link.viaChannel||ending?72:48;rounding:8
            tip:ending?"结束所有成员的同步":link.movie?"退出影厅":link.viaChannel?"关闭语音，保留同步":"退出语音"
            onClicked:{
                if(link.movie)desk.roomMenu("leave")
                else if(link.viaChannel)voice.setAudioEnabled(false)
                else voice.leave()
            }
        }
    }
    Item {
        id:foot;visible:!rail.useCards||tools
        readonly property int links:rail.treeBelow||rail.useCards&&tools?0:(rail.talk.online?1:0)+(rail.room.online?1:0)
        readonly property bool tools:!rail.shell.navSize
        height:(links?10+links*46:0)+(tools?46:0)+(links||tools?6:0)
        anchors.bottom:parent.bottom;width:parent.width
        Rectangle {visible:foot.height>0;width:parent.width;height:1;color:Theme.line}
        Column {
            x:12;y:6;width:parent.width-22
            Link {visible:rail.talk.online&&!rail.useCards}
            Rectangle {visible:rail.talk.online&&rail.room.online&&!rail.useCards;width:parent.width;height:1;color:Theme.line}
            Link {visible:rail.room.online&&!rail.useCards;movie:true}
            // Side panel only window: no navigation rail, so mic, headphone
            // and settings stay here.
            RowLayout {
                visible:foot.tools;width:parent.width;height:46;spacing:4
                Txt {Layout.fillWidth:true;elide:Text.ElideRight;text:rail.talk.online?rail.talk.nick:rail.room.online?rail.room.nickname:rail.shell.nickname||"还没有名字"}
                Btn {objectName:"panelDirectory";symbol:rail.directory?"layout":"users";tip:rail.directory?"返回频道卡片":"频道列表与成员管理";onClicked:rail.directory=!rail.directory}
                // Away while a card has these keys. They work as long as they can be seen.
                Item {
                    readonly property real share:rail.shell.ownSound??1
                    Layout.preferredWidth:(gains.width+4)*share-4;Layout.preferredHeight:gains.height
                    visible:rail.shell.hasVoice&&share>0;opacity:share;clip:share<1
                    Row {
                        id:gains;spacing:4;anchors.right:parent.right
                        GainButton {objectName:"panelGainInput";shell:rail.shell;popupSide:"above";input:true}
                        GainButton {objectName:"panelGainOutput";shell:rail.shell;popupSide:"above"}
                    }
                }
                Btn {symbol:"settings";objectName:"panelSettings";tip:"设置";onClicked:rail.shell.preferences(0)}
            }
        }
    }
}
