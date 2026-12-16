import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
Rectangle {
    id: rail
    required property var shell
    readonly property var talk:shell.talk
    readonly property var room:shell.room
    readonly property bool connected:talk.online||room.online
    readonly property bool both:shell.hasVoice&&shell.hasSync
    readonly property int available:sections.height-(both?16:0)
    property bool serverFold:false
    property var hiddenChannels:({})
    property string profile:""
    property int selectedPeer:-1
    property int selectedChannel:-1
    ActionMenu {
        id:memberMenu
        MenuItem {text:"发送私信";onTriggered:{voice.privateChat(rail.selectedPeer);rail.shell.openPage(3)}}
        MenuItem {text:"成员音量与座位";onTriggered:voice.memberVolume(rail.selectedPeer)}
    }
    ActionMenu {
        id:channelMenu
        MenuItem {text:"加入频道";onTriggered:{voice.changeChannel(rail.selectedChannel);voice.privateChat(-1);rail.shell.openPage(3)}}
    }
    color:Theme.side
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
    component Section:RowLayout {
        id:section
        property bool chat:false
        readonly property bool closed:chat?rail.shell.voiceFold:rail.shell.roomFold
        height:32;spacing:8
        Btn {
            objectName:section.chat?"voiceSection":"movieSection"
            Layout.fillWidth:true;alignLeft:true
            symbol:section.chat?"chat":"film";pixels:16
            text:section.chat?"语音聊天"+(rail.talk.unread?"  ("+rail.talk.unread+")":""):"同步观影"
            checked:!section.closed
            onClicked:rail.fold(section.chat)
            Icon {
                name:"right";size:17;tint:parent.ink;x:parent.width-24;y:7
                rotation:section.closed?0:90
                Behavior on rotation {NumberAnimation{duration:Theme.motion;easing.type:Easing.OutCubic}}
            }
        }
        Btn {
            visible:!section.closed;text:"+";implicitWidth:32
            tip:section.chat?"添加语音服务器":"房间与连接"
            onClicked:{
                if(section.chat)desk.shellOptions("addServer")
                else rail.shell.connection()
            }
            TapHandler {acceptedButtons:Qt.RightButton;onTapped:if(section.chat)voice.options("servers");else desk.roomMenu("server")}
        }
    }
    function tree(){
        let list=[],seen={},people={},children={}
        for(let u of talk.all){if(!people[u.channel])people[u.channel]=[];people[u.channel].push(u)}
        const channels=talk.channels
        const ids=new Set(channels.map(c=>c.id))
        for(let c of channels){
            if(!children[c.parent])children[c.parent]=[]
            children[c.parent].push(c)
        }
        function branch(c,level){
            if(seen[c.id]||level>48)return
            seen[c.id]=true
            list.push({channel:true,id:c.id,name:c.name,level:level,badge:c.id===talk.channel?talk.channelBadge:0})
            if(hiddenChannels[c.id])return
            for(let u of people[c.id]||[])list.push(Object.assign({level:level+1,person:true},u))
            for(let sub of children[c.id]||[])branch(sub,level+1)
        }
        if(talk.online){
            list.push({active:true,name:talk.title,level:0})
            if(!serverFold)for(let c of channels)if(!ids.has(c.parent)||c.parent===c.id)branch(c,1)
        }
        for(let p of voice.profiles){
            if(talk.online&&p.address===talk.host&&p.port===talk.port)continue
            list.push({profile:p.id,name:p.title,level:0})
        }
        return list
    }
    ActionMenu {
        id:serverMenu
        MenuItem {text:"连接";onTriggered:voice.server("join",rail.profile)}
        MenuItem {text:"编辑服务器";onTriggered:voice.server("edit",rail.profile)}
        MenuItem {text:"身份与证书";onTriggered:voice.server("identity",rail.profile)}
        MenuItem {text:"移除入口";onTriggered:voice.server("remove",rail.profile)}
    }
    Item {
        id:sections
        anchors {top:parent.top;topMargin:10;left:parent.left;right:parent.right;margins:12;bottom:library.top;bottomMargin:8}
        Item {
            id:voices
            width:parent.width;visible:rail.shell.hasVoice;clip:true
            height:!visible?0:rail.shell.voiceFold?32:!rail.both?rail.available:rail.shell.roomFold?rail.available-32:
                   Math.max(84,Math.min(rail.available-84,rail.available*rail.shell.split))
            Behavior on height {enabled:!divider.pressed;NumberAnimation{duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
            Section {id:voiceHeading;width:parent.width;chat:true}
            ListView {
                id:treeView
                anchors {top:voiceHeading.bottom;topMargin:7;bottom:parent.bottom;left:parent.left;right:parent.right}
                visible:!rail.shell.voiceFold;clip:true
                model:rail.tree()
                ScrollBar.vertical:ScrollBar{interactive:true}
                delegate:Rectangle {
                    required property var modelData
                    readonly property var row:modelData
                    width:treeView.width;height:35;radius:7
                    color:mouse.containsMouse?Theme.hover:"transparent"
                    RowLayout {
                        anchors.fill:parent;anchors.leftMargin:Math.min(90,row.level*15)
                        anchors.rightMargin:6;spacing:6
                        Icon {
                            visible:!row.person;name:row.active?(rail.serverFold?"right":"down"):row.channel&&!rail.hiddenChannels[row.id]?"down":"right"
                            size:13;tint:Theme.dim;Layout.preferredWidth:15
                        }
                        Icon {visible:!!row.channel;name:"speaker";size:20}
                        Rectangle {visible:!!row.active||!!row.profile;width:6;height:6;radius:3;color:row.active?Theme.green:Theme.dim}
                        Item {visible:!!row.person;implicitWidth:15}
                        Rectangle {
                            visible:!!row.person;width:24;height:24;radius:12
                            color:row.id===rail.talk.session?Theme.deep:["#396a68","#695386","#466089","#665986"][Number(row.id||0)%4]
                            Txt {anchors.centerIn:parent;text:row.name.slice(0,1);color:"#eef2f6";font.pixelSize:12}
                        }
                        Txt {text:row.name+(row.badge?"  ("+row.badge+")":"");Layout.fillWidth:true;color:row.active||row.talking?Theme.green:row.profile?Theme.dim:Theme.ink}
                        Icon {visible:!!row.person&&(!!row.deaf||!!row.mute||!!row.talking);size:row.talking?22:16
                            name:row.deaf?"deaf":row.mute?"mute":"talk";tint:row.talking?Theme.green:Theme.dim}
                    }
                    MouseArea {
                        id:mouse;anchors.fill:parent;hoverEnabled:true;acceptedButtons:Qt.LeftButton|Qt.RightButton
                        cursorShape:Qt.PointingHandCursor
                        onClicked:m=>{
                            if(m.button===Qt.RightButton){
                                if(row.person&&row.id===rail.talk.session)rail.shell.preferences(3)
                                else if(row.person){rail.selectedPeer=row.id;memberMenu.popup()}
                                else if(row.channel){rail.selectedChannel=row.id;channelMenu.popup()}
                                else if(row.profile){rail.profile=row.profile;serverMenu.popup()}
                                else voice.options("servers")
                            }else if(row.active)rail.serverFold=!rail.serverFold
                            else if(row.channel&&m.x<row.level*15+20){
                                let next=Object.assign({},rail.hiddenChannels)
                                next[row.id]=!next[row.id];rail.hiddenChannels=next
                            }else if(row.channel&&row.id===rail.talk.channel){voice.privateChat(-1);rail.shell.openPage(3)}
                        }
                        onDoubleClicked:m=>{
                            if(m.button!==Qt.LeftButton)return
                            if(row.active)rail.shell.openPage(3)
                            else if(row.profile)voice.server("join",row.profile)
                            else if(row.person){voice.privateChat(row.id===rail.talk.session?-1:row.id);rail.shell.openPage(3)}
                            else if(row.channel){voice.changeChannel(row.id);voice.privateChat(-1);rail.shell.openPage(3)}
                        }
                    }
                }
            }
            Btn {
                visible:!rail.shell.voiceFold&&!rail.talk.online&&!treeView.count
                anchors.top:voiceHeading.bottom;anchors.topMargin:8
                width:parent.width;ink:Theme.dim
                text:rail.talk.busy?"连接中…":treeView.count?"":"＋  添加语音服务器"
                enabled:!!text
                onClicked:if(rail.talk.busy)rail.shell.openPage(3);else desk.shellOptions("addServer")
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
            y:divider.y+divider.height;width:parent.width;spacing:8;visible:rail.shell.hasSync
            Section {width:parent.width}
            Btn {
                visible:!rail.shell.roomFold;width:parent.width;symbol:rail.room.online?"film":""
                kind:rail.room.online?"outline":"flat"
                ink:rail.room.online?Theme.accent:Theme.dim
                text:rail.room.online?(rail.room.demo?"周末放映室":"观影房间")+"    "+rail.room.members.length+" / 8":rail.room.connecting?"正在连接…":"创建或加入房间"
                onClicked:if(rail.room.online)rail.shell.openPage(2);else rail.shell.connection()
                TapHandler {acceptedButtons:Qt.RightButton;onTapped:if(rail.room.online)desk.roomMenu("tools");else desk.roomMenu("server")}
            }
        }
    }
    Btn {
        id:library;objectName:"libraryEntry";visible:rail.shell.hasLibrary
        x:12;width:parent.width-24;height:visible?32:0;anchors.bottom:foot.top;anchors.bottomMargin:visible?7:0
        symbol:"library";text:"影视库";pixels:16;alignLeft:true;checked:rail.shell.mode===0
        onClicked:rail.shell.openPage(0)
    }
    component Gain:Btn {
        id:gain
        property bool input:false
        readonly property int level:input?rail.talk.gain:rail.talk.volume
        symbol:input?(rail.talk.mic?"mic":"mute"):(rail.talk.deaf?"deaf":"head")
        ink:input?(!rail.talk.mic&&rail.talk.online?Theme.red:Theme.dim):(rail.talk.deaf?Theme.red:Theme.dim)
        Accessible.name:input?"麦克风":"耳机"
        onClicked:{
            if(!rail.talk.online)rail.shell.openPage(3)
            else if(input)voice.setMic(!rail.talk.mic)
            else voice.setDeaf(!rail.talk.deaf)
        }
        onHoveredChanged:if(hovered)showGain();else dismiss.restart()
        function showGain(){
            if(levelBar.pressed)return
            volume.anchorButton=gain;volume.input=input
            if(!volume.visible)volume.open()
            dismiss.restart()
        }
        WheelHandler {
            onWheel:event=>{gain.showGain();voice.volume(gain.input,gain.level+(event.angleDelta.y>0?5:-5));event.accepted=true}
        }
        TapHandler {acceptedButtons:Qt.RightButton;onTapped:rail.shell.preferences(3)}
    }
    Item {
        id:foot;height:rail.connected?81:51;anchors.bottom:parent.bottom;width:parent.width
        Rectangle {x:12;width:parent.width-24;height:1;color:Theme.line}
        RowLayout {
            visible:rail.connected;x:12;y:9;width:parent.width-24;height:22
            Txt {font.pixelSize:13;Layout.fillWidth:true;color:Theme.green
                text:"●  "+(rail.room.online?"观影 · "+rail.room.members.length+" / 8 人":rail.talk.room)+(rail.shell.compact?"    "+Math.max(0,rail.room.online?rail.room.rtt:rail.talk.rtt)+" ms":"")}
            Btn {kind:"danger";symbol:"leave";size:15;text:"退出";pixels:13;implicitWidth:68;implicitHeight:21;onClicked:desk.roomMenu("disconnect")}
        }
        RowLayout {
            x:12;y:parent.height-42;width:parent.width-24;spacing:4
            Txt {Layout.fillWidth:true;text:rail.talk.online?rail.talk.nick:rail.room.online?rail.room.nickname:rail.shell.nickname}
            Gain {objectName:"gainInput";visible:rail.shell.hasVoice;input:true}
            Gain {objectName:"gainOutput";visible:rail.shell.hasVoice}
            Btn {symbol:"settings";objectName:"settingsButton";tip:"设置";onClicked:rail.shell.preferences(0)}
        }
    }
    Popup {
        id:volume
        property bool input
        property var anchorButton
        property real rise:0
        width:202;height:78;x:rail.width-width-12;y:rail.height-height-46+rise;padding:12
        enter:Transition {
            NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
            NumberAnimation {target:volume;property:"rise";from:9;to:0;duration:Theme.motion;easing.type:Easing.OutCubic}
        }
        exit:Transition {NumberAnimation {property:"opacity";to:0;duration:Theme.fast}}
        Connections {
            target:rail.shell
            function onActiveChanged(){if(!rail.shell.active)volume.close()}
            function onWidthChanged(){volume.close()}
            function onHeightChanged(){volume.close()}
        }
        background:Card{}
        contentItem:Column {
            spacing:8
            HoverHandler {id:volumeHover}
            RowLayout {
                width:parent.width
                Txt {Layout.fillWidth:true;text:volume.input?"麦克风增益":"耳机音量";font.pixelSize:13}
                Txt {text:Math.round(levelBar.value)+"%";font.pixelSize:13;color:Theme.accent}
            }
            RangeBar {
                id:levelBar;width:parent.width;from:0;to:200;stepSize:1
                value:volume.input?rail.talk.gain:rail.talk.volume
                onMoved:voice.volume(volume.input,value)
            }
        }
    }
    Timer {id:dismiss;interval:260;onTriggered:if(volume.visible&&(volumeHover.hovered||levelBar.pressed||(volume.anchorButton&&volume.anchorButton.hovered)))restart();else volume.close()}
}
