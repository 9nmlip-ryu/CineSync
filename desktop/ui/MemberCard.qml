import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

// Keep identity, focus, the menu and the level envelope alive across density changes.
Rectangle {
    id:card
    required property var person
    required property var info
    required property string viewMode
    required property bool compact
    property var shell:null
    signal chatRequested()
    signal viewRequested(string mode)
    readonly property bool me:person.id===info.session
    readonly property string label:person.note||person.name||""
    readonly property string initial:{
        const n=label.trim()
        return /[\u3400-\u9fff]$/.test(n)?n.slice(-1):n.slice(0,1).toUpperCase()
    }
    readonly property bool talking:(!!person.talking||(!!person.muted&&silent.running))&&!person.mute&&!person.deaf
    readonly property color glowColor:person.muted?Theme.dim:person.directed?Theme.whisper:Theme.green
    readonly property int volume:me?(info.gain??100):(person.volume??100)
    readonly property string firstAction:me?(info.mic?"闭麦":"开麦"):"私信"
    readonly property string secondAction:me?(info.deaf?"开声音":"关声音"):(person.muted?"取消静音":"静音")
    readonly property bool menuOpen:menu.visible
    // Give the pointer time to reach the volume pill before replacing it
    // with the mute action. Keep the pill clickable while it is hovered.
    readonly property bool actionsShown:activeFocus||menuOpen||
        (hover.hovered&&!approach.running&&!volumeHover.hovered)
    Timer {id:approach;interval:180}
    property real reveal:actionsShown?1:0
    Behavior on reveal {NumberAnimation {duration:Theme.fast}}
    function primary(){
        if(me)voice.setMic(!info.mic)
        else {voice.privateChat(person.id);chatRequested()}
    }
    function secondary(){
        if(me)voice.setDeaf(!info.deaf)
        else voice.action("mute",person.id)
    }
    function setVolume(value){
        if(me)voice.volume(true,Math.round(value))
        else voice.setMemberVolume(person.id,Math.round(value))
    }
    function openMenu(){menu.popup(card,card.width-36,card.height-8)}
    objectName:"memberCard"+person.id
    height:compact?46:152;radius:compact?12:Theme.cornerCard
    color:Theme.card;border.width:talking?(compact?2:3):1
    border.color:talking?glowColor:hover.hovered?Theme.edge:Theme.line
    Behavior on border.color {ColorAnimation {duration:Theme.fast}}
    activeFocusOnTab:true
    Accessible.role:Accessible.Button
    Accessible.name:label+(me?" 我":"")
    Accessible.onPressAction:primary()
    Keys.onPressed:event=>{
        if(event.key===Qt.Key_Menu||(event.key===Qt.Key_F10&&(event.modifiers&Qt.ShiftModifier))){
            event.accepted=true;menu.popup(card,8,card.height-4)
        }else if(event.key===Qt.Key_Return||event.key===Qt.Key_Enter){
            event.accepted=true
            if(!event.isAutoRepeat)primary()
        }
    }
    HoverHandler {
        id:hover
        onHoveredChanged:{
            if(hovered&&volumeTag.visible&&!Theme.still)approach.restart()
            else approach.stop()
        }
    }
    TapHandler {acceptedButtons:Qt.RightButton;onTapped:point=>menu.popup(card,point.position.x,point.position.y)}
    Rectangle {
        anchors.fill:parent;anchors.margins:-3;radius:card.radius+3
        color:"transparent";border.width:2;border.color:Theme.accent;visible:card.activeFocus
    }

    property real level:0
    Connections {
        target:card.talking&&!card.person.muted?voice:null
        function onSpeakerLevel(session,strength){if(card.person.id===session){card.level=Math.min(100,strength);fade.restart()}}
        function onMeter(){if(card.me){card.level=Math.min(100,Math.sqrt(voice.inputLevel)*10);fade.restart()}}
    }
    Connections {
        target:card.person.muted?voice:null
        function onMutedActivity(session){if(card.person.id===session)silent.restart()}
    }
    Timer {id:silent;interval:380}
    Timer {id:fade;interval:220;onTriggered:card.level=0}
    property real glow:card.talking&&!Theme.still&&!person.muted?level/100:0
    Behavior on glow {enabled:!Theme.still&&!card.person.muted;NumberAnimation {duration:card.glow>0?120:420;easing.type:Easing.OutCubic}}
    Rectangle {
        objectName:"memberGlow";anchors.fill:parent;anchors.margins:card.border.width;radius:card.radius-card.border.width
        opacity:Math.min(1,.15+card.glow*.85)*(card.glow>0.01?1:0)
        gradient:Gradient {
            orientation:card.compact?Gradient.Horizontal:Gradient.Vertical
            GradientStop {position:0;color:Qt.rgba(card.glowColor.r,card.glowColor.g,card.glowColor.b,Theme.day?.30:.26)}
            GradientStop {position:.55;color:Qt.rgba(card.glowColor.r,card.glowColor.g,card.glowColor.b,Theme.day?.10:.08)}
            GradientStop {position:1;color:"transparent"}
        }
    }
    Rectangle {
        id:avatar;objectName:"memberAvatar"+card.person.id
        width:card.compact?30:64;height:width;radius:width/2
        x:card.compact?12:Math.round((parent.width-width)/2);y:card.compact?8:16
        opacity:card.person.deaf?.42:1
        color:card.me?Theme.deep:["#396a68","#466089","#695386","#466089","#396a68","#665986","#795838","#396988"][Number(card.person.id||0)%8]||Theme.deep
        Txt {anchors.centerIn:parent;text:card.initial;color:"#eef2f6";font.pixelSize:card.compact?14:24;font.bold:true}
        Image {
            anchors.fill:parent;visible:!!card.person.avatar;fillMode:Image.PreserveAspectCrop
            source:card.person.avatar?"data:image/jpeg;base64,"+card.person.avatar:"";sourceSize.width:128;sourceSize.height:128
        }
    }
    Rectangle {
        visible:!card.compact&&(!!card.person.mute||!!card.person.deaf)
        width:24;height:24;radius:12;x:avatar.x+44;y:avatar.y+44;color:Theme.card;border.color:Theme.line
        Icon {anchors.centerIn:parent;size:14;name:card.person.deaf?"deaf":"mute";tint:Theme.red}
    }
    Row {
        x:card.compact?52:Math.round((card.width-width)/2);y:card.compact?12:88;spacing:5
        Txt {
            objectName:"memberName"+card.person.id
            width:Math.min(implicitWidth,Math.max(0,card.width-(card.compact?64+compactState.width:16)-(card.me?selfLabel.width+5:0)))
            height:22;text:card.label;font.pixelSize:Theme.textSubtitle;font.bold:true
            HoverHandler {id:nameHover}
            ToolTip.visible:nameHover.hovered&&(!!card.person.note||truncated)
            ToolTip.delay:450;ToolTip.text:card.person.name||""
        }
        Txt {id:selfLabel;visible:card.me;height:22;text:"我";color:Theme.dim;font.pixelSize:Theme.textCaption}
    }
    MemberRow {id:compactState;member:card;visible:card.compact;anchors.right:parent.right;anchors.rightMargin:8;anchors.verticalCenter:parent.verticalCenter}
    component Tag:Rectangle {
        id:pill
        property string label
        property string symbol:""
        property color ink:Theme.dim
        property bool dot:false
        property bool solid:false
        width:tagContent.width+14;height:21;radius:6
        color:solid?Theme.brand:Qt.rgba(ink.r,ink.g,ink.b,Theme.day?.09:.14)
        Row {
            id:tagContent;anchors.centerIn:parent;spacing:4
            Rectangle {visible:pill.dot;width:7;height:7;radius:4;color:pill.ink;anchors.verticalCenter:parent.verticalCenter}
            Icon {visible:!!pill.symbol;name:pill.symbol;size:13;tint:pill.ink;anchors.verticalCenter:parent.verticalCenter}
            Txt {text:pill.label;font.pixelSize:Theme.textCaption;color:pill.ink}
        }
    }
    Tag {visible:!card.compact&&!!card.person.recording;x:10;y:10;label:"录音";dot:true;ink:Theme.red}
    Tag {visible:!card.compact&&!card.me&&!!card.person.badge;x:parent.width-width-10;y:10;label:String(card.person.badge||0);ink:Theme.onBrand;solid:true}
    Row {
        id:tags;visible:!card.compact&&opacity>0;opacity:1-card.reveal
        anchors.horizontalCenter:parent.horizontalCenter;y:117;spacing:4
        // Measure the prefix independently of Row's visibility-based layout.
        function fits(last){
            let used=0
            for(let i=0;i<=last;++i)if(children[i].wanted)used+=children[i].width+spacing
            return used<=card.width-10
        }
        Tag {property bool wanted:!!card.person.directed;visible:wanted;label:"密语";ink:Theme.whisper}
        Tag {property bool wanted:!!card.person.muted;visible:wanted&&tags.fits(1);label:"本地静音";symbol:"speakerOff"}
        Tag {property bool wanted:!!card.person.ignored;visible:wanted&&tags.fits(2);label:"已忽略文字"}
        Tag {property bool wanted:!!card.person.priority;visible:wanted&&tags.fits(3);label:"优先发言"}
        Tag {
            id:volumeTag;objectName:"memberVolumeTag"+card.person.id
            property bool wanted:!card.me&&card.volume!==100
            visible:wanted&&tags.fits(4);label:card.volume+"%";symbol:"speaker"
            HoverHandler {id:volumeHover;cursorShape:Qt.PointingHandCursor}
            TapHandler {onTapped:card.openMenu()}
        }
    }
    Row {
        id:buttons;spacing:4;anchors.horizontalCenter:parent.horizontalCenter;y:114
        visible:!card.compact&&opacity>0;opacity:card.reveal;enabled:card.actionsShown
        readonly property bool icons:card.width>=(card.secondAction.length>=4?208:182)
        Btn {
            height:28;width:(buttons.icons?60:44);pixels:12;size:14;kind:"normal";focusPolicy:Qt.NoFocus
            symbol:!buttons.icons?"":card.me?(card.info.mic?"mic":"mute"):"chat"
            ink:card.me&&!card.info.mic?Theme.red:Theme.ink
            text:card.firstAction;onClicked:card.primary()
        }
        Btn {
            height:28;width:(buttons.icons?36:16)+text.length*12;pixels:12;size:14;kind:"normal";focusPolicy:Qt.NoFocus
            symbol:!buttons.icons?"":card.me?(card.info.deaf?"deaf":"head"):card.person.muted?"speaker":"speakerOff"
            ink:(card.me?card.info.deaf:card.person.muted)?Theme.red:Theme.ink
            text:card.secondAction;onClicked:card.secondary()
        }
        Btn {
            objectName:"memberMore"+card.person.id;width:30;height:28;kind:"normal";symbol:"more";size:16
            tip:"更多";focusPolicy:Qt.NoFocus;onClicked:card.openMenu()
        }
    }
    ActionMenu {
        id:menu;objectName:"memberMenu"+card.person.id
        implicitWidth:248;margins:10
        Item {
            implicitHeight:38
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:8;anchors.rightMargin:8;spacing:8
                Txt {text:card.me?"增益":"音量";color:Theme.dim;font.pixelSize:Theme.textSmall}
                RangeBar {
                    objectName:(card.me?"memberGain":"memberVolume")+card.person.id
                    Layout.fillWidth:true;from:0;to:200;stepSize:5
                    value:card.volume
                    onMoved:card.setVolume(value)
                    // Let Slider finish processing the release before resetting.
                    TapHandler {onDoubleTapped:resetLevel.restart()}
                    Timer {id:resetLevel;interval:0;onTriggered:card.setVolume(100)}
                }
                Txt {
                    text:card.volume+"%";color:Theme.dim;font.pixelSize:Theme.textSmall
                    Layout.preferredWidth:40;horizontalAlignment:Text.AlignRight
                }
            }
        }
        MenuSeparator {}
        MenuItem {text:card.firstAction;onTriggered:card.primary()}
        MenuItem {text:card.secondAction+(card.me?"":"（仅对我）");onTriggered:card.secondary()}
        MenuItem {visible:card.me;height:visible?implicitHeight:0;text:"语音设置…";onTriggered:if(card.shell)card.shell.preferences(3)}
        MenuItem {visible:card.me;height:visible?implicitHeight:0;text:card.info.monitoring?"关闭耳返":"本地耳返（请佩戴耳机）";enabled:!card.info.deaf&&!card.info.demo;onTriggered:voice.action("monitor")}
        MenuItem {visible:card.me;height:visible?implicitHeight:0;text:"服务器回环试音";enabled:!card.info.guard;onTriggered:voice.action("loop")}
        MenuItem {visible:!card.me;height:visible?implicitHeight:0;text:"切换到密语";enabled:!card.info.guard;onTriggered:voice.action("whisper",card.person.id)}
        MenuItem {visible:!card.me;height:visible?implicitHeight:0;text:"跟随加入频道";enabled:card.person.channel!==card.info.channel;onTriggered:voice.action("follow",card.person.id)}
        MenuItem {visible:!card.me;height:visible?implicitHeight:0;text:"成员音量与座位…";onTriggered:voice.memberVolume(card.person.id)}
        MenuItem {visible:!card.me;height:visible?implicitHeight:0;text:card.person.ignored?"恢复接收文字":"忽略成员文字";onTriggered:voice.action("ignore",card.person.id)}
        MenuItem {visible:!card.me;height:visible?implicitHeight:0;text:card.person.friendMark?"取消好友标记":"标记为好友";onTriggered:voice.action("friend",card.person.id)}
        MenuItem {visible:!card.me;height:visible?implicitHeight:0;text:"成员详情与管理…";onTriggered:voice.action("person",card.person.id)}
        MenuSeparator {}
        ActionMenu {
            title:"成员显示"
            MenuItem {text:"自动";checkable:true;checked:card.viewMode==="auto";onTriggered:card.viewRequested("auto")}
            MenuItem {text:"卡片";checkable:true;checked:card.viewMode==="cards";onTriggered:card.viewRequested("cards")}
            MenuItem {text:"紧凑";checkable:true;checked:card.viewMode==="compact";onTriggered:card.viewRequested("compact")}
        }
    }
}
