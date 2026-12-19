import QtQuick

// Segmented switch with a sliding thumb, e.g. 成员 / 聊天.
Rectangle {
    id:seg
    property var model:[]
    property int currentIndex:0
    signal picked(int index)
    readonly property int count:model.length
    readonly property real cell:(width-6)/Math.max(1,model.length)
    implicitWidth:model.length*72+6;implicitHeight:34
    radius:10;color:Theme.segment;border.color:Theme.line
    Accessible.role:Accessible.PageTabList
    Rectangle {
        x:3+seg.currentIndex*seg.cell;y:3;width:seg.cell;height:seg.height-6;radius:8
        color:Theme.checked;border.color:Theme.day?Theme.line:"transparent"
        Behavior on x {enabled:!Theme.still;SpringAnimation {spring:Theme.springSnappy;damping:Theme.dampSnappy;epsilon:.25}}
    }
    Repeater {
        model:seg.model
        Item {
            required property int index
            required property string modelData
            objectName:"segment"+index
            x:3+index*seg.cell;y:3;width:seg.cell;height:seg.height-6
            Accessible.role:Accessible.PageTab;Accessible.name:modelData;Accessible.selected:index===seg.currentIndex
            Txt {
                anchors.centerIn:parent;text:modelData;font.pixelSize:Theme.textSmall
                color:index===seg.currentIndex?Theme.ink:Theme.dim
            }
            MouseArea {
                anchors.fill:parent;cursorShape:Qt.PointingHandCursor
                onClicked:{if(seg.currentIndex!==index){seg.currentIndex=index;seg.picked(index)}}
            }
        }
    }
}
