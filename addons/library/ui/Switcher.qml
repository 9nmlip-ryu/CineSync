import QtQuick
import "qrc:/ui" as B

// Segmented switch for the library's own pages, styled like the host's 成员 / 聊天 switch.
// Kept inside the module so it also loads in hosts that predate that control.
Rectangle {
    id:seg
    property var model:[]          // [{label, name, count}]
    property int currentIndex:0
    property bool day:false
    signal picked(int index)
    readonly property real cell:(width-6)/Math.max(1,model.length)
    implicitWidth:model.length*92+6;implicitHeight:34
    radius:10;color:day?"#e6eaf0":"#0b0d11";border.color:day?"#d8dee6":"#232833"
    Accessible.role:Accessible.PageTabList
    Rectangle {
        visible:seg.currentIndex>=0
        x:3+seg.currentIndex*seg.cell;y:3;width:seg.cell;height:seg.height-6;radius:8
        color:seg.day?"#ffffff":"#262b35";border.color:seg.day?"#d8dee6":"transparent"
        Behavior on x {enabled:B.Theme.still!==true;SpringAnimation {spring:B.Theme.springSnappy||7;damping:B.Theme.dampSnappy||.62;epsilon:.25}}
    }
    Repeater {
        model:seg.model
        Item {
            required property int index
            required property var modelData
            readonly property bool current:index===seg.currentIndex
            objectName:modelData.name||"segment"+index
            x:3+index*seg.cell;y:3;width:seg.cell;height:seg.height-6
            activeFocusOnTab:true
            Accessible.role:Accessible.PageTab;Accessible.name:modelData.label;Accessible.selected:current
            Keys.onReturnPressed:seg.choose(index)
            Text {
                id:word
                anchors.centerIn:parent;text:modelData.label
                font.family:Qt.platform.os==="osx"?"PingFang SC":"Microsoft YaHei UI";font.pixelSize:13
                font.weight:current?Font.DemiBold:Font.Normal
                color:current?(seg.day?"#1c2534":"#eef1f6"):(seg.day?"#536073":"#9aa3b2")
            }
            Rectangle {
                // Count at the label's top-right, like the rail's unread badges.
                visible:(modelData.count||0)>0
                width:Math.max(16,number.implicitWidth+8);height:16;radius:8;color:B.Theme.brand
                x:word.x+word.width+2;y:word.y-6
                Text {id:number;anchors.centerIn:parent;text:(modelData.count||0)>99?"99+":String(modelData.count||0);color:B.Theme.onBrand;font.pixelSize:10;font.bold:true}
            }
            MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:seg.choose(index)}
        }
    }
    function choose(index){if(currentIndex!==index){currentIndex=index;picked(index)}}
}
