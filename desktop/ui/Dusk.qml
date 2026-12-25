import QtQuick

// Lights out: while a film plays in the window, a sheet in the colour of the page lies
// over each part around it. The part under the pointer, the one with the keyboard and
// one with news are lit again. A plain rectangle on top, never a layer.
Rectangle {
    id:dusk
    property real part:1            // how much of the darkness this place takes
    property bool news:false
    property Item region:parent
    readonly property bool keyed:{
        const at=region?.Window.activeFocusItem??null
        if(!at||!at.visualFocus&&at.cursorPosition===undefined)return false
        for(let p=at;p;p=p.parent)if(p===region)return true
        return false
    }
    readonly property bool awake:near.hovered||keyed||news
    property real lit:awake?1:0
    Behavior on lit {id:turn;enabled:!Theme.still;NumberAnimation {duration:turn.targetValue===1?200:1400;easing.type:Easing.InOutQuad}}
    anchors.fill:region;z:40
    color:Theme.bg;enabled:false
    opacity:Theme.calm*(1-lit)*(1-Theme.duskLight)*part
    visible:opacity>0
    HoverHandler {id:near;parent:dusk.region;enabled:Theme.calm>0;blocking:false}
}
