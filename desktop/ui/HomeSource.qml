pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Popup {
    id: chooser
    objectName: "homeSource"
    required property var room
    required property var rows
    required property var provider
    property string selectPath: ""
    signal openLibrary()

    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true
    focus: true
    padding: width < 410 ? 12 : 18
    width: Math.min(548, parent ? parent.width - 22 : 548)
    height: Math.min(parent ? parent.height - 22 : 570,
                     !catalog.length ? 248 : 205 + (catalog.length>columns?44:0) + Math.min(2, Math.ceil(works.length / columns)) * tileHeight)
    background: Card { raised:true; radius: Theme.cornerCard }
    // While it grows, the content is scaled as one picture.
    Binding {target:chooser.contentItem;property:"layer.enabled";value:chooser.scale!==1}
    Binding {target:chooser.contentItem;property:"layer.smooth";value:true}
    enter: Transition {
        NumberAnimation { property:"scale"; from:.97; to:1; duration:Theme.motion; easing.type:Easing.OutCubic }
        NumberAnimation { property:"opacity"; from:0; to:1; duration:Theme.motion }
    }
    exit: Transition { NumberAnimation { property:"opacity"; to:0; duration:Theme.fast } }

    readonly property int columns: width < 430 ? 3 : 4
    readonly property int tileHeight: Math.round((availableWidth / columns - 18) * 1.24) + 42
    property bool browsing: false
    property bool submitting: false
    property string workKey: ""
    property string choice: ""
    property string message: ""
    property string session: ""
    property var originalProvider
    property var generation
    readonly property string currentSession: JSON.stringify([room.me, room.leader, room.leading, room.mumbleChannel,
                                                              room.film, room.ep, room.mediaPath, room.utc])
    readonly property bool leader: !!room.leading
    readonly property bool replacing: !!(room.film || room.local || room.selected || room.mediaPath)
    readonly property bool changedRoom: browsing && (session !== currentSession || !room.online)
    readonly property bool changedProvider: browsing && provider !== originalProvider
    readonly property bool online: !!room.online
    onOnlineChanged: if (!online && visible) close()

    function episodeLabel(code) {
        const match = /^S(\d+)E(\d+)$/i.exec(code)
        if (!match || !Number(match[2])) return code
        return (Number(match[1]) !== 1 ? "第 " + Number(match[1]) + " 季 " : "") + "第 " + Number(match[2]) + " 集"
    }
    // Keep the full, unfiltered catalogue local to this popup. Searching the
    // library itself would change the user's view in the other tab.
    readonly property var catalog: {
        if (!browsing || !provider) return []
        const groups = new Map()
        for (const row of rows || []) {
            if (!row.ident) continue
            const key = String(row.groupId || row.ident)
            if (!groups.has(key))
                groups.set(key, {key, title:row.homeTitle || row.displayTitle || row.work || row.title || row.filename || "未命名影片",
                                 poster:row.poster || "", items:[]})
            const items = groups.get(key).items
            const parts = row.web && row.parts?.length ? row.parts : [null]
            for (const part of parts) {
                const ep = part ? part.episode || "" : row.ep || ""
                const path = part ? part.url : row.web ? row.url : row.path
                const keyParts = [row.ident, path, row.sample || "", ep]
                const caption = [episodeLabel(ep), row.web ? (!ep ? part?.title || row.folder : "") : row.quality]
                                .filter(Boolean).join(" · ")
                items.push({row, part, ep, path, caption:caption || row.filename || row.title || "影片",
                            identity:JSON.stringify(keyParts)})
            }
        }
        for (const group of groups.values()) {
            const counts = new Map()
            for (const file of group.items) counts.set(file.caption, (counts.get(file.caption) || 0) + 1)
            for (const file of group.items)
                if (counts.get(file.caption) > 1)
                    file.caption += " · " + (file.part?.title || file.row.edition || file.row.filename || "#" + file.row.ident)
            group.items.sort((a,b) => a.ep.localeCompare(b.ep) || Number(!!b.row.preferred) - Number(!!a.row.preferred))
        }
        return Array.from(groups.values())
    }
    readonly property var works: {
        const term=filter.text.trim().toLowerCase()
        if (!term || catalog.length<=columns) return catalog
        return catalog.filter(w=>w.title.toLowerCase().includes(term)||
            w.items.some(i=>[i.row.title,i.row.work,i.row.filename,i.caption].join(" ").toLowerCase().includes(term)))
    }
    readonly property var work: works.find(w => w.key === workKey)
    readonly property int fileIndex: work ? work.items.findIndex(f => f.identity === choice) : -1
    readonly property var file: fileIndex >= 0 ? work.items[fileIndex] : null
    readonly property bool stale: !!choice && !file
    readonly property bool web: !!file?.row.web
    function pick(index, path) {
        const w = works[index]
        if (!w) return
        const f = (path && w.items.find(item => item.path === path)) || w.items[0]
        workKey = w.key
        choice = f.identity
        grid.currentIndex = index
        message = ""
    }
    onAboutToShow: {
        filter.clear()
        originalProvider = provider
        submitting = false
        session = currentSession
        generation = desk.invokeService("media.generation", {})
        choice = ""
        workKey = ""
        message = ""
        browsing = true
        const path = room.mediaPath || selectPath
        const index = path ? works.findIndex(w => w.items.some(item => item.path === path)) : -1
        pick(Math.max(0, index), path)
    }
    onOpened: {
        if (works.length) {
            grid.positionViewAtIndex(Math.max(0, grid.currentIndex), GridView.Contain)
            grid.forceActiveFocus()
        } else localFile.forceActiveFocus()
    }
    onClosed: {
        browsing = false
        originalProvider = null
        choice = ""
    }

    function submit(manual) {
        if (!browsing || !online || changedRoom || submitting) return
        if (generation !== desk.invokeService("media.generation", {})) {
            message = "当前片源已改变，请重新打开选片"
            return
        }
        if (desk.invokeService("state", {}).opening) {
            message = "正在打开片源，请稍后重试"
            return
        }
        if (manual) {
            submitting = true
            close()
            desk.action("homeManual", 0)
            return
        }
        const selected = file
        const library = provider
        if (!selected?.path || stale || changedProvider || !library || typeof library.action !== "function" ||
                (selected.part && typeof library.webPart !== "function")) {
            message = "此片源不可用，请重新选择"
            return
        }
        const announce = leader && !web
        submitting = true
        close()
        if (selected.part) library.webPart(selected.row.ident, selected.path, "open")
        else library.action(announce ? "together" : "play", selected.row.ident)
    }

    contentItem: ColumnLayout {
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Txt {
                text: chooser.leader ? "选择影厅片源" : "选择本机片源"
                font.pixelSize: Theme.textTitle
                font.bold: true
                Layout.fillWidth: true
            }
            Btn { objectName:"homeSourceClose"; symbol:"close"; tip:"关闭选片"; onClicked:chooser.close() }
        }
        Field {
            id:filter;objectName:"homeSourceFilter"
            visible:chooser.catalog.length>chooser.columns
            Layout.fillWidth:true;placeholderText:"搜索片名、原名或文件名"
            onTextEdited:{
                chooser.choice="";chooser.workKey=""
                if(chooser.works.length)chooser.pick(0,"")
                grid.positionViewAtBeginning()
            }
            onAccepted:if(chooser.works.length)grid.forceActiveFocus()
        }
        GridView {
            id: grid
            objectName: "homeSourceGrid"
            visible: chooser.works.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: chooser.works
            cellWidth: Math.max(1, Math.floor((width - 8) / chooser.columns))
            cellHeight: chooser.tileHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Scroll {}
            Keys.onReturnPressed: chooser.pick(currentIndex, "")
            Keys.onSpacePressed: chooser.pick(currentIndex, "")
            delegate: AbstractButton {
                id: tile
                required property var modelData
                required property int index
                objectName: "homeSourceItem" + index
                width: grid.cellWidth - 5
                height: grid.cellHeight - 6
                padding: 5
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                checked: chooser.workKey === modelData.key
                Accessible.name: modelData.title
                ToolTip.visible: hovered && movieTitle.truncated
                ToolTip.text: modelData.title
                ToolTip.delay: 450
                onClicked: chooser.pick(index, "")
                HoverHandler { cursorShape:Qt.PointingHandCursor }
                background: Rectangle {
                    radius: Theme.cornerControl
                    border.color: tile.checked || grid.activeFocus && grid.currentIndex === tile.index ? Theme.accent : "transparent"
                    color: tile.checked ? Theme.selected : tile.hovered ? Theme.hover : "transparent"
                }
                contentItem: ColumnLayout {
                    spacing: 4
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        color: Theme.bubble
                        radius: Theme.cornerSmall
                        clip: true
                        Icon { anchors.centerIn:parent; name:"film"; size:28; tint:Theme.dim; visible:cover.status !== Image.Ready }
                        Image {
                            id: cover
                            anchors.fill: parent
                            asynchronous: true
                            sourceSize.width: 254
                            fillMode: Image.PreserveAspectCrop
                            source: chooser.provider?.artwork?.[tile.modelData.key]?.poster || tile.modelData.poster
                        }
                        Rectangle {
                            visible: tile.checked
                            x: parent.width - 26; y: 5
                            width: 21; height: 21; radius: 11
                            color: Theme.brand
                            Icon { anchors.centerIn:parent; name:"check"; size:14; tint:Theme.onBrand }
                        }
                    }
                    Txt {
                        id: movieTitle
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        font.pixelSize: Theme.textSmall
                        text: tile.modelData.title
                        color: tile.checked ? Theme.accent : Theme.ink
                    }
                }
            }
        }
        ColumnLayout {
            visible: !chooser.works.length
            Layout.fillWidth: true
            Layout.fillHeight: true
            Icon { name:"film"; size:28; tint:Theme.dim; Layout.alignment:Qt.AlignHCenter }
            Txt {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: chooser.catalog.length ? "没有匹配的影片，请更换关键词" : chooser.provider ? "影视库暂无可选影片" : "可从本机选择视频"
                color: Theme.dim
            }
        }
        RowLayout {
            visible: !!chooser.work
            Layout.fillWidth: true
            Txt {
                objectName: "homeSourceCurrent"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                font.bold: true
                text: chooser.work?.title || ""
            }
            Combo {
                objectName: "homeSourceEpisode"
                visible: count > 1 || !!chooser.file?.ep
                Layout.preferredWidth: Math.min(224, chooser.availableWidth * .55)
                model: chooser.work?.items || []
                textRole: "caption"
                currentIndex: chooser.fileIndex
                Accessible.name: "选择集数或版本"
                onActivated: index => {
                    const item = chooser.work?.items[index]
                    if (item) {
                        chooser.choice = item.identity
                        chooser.message = ""
                    }
                }
            }
        }
        Txt {
            objectName: "homeSourceHint"
            Layout.fillWidth: true
            font.pixelSize: Theme.textSmall
            wrapMode: Text.Wrap
            maximumLineCount: 2
            color: chooser.changedRoom || chooser.changedProvider || chooser.message || chooser.stale ? Theme.dangerInk : Theme.dim
            text: chooser.changedRoom ? "影厅或主控已变化，请重新打开选片" :
                  chooser.changedProvider ? "影视库已切换，请重新打开选片" : chooser.message ||
                  (chooser.stale ? "原片源已变化，请重新选择" :
                   chooser.web ? "请在浏览器扩展中绑定所选视频页" :
                   !chooser.leader ? "仅更换本机片源，影厅片源由主控选择" :
                   chooser.replacing ? "更换后将向全厅同步新的片源信息" : "选片后将向全厅同步片源信息")
        }
        Rectangle { Layout.fillWidth:true; Layout.preferredHeight:1; color:Theme.line }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Btn {
                objectName: "homeSourceLibrary"
                visible: !!chooser.provider
                text: chooser.width < 360 ? "影视库 ↗" : "打开影视库 ↗"
                pixels: Theme.textSmall
                ink: Theme.dim
                onClicked: { chooser.close(); chooser.openLibrary() }
            }
            Item { Layout.fillWidth:true }
            Btn {
                id: localFile
                objectName: "homeSourceFile"
                kind: chooser.works.length ? "normal" : "primary"
                text: chooser.width < 360 ? "文件…" : "本机文件…"
                tip: chooser.leader ? "为影厅选择本机视频" : "仅为本机选择视频"
                enabled: chooser.online && !chooser.changedRoom && !chooser.submitting
                onClicked: chooser.submit(true)
            }
            Btn {
                objectName: "homeSourceAccept"
                visible: !!chooser.works.length
                kind: "primary"
                implicitHeight: 36
                text: chooser.web ? "打开网页" : !chooser.leader ? "本机打开" : chooser.replacing ? "更换并放映" : "在影厅放映"
                enabled: chooser.online && !chooser.changedRoom && !chooser.changedProvider &&
                         !chooser.submitting && !!chooser.file?.path && !chooser.stale
                onClicked: chooser.submit(false)
            }
        }
    }
}
