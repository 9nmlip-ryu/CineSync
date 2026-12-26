import QtQuick
import QtQuick.Layouts
import CineSync.Frames 1.0

// The & that is written while something loads. It shows up after a quarter of a
// second, stays long enough to be seen and leaves its place while it fades, so a
// text or button beside it moves over smoothly. Every place that waits has its own.
Item {
    id:mark
    property bool running:false
    property int side:26
    property color ink:Theme.day?"#14181f":"#f4f6fa"
    // Ten seconds without an answer: the place says that it takes longer than usual.
    property bool slow:false
    readonly property string patience:"比平时久一些，可以继续等，也可以取消"
    readonly property real strength:sign.strength
    readonly property bool active:sign.active
    readonly property bool live:(parent?.visible??false)&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    visible:sign.active
    implicitWidth:side*strength;implicitHeight:side
    Layout.rightMargin:-(parent?.spacing??0)*(1-strength)
    onRunningChanged:slow=false
    onLiveChanged:if(!live||!running)sign.settle()
    Timer {interval:10000;running:mark.running;onTriggered:mark.slow=true}
    WritingSign {
        id:sign
        width:mark.side;height:mark.side;running:mark.running;still:Theme.still;ink:mark.ink
        FrameAnimation {
            running:mark.live&&sign.active
            property real waited:0
            // Real frame time, at most 75 pictures a second.
            onTriggered:{waited+=Math.min(frameTime,.1);if(waited>=1/80){sign.advance(waited);waited=0}}
        }
    }
    Accessible.role:Accessible.Animation;Accessible.name:"加载中"
}
