import QtQuick
Item {
    property var shell: Window.window
    anchors.fill:parent;z:300
    visible:shell&&shell.visibility!==Window.Maximized&&shell.visibility!==Window.FullScreen
    Repeater {
        model:[Qt.LeftEdge,Qt.TopEdge,Qt.RightEdge,Qt.BottomEdge,Qt.LeftEdge|Qt.TopEdge,Qt.RightEdge|Qt.TopEdge,Qt.LeftEdge|Qt.BottomEdge,Qt.RightEdge|Qt.BottomEdge]
        delegate: MouseArea {
            required property int modelData
            readonly property int h:modelData&(Qt.RightEdge|Qt.LeftEdge)
            readonly property int v:modelData&(Qt.TopEdge|Qt.BottomEdge)
            width:h?(v?8:5):parent.width;height:v?(h?8:5):parent.height
            x:h===Qt.RightEdge?parent.width-width:0;y:v===Qt.BottomEdge?parent.height-height:0
            cursorShape:h&&v?((h===Qt.LeftEdge)===(v===Qt.TopEdge)?Qt.SizeFDiagCursor:Qt.SizeBDiagCursor):h?Qt.SizeHorCursor:Qt.SizeVerCursor
            onPressed:Window.window.startSystemResize(modelData)
        }
    }
}
