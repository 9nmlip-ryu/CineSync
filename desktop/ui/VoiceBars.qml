import QtQuick

// Five small bars that follow one speaker.
Item {
    id:bars
    required property var who
    required property var talk
    property color ink:Theme.green
    width:23;height:24
    property var levels:[0,0,who.amplitude||0,0,0]
    function sample(value){levels=levels.slice(1).concat([Math.min(100,value)]);silence.restart()}
    Component.onCompleted:silence.restart()
    Timer {id:silence;interval:155;onTriggered:bars.levels=[0,0,0,0,0]}
    Connections {
        target:bars.visible&&bars.Window.visibility!==Window.Minimized&&bars.Window.visibility!==Window.Hidden?voice:null
        function onSpeakerLevel(session,strength){if(bars.who.id===session)bars.sample(strength)}
        function onMeter(){if(bars.who.id===bars.talk.session)bars.sample(Math.sqrt(voice.inputLevel)*10)}
    }
    Repeater {
        model:5
        Rectangle {
            required property int index
            anchors.verticalCenter:parent.verticalCenter
            x:index*5;width:3;radius:1.5;color:bars.ink
            height:3+bars.levels[index]*(.14-.03*Math.abs(index-2))
            Behavior on height {NumberAnimation{duration:92;easing.type:Easing.OutCubic}}
        }
    }
}
