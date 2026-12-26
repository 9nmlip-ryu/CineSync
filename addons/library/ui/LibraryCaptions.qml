import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "qrc:/ui"

Popup {
    id: panel
    objectName: "subtitlesPanel"
    required property var service
    readonly property var s: service ? service.state : ({})
    readonly property bool planned: !!(s.plan && s.plan.length)
    readonly property bool batch: tab === 2
    property int tab: 0
    readonly property var found: s.results || []
    readonly property var displayed: found.filter(function(r) {
        return (!providerFilter.currentIndex || providerFilter.currentIndex < 0 || r.source === providerFilter.currentText)
            && (!lang.currentIndex || lang.currentIndex < 0 || r.langText === lang.currentText)
            && (!fmt.currentIndex || fmt.currentIndex < 0 || r.format.toUpperCase() === fmt.currentText)
            && (!team.currentIndex || team.currentIndex < 0 || r.group === team.currentText)
            && (!match.currentIndex || match.currentIndex < 0 || r.match === match.currentText)
    })
    function selectOption(number, index, enabled) {
        const y = list.contentY
        service.option(number, index, enabled)
        Qt.callLater(function() { if (planned) list.contentY = y })
    }
    function values(field, title) {
        let options = [title]
        for (let r of found) {
            let v = r[field]
            if (field === "format" && v) v = v.toUpperCase()
            if (v && options.indexOf(v) < 0) options.push(v)
        }
        return options
    }
    function time(ms) {
        if (!ms) return ""
        let n = Math.floor(ms / 1000)
        return [Math.floor(n/3600), Math.floor(n/60)%60, n%60].map(v => ("0"+v).slice(-2)).join(":")
    }
    function present(id,title,ids) {
        if (s.writing) return
        service.open(id,title,ids)
        if (!s.valid) return
        query.text = title
        tab = s.count ? 1 : 0
        open()
    }
    function searchNow() {
        providerFilter.currentIndex = lang.currentIndex = fmt.currentIndex = match.currentIndex = team.currentIndex = 0
        service.search(query.text, batch)
    }
    function showTab(index) {
        tab = index
        if (tab !== 1 && (batch !== s.season || (!s.busy && !s.note && !found.length))) searchNow()
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(860, parent ? parent.width-36 : 800)
    height: Math.min(622, parent ? parent.height-42 : 560)
    padding: 20
    modal: true
    focus: true
    closePolicy: s.writing ? Popup.NoAutoClose : Popup.CloseOnEscape
    onClosed: if (service) service.cancel()
    enter: Transition { NumberAnimation { property:"opacity"; from:0; to:1; duration:Theme.motion; easing.type:Easing.OutCubic } }
    exit: Transition { NumberAnimation { property:"opacity"; to:0; duration:Theme.fast } }
    background: Rectangle {color:Theme.card; radius:15; border.color:Theme.stroke}
    Overlay.modal: Rectangle {color:"#8c050911"}
    component LineText: Txt {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        HoverHandler {id:hover}
        ToolTip.visible: truncated && hover.hovered
        ToolTip.text: text
        ToolTip.delay: 400
    }
    component Hint: LineText {color:Theme.dim; font.pixelSize:13}
    contentItem: ColumnLayout {
        spacing: 12
        RowLayout {
            Layout.fillWidth:true
            ColumnLayout {
                Layout.fillWidth:true
                LineText {text:panel.planned ? "确认保存字幕" : "字幕"; font.bold:true; font.pixelSize:21}
                Hint {text:(panel.s.filename||"")+(panel.s.duration?"    ·    "+panel.time(panel.s.duration):"")+(panel.s.fps?"    ·    "+panel.s.fps+" fps":"")}
            }
            Btn {text:"来源设置"; tip:"迅雷字幕、Stremio 和 Subtitle Cat 无需密钥"; visible:!panel.planned; enabled:!panel.s.busy; onClicked:panel.service.settings()}
            Btn {objectName:"closeSubtitles"; symbol:"close"; tip:"关闭"; enabled:!panel.s.writing; onClicked:panel.close()}
        }
        RowLayout {
            visible:!panel.planned
            Btn {text:"在线搜索"; checked:panel.tab===0; onClicked:panel.showTab(0)}
            Btn {objectName:"localSubtitles"; text:"本地字幕  "+(panel.s.count||0); checked:panel.tab===1; onClicked:panel.showTab(1)}
            Btn {objectName:"seasonSubtitles"; text:"整季补全"; visible:panel.s.countSeason>1; checked:panel.batch; onClicked:panel.showTab(2)}
            Item {Layout.fillWidth:true}
            Btn {text:panel.batch?"导入整季包":"导入字幕"; kind:"normal"; enabled:!panel.s.busy; onClicked:panel.service.importFile(panel.batch)}
        }
        RowLayout {
            visible:!panel.planned && panel.tab!==1
            Field {id:query; Layout.fillWidth:true; placeholderText:"搜索片名、别名或原名"; onAccepted:panel.searchNow()}
            Btn {text:"搜索"; kind:"primary"; enabled:query.text.trim().length>0; onClicked:panel.searchNow()}
            Btn {text:"SubHD ↗"; tip:"用浏览器打开 SubHD"; onClicked:Qt.openUrlExternally("https://subhd.tv/search/"+encodeURIComponent(query.text.trim()))}
        }
        RowLayout {
            visible:!panel.planned && panel.tab!==1 && panel.found.length>0
            Combo {id:providerFilter; Layout.fillWidth:true; Layout.preferredWidth:175; model:panel.values("source","全部来源")}
            Combo {id:lang; Layout.fillWidth:true; Layout.preferredWidth:128; model:panel.values("langText","全部语言")}
            Combo {id:fmt; Layout.fillWidth:true; Layout.preferredWidth:102; model:panel.values("format","全部格式")}
            Combo {id:team; Layout.fillWidth:true; Layout.preferredWidth:160; model:panel.values("group","全部字幕组")}
            Combo {id:match; Layout.fillWidth:true; Layout.preferredWidth:132; model:panel.values("match","全部匹配")}
        }
        RowLayout {
            visible:panel.batch && !panel.planned
            Hint {text:"本季 "+panel.s.countSeason+" 集    ·    "+panel.s.missing+" 集未识别到中文字幕"}
            Btn {text:"按集生成方案"; kind:"outline"; enabled:!panel.s.busy && !!panel.s.missing; onClicked:panel.service.fetch(-1,true)}
        }
        Rectangle {
            color:Theme.bg; radius:10
            Layout.fillWidth:true; Layout.fillHeight:true
            ListView {
                id:list
                objectName:"captionRows"
                anchors.fill:parent; anchors.margins:8; clip:true; spacing:5
                boundsBehavior:Flickable.StopAtBounds
                ScrollBar.vertical:ScrollBar { policy: ScrollBar.AsNeeded }
                model:panel.planned ? panel.s.plan : panel.tab===1 ? (panel.s.tracks||[]) : panel.displayed
                delegate:Loader {
                    required property var modelData
                    required property int index
                    property var row:modelData
                    property int number:index
                    width:list.width-12
                    sourceComponent:panel.planned ? preview : panel.tab===1 ? local : online
                }
                Component {
                    id:online
                    Rectangle {
                        height:78; radius:8; color:Theme.card
                        RowLayout {
                            anchors.fill:parent; anchors.margins:10
                            ColumnLayout {
                                Layout.fillWidth:true
                                LineText {text:row.name; font.bold:true}
                                Hint {text:[row.source,row.group,row.langText,(row.format||"").toUpperCase(),row.fps?row.fps+" fps":"",panel.time(row.durationMs)].filter(Boolean).join("   ·   ")}
                            }
                            Txt {text:row.match; color:row.score>=400 ? Theme.accent:Theme.dim; font.pixelSize:13}
                            Btn {
                                text:panel.batch?(row.pack?"预览整季包":"查看匹配"):"下载"
                                kind:"outline"
                                enabled:!panel.s.busy || !!panel.s.querying
                                onClicked:panel.service.fetch(row.index,panel.batch)
                            }
                        }
                    }
                }
                Component {
                    id:local
                    Rectangle {
                        height:70; radius:8; color:row.key===panel.s.selected?Theme.selected:Theme.card
                        RowLayout {
                            anchors.fill:parent; anchors.margins:10
                            ColumnLayout {
                                Layout.fillWidth:true
                                LineText {text:row.label+(row.default?" · 默认":""); font.bold:true}
                                Hint {text:row.embedded?"轨道 "+row.index+"    "+(row.name||""):row.key}
                            }
                            Btn {text:"移除"; visible:!row.embedded && !row.shared && row.format!=="idx"; enabled:!panel.s.busy; onClicked:panel.service.remove(row.key)}
                            Btn {text:row.key===panel.s.selected?"已选用":"选用"; kind:"outline"; enabled:!panel.s.busy; onClicked:panel.service.choose(row.key)}
                        }
                    }
                }
                Component {
                    id:preview
                    Rectangle {
                        height:row.options.length?98:60; radius:8; color:Theme.card
                        RowLayout {
                            anchors.fill:parent; anchors.margins:8
                            CheckBox {checked:row.checked; enabled:row.options.length>0 && !panel.s.busy; onClicked:panel.selectOption(number,row.chosen,checked)}
                            ColumnLayout {
                                Layout.fillWidth:true
                                LineText {text:(row.title?row.title+"    ":"")+row.file}
                                Hint {visible:!!row.note; text:row.note||""}
                                Combo {
                                    Layout.fillWidth:true; visible:row.options.length>0; model:row.options; currentIndex:row.chosen
                                    enabled:!panel.s.busy
                                    onActivated:function(i){panel.selectOption(number,i,true)}
                                    ToolTip.visible:hovered; ToolTip.text:currentText
                                }
                            }
                        }
                    }
                }
            }
            Column {
                anchors.centerIn:parent; width:parent.width-32; spacing:12; visible:list.count===0
                Searching {objectName:"captionWaiting"; side:40; running:!!panel.s.busy&&!panel.s.writing&&panel.tab!==1&&list.count===0; anchors.horizontalCenter:parent.horizontalCenter}
                Txt {
                    width:parent.width; horizontalAlignment:Text.AlignHCenter; font.pixelSize:16
                    text:panel.tab===1?(panel.s.tip||""):(panel.s.busy?"正在搜索…":panel.found.length?"没有符合筛选条件的字幕":"暂无在线结果")
                }
                Txt {width:parent.width; horizontalAlignment:Text.AlignHCenter; color:Theme.dim; text:panel.tab===1?"仅检查内嵌轨和外挂文件，不识别画面中的文字":"可导入 SRT、ASS、VTT 或 ZIP、RAR、7z 字幕包"}
            }
        }
        RowLayout {
            visible:!panel.planned && panel.tab===1 && !!panel.s.selected
            LineText {text:"本机偏移    "+((panel.s.shift||0)/1000).toFixed(1)+" 秒"}
            Btn {text:"提前 0.5 秒"; kind:"normal"; onClicked:panel.service.offset(-500)}
            Btn {text:"延后 0.5 秒"; kind:"normal"; onClicked:panel.service.offset(500)}
            Btn {text:"重置"; onClicked:panel.service.offset(0)}
        }
        RowLayout {
            Searching {objectName:"captionMore"; side:18; running:!!panel.s.busy&&!panel.s.writing&&panel.tab!==1&&list.count>0}
            Hint {text:panel.s.note||""; wrapMode:Text.Wrap; maximumLineCount:3}
            Btn {visible:!!panel.s.busy; text:panel.s.writing?"停止剩余任务":"取消"; onClicked:panel.s.writing ? panel.service.cancel() : panel.service.back()}
            Btn {visible:panel.planned&&!panel.s.busy; text:"返回"; enabled:!panel.s.busy; onClicked:panel.service.back()}
            Btn {
                objectName:"confirmSubtitles"
                visible:panel.planned
                readonly property int total:panel.planned ? panel.s.plan.filter(r=>r.checked).length : 0
                text:"确认保存  "+total; kind:"primary"
                enabled:total>0 && !panel.s.busy && !panel.s.scanning
                onClicked:panel.service.confirm()
            }
        }
    }
}
