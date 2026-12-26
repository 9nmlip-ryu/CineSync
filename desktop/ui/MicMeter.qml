import QtQuick
// How loud the microphone is, on the scale of the threshold under it. The colour tells what
// the gate really does: green is sent, yellow nearly enough, red is not sent.
Item {
    id:meter
    property real from:-80
    property real to:-10
    property real inset:6.5         // half the knob of the slider below
    property bool running:false
    property int loudness:0
    property int trigger:0
    property bool sent:false
    readonly property real level:db(loudness)
    readonly property real needed:trigger>0?db(trigger):from
    readonly property bool near:!sent&&loudness>=trigger*.7
    readonly property color tone:sent?Theme.green:near?(Theme.day?"#8a5200":"#ffc066"):Theme.red
    readonly property string word:sent?"正在发送":loudness>trigger&&trigger>0?"不会发送，听起来不像说话":"不会发送"
    function db(v){return v>0?20*Math.log10(v/32767):-100}
    function share(v){return Math.max(0,Math.min(1,(v-from)/(to-from)))}
    implicitHeight:12
    Accessible.role:Accessible.ProgressBar;Accessible.name:running?word:"麦克风音量"
    // Only a meter that is on the screen makes the audio thread measure.
    readonly property bool watching:visible&&running
    onWatchingChanged:{voice.metering=watching;if(!watching){loudness=0;sent=false}}
    Component.onCompleted:if(watching)voice.metering=true
    Component.onDestruction:if(watching)voice.metering=false
    Connections {
        target:meter.watching?voice:null
        function onGated(loudness,trigger,sent){meter.loudness=loudness;meter.trigger=trigger;meter.sent=sent}
    }
    Rectangle {
        x:meter.inset;width:parent.width-2*x;height:6;radius:3;anchors.verticalCenter:parent.verticalCenter
        color:Theme.edge;opacity:meter.running?1:.6
        Rectangle {
            objectName:"micLevel"
            height:6;radius:3;color:meter.tone;visible:meter.running&&width>=1
            width:parent.width*meter.share(meter.level)
            Behavior on width {enabled:!Theme.still;NumberAnimation {duration:70}}
        }
        // What it takes right now. In a noisy room it is more than the knob says.
        Rectangle {
            visible:meter.running&&meter.trigger>0
            x:Math.round(parent.width*meter.share(meter.needed))-1;y:-4;width:2;height:14;radius:1;color:Theme.bright
        }
    }
}
