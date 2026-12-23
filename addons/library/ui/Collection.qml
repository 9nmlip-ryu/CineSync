import QtQuick
import "qrc:/ui" as B
import QtQuick.Layouts
import QtQuick.Controls.Basic as Controls

Rectangle {
    id: page
    function focusSearch(){query.forceActiveFocus();query.selectAll()}
    property bool downloads: false
    property bool downloadEnabled: true
    property bool closable: true
    property bool day: false
    property bool posters: true
    property var rows: []
    property var transferStatus: ({})
    property bool completedTab: false
    readonly property int completedCount: downloads ? rows.filter(r=>!!r.completed).length : 0
    readonly property int activeCount: rows.length-completedCount
    readonly property var shownRows: downloads ? rows.filter(r=>!!r.completed===completedTab) : rows
    function setGroup(completed) {
        completedTab=completed
        shelf.positionViewAtBeginning()
    }
    property string summary: ""
    property string status: ""
    property string filterName: "全部影片"
    readonly property color ink: day ? "#1c2534" : "#eef1f6"
    readonly property color dim: day ? "#536073" : "#9aa3b2"
    readonly property color line: day ? "#d8dee6" : "#2a2f3a"
    readonly property color panel: day ? "#ffffff" : "#161920"
    readonly property color accent: B.Theme.accent
    readonly property bool grid: posters && !downloads
    signal action(string key, int ident)
    signal search(string query)
    color: day ? "#f3f5f8" : "#0e1014"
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
        property bool menu: false
        implicitHeight: 34
        implicitWidth: content.implicitWidth+(menu?18:0)+24
        radius: 10
        color: accent ? (hit.containsMouse ? B.Theme.bright : B.Theme.brand)
                      : (hit.containsMouse ? page.line : page.panel)
        border.color: accent ? color : page.line
        B.Icon {visible:button.menu;name:"down";size:12;tint:content.color;opacity:.8
            anchors.verticalCenter:parent.verticalCenter;anchors.left:content.right;anchors.leftMargin:6}
        Txt {
            id: content
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: button.menu?-9:0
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
                radius: 10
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
                    onTextChanged: if (!inputMethodComposing) debounce.restart()
                    onInputMethodComposingChanged: { if (inputMethodComposing) debounce.stop(); else debounce.restart() }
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
            Button { visible: !page.downloads; caption: page.filterName; menu: true; command: "filter" }
            Button { visible: !page.downloads; caption: page.grid ? "列表" : "海报"; command: "view" }
            Button { visible: page.downloads; caption: "清理缓存"; command: "cache" }
            Button { caption: page.downloads ? "下载设置" : "管理"; command: "manage" }
        }
        RowLayout {
            visible: page.downloads
            Layout.fillWidth:true
            spacing:6
            Switcher {
                day:page.day
                model:[{label:"下载中  "+page.activeCount,name:"activeDownloads"},{label:"已完成  "+page.completedCount,name:"completedDownloads"}]
                implicitWidth:220
                currentIndex:page.completedTab?1:0
                onPicked:index=>{page.setGroup(index===1);currentIndex=Qt.binding(()=>page.completedTab?1:0)}
            }
            Txt {
                objectName:"queueSummary"
                Layout.fillWidth:true;Layout.minimumWidth:0
                horizontalAlignment:Text.AlignRight
                font.pixelSize:12;color:page.dim
                text:page.transferStatus.limit?
                    ("活动 "+page.transferStatus.active+"/"+page.transferStatus.limit+"   排队 "+page.transferStatus.queued+
                     (page.width>660?"      ↓ "+page.transferStatus.down+"    ↑ "+page.transferStatus.up:"")):""
            }
            Button {
                objectName:"queueToggle"
                visible:!!page.transferStatus.active||!!page.transferStatus.queued||!!page.transferStatus.paused
                caption: page.transferStatus.paused?"继续队列":"暂停队列"
                command:"queue"
            }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            DragBar { objectName:"downloadBar"; view:shelf; day:page.day }
            GridView {
            id: shelf
            // Animate one viewport per entry. Progress and artwork changes never reset the clock.
            property real arrival:1
            property int firstShown:0
            property bool entered:false
            function reveal(){
                if(!visible||entered||count===0||height<=0||width<=0)return
                entered=true
                firstShown=Math.max(0,indexAt(contentX+1,contentY+1))
                if(!B.Theme.still)appear.restart()
            }
            onVisibleChanged:{if(!visible){entered=false;appear.stop();arrival=1}else Qt.callLater(reveal)}
            onCountChanged:if(!entered)Qt.callLater(reveal)
            onHeightChanged:if(!entered)Qt.callLater(reveal)
            onWidthChanged:if(!entered)Qt.callLater(reveal)
            onMovementStarted:{appear.stop();arrival=1}
            NumberAnimation{id:appear;target:shelf;property:"arrival";from:0;to:1;duration:B.Theme.motion*2}
            anchors.fill:parent
            clip: true
            cellWidth: page.grid ? width / Math.max(1,Math.floor(width/156)) : width
            cellHeight: page.grid ? Math.round(cellWidth*1.22)+64 : (page.downloads ? (page.completedTab?78:102) : 82)
            boundsBehavior: Flickable.StopAtBounds
            // Progress updates change the row data, not the lifetime of each delegate.
            model: 0
            function refresh() {
                if (model === page.shownRows.length) return
                let old=contentY-originY
                model=page.shownRows.length
                forceLayout()
                contentY=originY+Math.max(0,Math.min(old,contentHeight-height))
            }
            Component.onCompleted:refresh()
            Connections {target:page; function onShownRowsChanged(){shelf.refresh()}}
            delegate: Item {
                id: tile
                required property int index
                readonly property var row: page.shownRows[index] || {ident:0,title:"",sub:"",detail:"",badge:"",fraction:0}
                readonly property bool history: page.downloads && !!row.completed
                readonly property bool removed: history && !!row.deleted
                width: shelf.cellWidth
                height: shelf.cellHeight
                readonly property int offset:index-shelf.firstShown
                readonly property real shown:offset<0||offset>15?1:Math.max(0,Math.min(1,shelf.arrival*2-offset*.064))
                opacity:.30+.70*shown
                transform:Translate {y:6*(1-tile.shown)}
                Rectangle {
                    id: card
                    anchors.fill: parent
                    anchors.margins: 4
                    radius: tile.history ? 9 : 7
                    color: pointer.containsMouse ? page.line : page.panel
                    border.color: tile.history ? "transparent" : pointer.containsMouse ? page.accent : page.line
                    Rectangle {
                        id: art
                        x: page.grid ? 1 : 10
                        y: tile.history ? (parent.height-height)/2 : page.grid ? 1 : 9
                        width: page.grid ? parent.width-2 : 43
                        height: tile.history ? 40 : page.grid ? parent.height-58 : parent.height-18
                        radius: 6
                        opacity: tile.removed ? 0.47 : 1
                        color: tile.history ? B.Theme.brand : ["#38445c","#334a48","#514154","#534237","#354855"][tile.row.ident%5]
                        clip: true
                        Rectangle {
                            anchors.fill: parent
                            visible: page.grid && !tile.row.poster
                            gradient: Gradient {
                                GradientStop { position: 0; color: "#28ffffff" }
                                GradientStop { position: 1; color: "#400b1019" }
                            }
                        }
                        B.Icon {visible:tile.history;name:"play";tint:"white";size:23;anchors.centerIn:parent}
                        Txt {
                            visible: !tile.history
                            anchors.centerIn: parent
                            text: page.downloads ? (tile.row.queuePosition?"#"+tile.row.queuePosition:tile.row.completed?"✓":tile.row.active?"↓":"Ⅱ") : tile.row.title.slice(0,page.grid ? 2 : 1)
                            font.pixelSize: page.grid ? 38 : tile.row.queuePosition?14:22
                            font.bold: true
                            color: "#dce5ef"
                        }
                        Image {
                            anchors.fill: parent
                            asynchronous: true
                            sourceSize.width: 400
                            fillMode: Image.PreserveAspectCrop
                            source: tile.row.poster||""
                        }
                        Rectangle {
                            visible: page.grid
                            x: 9; y: 9
                            radius: 4
                            width: tag.implicitWidth+14
                            height: 22
                            color: "#bc10151a"
                            Txt { id: tag; anchors.centerIn: parent; color: "white"; font.pixelSize: 11; text: tile.row.badge }
                        }
                    }
                    Column {
                        z: 1
                        x: page.grid ? 11 : 66
                        width: Math.max(0,parent.width-x-(page.grid ? 9 : tile.history ? 83 : 37))
                        y: tile.history ? (parent.height-height)/2 : page.grid ? art.height+7 : 7
                        spacing: 1
                        B.Marquee {
                            font.family:Qt.platform.os==="osx"?"PingFang SC":"Microsoft YaHei UI"
                            renderType:Text.QtRendering
                            width:parent.width;height:22;font.weight:Font.DemiBold;text:tile.row.title
                            color:tile.removed?page.dim:page.ink
                            opacity:tile.removed ? 0.68 : 1
                            elide:tile.history?Text.ElideMiddle:Text.ElideRight
                        }
                        Row {
                            width:parent.width;height:18;spacing:15
                            Txt {
                                width:tile.history&&tile.row.detail?Math.max(0,Math.min(implicitWidth,parent.width-137)):parent.width
                                height:18;font.pixelSize:12;color:page.dim;text:tile.row.sub
                                opacity:tile.removed ? 0.65 : 1
                            }
                            Txt {
                                visible:tile.history;width:Math.max(0,parent.width-x);height:18
                                font.pixelSize:12;color:tile.row.partial?page.accent:page.dim;text:tile.row.detail
                            }
                        }
                        Txt { visible: !page.grid&&!tile.history; width: parent.width; height: 18; font.pixelSize: 12; color: page.dim; text: tile.row.detail }
                        Item { height: 4; width: 1; visible: page.downloads&&!tile.history }
                        Rectangle {
                            height: 4; width: parent.width
                            color: page.line
                            visible: page.downloads&&!tile.history
                            Rectangle {height: 4; width: parent.width*tile.row.fraction; color: page.accent}
                        }
                    }
                    Txt {visible: !page.grid&&!tile.history; anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; text: "•••"; color: page.dim}
                    MouseArea {
                        id: pointer
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        property int pressedId: 0
                        onPressed: pressedId = tile.row.ident
                        onClicked: if (pressedId && pressedId === tile.row.ident) page.action("item",pressedId)
                    }
                    Row {
                        visible:tile.history
                        anchors.right:parent.right;anchors.rightMargin:9;anchors.verticalCenter:parent.verticalCenter
                        Repeater {
                            model:tile.history?2:0
                            delegate:Rectangle {
                                required property int index
                                readonly property string hint:index===0?"任务选项":tile.removed?"仅移除下载记录":"播放本地文件"
                                width:34;height:34;radius:6
                                color:quick.containsMouse?page.line:"transparent"
                                Accessible.role:Accessible.Button;Accessible.name:hint
                                B.Icon {anchors.centerIn:parent;size:20;tint:quick.containsMouse?page.accent:page.dim
                                    name:parent.index===0?"more":tile.removed?"close":"play"}
                                Controls.ToolTip.visible:quick.containsMouse
                                Controls.ToolTip.delay:450
                                Controls.ToolTip.text:hint
                                MouseArea {
                                    id:quick;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor
                                    property int targetId:0
                                    property string op:""
                                    onPressed:{targetId=tile.row.ident;op=parent.index===0?"item":tile.removed?"forget":"open"}
                                    onClicked:if(targetId&&targetId===tile.row.ident)page.action(op,targetId)
                                }
                            }
                        }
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
        visible: page.shownRows.length===0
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
            text: query.text || page.filterName!=="全部影片" ? "没有匹配项" : page.downloads ? (page.completedTab?"还没有已完成的下载":"没有进行中的下载") : "从本地电影开始"
        }
        Txt {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            color: page.dim
            text: query.text || page.filterName!=="全部影片" ? "试试其他关键词或筛选条件" :
                page.downloads ? (page.completedTab?"校验完成的任务会显示在这里":"可以添加种子、磁力链接或查看已完成的任务") : (Qt.platform.os==="osx"?"仅扫描你选择的目录，使用内置播放器":"仅扫描你选择的目录，播放使用现有的 PotPlayer")
        }
    }
}
