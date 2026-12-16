import QtQuick
import QtQuick.Layouts
import "Series.js" as Series

Rectangle {
    id: page
    objectName: "library"
    property bool downloadEnabled:true
    property bool closable:true
    property bool day:false
    property bool posters:true
    property bool syncEnabled:true
    property bool searchEnabled:true
    property var rows:[]
    property var aliases:[]
    property string filterName:"全部影片"
    property string status
    property string summary
    property var provider:null
    property string chosen:""
    property int seasonId:-1
    property int fileId:0
    property bool latestFirst:true
    readonly property color ink:day?"#1d2736":"#edf0f5"
    readonly property color dim:day?"#59667a":"#a9b0bd"
    readonly property color panel:day?"#fff":"#181b22"
    readonly property color line:day?"#d8dfe8":"#303441"
    readonly property color active:day?"#ffead8":"#37291f"
    readonly property color accent:day?"#b04906":"#ff994f"
    readonly property bool narrow:width<665
    property int savedListWidth:0
    readonly property int maxListWidth:Math.max(165,Math.min(480,width-341))
    readonly property int defaultListWidth:Math.max(226,Math.min(340,Math.round(width*.35)))
    readonly property int listWidth:Math.min(maxListWidth,Math.max(165,savedListWidth||defaultListWidth))
    readonly property int detailsWidth:width-listWidth-7
    signal listResized(int value)
    function resetListWidth(){savedListWidth=0;listResized(0)}
    readonly property var works:Series.group(rows,aliases)
    readonly property var found:Series.filter(works,query.text)
    readonly property var items:latestFirst?found.slice().sort(function(a,b){return b.latest-a.latest||b.added-a.added}):found
    readonly property var work:chosen?found.filter(function(w){return w.id===chosen})[0]||null:null
    readonly property var picked:work?Series.pick(work,seasonId,fileId):null
    readonly property var file:picked?picked.file:null
    readonly property int workCount:found.length
    readonly property int episodeCount:work?work.episodes:0
    readonly property int versionCount:picked?picked.episode.files.length:0
    signal action(string key,int ident)
    signal search(string query)
    color:day?"#f1f3f7":"#101216"
    function choose(id) {
        chosen=id;seasonId=-1;fileId=work?work.lastId:0
        if(work && query.text) {
            let code=/S\d+E\d+/i.exec(query.text)
            if(code) for(let s of work.seasons) for(let e of s.entries)
                if(e.code===code[0].toUpperCase()) fileId=e.files[0].ident
        }
        reveal()
    }
    function reveal() {
        Qt.callLater(function(){
            if(!picked)return
            let n=picked.season.entries.indexOf(picked.episode)
            if(n>=0) episodes.positionViewAtIndex(n,ListView.Contain)
        })
    }
    function activate(w) {home=false;choose(w.id);if(w.web)play()}
    function play() {if(file) action(file.position?"resume":"play",file.ident)}
    component Label: Text {
        color:page.ink;font.family:"Microsoft YaHei UI";font.pixelSize:13
        textFormat:Text.PlainText;elide:Text.ElideRight;verticalAlignment:Text.AlignVCenter
    }
    component Hit:MouseArea {anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor}
    component Btn:Rectangle {
        id:b
        property string label
        property bool primary:false
        property bool selected:false
        signal go()
        implicitWidth:txt.implicitWidth+(page.narrow?15:22);implicitHeight:32;radius:5
        color:primary?(hot.containsMouse?"#ffaa68":"#ff903f"):selected?page.active:hot.containsMouse?page.line:page.panel
        border.color:activeFocus?page.accent:primary?color:page.line
        activeFocusOnTab:true
        Accessible.name:label;Accessible.role:Accessible.Button
        Keys.onReturnPressed:go()
        Label {id:txt;anchors.centerIn:parent;text:b.label;font.weight:Font.DemiBold;color:b.primary?"#29180b":b.selected?page.accent:page.ink}
        Hit {id:hot;onClicked:b.go()}
    }
    property bool online:false
    property bool downloading:false
    property Component downloadView
    function switchPage(index) {
        downloading=index===2 && downloadEnabled
        online=index===0 && searchEnabled
        if(online)term.forceActiveFocus()
    }
    property bool home:false
    property bool canOrganize:false
    property var artwork:({})
    property var results:[]
    property string response:""
    property bool waiting:false
    property var selected:work?picked:null
    readonly property var pictures:work?(artwork[work.id]||{}):({})
    readonly property int selectedId:file?file.ident:0
    signal request(string op,string value,int index)
    function lookup() {
        let q=term.text.trim()
        if(!q || waiting) return
        response="搜索中…";waiting=true;results=[]
        request("lookup",q,0)
    }
    function currentArt(w) {
        let p=artwork[w.id]||{}
        return {title:w.title,hue:w.hue,cover:p.poster||w.cover||"",banner:p.banner||w.banner||p.thumb||"",still:p.thumb||""}
    }
    function selectDefault() {
        if(!work && items.length && !home) choose(items[0].id)
    }
    onItemsChanged:Qt.callLater(selectDefault)
    onPickedChanged:if(picked) reveal()
    onSearchEnabledChanged:if(!searchEnabled&&!downloadEnabled)online=false
    onDownloadEnabledChanged:if(!searchEnabled&&!downloadEnabled)online=false
    ColumnLayout {
        anchors.fill:parent;spacing:0
        RowLayout {
            Layout.fillWidth:true;Layout.preferredHeight:52;Layout.maximumHeight:52;Layout.leftMargin:15;Layout.rightMargin:11;spacing:17
            Label {text:"影视库";font.pixelSize:18;font.bold:true;visible:page.width>530}
            Repeater {
                model:["搜索资源","本地资源","下载管理"]
                delegate:Item {
                    id:tab;required property int index;required property string modelData
                    readonly property bool active:index===(page.downloading?2:page.online?0:1)
                    visible:index===2?page.downloadEnabled:index===1||page.searchEnabled
                    objectName:index===2?"openDownloads":index===0?"searchTab":"localTab"
                    implicitWidth:76;Layout.fillHeight:true
                    Label {anchors.centerIn:parent;text:tab.modelData;font.pixelSize:14;font.bold:tab.active;color:tab.active?page.accent:overTab.containsMouse?page.accent:page.dim}
                    Rectangle {height:3;anchors.bottom:parent.bottom;width:parent.width;visible:tab.active;color:"#ff903f";radius:2}
                    Hit {id:overTab;onClicked:page.switchPage(tab.index)}
                }
            }
            Item {Layout.fillWidth:true}
            Btn {visible:page.closable;label:"×";onGo:page.action("close",0)}
        }
        Rectangle {Layout.fillWidth:true;implicitHeight:1;color:page.line}
        Loader {
            objectName:"downloadPane"
            Layout.fillWidth:true;Layout.fillHeight:true
            visible:page.downloading
            sourceComponent:page.downloadView
        }
        Item {
            Layout.fillWidth:true;Layout.fillHeight:true;Layout.preferredHeight:420;visible:page.online&&!page.downloading
            RowLayout {
                id:form;visible:page.searchEnabled
                anchors.horizontalCenter:parent.horizontalCenter
                width:Math.min(parent.width-40,600);height:44
                y:page.response||page.results.length?20:Math.max(16,(parent.height-height)*.36)
                spacing:10
                Rectangle {
                    Layout.fillWidth:true;Layout.fillHeight:true;radius:7;color:page.panel;border.color:term.activeFocus?page.accent:page.line
                    TextInput {
                        id:term;objectName:"searchTerm";anchors.fill:parent;anchors.leftMargin:14;anchors.rightMargin:32
                        clip:true;selectByMouse:true;maximumLength:80;verticalAlignment:Text.AlignVCenter;color:page.ink;font.pixelSize:15
                        onAccepted:page.lookup()
                        Label {anchors.fill:parent;visible:!term.text&&!term.preeditText;text:"输入片名或关键词";color:page.dim;font.pixelSize:15}
                    }
                    Label {anchors.right:parent.right;height:parent.height;width:26;visible:!!term.text;text:"×";font.pixelSize:17;Hit{onClicked:{term.clear();page.results=[];page.response="";page.waiting=false;page.request("cancel","",0)}}}
                }
                Btn {Layout.fillHeight:true;implicitWidth:84;primary:true;label:page.waiting?"搜索中":"搜索";onGo:page.lookup()}
            }
            Label {visible:!page.searchEnabled;anchors.centerIn:parent;text:"资源搜索模块未安装";color:page.dim}
            ColumnLayout {
                visible:page.searchEnabled&&(!!page.response||page.results.length>0);spacing:8
                anchors.top:form.bottom;anchors.topMargin:14;anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter;width:Math.min(840,parent.width-30)
                RowLayout {
                    Layout.fillWidth:true
                    Label {Layout.fillWidth:true;Layout.minimumWidth:0;text:page.response;color:page.dim;font.pixelSize:12;wrapMode:Text.Wrap;maximumLineCount:3}
                    Btn {label:"SidHub 网页";onGo:page.request("site",term.text,0)}
                }
                Item {
                    Layout.fillWidth:true;Layout.fillHeight:true
                    ListView {
                        id:hits;anchors.fill:parent;clip:true;model:page.results;spacing:5;boundsBehavior:Flickable.StopAtBounds
                        delegate:Rectangle {
                            id:result;required property var modelData;required property int index
                            color:page.panel;width:hits.width-14;height:85;radius:6
                            RowLayout {
                                anchors.fill:parent;anchors.margins:10
                                ColumnLayout {
                                    Layout.fillWidth:true;Layout.minimumWidth:0
                                    Label {Layout.fillWidth:true;Layout.minimumWidth:0;text:result.modelData.title;maximumLineCount:2;wrapMode:Text.Wrap}
                                    Label {Layout.fillWidth:true;Layout.minimumWidth:0;color:page.dim;text:result.modelData.meta;font.pixelSize:12}
                                }
                                Btn {label:"详情";onGo:page.request("detail","",result.index)}
                                Btn {visible:page.downloadEnabled&&!!result.modelData.available;label:"下载";primary:true;onGo:page.request("get","",result.index)}
                            }
                        }
                    }
                    DragBar {view:hits;day:page.day;objectName:"resultsBar"}
                }
            }
        }
        RowLayout {
            visible:!page.online&&!page.downloading;Layout.fillHeight:true;Layout.fillWidth:true;spacing:0
            Rectangle {
                objectName:"workList"
                Layout.fillHeight:true;Layout.minimumWidth:page.listWidth;Layout.maximumWidth:page.listWidth
                Layout.preferredWidth:page.listWidth;color:page.panel
                ColumnLayout {
                    anchors.fill:parent;anchors.topMargin:12;spacing:6
                    Rectangle {
                        Layout.fillWidth:true;Layout.leftMargin:9;Layout.rightMargin:9
                        color:page.color;radius:5;implicitHeight:35;border.color:query.activeFocus?page.accent:page.line
                        TextInput {
                            id:query;objectName:"libraryQuery";anchors.fill:parent;anchors.leftMargin:9;anchors.rightMargin:24
                            clip:true;font.pixelSize:13;color:page.ink;verticalAlignment:TextInput.AlignVCenter
                            selectByMouse:true;selectionColor:"#b75c23"
                            onTextChanged:{page.home=false;page.choose("");Qt.callLater(page.selectDefault)}
                            onAccepted:if(page.found.length)page.choose(page.found[0].id)
                            Label {anchors.fill:parent;text:"搜索作品或网站";color:page.dim;visible:!query.text&&!query.preeditText}
                        }
                        Label {anchors.right:parent.right;width:23;height:parent.height;text:"×";visible:!!query.text;Hit {onClicked:query.clear()}}
                    }
                    RowLayout {
                        Layout.fillWidth:true;Layout.leftMargin:10;Layout.rightMargin:10;Layout.preferredHeight:29
                        Label {Layout.fillWidth:true;text:(page.filterName==="全部影片"?"全部作品":page.filterName)+"   "+page.workCount;color:filterHit.containsMouse?page.accent:page.dim;font.pixelSize:12
                            Hit {id:filterHit;onClicked:page.action("filter",0)}}
                        Label {visible:page.filterName!=="全部影片";text:"清除";font.pixelSize:12;color:page.accent;Hit {onClicked:page.action("clearFilter",0)}}
                        Label {text:"筛选";font.pixelSize:12;color:page.dim;Hit {onClicked:page.action("filter",0)}}
                    }
                    Item {
                        Layout.fillWidth:true;Layout.fillHeight:true
                        ListView {
                            id:nav;anchors.fill:parent;clip:true;boundsBehavior:Flickable.StopAtBounds
                            model:page.found
                            delegate:Rectangle {
                                id:entry;required property var modelData;required property int index
                                readonly property bool roomy:width>=226
                                objectName:"entry"+index;x:5;width:nav.width-17;height:roomy?70:61;radius:5
                                color:modelData.id===page.chosen?page.active:navHit.containsMouse?page.line:"transparent"
                                Rectangle {width:3;y:10;height:parent.height-20;visible:entry.modelData.id===page.chosen;color:page.accent}
                                Art {x:9;y:8;width:entry.roomy?38:33;height:parent.height-16;work:page.currentArt(entry.modelData)}
                                Label {x:entry.roomy?58:50;y:entry.roomy?13:11;width:parent.width-x-6;font.pixelSize:entry.roomy?14:13;text:(entry.modelData.favorite?"★ ":"")+entry.modelData.title;font.bold:true;color:entry.modelData.id===page.chosen?page.accent:page.ink}
                                Label {x:entry.roomy?58:50;y:entry.roomy?38:33;width:parent.width-x-6;text:entry.modelData.meta;color:page.dim;font.pixelSize:12}
                                Hit {id:navHit;acceptedButtons:Qt.LeftButton|Qt.RightButton;onClicked:m=>{if(m.button===Qt.RightButton&&entry.modelData.web)page.action("item",entry.modelData.files[0].ident);else page.activate(entry.modelData)}}
                            }
                        }
                        DragBar {objectName:"navigationBar";view:nav;day:page.day}
                    }
                    Btn {Layout.fillWidth:true;Layout.leftMargin:9;Layout.rightMargin:9;label:"＋ 在线入口";onGo:page.action("bookmark",0)}
                    Btn {Layout.fillWidth:true;Layout.leftMargin:9;Layout.rightMargin:9;label:"海报墙";selected:page.home;onGo:{page.home=true;page.choose("")}}
                    Btn {Layout.fillWidth:true;Layout.leftMargin:9;Layout.rightMargin:9;Layout.bottomMargin:10;label:"管理目录";onGo:page.action("manage",0)}
                }
            }
            MouseArea {
                id:divider;objectName:"workListDivider"
                Layout.fillHeight:true;Layout.preferredWidth:7
                cursorShape:Qt.SplitHCursor;hoverEnabled:true;preventStealing:true
                property real initialX
                property int initialWidth
                property bool moved
                onPressed:event=>{
                    moved=false
                    initialX=mapToGlobal(event.x,0).x;initialWidth=page.listWidth
                }
                onPositionChanged:event=>{
                    if(!pressed)return
                    let delta=Math.round(mapToGlobal(event.x,0).x-initialX)
                    if(!moved&&Math.abs(delta)<2)return
                    moved=true
                    page.savedListWidth=Math.max(165,Math.min(page.maxListWidth,initialWidth+delta))
                }
                onReleased:if(moved)page.listResized(page.savedListWidth)
                onDoubleClicked:page.resetListWidth()
                Rectangle {width:1;x:0;height:parent.height;color:page.line}
                Rectangle {
                    anchors.centerIn:parent;width:3;height:44;radius:2
                    color:divider.containsMouse||divider.pressed?page.accent:page.dim
                    opacity:divider.containsMouse||divider.pressed?1:.46
                }
            }
            ColumnLayout {
                Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumWidth:0;spacing:0
                RowLayout {
                    visible:!page.work;Layout.fillWidth:true;Layout.margins:12;spacing:6
                    Label {Layout.fillWidth:true;Layout.minimumWidth:0;font.pixelSize:15;font.bold:true;text:query.text?"搜索结果":page.filterName==="全部影片"?"全部作品":page.filterName}
                    Btn {label:page.latestFirst?"最近优先":"按名称";onGo:page.latestFirst=!page.latestFirst}
                    Btn {label:page.posters?"列表":"海报";onGo:page.action("view",0)}
                }
                Item {
                    Layout.fillWidth:true;Layout.fillHeight:true;Layout.leftMargin:12
                    visible:!page.work
                    GridView {
                        id:shelf;anchors.fill:parent;anchors.rightMargin:2;clip:true;boundsBehavior:Flickable.StopAtBounds
                        model:page.items
                        cellWidth:page.posters?width/Math.max(2,Math.floor(width/148)):width
                        cellHeight:page.posters?Math.round(cellWidth*1.25)+55:76
                        delegate:Item {
                            id:tile;required property var modelData;required property int index
                            objectName:"tile"+index;width:shelf.cellWidth;height:shelf.cellHeight
                            Rectangle {
                                anchors.fill:parent;anchors.rightMargin:12;anchors.bottomMargin:9
                                color:hover.containsMouse?page.line:page.posters?"transparent":page.panel
                                Art {id:cover;work:page.currentArt(tile.modelData);width:page.posters?parent.width:49;height:page.posters?parent.height-46:parent.height}
                                Rectangle {
                                    visible:page.posters && tile.modelData.favorite
                                    x:7;y:7;width:24;height:24;radius:12;color:"#b00e1624"
                                    Label {anchors.centerIn:parent;text:"★";color:"#ffc27e"}
                                }
                                Label {
                                    x:page.posters?4:63;y:page.posters?cover.height+4:10;width:parent.width-x-4
                                    font.pixelSize:14;font.bold:true;text:tile.modelData.title
                                    color:hover.containsMouse?page.accent:page.ink
                                }
                                Label {
                                    x:page.posters?4:63;y:page.posters?cover.height+25:35;width:parent.width-x-4
                                    text:tile.modelData.meta+(tile.modelData.latest?"    ·    最近看过":"");color:page.dim;font.pixelSize:12
                                }
                                Hit {id:hover;onClicked:page.activate(tile.modelData)}
                            }
                        }
                    }
                    DragBar {objectName:"libraryBar";view:shelf;day:page.day}
                    Column {
                        anchors.centerIn:parent;visible:!page.workCount;spacing:12
                        Label {anchors.horizontalCenter:parent.horizontalCenter;text:query.text||page.filterName!=="全部影片"?"没有匹配的作品":"还没有作品";font.pixelSize:20;font.bold:true}
                        Btn {anchors.horizontalCenter:parent.horizontalCenter;label:query.text?"清除搜索":"＋ 添加目录";onGo:query.text?query.clear():page.action("add",0)}
                    }
                }


                ColumnLayout {
                    visible:!!page.work;Layout.fillHeight:true;Layout.fillWidth:true;spacing:0
                    Art {
                        Layout.fillWidth:true;Layout.preferredHeight:Math.max(98,Math.min(220,page.height*.295))
                        work:page.work?page.currentArt(page.work):null;wide:true
                        Column {
                            x:21;width:parent.width-42;anchors.bottom:parent.bottom;anchors.bottomMargin:16;spacing:6
                            Label {text:page.work?page.work.category:"";font.pixelSize:12;color:"#c4d4e8"}
                            Image {id:logo;visible:status===Image.Ready&&(!page.work||!/[\u3400-\u9fff]/.test(page.work.title)||page.pictures.userLogo);source:page.pictures.logo||"";width:Math.min(parent.width*.64,240);height:Math.min(78,page.height*.1);fillMode:Image.PreserveAspectFit;horizontalAlignment:Image.AlignLeft;asynchronous:true}
                            Label {visible:!logo.visible;text:page.work?page.work.title:"";width:parent.width;color:"white";font.pixelSize:page.detailsWidth<420?23:32;minimumPixelSize:16;fontSizeMode:Text.HorizontalFit;font.letterSpacing:1;font.bold:true}
                            Label {text:page.work&&page.work.web?page.work.meta+"  ·  "+page.file.folder:page.work?page.work.meta+"   ·   "+page.work.files.length+" 个文件   "+(page.file.quality||""):"";color:"#d4dfeb";width:parent.width}
                        }
                        Hit {acceptedButtons:Qt.RightButton;onClicked:page.request("art",page.chosen,page.selectedId)}
                    }
                    RowLayout {
                        Layout.fillWidth:true;Layout.margins:11;spacing:7
                        Btn {objectName:"playSelection";primary:true;label:page.file&&page.file.web?"打开网页":page.file?(page.file.position?"继续观看":"播放 "+(page.work.series?page.picked.episode.label:"")):"播放";onGo:page.play()}
                        Label {visible:!!page.file&&!!page.file.position&&page.detailsWidth>510;text:page.file?page.picked.episode.label+" · "+page.file.badge:"";color:page.dim}
                        Btn {visible:page.syncEnabled&&!(page.file&&page.file.web);label:"一起看";onGo:if(page.file)page.action("together",page.file.ident)}
                        Item {Layout.fillWidth:true}
                        Btn {label:"封面";visible:page.detailsWidth>350;onGo:page.request("art",page.chosen,page.selectedId)}
                        Btn {label:page.detailsWidth<428?"管理":"管理作品";onGo:page.request("manage",page.chosen,page.selectedId)}
                    }
                    Rectangle {Layout.fillWidth:true;implicitHeight:1;color:page.line}
                    Item {
                        Layout.fillWidth:true;Layout.preferredHeight:seasons.contentWidth>seasons.width?53:42;Layout.leftMargin:12
                        visible:page.work?page.work.series:false
                        ListView {
                            id:seasons;anchors.fill:parent;clip:true;orientation:ListView.Horizontal;spacing:6
                            model:page.work?page.work.seasons:[]
                            delegate:Btn {
                                required property var modelData
                                y:5;label:modelData.label+"   ·   "+modelData.entries.length+" 集"
                                selected:page.picked?page.picked.season.id===modelData.id:false
                                onGo:{page.seasonId=modelData.id;page.fileId=0;episodes.positionViewAtBeginning()}
                            }
                        }
                        DragBar {view:seasons;day:page.day;horizontal:true}
                    }
                    Item {
                        Layout.fillWidth:true;Layout.fillHeight:true;Layout.leftMargin:12
                        visible:page.work?page.work.series:false
                        GridView {
                            id:episodes;anchors.fill:parent;anchors.rightMargin:3;clip:true;boundsBehavior:Flickable.StopAtBounds
                            cellWidth:(width-12)/Math.max(2,Math.min(7,Math.floor((width-12)/61)));cellHeight:45
                            model:page.picked?page.picked.season.entries:[]
                            delegate:Item {
                                id:ep;required property var modelData;required property int index
                                objectName:"episode"+index;width:episodes.cellWidth;height:episodes.cellHeight
                                Btn {
                                    width:ep.width-6;height:ep.height-6
                                    selected:!!page.picked&&page.picked.episode.num===ep.modelData.num&&page.picked.episode.kind===ep.modelData.kind
                                    label:(ep.modelData.kind?ep.modelData.kind+" ":"")+Series.pad(ep.modelData.num)+(ep.modelData.seen?"  √":"")
                                    onGo:page.fileId=ep.modelData.files[0].ident
                                    Rectangle {visible:ep.modelData.files.length>1;width:5;height:5;radius:3;color:page.accent;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:5}
                                }
                            }
                        }
                        DragBar {objectName:"episodeBar";view:episodes;day:page.day}
                    }
                    RowLayout {
                        Layout.fillWidth:true;Layout.leftMargin:14;Layout.rightMargin:14;Layout.preferredHeight:37
                        Label {Layout.fillWidth:true;text:page.file&&page.file.web?"已收藏的观看入口":page.picked?page.picked.episode.label+"    /    "+page.versionCount+" 个版本":""}
                        Btn {label:page.file&&page.file.web?"复制地址":"文件位置";onGo:page.action("folder",page.selectedId)}
                    }
                    Item {
                        Layout.fillWidth:true;Layout.leftMargin:12
                        Layout.fillHeight:page.work?!page.work.series:false
                        Layout.preferredHeight:Math.min(page.versionCount,Math.max(1,Math.floor(page.height/280)))*53
                        ListView {
                            id:versions;anchors.fill:parent;clip:true;boundsBehavior:Flickable.StopAtBounds
                            model:page.picked?page.picked.episode.files:[]
                            delegate:Rectangle {
                                id:version;required property var modelData;required property int index
                                objectName:"version"+index;width:versions.width-14;height:51
                                readonly property bool selected:!!page.file && page.file.ident===modelData.ident
                                color:selected?page.active:fileHit.containsMouse?page.line:page.panel
                                Label {x:10;y:5;width:parent.width-20;text:(version.selected? "√    ":"      ")+version.modelData.filename;color:version.selected?page.accent:page.ink;elide:Text.ElideMiddle}
                                Label {x:30;y:27;font.pixelSize:12;width:parent.width-42;color:page.dim;text:(version.modelData.size||"")+"   ·   "+version.modelData.folder}
                                Hit {id:fileHit;onClicked:page.fileId=version.modelData.ident;onDoubleClicked:{page.fileId=version.modelData.ident;page.play()}}
                            }
                        }
                        DragBar {objectName:"versionBar";view:versions;day:page.day}
                    }
                }
                Label {Layout.fillWidth:true;Layout.margins:10;font.pixelSize:12;color:page.dim;text:page.summary+(page.status?"    ·    "+page.status:"")}
            }
        }
    }
}
