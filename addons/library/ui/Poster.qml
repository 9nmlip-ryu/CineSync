import QtQuick
import "qrc:/ui" as B

// One poster on a wall or in a row, the same on every page of the library. Under the
// pointer it is taken off the wall by `peek`, which draws the larger one.
Item {
    id:tile
    property var art:null
    property string name             // below the poster, when there is one
    property string sub
    property string say              // for screen readers
    property real share:0
    property bool fresh:false
    property string mark             // a small word on the poster
    property bool follow:false
    property bool lit:false
    property bool grey:false         // the files are gone
    property bool waiting:false
    property bool flat:false         // grows upwards inside its own row only
    property var peek:null
    property var subject:null        // handed to peek.card()
    readonly property bool taken:!!peek&&peek.tile===tile
    readonly property real posterH:Math.round(width*1.5)
    signal picked()
    signal menu()
    signal over(bool on)
    height:posterH+(name?46:sub?26:0)
    activeFocusOnTab:true
    Accessible.role:Accessible.Button;Accessible.name:say||name
    Keys.onReturnPressed:picked()
    Keys.onSpacePressed:picked()
    Keys.onMenuPressed:menu()
    Item {
        id:card;width:parent.width;height:tile.posterH;opacity:tile.taken?0:1
        Picture {anchors.fill:parent;art:tile.art;grey:tile.grey;opacity:tile.grey?.8:1;visible:!tile.waiting}
        Rectangle {
            anchors.fill:parent;visible:tile.waiting;radius:9;color:B.Theme.btn;border.color:B.Theme.line
            Loader {anchors.centerIn:parent;active:tile.waiting;sourceComponent:B.LoadingMark {running:true;side:32}}
        }
        Rectangle {
            visible:tile.share>0;anchors {left:parent.left;right:parent.right;bottom:parent.bottom;margins:7}
            height:4;radius:2;color:"#b0000000"
            Rectangle {height:4;radius:2;width:Math.max(4,parent.width*tile.share);color:"#4f9cff"}
        }
        Rectangle {
            visible:tile.fresh||!!tile.mark;x:8;y:parent.height-height-(tile.share>0?16:9);height:19;width:word.implicitWidth+14;radius:6
            color:tile.fresh?B.Theme.brand:"#d90c1016"
            B.Txt {id:word;anchors.centerIn:parent;text:tile.fresh?"新":tile.mark;font.pixelSize:11;font.bold:true;color:tile.fresh?B.Theme.onBrand:"#eef1f6"}
        }
        Rectangle {
            visible:tile.follow;x:8;y:parent.height-height-9;width:21;height:19;radius:6;color:B.Theme.brand
            B.Icon {anchors.centerIn:parent;name:"check";size:12;tint:B.Theme.onBrand}
        }
        Rectangle {anchors.fill:parent;radius:9;color:"transparent";border.width:2.5;border.color:B.Theme.accent;visible:tile.lit||tile.activeFocus}
    }
    B.Txt {visible:!!tile.name;x:2;y:tile.posterH+6;width:parent.width-4;text:tile.name;font.weight:Font.Medium;font.pixelSize:14}
    B.Txt {visible:!!tile.sub;x:2;y:tile.posterH+(tile.name?25:6);width:parent.width-4;text:tile.sub;color:B.Theme.dim;font.pixelSize:12}
    HoverHandler {
        id:hover;acceptedDevices:PointerDevice.Mouse|PointerDevice.TouchPad
        cursorShape:Qt.PointingHandCursor
        readonly property bool found:hovered&&!tile.peek?.held
        onFoundChanged:{tile.over(found);if(tile.peek)found?tile.peek.ask(tile,point.position.x<tile.width/2?-1:1):tile.peek.leave(tile)}
        onPointChanged:if(tile.taken)tile.peek.point(point.position.x/tile.width*2-1,Math.min(1,point.position.y/tile.posterH*2-1))
    }
    Connections {target:tile.peek;ignoreUnknownSignals:true;function onRested(){if(hover.found)tile.peek.ask(tile,1)}}
    MouseArea {
        anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton
        onClicked:m=>{if(m.button===Qt.RightButton){tile.peek?.off();tile.menu()}else tile.picked()}
    }
    onVisibleChanged:if(!visible&&taken)peek.off()
    Component.onDestruction:if(taken)peek.off()
}
