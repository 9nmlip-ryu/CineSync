import QtQuick

// One portrait of a card, 28 across. The ring lights up while its owner speaks.
Rectangle {
    id:portrait
    required property var member
    required property var talk
    property int order:0
    property bool motion:true
    // Portraits enter when somebody joins or their row appears. A card that only
    // travels between the page and the column keeps them.
    property bool shown:true
    // Closed microphone or headphones as a small badge, where nothing else says it.
    property bool marks:false
    readonly property bool silent:!!member.mute||!!member.deaf||member.id!==undefined&&member.id===talk.session&&!talk.mic
    property real markShade:1
    readonly property string letter:Theme.avatarText(member,talk)
    readonly property bool speaking:!!member.talking&&!member.mute&&!member.deaf&&!member.muted
    readonly property color ring:member.id!==undefined?Theme.speakerInk(member.id,talk.session):
        Theme.day?color:Qt.lighter(color,1.95)
    property real glow:speaking?1:0
    Behavior on glow {enabled:portrait.motion&&portrait.visible;NumberAnimation{duration:portrait.speaking?65:300}}
    width:28;height:28;radius:14;color:Theme.avatarColor(member,talk)
    border.width:1+glow*2;border.color:Theme.mix(Theme.card,ring,glow)
    Txt {anchors.centerIn:parent;color:"#fff";text:portrait.letter;font.pixelSize:text.length>1?11:14;visible:photo.status!==Image.Ready}
    Image {id:photo;anchors.centerIn:parent;width:20;height:20;visible:status===Image.Ready;sourceSize.width:48
        source:portrait.member.avatar?"data:image/jpeg;base64,"+portrait.member.avatar:""}
    Rectangle {
        visible:portrait.marks&&portrait.silent;x:18;y:17;width:15;height:15;radius:7.5;opacity:portrait.markShade
        color:Theme.card;border.color:Theme.line
        Icon {anchors.centerIn:parent;size:11;name:portrait.member.deaf?"deaf":"mute";tint:Theme.dangerInk}
    }
    TapHandler {
        acceptedButtons:Qt.RightButton;gesturePolicy:TapHandler.ReleaseWithinBounds
        enabled:!!portrait.talk.online&&portrait.member.id!==undefined&&portrait.member.id!==portrait.talk.session&&typeof portrait.Window.window?.memberMenu==="function"
        onTapped:portrait.Window.window.memberMenu(portrait.member.id)
    }
    function enter(){if(motion&&shown)entrance.restart()}
    Component.onCompleted:enter()
    onShownChanged:if(shown)enter();else entrance.stop()
    SequentialAnimation {
        id:entrance
        PropertyAction {target:portrait;property:"opacity";value:0}
        PauseAnimation {duration:180+portrait.order*50}
        ParallelAnimation {
            NumberAnimation {target:portrait;property:"opacity";to:1;duration:140}
            NumberAnimation {target:portrait;property:"scale";from:.6;to:1;duration:500;easing.type:Easing.BezierSpline;easing.bezierCurve:[.3,1.5,.5,1,1,1]}
        }
        onStopped:{portrait.opacity=1;portrait.scale=1}
    }
}
