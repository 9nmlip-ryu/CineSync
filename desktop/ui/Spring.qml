import QtQuick

// The curve of Qt's SpringAnimation, read at the real time of every frame
// instead of in whole steps of 16 ms.
QtObject {
    id:spring
    required property real goal
    required property real stiff        // Theme.spring*
    required property real damp         // Theme.damp*
    property real epsilon:.25
    property bool enabled:true
    property bool ready:false
    property real value:0
    property real e0:0                  // distance and speed at the last turn
    property real v0:0
    property real began:0
    readonly property real keep:1-damp
    readonly property real decay:Math.sqrt(keep)
    readonly property real angle:Math.acos(((1-.016*stiff)+keep)/(2*decay))
    function gap(n){
        const e1=(1-.016*stiff)*e0+.016*keep*v0
        return Math.pow(decay,n)*(e0*Math.cos(n*angle)+(e1/decay-e0*Math.cos(angle))/Math.sin(angle)*Math.sin(n*angle))
    }
    Component.onCompleted:{value=goal;ready=true}
    onGoalChanged:{
        if(!ready)return
        if(!enabled){run.stop();value=goal;return}
        const n=run.running?run.elapsedTime*62.5:0
        const v=run.running?(n>=1?(gap(n)-gap(n-1))/.016:(gap(n)-e0)/Math.max(.001,n*.016)):0
        e0=value-goal;v0=v
        run.reset();run.start()
    }
    property FrameAnimation run:FrameAnimation {
        onTriggered:{
            const n=elapsedTime*62.5,e=spring.gap(n),v=n>=1?(e-spring.gap(n-1))/.016:1
            if(n>=1&&Math.abs(e)<spring.epsilon&&Math.abs(v)<spring.epsilon){stop();spring.value=spring.goal}
            else spring.value=spring.goal+e
        }
    }
}
