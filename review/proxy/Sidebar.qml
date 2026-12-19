import QtQuick
import QtQuick.Layouts

Rectangle {
    id: row
    required property var panel
    property bool selected: false
    property bool compact: false
    property bool hostShowsActivity: false
    property alias icon: official
    property alias delayLabel: latency
    property alias dot: status
    signal requested()
    implicitWidth: compact ? 40 : 160
    implicitHeight: 37
    radius: 8
    visible: !!panel
    color: panel && selected ? panel.selected : hover.hovered && panel ? panel.raised : "transparent"
    Accessible.role: Accessible.Button
    Accessible.name: "网络代理" + (panel && panel.sidebarConnected ? " 已连接 " + panel.sidebarLatencyText : "")
    Accessible.onPressAction: requested()
    Rectangle {
        visible: row.selected
        anchors.verticalCenter: parent.verticalCenter
        width: 3
        height: 18
        radius: 2
        color: row.panel ? row.panel.accent : "transparent"
    }
    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: row.compact ? 0 : 10
        spacing: 8
        Image {
            id: official
            readonly property color tint:row.panel ? (row.selected ? row.panel.accent : row.panel.ink) : "transparent"
            sourceSize.width: Math.ceil(20*Screen.devicePixelRatio)
            sourceSize.height: Math.ceil(20*Screen.devicePixelRatio)
            source: "data:image/svg+xml;charset=utf-8," + encodeURIComponent(
                '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">' +
                '<path fill="none" stroke="'+tint+'" stroke-width="1.8" stroke-linejoin="round" stroke-linecap="round" d="M8 5h9.5a3.5 3.5 0 0 1 0 7h-11a3.5 3.5 0 0 0 0 7H16 M8 5a2.5 2.5 0 1 1-5 0 2.5 2.5 0 1 1 5 0 M21 19a2.5 2.5 0 1 1-5 0 2.5 2.5 0 1 1 5 0"/></svg>')
            Layout.preferredWidth: 20
            Layout.preferredHeight: 20
            fillMode: Image.PreserveAspectFit
            mipmap: true
        }
        Text {
            visible: !row.compact
            text: "网络代理"
            font.family: "Microsoft YaHei UI"
            font.pixelSize: 13
            font.weight: Font.DemiBold
            color: row.panel ? (row.selected ? row.panel.accent : row.panel.ink) : "transparent"
            elide: Text.ElideRight
            Layout.fillWidth: true
        }
        Row {
            visible: !row.compact
            spacing: 5
            Text {
                id: latency
                objectName: "netchSidebarLatency"
                text: row.panel ? row.panel.sidebarLatencyText : ""
                visible: text.length > 0
                font.family: "Microsoft YaHei UI"
                font.pixelSize: 12
                color: row.panel ? row.panel.green : "transparent"
            }
            Rectangle {
                id: status
                objectName: "netchSidebarDot"
                anchors.verticalCenter: parent.verticalCenter
                visible: !row.hostShowsActivity && !!row.panel && row.panel.sidebarConnected
                width: 7
                height: 7
                radius: 4
                color: row.panel ? row.panel.green : "transparent"
            }
        }
    }
    HoverHandler {id: hover; cursorShape: Qt.PointingHandCursor}
    TapHandler {onTapped: row.requested()}
    TapHandler {acceptedButtons: Qt.RightButton;onTapped: if(row.panel)row.panel.trayMenu()}
}
