import QtQuick
MouseArea {
    id: split
    property bool horizontal:false
    property bool line:true
    property point start
    signal moved(real delta)
    signal finished()
    signal reset()
    // A press and release without moving: lets one handle both resize and toggle.
    signal tapped()
    property real travel:0
    cursorShape:horizontal?Qt.SplitHCursor:Qt.SplitVCursor
    hoverEnabled:true;preventStealing:true
    onPressed:mouse=>{start=mapToGlobal(mouse.x,mouse.y);travel=0}
    onPositionChanged:mouse=>{
        if(!pressed)return
        const p=mapToGlobal(mouse.x,mouse.y)
        const step=horizontal?p.x-start.x:p.y-start.y
        travel+=Math.abs(step)
        moved(step)
        start=p
    }
    Timer {id:singleTap;interval:Qt.styleHints.mouseDoubleClickInterval;onTriggered:split.tapped()}
    onReleased:{finished();if(travel<4)singleTap.restart()}
    onDoubleClicked:{singleTap.stop();travel=4;reset()}
    onCanceled:singleTap.stop()
    Rectangle {
        anchors.centerIn:parent
        width:split.horizontal?1:parent.width;height:split.horizontal?parent.height:1
        color:split.line?Theme.line:"transparent"
        Rectangle {
            width:split.horizontal?3:Math.min(44,parent.width/4)
            height:split.horizontal?Math.min(46,parent.height/4):3
            anchors.centerIn:parent;radius:2
            color:split.containsMouse||split.pressed?Theme.accent:Theme.dim;opacity:split.containsMouse?1:.5
        }
    }
}
