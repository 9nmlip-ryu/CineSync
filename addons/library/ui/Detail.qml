import QtQuick
import QtQuick.Controls.Basic as Controls
import "qrc:/ui" as B
import "Series.js" as Series

// One work over the whole page: its poster and the files here at the left, what it is
// about at the right, and its episodes in one line. A click on the bare picture leaves.
Item {
    id:detail
    objectName:"workDetail"
    required property var page       // Library.qml
    readonly property var shelf:page.shelf
    readonly property var work:page.work
    readonly property var picked:page.picked
    readonly property var file:page.file
    readonly property var said:work&&visible?shelf.about(work,true):({})
    readonly property var now:work?shelf.nowOf(work):null
    readonly property bool web:!!file?.web
    readonly property string state_:shelf&&work?shelf.stateOf(work):"none"
    readonly property color soft:B.Theme.mix(B.Theme.card,B.Theme.ink,.74)
    readonly property color plate:B.Theme.over?B.Theme.over(B.Theme.btn,.78):B.Theme.btn
    // ---- sizes
    readonly property bool low:height<560
    readonly property int pad:width<560||low?18:28
    readonly property int gap:low?14:20
    readonly property int titleH:low?36:46
    readonly property int rowH:low?160:178
    readonly property int posterH:Math.round(Math.max(120,Math.min(height-2*pad-titleH-rowH-2*gap,Math.min(420,width*.51))))
    readonly property int posterW:Math.round(posterH/1.5)
    readonly property int leftW:Math.max(posterW,236)
    property alias poster:poster
    property string fromPage:"主页"
    readonly property bool absent:!!work?.absent       // it is kept, its files are gone
    readonly property bool strip:!!work&&(work.series||work.extraCount>0||page.webParts.length>1)
    signal leave()
    function reveal(){episodes.centre()}
    WorkFrame {
        id:frame;tag:"detail";anchors.fill:parent
        banner:detail.work?detail.page.currentArt(detail.work).banner:"";title:detail.work?.caption||"";backTo:detail.fromPage
        low:detail.low;pad:detail.pad;titleH:detail.titleH;gap:detail.gap;reach:detail.pad+detail.posterW+24+620
        tall:frame.upper+column.height+detail.pad
        onLeave:detail.leave()
        onPictured:detail.page.request("art",detail.page.chosen,detail.page.selectedId)
        Column {
            id:column;x:detail.pad;y:frame.upper;width:detail.width-2*detail.pad;spacing:detail.gap
            Row {
                spacing:24;width:parent.width
                Picture {
                    id:poster;objectName:"detailPoster";width:detail.posterW;height:detail.posterH;radius:12
                    art:detail.work?detail.page.currentArt(detail.work):null
                    MouseArea {anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton;onClicked:m=>{if(m.button===Qt.RightButton)detail.page.request("art",detail.page.chosen,detail.page.selectedId)}}
                }
                Item {
                    width:Math.min(620,parent.width-detail.posterW-24);height:detail.posterH
                    Column {
                        id:words;anchors.bottom:parent.bottom;width:parent.width;spacing:12
                        Tags {id:tags;objectName:"detailTags";solid:true;width:parent.width;tags:detail.work?detail.shelf.tagsOf(detail.work,detail.said):[];rows:detail.posterH<200?1:3}
                        Flickable {
                            id:text;width:parent.width;clip:true;boundsBehavior:Flickable.StopAtBounds;contentHeight:about.implicitHeight
                            height:Math.min(contentHeight,Math.max(52,Math.floor((detail.posterH-tags.height-(by.visible?by.height+12:0)-12)/26)*26))
                            // The wheel moves the page only. A long text is dragged.
                            interactive:contentHeight>height
                            MouseArea {width:about.width;height:about.height;visible:!!about.text}
                            B.Txt {
                                id:about;objectName:"detailAbout";width:parent.width;text:detail.said.text||"";wrapMode:Text.Wrap;font.pixelSize:15;lineHeight:26;lineHeightMode:Text.FixedHeight;verticalAlignment:Text.AlignTop;elide:Text.ElideNone
                                visible:!!text
                            }
                            Row {
                                visible:!about.text;spacing:12;height:40
                                onVisibleChanged:text.contentHeight=Qt.binding(()=>visible?40:about.implicitHeight)
                                Component.onCompleted:text.contentHeight=Qt.binding(()=>visible?40:about.implicitHeight)
                                Searching {objectName:"detailWaiting";running:!!detail.said.waiting;side:22;anchors.verticalCenter:parent.verticalCenter}
                                B.Txt {text:detail.said.waiting?"正在获取资料…":"没有找到资料";color:detail.soft;height:30}
                                B.Btn {visible:!detail.said.waiting&&!detail.web&&!detail.absent&&detail.page.selectedId>0;text:"手动匹配";kind:"normal";height:30;pixels:13;onClicked:detail.page.manageFile(detail.page.selectedId)}
                            }
                        }
                        B.Txt {
                            id:by;objectName:"detailCredit";visible:!!by.text;width:parent.width;text:detail.shelf.creditOf(detail.said);font.pixelSize:13;color:detail.soft
                            MouseArea {anchors.fill:parent;enabled:!!detail.said.article;cursorShape:Qt.PointingHandCursor;onClicked:Qt.openUrlExternally(detail.shelf.articleOf(detail.said))}
                        }
                    }
                }
            }
            Item {
                width:parent.width;height:Math.max(leftBox.height,rightBox.visible?rightBox.height:0)
                Column {
                    id:leftBox;width:detail.leftW
                    B.Txt {text:detail.web?"在线入口":"本地资源";height:28;font.pixelSize:13;color:detail.soft}
                    Item {width:1;height:6}
                    Rectangle {
                        width:parent.width;height:(detail.low?44:50)+1+(detail.low?34:38);radius:11;color:detail.plate;border.color:B.Theme.edge
                        B.Btn {
                            id:source;objectName:"localSource"
                            readonly property var versions:detail.picked?detail.picked.episode.files:[]
                            width:parent.width;height:detail.low?44:50;rounding:11;focusPolicy:versions.length>1?Qt.StrongFocus:Qt.NoFocus;lit:versions.length>1?B.Theme.hover:"transparent"
                            pressed_:lit
                            Accessible.name:"本地资源"
                            onClicked:if(versions.length>1)versionMenu.popup(0,height+4)
                            TapHandler {enabled:!detail.absent;acceptedButtons:Qt.RightButton;onTapped:detail.page.manageFile(detail.page.selectedId,"version")}
                            contentItem:Item {
                                Column {
                                    x:13;anchors.verticalCenter:parent.verticalCenter;width:parent.width-26-(source.versions.length>1?20:0)
                                    B.Txt {objectName:"localQuality";width:parent.width;font.weight:Font.DemiBold;text:!detail.file?"还没有本地资源":detail.absent?"没有本地文件":detail.web?detail.file.folder||"网页视频":detail.file.quality||detail.file.edition||"本地文件"}
                                    B.Txt {objectName:"localFile";width:parent.width;font.pixelSize:12;color:detail.soft;elide:Text.ElideMiddle
                                        text:!detail.file?"":detail.absent?detail.page.archived?"归档于 "+Qt.formatDate(new Date(detail.page.archived.at*1000),"yyyy-MM-dd"):"":detail.web?(detail.page.webParts.length?"已发现 "+detail.page.webParts.length+" 个入口":"网页"):[detail.file.size,detail.file.retainedDownload?"保留的下载原件":detail.file.downloadSource?"下载原件":"",detail.file.filename].filter(t=>!!t).join(" · ")
                                        Controls.ToolTip.visible:source.hovered&&!!detail.file&&!detail.web&&!detail.absent;Controls.ToolTip.delay:650;Controls.ToolTip.text:(detail.file?.filename||"")+"\n"+(detail.file?.location||detail.file?.folder||"")}
                                }
                                B.Icon {visible:source.versions.length>1;anchors.right:parent.right;anchors.rightMargin:13;anchors.verticalCenter:parent.verticalCenter;name:"down";size:15;tint:B.Theme.dim}
                            }
                            B.ActionMenu {
                                id:versionMenu
                                Repeater {
                                    model:source.versions
                                    Controls.MenuItem {
                                        required property var modelData
                                        objectName:"version"+modelData.ident
                                        text:[modelData.quality||modelData.filename,modelData.size].filter(t=>!!t).join("  ·  ")+(modelData.ident===detail.page.selectedId?"   ✓":"")
                                        onTriggered:detail.page.fileId=modelData.ident
                                    }
                                }
                                Controls.MenuSeparator {}
                                Controls.MenuItem {text:"管理这个版本…";onTriggered:detail.page.manageFile(detail.page.selectedId,"version")}
                            }
                        }
                        Rectangle {y:source.height;width:parent.width;height:1;color:B.Theme.edge}
                        Row {
                            id:keys;y:source.height+1;width:parent.width;height:detail.low?34:38
                            readonly property int shown:1+(captionKey.visible?1:0)+1
                            Key {
                                id:stateKey;objectName:"workState";text:detail.shelf?.stateNames[detail.state_]||"";menu:true
                                ink:detail.state_==="following"?B.Theme.accent:B.Theme.ink;onClicked:states.popup(0,height+4)
                                B.ActionMenu {
                                    id:states
                                    Repeater {
                                        model:detail.work?.series?["none","following","done","parked"]:["none","watching","done","parked"]
                                        Controls.MenuItem {required property string modelData;text:detail.shelf.stateNames[modelData]+(modelData===detail.state_?"   ✓":"");onTriggered:detail.page.setState(modelData)}
                                    }
                                }
                            }
                            Key {
                                id:captionKey;objectName:"subtitleEntry";visible:!!detail.page.captions&&!!detail.file&&!detail.web&&!detail.absent&&!detail.file.extraKind;symbol:"chat"
                                readonly property var found:detail.picked?detail.page.subtitleStatus(detail.picked.episode):({count:0})
                                text:width<74?"字幕":found.count?"字幕"+(found.chinese?" · 中文":""):"没有字幕";tip:found.tip||""
                                onClicked:detail.page.openCaptions()
                            }
                            Key {id:manageKey;objectName:"manageWork";symbol:"settings";text:"管理";onClicked:manage.popup(0,height+4)
                                ManageMenu {id:manage;page:detail.page}
                            }
                        }
                    }
                    Item {width:1;height:detail.low?6:8}
                    Row {
                        width:parent.width;height:detail.low?40:46;spacing:8
                        B.Btn {
                            objectName:"playSelection";kind:"primary";symbol:detail.absent||!detail.file&&detail.page.searchEnabled?"chatFind":"play";size:17;pixels:15;rounding:11;height:parent.height
                            width:parent.width-(calendarKey.visible?parent.height+8:0)-(archiveKey.visible?parent.height+8:0)
                            text:detail.absent?"搜索资源":detail.web?"打开网页":!detail.file?"播放":(Number(detail.file.position)>0?"继续播放":detail.file.seen&&!detail.work?.series?"再看一遍":"播放")+(detail.work?.series&&detail.picked?.episode.num>0?" "+detail.picked.episode.label.replace(/^第 0+/,"第 "):"")
                            enabled:!!detail.file&&(!detail.absent||detail.page.searchEnabled);onClicked:detail.absent?detail.page.seekKept(detail.work):detail.page.play()
                        }
                        B.Btn {
                            id:calendarKey;objectName:"trackSeason";visible:detail.page.canTrack&&!!detail.work?.series&&!detail.web&&!detail.absent;width:parent.height;height:parent.height;rounding:11;kind:"normal"
                            symbol:"calendar";size:21;tip:"追番设置";ink:detail.state_==="following"?B.Theme.accent:B.Theme.ink
                            onClicked:detail.page.track()
                        }
                        B.Btn {
                            id:archiveKey;objectName:"archiveWork";visible:!!detail.page.archive&&!!detail.work&&!detail.web;width:parent.height;height:parent.height;rounding:11;kind:"normal"
                            readonly property bool on:!!detail.page.archived
                            symbol:"archive";size:21;ink:on?B.Theme.accent:B.Theme.ink
                            tip:detail.absent?"删除归档记录":on?"已归档，删掉文件后仍会保留":"归档：删掉文件后仍保留海报和观看记录"
                            onClicked:detail.page.archive.set(detail.page.chosen,!on)
                        }
                    }
                }
                Column {
                    id:rightBox;x:detail.leftW+24;width:parent.width-x;visible:detail.strip
                    Row {
                        height:28;spacing:12
                        // All of them at once, where they do not fit into one line.
                        B.Btn {
                            objectName:"unfoldEpisodes";visible:episodes.overlong||episodes.unfolded;height:28;pixels:13;kind:"normal";checked:episodes.unfolded
                            text:(detail.page.webParts.length?"分集 ":"选集 ")+episodes.entries.length;symbol:episodes.unfolded?"up":"down";size:13
                            tip:episodes.unfolded?"收成一行":"展开全部";onClicked:episodes.turn()
                        }
                        B.Txt {visible:!episodes.overlong&&!episodes.unfolded;text:detail.page.webParts.length?"分集":"选集";height:28;font.pixelSize:13;color:detail.soft}
                        LineView {
                            id:seasons;objectName:"seasonLine";visible:(detail.work?.seasons.length||0)>1;height:28;width:Math.min(line.width,rightBox.width-110)
                            content:Row {
                                id:line;spacing:4
                                Repeater {
                                    model:detail.work&&detail.work.seasons.length>1?detail.work.seasons:[]
                                    B.Btn {
                                        required property var modelData
                                        objectName:"season"+modelData.id;height:28;pixels:12;checked:detail.picked?.season.id===modelData.id
                                        text:modelData.id===-2?"附加内容 "+modelData.entries.length:detail.work.series?modelData.label:"正片"
                                        onClicked:{detail.page.seasonId=modelData.id;detail.page.fileId=0;Qt.callLater(episodes.centre)}
                                    }
                                }
                            }
                        }
                    }
                    Item {width:1;height:6}
                    Episodes {id:episodes;objectName:"episodes";width:parent.width;page:detail.page;low:detail.low;view:frame.view}
                }
            }
        }
    }
    component Key:B.Btn {
        width:Math.floor(keys.width/keys.shown);height:keys.height;rounding:0;pixels:13;size:15;iconColor:detail.soft
        Rectangle {width:1;height:parent.height;color:B.Theme.edge;visible:parent.x>0}
    }
}
