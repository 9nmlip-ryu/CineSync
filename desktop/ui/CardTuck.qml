import QtQuick

// Folding the channel column: the card of a live connection shrinks into its rail
// entry and stays there as the coloured background. Unfolding runs the same way back.
// Lives inside the rail, above its background and below its icons, and only
// while the column moves.
Item {
    id:tuck
    required property real v          // 1 the card, 0 the rail entry
    required property var tiles       // where each picture starts and ends
    property var line:null            // the voice line, when it travels along
    property real loud:0
    property real clock:0
    // The line ends inside the ring of the voice sign.
    readonly property real reach:15
    readonly property real nest:(width-1-reach)/2
    function ramp(a,b,t){const x=Math.max(0,Math.min(1,(t-a)/(b-a)));return x*x*(3-2*x)}
    function mix(a,b){return a+(b-a)*v}
    Repeater {
        model:tuck.tiles
        Rectangle {
            id:tile
            required property var modelData
            // The picture keeps its size and is cut off. Its square corners stay
            // inside the rounded ones of the tile.
            readonly property real edge:5*Math.min(1,(1-tuck.v)*6)
            x:tuck.mix(9,modelData.x);y:tuck.mix(modelData.y1,modelData.y)
            width:tuck.mix(tuck.width-19,modelData.w);height:tuck.mix(modelData.h1,modelData.h)
            radius:tuck.mix(Theme.cornerControl,18)
            readonly property color goal:modelData.goal
            color:goal.a?Theme.mix(goal,Theme.card,tuck.v):Qt.rgba(Theme.card.r,Theme.card.g,Theme.card.b,Math.min(1,tuck.v*1.6))
            ShaderEffectSource {
                x:tile.edge;y:tile.edge;width:Math.max(1,tile.width-2*tile.edge);height:Math.max(1,tile.height-2*tile.edge)
                sourceItem:tile.modelData.card;hideSource:true
                sourceRect:Qt.rect(x,tile.modelData.top+y,width,height)
                opacity:tuck.ramp(.3,.9,tuck.v)
            }
        }
    }
    // The line of the card hands over to the small one on the way.
    Loader {
        active:!!tuck.line
        x:tuck.line?tuck.mix(tuck.nest,tuck.line.x):0;y:tuck.line?tuck.mix(tuck.line.y1,tuck.line.y)-tuck.line.h/2:0
        opacity:tuck.ramp(.55,.95,tuck.v)
        sourceComponent:ShaderEffectSource {
            width:tuck.mix(tuck.reach,tuck.line.w);height:tuck.line.h
            sourceItem:tuck.line.wave;hideSource:true;sourceRect:Qt.rect(0,0,width,height)
        }
    }
    RailWave {
        visible:!!tuck.line&&opacity>0;opacity:1-tuck.ramp(.55,.95,tuck.v)
        height:64;width:tuck.line?tuck.line.w:42
        x:tuck.line?tuck.mix(tuck.nest,tuck.line.x):0
        y:tuck.line?tuck.mix(tuck.line.y1,tuck.line.y)-32:0
        span:tuck.line?tuck.mix(tuck.reach,tuck.line.w):tuck.reach
        big:tuck.v;loud:tuck.loud;clock:tuck.clock
        ink:Theme.logoGreen
    }
}
