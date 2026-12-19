import QtQuick

// A non-null panel keeps the ABI 1 sidebar and open tabs alive between sessions.
Item {
    required property var adapter
    required property string moduleIcon
    required property var paletteTokens
    readonly property bool sidebarConnected: false
    readonly property string sidebarLatencyText: ""
    readonly property bool light: paletteTokens.theme === "light"
    readonly property color accent: paletteTokens.accent || (light ? "#1664c7" : "#60acff")
    readonly property color ink: paletteTokens.text || (light ? "#1b283c" : "#eef3fa")
    readonly property color selected: light ? "#d8e8fb" : "#1d334d"
    readonly property color raised: light ? "#e5ebf2" : "#252b35"
    readonly property color green: light ? "#007654" : "#56d8a3"
    function openSettings() { adapter.restorePanel(true) }
    function trayMenu() { adapter.popupMenu() }
    anchors.fill: parent
    Text {
        anchors.centerIn: parent
        width: Math.min(400, parent.width)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: parent.ink
        text: parent.adapter?.failed ? parent.adapter.status + "\n点击重试" : "正在恢复网络代理…"
        TapHandler { onTapped: if (adapter?.failed) adapter.restorePanel(false) }
    }
}
