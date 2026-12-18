import QtQuick
import "qrc:/ui" as B

Item {
    id: bar
    required property var view
    property bool day: false
    property bool horizontal: false
    readonly property real extent: horizontal ? view.contentWidth : view.contentHeight
    readonly property real viewport: horizontal ? view.width : view.height
    readonly property real origin: horizontal ? view.originX : view.originY
    readonly property real offset: horizontal ? view.contentX : view.contentY
    readonly property real length: horizontal ? width : height
    readonly property real thumbSize: Math.min(length,Math.max(30,length*viewport/Math.max(1,extent)))
    readonly property real travel: Math.max(0,length-thumbSize)
    readonly property real maxScroll: Math.max(0,extent-viewport)
    readonly property real position: Math.min(travel,Math.max(0,(offset-origin)*travel/Math.max(1,maxScroll)))
    visible: maxScroll>1
    z: 20
    width: horizontal ? view.width : 13
    height: horizontal ? 13 : view.height
    x: view.x+(horizontal ? 0:view.width-width)
    y: view.y+(horizontal ? view.height-height:0)
    function scroll(p) {
        let value=origin+maxScroll*Math.min(1,Math.max(0,p/Math.max(1,travel)))
        if (horizontal) view.contentX=value
        else view.contentY=value
    }
    Rectangle {
        anchors.fill: parent
        radius: 4
        color: hit.containsMouse || hit.pressed ? (bar.day?"#180c2544":"#15ffffff") : "transparent"
    }
    Rectangle {
        x:bar.horizontal ? bar.position : (bar.width-width)/2
        y:bar.horizontal ? (bar.height-height)/2 : bar.position
        width:bar.horizontal ? bar.thumbSize : (hit.containsMouse||hit.pressed?9:6)
        height:bar.horizontal ? (hit.containsMouse||hit.pressed?9:6) : bar.thumbSize
        radius:4
        color:hit.pressed?B.Theme.brand:hit.containsMouse?"#92aac1":bar.day?"#95a7b6":"#52687d"
    }
    MouseArea {
        id:hit
        anchors.fill:parent
        hoverEnabled:true
        preventStealing:true
        cursorShape:Qt.PointingHandCursor
        property real grab:0
        onPressed: mouse=>{
            bar.view.cancelFlick()
            let p=bar.horizontal?mouse.x:mouse.y
            grab=p>=bar.position && p<=bar.position+bar.thumbSize ? p-bar.position : bar.thumbSize/2
            bar.scroll(p-grab)
        }
        onPositionChanged: mouse=>{if (pressed) bar.scroll((bar.horizontal?mouse.x:mouse.y)-grab)}
        onWheel: wheel=>{
            bar.view.cancelFlick()
            let delta=wheel.pixelDelta.y||wheel.pixelDelta.x||wheel.angleDelta.y*.65||wheel.angleDelta.x*.65
            bar.scroll(bar.position-delta*bar.travel/Math.max(1,bar.maxScroll))
            wheel.accepted=true
        }
    }
}
