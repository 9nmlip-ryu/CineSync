import QtQuick
import QtQuick.Layouts

Card {
    id: panel
    objectName: "extensionManager"
    required property bool syncAvailable
    required property bool automatic
    property bool expanded: false
    property var info: ({})
    property string message: ""
    property string waitingFor: ""
    readonly property string connected: webPlayer.extensionVersion ? webPlayer.extensionBrowser : ""
    readonly property bool unidentified: !!webPlayer.extensionVersion && !connected
    implicitHeight: fields.implicitHeight + 28
    Layout.fillWidth: true

    function refresh() { info = desk.extensionInfo() }
    function showStatus() {
        message = desk.extensionStatus
        dismiss.restart()
    }
    Timer {
        id: dismiss; interval: 16000
        onTriggered: { panel.message = ""; panel.waitingFor = "" }
    }
    // It may be built on the page that is already open.
    Component.onCompleted: if (visible) refresh()
    onVisibleChanged: {
        if (visible) refresh()
        else { expanded = false; message = ""; waitingFor = "" }
    }
    Connections {
        target: panel.Window.window
        function onActiveChanged() { if (panel.visible && panel.Window.window.active) panel.refresh() }
    }
    onConnectedChanged: {
        if (connected && waitingFor === connected) {
            waitingFor = ""
            message = ""
        }
    }
    component Divider: Rectangle {
        implicitHeight: 1; Layout.fillWidth: true; color: Theme.line
    }
    ColumnLayout {
        id: fields
        x: 17; y: 14; width: parent.width - 34; spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Txt { text: "浏览器连接"; font.pixelSize: 16; font.weight: Font.DemiBold; Layout.fillWidth: true }
            Btn {
                objectName: "extensionMore"
                text: panel.expanded ? "收起" : "更多"
                symbol: panel.expanded ? "down" : "more"
                ink: panel.expanded ? Theme.accent : Theme.dim
                onClicked: panel.expanded = !panel.expanded
            }
        }
        Repeater {
            model: panel.info.browsers || []
            delegate: RowLayout {
                id: row
                required property var modelData
                readonly property string key: modelData.key
                readonly property bool linked: panel.connected === key
                readonly property string name: key === "Edge" ? "Microsoft Edge" : "Google Chrome"
                Layout.fillWidth: true; Layout.minimumHeight: 48; spacing: 12
                Item {
                    Layout.preferredWidth: 36; Layout.preferredHeight: 36
                    Image {
                        id: logo; anchors.fill: parent; source: row.modelData.icon || ""
                        fillMode: Image.PreserveAspectFit; mipmap: true
                    }
                    Rectangle {
                        anchors.fill: parent; radius: 10; color: Theme.btn; visible: logo.status !== Image.Ready
                        Icon { name: "browser"; size: 21; tint: Theme.dim; anchors.centerIn: parent }
                    }
                }
                ColumnLayout {
                    spacing: 3; Layout.fillWidth: true; Layout.minimumWidth: 0
                    Txt { text: row.name; font.pixelSize: 15; Layout.fillWidth: true }
                    RowLayout {
                        spacing: 6; Layout.fillWidth: true
                        Rectangle { width: 7; height: 7; radius: 4; color: row.linked ? Theme.green : Theme.dim }
                        Txt {
                            objectName: "extensionState" + row.key
                            Layout.fillWidth: true; font.pixelSize: 12
                            color: row.linked ? Theme.green : Theme.dim
                            text: row.linked ? "已连接  ·  v" + webPlayer.extensionVersion :
                                  !row.modelData.found ? "未检测到浏览器" :
                                  !panel.syncAvailable ? "仅用于收藏网页" :
                                  !webPlayer.enabled ? "桌面连接已关闭" :
                                  panel.waitingFor === row.key ? "等待扩展连接" : "未连接"
                        }
                    }
                }
                Btn {
                    objectName: "extensionAction" + row.key
                    visible: row.modelData.found || row.linked
                    kind: row.linked ? "normal" : "outline"
                    text: row.linked ? "管理" : "加载扩展"
                    tip: row.linked ? "打开扩展管理页" : "复制扩展目录路径并打开浏览器扩展页"
                    onClicked: {
                        if (row.linked) desk.manageBrowserExtension(row.key)
                        else if (desk.prepareBrowserExtension(row.key) && !panel.connected) panel.waitingFor = row.key
                        panel.showStatus()
                        panel.refresh()
                    }
                }
            }
        }
        Txt {
            Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone; font.pixelSize: 13
            visible: !!text; color: Theme.dim
            text: panel.message || (panel.info.browsers && !panel.connected && !panel.unidentified &&
                !panel.info.browsers.some(b => b.found) ? "未在常用位置找到浏览器。可从「更多」复制路径，在浏览器中手动加载。" :
                panel.unidentified ? "已有扩展连接  ·  v" + webPlayer.extensionVersion + "  ·  浏览器类型未知" :
                panel.connected && panel.info.local && panel.info.local !== webPlayer.extensionVersion ?
                "固定目录为 v" + panel.info.local + "，与正在运行的扩展版本不同。" : "")
        }
        Divider {}
        RowLayout {
            Layout.fillWidth: true; Layout.minimumHeight: 30
            Txt { text: "随客户端自动更新"; Layout.fillWidth: true }
            SwitchBar {
                objectName: "extensionAuto"
                Accessible.name: "随客户端自动更新"
                checked: panel.automatic
                onClicked: {
                    desk.preference("extensionAuto", checked)
                    panel.refresh()
                    panel.showStatus()
                }
            }
        }
        ColumnLayout {
            visible: panel.expanded; Layout.fillWidth: true; spacing: 10
            Divider {}
            Txt {
                Layout.fillWidth: true; color: Theme.dim; font.pixelSize: 13
                text: "内置版本  v" + (panel.info.bundled || "—") + "     固定目录  " +
                      (panel.info.local ? "v" + panel.info.local : "未就绪")
            }
            Flow {
                Layout.fillWidth: true; Layout.preferredHeight: implicitHeight; spacing: 7
                Btn {
                    objectName: "extensionCopy"; text: "复制路径"; symbol: "copy"; kind: "normal"
                    onClicked: {
                        if (desk.copyExtensionPath()) { panel.message = "已复制扩展目录路径"; dismiss.restart() }
                        else panel.showStatus()
                        panel.refresh()
                    }
                }
                Btn { text: "打开目录"; kind: "normal"; onClicked: desk.openExtension() }
                Btn {
                    objectName: "extensionRepair"; text: "检查与修复"; kind: "normal"
                    tip: "核对并修复固定目录中的扩展文件"
                    onClicked: { desk.syncExtension(true); panel.refresh(); panel.showStatus() }
                }
            }
            Txt {
                Layout.fillWidth: true; wrapMode: Text.Wrap; elide: Text.ElideNone
                font.pixelSize: 12; color: Theme.dim
                text: "首次加载需在浏览器扩展页打开开发者模式，选择「加载已解压的扩展」并粘贴目录路径。一次只能连接一个浏览器。"
            }
        }
    }
}
