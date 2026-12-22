import QtQuick
import QtQuick.Layouts
Sheet {
    id:sheet;title:"互动把手的位置";width:568;objectName:"positionSheet"
    onVisibleChanged:if(visible)preview.forceActiveFocus()
    HandlePosition {id:pos;w:preview.width;h:preview.height}
    Rectangle {
        id:preview;Layout.fillWidth:true;Layout.preferredHeight:292
        radius:12;color:Theme.field;clip:true;focus:true
        Keys.onLeftPressed:pos.save(false,pos.level)
        Keys.onRightPressed:pos.save(true,pos.level)
        Keys.onUpPressed:pos.save(pos.right,pos.level-.02)
        Keys.onDownPressed:pos.save(pos.right,pos.level+.02)
        Rectangle {width:parent.width;height:25;color:Theme.edge;opacity:.65}
        Txt {x:12;height:25;text:"PotPlayer";font.pixelSize:12}
        Rectangle {y:parent.height-height;width:parent.width;height:32;color:Theme.edge;opacity:.65}
        Txt {x:14;y:parent.height-32;height:32;text:"▶     00:34     ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━     2:07:07";color:Theme.dim}
        Txt {anchors.horizontalCenter:parent.horizontalCenter;y:218;text:"字幕位置";color:Theme.dim}
        Repeater {
            model:6
            Item {
                required property int index
                property real level:[.26,.50,.70][index%3]
                x:(index<3?40:preview.width-40)-18;y:level*preview.height-18;width:36;height:36
                Rectangle {anchors.centerIn:parent;width:10;height:10;radius:5;color:dot.containsMouse?Theme.accent:Theme.dim}
                MouseArea {id:dot;anchors.fill:parent;hoverEnabled:true;onClicked:pos.save(parent.index>=3,parent.level)}
            }
        }
        Rectangle {
            width:320;height:84;x:pos.right?preview.width-width-72:72;y:Math.max(30,Math.min(132,pos.cy-42))
            color:Theme.card;border.color:Theme.edge;radius:14;opacity:pos.dragging?.35:1
            Txt {x:10;y:5;height:36;text:desk.interaction.marks.join("   ");font.pixelSize:18}
            Rectangle {x:10;y:42;width:parent.width-20;height:32;color:Theme.field;radius:8
                Txt {x:10;height:parent.height;color:Theme.dim;text:"发弹幕，也会留在影厅聊天"}}
        }
        Rectangle {
            id:handle;objectName:"previewHandle";width:40;height:40;radius:20;color:Theme.selected;border.color:Theme.edge
            x:pos.cx-20;y:pos.cy-20;scale:pos.dragging&&!Theme.still?1.08:1
            Behavior on x {enabled:!pos.dragging;NumberAnimation{duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
            Behavior on y {enabled:!pos.dragging;NumberAnimation{duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
            Icon {anchors.centerIn:parent;size:20;tint:Theme.accent;name:"chatSmile"}
            MouseArea {
                anchors.fill:parent;cursorShape:Qt.SizeAllCursor
                onPressed:m=>pos.press(handle.x+m.x,handle.y+m.y)
                onPositionChanged:m=>{if(pressed)pos.move(handle.x+m.x,handle.y+m.y)}
                onReleased:pos.release(false)
                onCanceled:pos.release(true)
            }
        }
    }
    RowLayout {
        Layout.fillWidth:true
        Txt {text:pos.caption;Layout.fillWidth:true}
        Btn {text:"恢复默认";onClicked:pos.save(false,.5)}
        Btn {text:"完成";kind:"primary";onClicked:sheet.close()}
    }
}
