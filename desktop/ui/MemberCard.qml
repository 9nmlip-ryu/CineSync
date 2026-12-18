import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

// One member on the voice page's 成员 view. Other members: live level,
// status tags, volume, 私信 / 静音 and a 更多 menu with the side panel's
// member actions. Own card: mic and sound toggles and microphone gain.
Rectangle {
    id:card
    required property var person
    required property var info
    property string speech:"gate"
    property var shell:null
    readonly property bool me:person.id===info.session
    readonly property bool talking:!!person.talking&&!person.mute&&!person.deaf
    readonly property var tags:[
        person.muted?{t:"本地静音",c:Theme.red}:null,
        person.ignored?{t:"已忽略文字",c:Theme.dim}:null,
        person.directed?{t:"密语",c:Theme.accent}:null,
        person.priority?{t:"优先发言",c:Theme.accent}:null,
        person.recording?{t:"录音中",c:Theme.red}:null,
        person.friendMark?{t:"好友",c:Theme.green}:null,
        person.registered?{t:"已注册",c:Theme.dim}:null
    ].filter(x=>!!x)
    property real level:0
    // CJK names read best by their last character, others by the first letter.
    readonly property string initial:{
        const n=(person.note||person.name||"").trim()
        return /[\u3400-\u9fff]$/.test(n)?n.slice(-1):n.slice(0,1).toUpperCase()
    }
    signal chatRequested()
    objectName:"memberCard"+person.id
    height:332;radius:18
    color:Theme.card;border.width:talking?3:1;border.color:talking?Theme.green:Theme.line
    Behavior on border.color {ColorAnimation {duration:Theme.fast}}

    Connections {
        target:card.talking?voice:null
        function onSpeakerLevel(session,strength){if(card.person.id===session){card.level=Math.min(100,strength);fade.restart()}}
        function onMeter(){if(card.me){card.level=Math.min(100,Math.sqrt(voice.inputLevel)*10);fade.restart()}}
    }
    Timer {id:fade;interval:220;onTriggered:card.level=0}
    // Background glow follows the voice: brighter when louder, fading out
    // after the member stops.
    property real glow:card.talking?card.level/100:0
    Behavior on glow {NumberAnimation {duration:card.glow>0?120:420;easing.type:Easing.OutCubic}}
    Rectangle {
        objectName:"memberGlow";anchors.fill:parent;anchors.margins:card.border.width;radius:card.radius-card.border.width
        opacity:Math.min(1,.15+card.glow*.85)*(card.glow>0.01?1:0)
        gradient:Gradient {
            GradientStop {position:0;color:Qt.rgba(Theme.green.r,Theme.green.g,Theme.green.b,Theme.day?.30:.26)}
            GradientStop {position:.55;color:Qt.rgba(Theme.green.r,Theme.green.g,Theme.green.b,Theme.day?.10:.08)}
            GradientStop {position:1;color:"transparent"}
        }
    }

    // Unread private messages.
    Rectangle {
        visible:!card.me&&(card.person.badge||0)>0
        x:parent.width-width-12;y:12;height:20;width:Math.max(20,unread.implicitWidth+12);radius:10;color:Theme.brand
        Txt {id:unread;anchors.centerIn:parent;text:card.person.badge||0;font.pixelSize:Theme.textCaption;font.bold:true;color:Theme.onBrand}
    }

    ColumnLayout {
        x:18;y:22;width:parent.width-36;height:parent.height-38;spacing:8
        Rectangle {
            Layout.alignment:Qt.AlignHCenter;implicitWidth:96;implicitHeight:96;radius:48
            color:card.me?Theme.deep:["#396a68","#695386","#466089","#665986"][Number(card.person.id||0)%4]
            Txt {anchors.centerIn:parent;text:card.initial;color:"#eef2f6";font.pixelSize:32;font.bold:true}
            Image {
                anchors.fill:parent;visible:!!card.person.avatar;fillMode:Image.PreserveAspectCrop
                source:card.person.avatar?"data:image/jpeg;base64,"+card.person.avatar:"";sourceSize.width:192;sourceSize.height:192
            }
            Rectangle {
                visible:!!card.person.mute||!!card.person.deaf
                width:28;height:28;radius:14;x:parent.width-24;y:parent.height-26;color:Theme.card;border.color:Theme.line
                Icon {anchors.centerIn:parent;size:16;name:card.person.deaf?"deaf":"mute";tint:Theme.red}
            }
        }
        // Live speaking level.
        Rectangle {
            Layout.alignment:Qt.AlignHCenter;implicitWidth:96;implicitHeight:4;radius:2;color:Theme.segment
            Rectangle {
                height:parent.height;radius:2;color:Theme.green;width:parent.width*card.level/100
                Behavior on width {NumberAnimation {duration:90}}
            }
        }
        Txt {
            Layout.fillWidth:true;horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight
            text:card.person.note||card.person.name||"";font.pixelSize:Theme.textTitle;font.bold:true
        }
        Txt {
            Layout.fillWidth:true;horizontalAlignment:Text.AlignHCenter;font.pixelSize:Theme.textSmall
            color:card.talking?Theme.green:card.person.mute||card.person.deaf?Theme.red:Theme.dim
            text:card.talking?"正在说话":card.person.deaf?"已关闭声音":card.person.mute?"已闭麦"
                :card.me?(card.speech==="ptt"?"按住说话键发言":card.speech==="gate"?"语音激活":"持续发言"):"在听"
        }
        Row {
            Layout.alignment:Qt.AlignHCenter;Layout.maximumWidth:parent.width;spacing:4;clip:true
            visible:card.tags.length>0
            Repeater {
                model:card.tags
                Rectangle {
                    required property var modelData
                    width:tag.implicitWidth+12;height:20;radius:6;color:Theme.segment
                    Txt {id:tag;anchors.centerIn:parent;text:modelData.t;font.pixelSize:Theme.textCaption;color:modelData.c}
                }
            }
        }
        Item {Layout.fillHeight:true}
        RowLayout {
            Layout.fillWidth:true;spacing:8
            Txt {text:card.me?"增益":"音量";color:Theme.dim;font.pixelSize:Theme.textSmall}
            RangeBar {
                objectName:(card.me?"memberGain":"memberVolume")+card.person.id
                Layout.fillWidth:true;from:0;to:200;stepSize:5
                value:card.me?(card.info.gain||100):(card.person.volume??100)
                onMoved:card.me?voice.volume(true,Math.round(value)):voice.setMemberVolume(card.person.id,Math.round(value))
            }
            Txt {
                text:Math.round(card.me?(card.info.gain||100):(card.person.volume??100))+"%"
                color:Theme.dim;font.pixelSize:Theme.textSmall;Layout.preferredWidth:40;horizontalAlignment:Text.AlignRight
            }
        }
        RowLayout {
            Layout.fillWidth:true;spacing:6
            Btn {
                Layout.fillWidth:true;implicitHeight:Theme.controlRegular;kind:"normal";pixels:Theme.textSmall
                symbol:card.me?(card.info.mic?"mic":"mute"):"chat";size:15
                ink:card.me&&!card.info.mic?Theme.red:Theme.ink
                text:card.me?(card.info.mic?"闭麦":"开麦"):"私信"
                onClicked:{
                    if(card.me)voice.setMic(!card.info.mic)
                    else{voice.privateChat(card.person.id);card.chatRequested()}
                }
            }
            Btn {
                Layout.fillWidth:true;implicitHeight:Theme.controlRegular;kind:"normal";pixels:Theme.textSmall
                symbol:card.me?(card.info.deaf?"deaf":"head"):card.person.muted?"speaker":"mute";size:15
                ink:(card.me?card.info.deaf:card.person.muted)?Theme.red:Theme.ink
                text:card.me?(card.info.deaf?"开声音":"关声音"):card.person.muted?"取消静音":"静音"
                onClicked:card.me?voice.setDeaf(!card.info.deaf):voice.action("mute",card.person.id)
            }
            Btn {
                objectName:"memberMore"+card.person.id
                implicitWidth:Theme.controlRegular;implicitHeight:Theme.controlRegular;kind:"normal";symbol:"more";size:16
                tip:"更多"
                onClicked:(card.me?mine:theirs).popup()
            }
        }
    }
    TapHandler {acceptedButtons:Qt.RightButton;onTapped:(card.me?mine:theirs).popup()}
    ActionMenu {
        id:theirs
        MenuItem {text:"成员音量与座位…";onTriggered:voice.memberVolume(card.person.id)}
        MenuItem {text:card.person.ignored?"恢复接收文字":"忽略成员文字";onTriggered:voice.action("ignore",card.person.id)}
        MenuItem {text:card.person.friendMark?"取消好友标记":"标记为好友";onTriggered:voice.action("friend",card.person.id)}
        MenuItem {text:"切换到密语";enabled:!card.info.guard;onTriggered:voice.action("whisper",card.person.id)}
        MenuItem {text:"跟随加入频道";enabled:card.person.channel!==card.info.channel;onTriggered:voice.action("follow",card.person.id)}
        MenuItem {text:"成员详情与管理…";onTriggered:voice.action("person",card.person.id)}
    }
    ActionMenu {
        id:mine
        MenuItem {text:"语音设置…";onTriggered:if(card.shell)card.shell.preferences(3)}
        MenuItem {text:card.info.monitoring?"关闭耳返":"本地耳返（请佩戴耳机）";enabled:!card.info.deaf&&!card.info.demo;onTriggered:voice.action("monitor")}
        MenuItem {text:"服务器回环试音";enabled:!card.info.guard;onTriggered:voice.action("loop")}
    }
}
