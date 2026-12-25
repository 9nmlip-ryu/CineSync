import QtQuick
import "qrc:/ui" as B

// One thing that happened on a day: a viewing, or an episode that came out. The same in
// the week and in the opened day of the month. Its keys lie over its picture.
Item {
    id:card
    required property var entry      // see Calendar.dayOf()
    property var art:null
    property var cal:null
    property bool dimmed:false
    property bool bright:false
    readonly property color tone:entry.tone
    readonly property bool viewing:!!entry.rows
    readonly property bool awake:hover.hovered||done.visualFocus||drop.visualFocus||activeFocus
    readonly property real shot:Math.round((width-8)*9/16)
    height:shot+4+(title.height+part.height)+7
    opacity:dimmed?.32:1
    Behavior on opacity {NumberAnimation {duration:B.Theme.fast}}
    activeFocusOnTab:true
    Accessible.role:Accessible.Button;Accessible.name:entry.title+"，"+entry.label
    Keys.onReturnPressed:cal.openEntry(entry)
    Keys.onSpacePressed:cal.openEntry(entry)
    HoverHandler {id:hover;cursorShape:Qt.PointingHandCursor}
    TapHandler {onTapped:card.cal.openEntry(card.entry)}
    Rectangle {
        anchors.fill:parent;radius:9
        color:card.entry.mark==="soon"||card.entry.mark==="new"?card.bright?Qt.alpha(card.tone,.34):"transparent":Qt.alpha(card.tone,card.bright?.34:hover.hovered?.28:.15)
        border.width:card.entry.mark==="soon"?0:card.bright||card.activeFocus?1.5:1;border.color:card.activeFocus?B.Theme.accent:Qt.alpha(card.tone,card.bright?1:.34)
    }
    // Not out yet: only an outline of dashes.
    Canvas {
        id:dashes;anchors.fill:parent;visible:card.entry.mark==="soon"
        property color tint:Qt.alpha(card.tone,.5)
        onTintChanged:requestPaint()
        onPaint:{const c=getContext("2d");c.reset();c.strokeStyle=tint;c.lineWidth=1.5;c.setLineDash([3,2.5]);c.beginPath();c.roundedRect(.75,.75,width-1.5,height-1.5,9,9);c.stroke()}
    }
    Picture {
        id:picture;x:4;y:4;width:parent.width-8;height:card.shot;radius:6;rim:false
        art:({title:"",hue:card.art?.hue||0,cover:card.art?.still||card.art?.cover||""})
        opacity:card.entry.mark==="soon"?.55:1
    }
    Rectangle {
        visible:!!card.entry.time;x:8;y:card.shot-height;width:clock.implicitWidth+10;height:17;radius:5;color:"#cc0b1019"
        B.Txt {id:clock;anchors.centerIn:parent;text:card.entry.time||"";font.pixelSize:11;color:"white"}
    }
    Rectangle {
        visible:card.viewing&&card.entry.share>0&&card.entry.share<1&&!card.entry.done;x:4;y:card.shot+1;width:parent.width-8;height:3;radius:1.5;color:"#80000000"
        Rectangle {height:3;radius:1.5;width:parent.width*(card.entry.share||0);color:"#4f9cff"}
    }
    B.Txt {id:title;x:7;y:card.shot+6;width:parent.width-14;height:19;text:card.entry.title;font.pixelSize:12;font.bold:true}
    B.Txt {id:part;x:7;y:card.shot+25;width:parent.width-14;height:15;text:card.entry.label;font.pixelSize:11;color:card.cal?card.cal.mixed(card.tone):B.Theme.dim}
    Rectangle {
        x:4;y:4;width:parent.width-8;height:card.shot;radius:6;color:"#c90a0e16"
        opacity:card.awake&&(done.visible||drop.visible)?1:0;visible:opacity>0
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:B.Theme.motion}}
        component Key:B.Btn {
            id:key
            property color tone
            width:parent.width;height:Math.max(18,Math.min(25,(card.shot-8)/2));rounding:7;pixels:card.width<100?11:12
            fill:Qt.tint("#10151f",Qt.alpha(tone,hovered?.52:.26));ink:Qt.tint("white",Qt.alpha(tone,.45))
        }
        Column {
            anchors.centerIn:parent;width:parent.width-10;spacing:3
            Key {
                id:done;objectName:"watchDone"
                visible:card.viewing||card.entry.markable;tone:card.entry.done?"#efb547":"#3fcf8e"
                text:card.entry.done?"标为未看完":"标为已看完";onClicked:card.cal.markEntry(card.entry,!card.entry.done)
            }
            Key {id:drop;objectName:"deleteWatch";visible:card.viewing;tone:"#ff6b5e";text:"删除";onClicked:card.cal.dropEntry(card.entry)}
        }
    }
}
