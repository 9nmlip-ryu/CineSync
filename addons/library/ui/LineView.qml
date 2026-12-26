import QtQuick
import "qrc:/ui" as B

// One line that may be longer than its place. It moves by dragging or by the arrows at
// its ends. The wheel is left to the page.
Item {
    id:frame
    default property alias content:holder.data
    property int arrow:30
    property real picture:height     // height of the part the arrows stand beside
    readonly property alias view:view
    readonly property bool overlong:view.contentWidth>view.width+1
    clip:true
    function go(x){move.stop();const to=Math.max(0,Math.min(view.contentWidth-view.width,x));if(B.Theme.still)view.contentX=to;else{move.to=to;move.start()}}
    NumberAnimation {id:move;target:view;property:"contentX";duration:320;easing.type:Easing.OutCubic}
    Flickable {
        id:view;anchors.fill:parent;contentWidth:holder.childrenRect.width;contentHeight:height;flickableDirection:Flickable.HorizontalFlick;boundsBehavior:Flickable.StopAtBounds
        interactive:frame.overlong
        onMovementStarted:move.stop()
        Item {id:holder;width:childrenRect.width;height:view.height}
    }
    HoverHandler {id:near}
    component Arrow:B.Btn {
        property int way:1
        width:frame.arrow;height:Math.min(frame.picture-8,48);y:(frame.picture-height)/2;rounding:9;kind:"normal";size:16;focusPolicy:Qt.NoFocus
        fill:B.Theme.day?"#f2ffffff":"#e6171c28";symbol:way>0?"right":"left"
        opacity:near.hovered?1:.0;visible:opacity>0&&frame.overlong&&(way>0?view.contentX<view.contentWidth-view.width-2:view.contentX>2)
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:B.Theme.motion}}
        onClicked:frame.go(view.contentX+way*view.width*.8)
    }
    Arrow {way:-1;x:4}
    Arrow {anchors.right:parent.right;anchors.rightMargin:4}
}
