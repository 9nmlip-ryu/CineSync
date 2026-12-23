import QtQuick

// The poster turns a little towards the pointer. Only a pointer inside the card
// and near the poster does that. Away from it no value changes and nothing is
// drawn.
Item {
    id:sway
    visible:false
    property bool on:true
    property bool hovered:false
    property point at                // the pointer
    property rect box                // the poster, both in the card
    readonly property real dx:at.x-box.x-box.width/2
    readonly property real dy:at.y-box.y-box.height/2
    readonly property real near:{
        if(!on||!hovered||Theme.still||box.width<=0)return 0
        const far=Math.hypot(Math.max(0,Math.abs(dx)-box.width/2),Math.max(0,Math.abs(dy)-box.height/2)),r=Math.max(0,Math.min(1,far/110))
        return 1-r*r*(3-2*r)
    }
    readonly property real wantX:near?Math.max(-1,Math.min(1,dx/(box.width/2)))*near:0
    readonly property real wantY:near?Math.max(-1,Math.min(1,dy/(box.height/2)))*near:0
    property real x_:0
    property real y_:0
    property real k:0
    readonly property bool still:x_===wantX&&y_===wantY&&k===near
    readonly property bool tilted:k>0||x_!==0||y_!==0
    FrameAnimation {
        running:!sway.still
        function step(now,goal,share){const d=goal-now;return Math.abs(d)<.003?goal:now+d*share}
        onTriggered:{
            const share=1-Math.exp(-Math.min(.04,Math.max(.001,frameTime))/.085)
            sway.x_=step(sway.x_,sway.wantX,share);sway.y_=step(sway.y_,sway.wantY,share);sway.k=step(sway.k,sway.near,share)
        }
    }
}
