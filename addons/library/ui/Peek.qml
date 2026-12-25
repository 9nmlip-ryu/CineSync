import QtQuick
import "qrc:/ui" as B

// The poster under the pointer comes off the wall, larger, and its card slides out from
// behind it. All of that is only a picture: the pointer goes through it, so every other
// poster stays in reach. The one key stands inside the place of the poster itself.
Item {
    id:peek
    required property Item page      // what it may cover
    property var view:null           // the Flickable the posters stand in
    // Tells about a tile: {title, tags, text, symbol, act, run}. No act, no key.
    property var card:null
    property bool enabled_:true
    property Item tile:null
    property Item next:null
    property int side:1              // where the pointer came from
    property var told:null
    property rect from
    property bool flat:false
    signal rested()
    // While something is dragged nothing is looked for under the pointer.
    property bool held:false
    onHeldChanged:if(held)off();else rest.restart()
    // Watched from above the posters, whose own click would keep the press to itself.
    Item {
        parent:peek.parent;anchors.fill:parent;z:61
        PointHandler {
            readonly property bool dragging:active&&Math.abs(point.position.x-point.pressPosition.x)+Math.abs(point.position.y-point.pressPosition.y)>Application.styleHints.startDragDistance
            onDraggingChanged:if(dragging)peek.held=true
            onActiveChanged:if(!active)peek.held=false
        }
    }
    anchors.fill:parent;z:60;visible:!!tile
    readonly property bool turned:!!tile
    function ask(t,way){
        if(tile===t||next===t||held||!enabled_||!card)return
        side=way;next=t;delay.restart()
    }
    function leave(t){if(next===t){next=null;delay.stop()}if(tile===t)Qt.callLater(settle)}
    function settle(){if(tile&&!go.hovered)off()}
    function off(){delay.stop();next=null;tile=null;swing.stop();tiltX=0;tiltY=0;told=null}
    Timer {id:delay;interval:B.Theme.still?0:280;onTriggered:{const t=peek.next;peek.next=null;if(t&&peek.enabled_&&t.visible)peek.show(t)}}
    Timer {id:rest;interval:120;onTriggered:if(!peek.tile)peek.rested()}
    Connections {target:peek.view;ignoreUnknownSignals:true;function onContentYChanged(){peek.off();rest.restart()}}
    onEnabled_Changed:if(!enabled_)off()
    function clamp(v,a,b){return Math.max(a,Math.min(b,v))}
    property rect box                // poster and card together
    property real pw:0
    property real keyY:0
    property bool toRight:true         // the card opens to the right
    function show(t){
        const info=card(t.subject)
        if(!info)return
        const a=t.mapToItem(peek,0,0,t.width,t.posterH),v=view?view.mapToItem(peek,0,0,view.width,view.height):Qt.rect(0,0,width,height)
        const ph=t.flat?a.height+24:clamp(a.height*1.2,226,312),w1=ph/1.5
        const by=t.flat?a.y+a.height+5:Math.min(a.y+a.height,v.y+v.height-6)-36
        const w=w1+clamp(width-20-w1,210,t.flat?350:300),cx=a.x+a.width/2
        toRight=cx-w1/2+w<=width-10
        const x=clamp(toRight?cx-w1/2:cx+w1/2-w,8,Math.max(8,width-w-10))
        box=Qt.rect(x,t.flat?a.y+a.height+2-ph:clamp(by-9-ph,6,Math.max(6,height-ph-10)),w,ph)
        pw=w1;keyY=by;from=a;flat=t.flat;told=info;tile=t;tiltX=0;tiltY=0
        if(!B.Theme.still)swing.restart();else{swing.stop();move=1;open=1;sweep=1}
    }
    function renew(){if(tile)told=card(tile.subject)||told}
    // The poster leans a little towards the pointer.
    property real tiltX:0
    property real tiltY:0
    function point(x,y){if(!B.Theme.still){tiltX=clamp(x,-1,1);tiltY=clamp(y,-1,1)}}
    Behavior on tiltX {enabled:peek.turned;SmoothedAnimation {duration:140;velocity:-1}}
    Behavior on tiltY {enabled:peek.turned;SmoothedAnimation {duration:140;velocity:-1}}
    property real move:1             // 0 on the wall, 1 in front of it
    property real open:1
    property real sweep:1
    property real lean:0
    property real grow:1
    property real lift:0
    ParallelAnimation {
        id:swing
        NumberAnimation {target:peek;property:"move";from:0;to:1;duration:235;easing.type:Easing.InOutCubic}
        // It runs a little past its size, swings back and comes to rest.
        SequentialAnimation {
            ParallelAnimation {
                NumberAnimation {target:peek;property:"lean";from:0;to:peek.side*-24;duration:235;easing.type:Easing.InOutQuad}
                NumberAnimation {target:peek;property:"grow";from:1;to:peek.flat?1.03:1.06;duration:235;easing.type:Easing.InOutQuad}
                NumberAnimation {target:peek;property:"lift";from:0;to:peek.flat?-2:-9;duration:235;easing.type:Easing.InOutQuad}
            }
            ParallelAnimation {
                NumberAnimation {target:peek;property:"lean";to:peek.side*7;duration:180;easing.type:Easing.InOutQuad}
                NumberAnimation {target:peek;property:"grow";to:.992;duration:180;easing.type:Easing.InOutQuad}
                NumberAnimation {target:peek;property:"lift";to:1;duration:180;easing.type:Easing.InOutQuad}
            }
            ParallelAnimation {
                NumberAnimation {target:peek;property:"lean";to:0;duration:145;easing.type:Easing.OutQuad}
                NumberAnimation {target:peek;property:"grow";to:1;duration:145;easing.type:Easing.OutQuad}
                NumberAnimation {target:peek;property:"lift";to:0;duration:145;easing.type:Easing.OutQuad}
            }
        }
        SequentialAnimation {PropertyAction {target:peek;property:"open";value:0}PauseAnimation {duration:150}NumberAnimation {target:peek;property:"open";to:1;duration:320;easing.type:Easing.OutCubic}}
        SequentialAnimation {PropertyAction {target:peek;property:"sweep";value:0}PauseAnimation {duration:110}NumberAnimation {target:peek;property:"sweep";to:1;duration:460;easing.type:Easing.InOutCubic}}
    }
    Item {
        id:cardBox
        // From behind the poster to the outer edge.
        readonly property real hide:peek.pw*.4
        readonly property real full:peek.box.width-hide
        x:peek.toRight?peek.box.x+hide:peek.box.x+full*(1-peek.open);y:peek.box.y+(peek.flat?11:13)
        width:full*peek.open;height:peek.box.height-2*(peek.flat?11:13);clip:peek.open<1
        Rectangle {
            x:peek.toRight?0:cardBox.width-width;width:cardBox.full;height:parent.height;radius:16
            color:B.Theme.day?B.Theme.card:"#171c28";border.color:B.Theme.edge
            Column {
                id:words
                x:peek.toRight?peek.pw*.6+18:16;y:14;width:parent.width-peek.pw*.6-34;spacing:9
                opacity:Math.max(0,Math.min(1,(peek.open-.35)/.5))
                transform:Translate {x:(peek.toRight?-16:16)*(1-words.opacity)}
                B.Txt {objectName:"peekTitle";width:parent.width;text:peek.told?.title||"";font.pixelSize:19;font.bold:true}
                Tags {id:tags;width:parent.width;rows:2;tags:peek.told?.tags||[];pixels:12}
                B.Txt {
                    width:parent.width;visible:maximumLineCount>0;text:peek.told?.text||(peek.told?.waiting?"正在获取资料…":"没有找到资料")
                    font.pixelSize:13;lineHeight:22;lineHeightMode:Text.FixedHeight;wrapMode:Text.Wrap;verticalAlignment:Text.AlignTop
                    color:B.Theme.mix(B.Theme.card,B.Theme.ink,.84)
                    maximumLineCount:Math.max(0,Math.min(5,Math.floor((cardBox.height-28-28-9-tags.height-9)/22)))
                }
            }
        }
    }
    Item {
        id:poster
        readonly property real endX:peek.box.x+(peek.toRight?0:peek.box.width-peek.pw)
        width:peek.pw;height:peek.box.height
        x:(peek.from.x+peek.from.width/2-width/2)*(1-peek.move)+endX*peek.move
        y:(peek.from.y+peek.from.height/2-height/2)*(1-peek.move)+peek.box.y*peek.move+peek.lift
        scale:(peek.from.height/Math.max(1,height)*(1-peek.move)+peek.move)*peek.grow
        transform:[Rotation {origin.x:poster.width/2;origin.y:poster.height/2;axis {x:0;y:1;z:0}angle:peek.lean+peek.tiltX*7},
            Rotation {origin.x:poster.width/2;origin.y:poster.height/2;axis {x:1;y:0;z:0}angle:-peek.tiltY*7}]
        Repeater {
            model:3
            Rectangle {required property int index;x:-3-index*4;y:4-index*2;width:poster.width-2*x;height:poster.height+index*6;radius:12+index*4;color:"#000000";opacity:.2/(1+index)}
        }
        Picture {anchors.fill:parent;art:peek.tile?.art||null;radius:11}
        Item {
            anchors.fill:parent;anchors.margins:3;clip:true
            Rectangle {
                visible:peek.sweep<1;width:parent.width*.6;height:parent.height*1.5;y:-parent.height*.25;rotation:16
                x:parent.width*(peek.side>0?1.5-2.4*peek.sweep:-.9+2.4*peek.sweep)
                gradient:Gradient {orientation:Gradient.Horizontal;GradientStop {position:0;color:"#00ffffff"}GradientStop {position:.5;color:"#5cffffff"}GradientStop {position:1;color:"#00ffffff"}}
            }
        }
    }
    B.Btn {
        id:go;objectName:"peekKey"
        visible:!!peek.told?.act;x:peek.from.x;y:peek.keyY;width:peek.from.width;height:36;focusPolicy:Qt.NoFocus
        kind:"primary";symbol:peek.told?.symbol||"";size:width<110?12:14;pixels:width<110?12:13;text:peek.told?.act||""
        opacity:Math.min(1,peek.open*3)
        onHoveredChanged:if(!hovered)Qt.callLater(peek.over_)
        onClicked:{const run=peek.told.run;peek.off();run()}
    }
    function over_(){if(tile&&!go.hovered&&!tileHover.hovered)off()}
    // The pointer may come back from the key to its poster.
    HoverHandler {id:tileHover;parent:peek.tile||peek;enabled:!!peek.tile}
}
