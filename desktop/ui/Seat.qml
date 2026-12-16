import QtQuick
Item {
    id:tile
    property bool mine:false
    property bool hovered:false
    property string nickname
    property bool occupied:!!nickname
    readonly property bool round:Theme.shape===2
    readonly property color base:mine?Theme.brand:occupied?"#72dfb7":Theme.seat
    Rectangle {
        id:chair
        anchors.centerIn:parent
        width:tile.round?Math.min(tile.width,tile.height):tile.width
        height:tile.round?width:tile.height
        radius:tile.round?width/2:Theme.shape===1?height*Theme.radius/100:2
        color:tile.occupied?tile.base:tile.hovered?Theme.selected:Theme.realistic?Qt.darker(tile.base,1.55):"transparent"
        border.color:tile.hovered?Theme.accent:tile.base
        Rectangle {visible:Theme.realistic;anchors.fill:parent;anchors.margins:2;radius:Math.max(1,parent.radius-1)
            gradient:Gradient {
                GradientStop {position:0;color:"#45ffffff"}
                GradientStop {position:0.33;color:"#07ffffff"}
                GradientStop {position:0.79;color:"#30000000"}
                GradientStop {position:0.83;color:"#0fffffff"}
                GradientStop {position:1;color:"#33000000"}
            }
        }
        Repeater {
            model:Theme.realistic&&!tile.round?2:0
            Rectangle {
                required property int index
                x:index?chair.width-4:-1;y:chair.height*.38;width:5;height:chair.height*.55
                radius:2;color:tile.base;border.color:Qt.darker(tile.base,1.15)
            }
        }
        Txt {anchors.centerIn:parent;width:parent.width-3;font.pixelSize:12;font.bold:true;color:tile.mine?Theme.onBrand:"#07192e"
            horizontalAlignment:Text.AlignHCenter;text:tile.nickname}
    }
}
