import QtQuick

// Five-bar live speaking wave, the same one the channel tree shows.
Item {
    id:wave
    property int session:-1
    property bool self:false
    property bool active:false
    property real bar:3
    property real gap:2
    property real amp:1
    property color tint:Theme.green
    property var levels:[0,0,0,0,0]
    implicitWidth:5*bar+4*gap;implicitHeight:24*amp
    function sample(value){
        levels=[levels[1],levels[2],levels[3],levels[4],Math.min(100,value)]
        fade.restart()
    }
    onActiveChanged:if(!active){fade.stop();levels=[0,0,0,0,0]}
    Timer {id:fade;interval:155;onTriggered:wave.levels=[0,0,0,0,0]}
    Connections {
        target:wave.active?voice:null
        function onSpeakerLevel(session,strength){if(wave.session===session)wave.sample(strength)}
        function onMeter(){if(wave.self)wave.sample(Math.sqrt(voice.inputLevel)*10)}
    }
    Repeater {
        model:5
        Rectangle {
            required property int index
            anchors.verticalCenter:parent.verticalCenter
            x:index*(wave.bar+wave.gap);width:wave.bar;radius:wave.bar/2
            color:wave.active?wave.tint:Theme.line
            height:(3+wave.levels[index]*(.20-.035*Math.abs(index-2)))*wave.amp
            Behavior on height {NumberAnimation {duration:92;easing.type:Easing.OutCubic}}
        }
    }
}
