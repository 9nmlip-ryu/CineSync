import QtQuick
import "qrc:/ui" as B
import QtQuick.Layouts

Rectangle {
    id: page
    property bool downloads: false
    property bool downloadEnabled: true
    property bool closable: true
    property bool day: false
    property bool posters: true
    property var rows: []
    property string summary: ""
    property string status: ""
    property string filterName: "全部影片"
    readonly property color ink: day ? "#1d2736" : "#edf0f5"
    readonly property color dim: day ? "#4e5b70" : "#a9b0bd"
    readonly property color line: day ? "#c6ced9" : "#303441"
    readonly property color panel: day ? "#eaeef3" : "#181b22"
    readonly property color accent: B.Theme.accent
    readonly property bool grid: posters && !downloads
    signal action(string key, int ident)
    signal search(string query)
    color: day ? "#dfe3e9" : "#101216"
    component Txt: Text {
        color: page.ink
        font.family:Qt.platform.os==="osx"?"PingFang SC":"Microsoft YaHei UI"
        font.pixelSize: 14
        textFormat: Text.PlainText
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    component Button: Rectangle {
        id: button
        property string caption
        property string command
        property bool accent: false
        implicitHeight: 34
        implicitWidth: content.implicitWidth+24
        radius: 6
        color: accent ? (hit.containsMouse ? B.Theme.bright : B.Theme.brand)
                      : (hit.containsMouse ? page.line : page.panel)
        border.color: accent ? color : page.line
        Txt {
            id: content
            anchors.centerIn: parent
            text: button.caption
            font.pixelSize: 13
            font.weight: Font.DemiBold
            color: button.accent ? B.Theme.onBrand : page.ink
        }
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: caption
        Keys.onReturnPressed: page.action(command,0)
        MouseArea {
            id: hit
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: page.action(button.command,0)
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: page.width < 620 ? 15 : 24
        spacing: 15
        RowLayout {
            spacing: 8
            Layout.fillWidth: true
            Txt {
                text: page.downloads ? "下载管理" : "影视库"
                font.pixelSize: 23
                font.bold: true
            }
            Txt { text: page.width < 620 ? summary.split("    ")[0] : summary; color: page.dim; font.pixelSize: 12; Layout.fillWidth: true }
            Button {
                objectName: "legacyDownloadShortcut"
                caption: "↓ 下载管理"
                command: "downloads"
                visible: !page.downloads && page.downloadEnabled
            }
            Button { caption: page.downloads ? "磁力链接" : "重扫"; command: page.downloads ? "magnet" : "scan" }
            Button { caption: page.downloads ? "＋ 种子" : "＋ 添加目录"; command: "add"; accent: true }
            Button { visible: page.closable; caption: "×"; command: "close"; implicitWidth: 34 }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 35
                color: page.panel
                border.color: query.activeFocus ? page.accent : page.line
                radius: 6
                TextInput {
                    id: query
                    objectName: "search"
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    clip: true
                    verticalAlignment: TextInput.AlignVCenter
                    font.family:Qt.platform.os==="osx"?"PingFang SC":"Microsoft YaHei UI"
                    font.pixelSize: 13
                    color: page.ink
                    selectionColor: B.Theme.deep
                    selectByMouse: true
                    onTextChanged: debounce.restart()
                    Timer { id: debounce; interval: 140; onTriggered: page.search(query.text) }
                    Txt {
                        anchors.fill: parent
                        visible: !query.text && !query.preeditText
                        text: page.downloads ? "搜索下载任务" : "搜索片名、年份、季集或画质"
                        font.pixelSize: 13
                        color: page.dim
                    }
                }
            }
            Button { visible: !page.downloads; caption: page.filterName + "  ﹀"; command: "filter" }
            Button { visible: !page.downloads; caption: page.grid ? "列表" : "海报"; command: "view" }
            Button { caption: page.downloads ? "限速与设置" : "管理"; command: "manage" }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            DragBar { objectName:"downloadBar"; view:shelf; day:page.day }
            GridView {
            id: shelf
            anchors.fill:parent
            clip: true
            cellWidth: page.grid ? width / Math.max(1,Math.floor(width/156)) : width
            cellHeight: page.grid ? Math.round(cellWidth*1.22)+64 : (page.downloads ? 102 : 82)
            boundsBehavior: Flickable.StopAtBounds
            model: []
            function refresh() {
                let old=contentY-originY
                model=page.rows
                forceLayout()
                contentY=originY+Math.max(0,Math.min(old,contentHeight-height))
            }
            Component.onCompleted:refresh()
            Connections {target:page; function onRowsChanged(){shelf.refresh()}}
            delegate: Item {
                id: tile
                required property var modelData
                required property int index
                width: shelf.cellWidth
                height: shelf.cellHeight
                Rectangle {
                    id: card
                    anchors.fill: parent
                    anchors.margins: 4
                    radius: 7
                    color: pointer.containsMouse ? page.line : page.panel
                    border.color: pointer.containsMouse ? page.accent : page.line
                    Rectangle {
                        id: art
                        x: page.grid ? 1 : 10
                        y: page.grid ? 1 : 9
                        width: page.grid ? parent.width-2 : 43
                        height: page.grid ? parent.height-58 : parent.height-18
                        radius: 6
                        color: ["#38445c","#334a48","#514154","#534237","#354855"][tile.modelData.ident%5]
                        clip: true
                        Rectangle {
                            anchors.fill: parent
                            visible: page.grid && !tile.modelData.poster
                            gradient: Gradient {
                                GradientStop { position: 0; color: "#28ffffff" }
                                GradientStop { position: 1; color: "#400b1019" }
                            }
                        }
                        Txt {
                            anchors.centerIn: parent
                            text: page.downloads ? "↓" : tile.modelData.title.slice(0,page.grid ? 2 : 1)
                            font.pixelSize: page.grid ? 38 : 22
                            font.bold: true
                            color: "#dce5ef"
                        }
                        Image {
                            anchors.fill: parent
                            asynchronous: true
                            sourceSize.width: 400
                            fillMode: Image.PreserveAspectCrop
                            source: tile.modelData.poster||""
                        }
                        Rectangle {
                            visible: page.grid
                            x: 9; y: 9
                            radius: 4
                            width: tag.implicitWidth+14
                            height: 22
                            color: "#bc10151a"
                            Txt { id: tag; anchors.centerIn: parent; color: "white"; font.pixelSize: 11; text: tile.modelData.badge }
                        }
                    }
                    Column {
                        x: page.grid ? 11 : 66
                        width: parent.width-x-(page.grid ? 9 : 37)
                        y: page.grid ? art.height+7 : 7
                        spacing: 1
                        Txt { width: parent.width; height: 22; font.weight: Font.DemiBold; text: tile.modelData.title }
                        Txt { width: parent.width; height: 18; font.pixelSize: 12; color: page.dim; text: tile.modelData.sub }
                        Txt { visible: !page.grid; width: parent.width; height: 18; font.pixelSize: 12; color: page.dim; text: tile.modelData.detail }
                        Item { height: 4; width: 1; visible: page.downloads }
                        Rectangle {
                            height: 4; width: parent.width
                            color: page.line
                            visible: page.downloads
                            Rectangle {height: 4; width: parent.width*tile.modelData.fraction; color: page.accent}
                        }
                    }
                    Txt {visible: !page.grid; anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; text: "•••"; color: page.dim}
                    MouseArea {
                        id: pointer
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.action("item",tile.modelData.ident)
                    }
                }
            }
            }
        }
        Txt {
            Layout.fillWidth: true
            font.pixelSize: 12
            color: page.dim
            text: page.status
        }
    }
    Column {
        anchors.centerIn: parent
        width: parent.width-50
        visible: page.rows.length===0
        spacing: 13
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 68; height: 68; radius: 16
            color: B.Theme.selected
            Txt { anchors.centerIn: parent; font.pixelSize: 30; color: page.accent; text: page.downloads ? "↓" : "▶" }
        }
        Txt {
            anchors.horizontalCenter: parent.horizontalCenter
            font.pixelSize: 19; font.bold: true
            text: query.text || page.filterName!=="全部影片" ? "没有匹配项" : page.downloads ? "还没有下载任务" : "从本地电影开始"
        }
        Txt {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            color: page.dim
            text: query.text || page.filterName!=="全部影片" ? "试试其他关键词或筛选条件" :
                page.downloads ? "添加种子或磁力链接，校验完成后自动入库" : (Qt.platform.os==="osx"?"仅扫描你选择的目录，使用内置播放器":"仅扫描你选择的目录，播放使用现有的 PotPlayer")
        }
    }
}
