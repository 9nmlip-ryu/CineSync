import QtQuick

// Keep the normal Text responsible for layout and elision. The moving copy
// exists only for the clipped label currently under the pointer.
Item {
    id: frame
    property alias text: label.text
    property alias color: label.color
    property alias font: label.font
    property alias elide: label.elide
    property alias renderType: label.renderType
    property alias fontSizeMode: label.fontSizeMode
    property alias minimumPixelSize: label.minimumPixelSize
    readonly property bool truncated: label.truncated
    readonly property bool wanted: visible && enabled && width > 0 && truncated && hover.hovered
    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight
    clip: moving.active
    // Sit above the delegate's click area for hover only. Clicks, drags and
    // right-clicks still belong to the original delegate underneath.
    z: 1
    HoverHandler { id: hover; blocking: false }
    Txt {
        id: label
        anchors.fill: parent
        visible: !moving.active
    }
    function reset() {
        delay.stop()
        moving.active = false
        if (wanted) delay.restart()
    }
    onWantedChanged: reset()
    onTextChanged: reset()
    onWidthChanged: reset()
    Timer {
        id: delay
        interval: 360
        onTriggered: if (frame.wanted) moving.active = true
    }
    Loader {
        id: moving
        anchors.fill: parent
        active: false
        sourceComponent: Item {
            Txt {
                id: full
                objectName: "scrollingTitle"
                // As wide as the text and drawn once: moving it then costs one
                // textured rectangle and it can stand between two pixels.
                width: Math.ceil(implicitWidth)
                height: Math.ceil(frame.height)
                layer.enabled: true
                layer.smooth: true
                text: label.text
                color: label.color
                font: label.font
                renderType: label.renderType
                fontSizeMode: label.fontSizeMode
                minimumPixelSize: label.minimumPixelSize
                horizontalAlignment: Text.AlignLeft
                elide: Text.ElideNone
                readonly property real distance: Math.max(0, Math.ceil(contentWidth - frame.width))
                readonly property int travel: Math.max(360, Math.round(distance * 1000 / 52))
                SequentialAnimation on x {
                    running: full.distance > 0
                    loops: Animation.Infinite
                    NumberAnimation { from: 0; to: -full.distance; duration: full.travel }
                    PauseAnimation { duration: 900 }
                    NumberAnimation { from: -full.distance; to: 0; duration: full.travel }
                    PauseAnimation { duration: 900 }
                }
            }
        }
    }
}
