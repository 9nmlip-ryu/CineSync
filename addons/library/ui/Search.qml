import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import "qrc:/ui" as B
import "Releases.js" as Releases

Item {
    id:root;objectName:"resourceSearch"
    readonly property int workCount:works.length
    readonly property int groupCount:groups.length
    required property var library
    readonly property bool compact:width<825
    readonly property bool empty:!library.waiting&&!library.results.length&&!library.response
    property string submittedQuery:""
    // A new search starts at its best matches.
    onSubmittedQueryChanged:Qt.callLater(()=>list.positionViewAtBeginning())
    readonly property var works:Releases.group(library.results,library.aliases,library.provider,submittedQuery,library.provider?library.provider.titleRevision:0)
    readonly property var filtered:works.filter(w=>category.currentIndex<=0||w.category===category.currentText)
    property string selected:""
    readonly property var work:filtered.find(w=>w.id===selected)||filtered[0]||null
    property int season:0
    readonly property int currentSeason:work&&work.seasons.includes(season)?season:work?work.seasons[0]:1
    readonly property var rows:work?Releases.recommendations(work.rows.filter(r=>r.season===currentSeason),work,currentSeason,library.works):[]
    property string quality:""
    property string subtitles:""
    property string grouping:""
    readonly property string field:grouping||(work&&work.series?"team":"version")
    readonly property var groups:Releases.groups(rows,field,quality,subtitles)
    property string openGroup:""
    property int episode:-1
    readonly property int matches:groups.reduce((n,g)=>n+g.total,0)
    function art(w){
        if(!w)return null
        let match=library.works.find(x=>x.series===w.series&&Releases.key(x.title)===Releases.key(w.title)
            &&(x.edition||"")===(w.edition||"")&&(!w.distinct||x.caption===w.caption)
            &&(w.series||String(w.year||"")===String(x.year||"")))
        let local=match?library.currentArt(match):{}
        let a=library.artwork["search/"+w.id]||{}
        return {title:w.title,hue:w.hue,cover:local.cover||a.poster||"",
                banner:local.banner&&local.banner!==local.still?local.banner:a.banner||local.banner||"",still:local.still||""}
    }
    function requestArt(w,priority){
        if(!w||!w.rows.length||w.edition==="版本待确认")return
        let existing=art(w)
        if(existing.cover&&existing.banner&&existing.banner!==existing.still)return
        library.request("searchArt",JSON.stringify({id:w.id,title:w.lookup||w.original||w.title,year:w.year,
            series:w.series,anime:w.category==="动画",priority:priority}),w.rows[0].raw.index)
    }
    Timer {
        id:artDelay;interval:240
        onTriggered:if(root.work&&root.visible){
            root.requestArt(root.work,true)
            const first=Math.max(0,Math.floor((list.contentY-list.originY)/84))
            const end=Math.min(first+Math.ceil(list.height/84)+1,root.filtered.length)
            for(let i=first;i<end;i++)if(root.filtered[i].id!==root.work.id)root.requestArt(root.filtered[i],false)
        }
    }
    onVisibleChanged:if(visible&&work)artDelay.restart()
    onWorkChanged:if(visible&&work)artDelay.restart()
    onFilteredChanged:if(visible)artDelay.restart()
    // From the page of a work: the words it is known by, and one episode of it.
    function look(title,season,episode){term.text=title+(episode?" "+(season>1?"S"+String(season).padStart(2,"0")+"E":"")+String(episode).padStart(2,"0"):"");submit()}
    function focusTerm(){term.forceActiveFocus()}
    function saveSearch(){
        return {text:term.text,submitted:submittedQuery,id:selected,season:season,quality:quality,
            subtitles:subtitles,grouping:grouping,group:openGroup,episode:episode,category:category.currentIndex}
    }
    function restoreSearch(s){
        term.text=s.text;submittedQuery=s.submitted;category.currentIndex=s.category
        selected=s.id;season=s.season;quality=s.quality;subtitles=s.subtitles
        grouping=s.grouping;openGroup=s.group;episode=s.episode
    }
    function resetFilter(){
        quality="";subtitles="";episode=-1;openGroup=""
        if(detail)detail.contentY=0
    }
    function changeWork(id){
        selected=id;season=0;grouping="";resetFilter();reveal.restart()
    }
    function clear(){
        library.request("cancel","",0);library.waiting=false;library.results=[];library.response=""
        submittedQuery="";category.currentIndex=0;changeWork("")
    }
    function submit(){
        let query=term.text.trim()
        if(!query)return
        clear();submittedQuery=query;library.waiting=true;library.response="正在搜索…"
        library.request("lookup",query,0)
    }
    component Fine:B.Txt {color:B.Theme.dim;font.pixelSize:12}
    component Pick:B.Combo {
        implicitWidth:root.compact?94:105;implicitHeight:32;leftPadding:root.compact?6:9;rightPadding:21
        Layout.minimumWidth:81
    }
    component SearchButton:B.Btn {pixels:13;kind:"normal";implicitHeight:32}
    Rectangle {
        id:form
        width:root.empty?Math.min(parent.width-26,680):parent.width;height:66
        anchors.horizontalCenter:parent.horizontalCenter
        y:root.empty?Math.max(0,(root.height-height)*.37):0
        color:root.empty?"transparent":B.Theme.card
        RowLayout {
            anchors.fill:parent;anchors.margins:13;spacing:9
            B.Field {
                id:term;objectName:"searchTerm";Layout.fillHeight:true;Layout.fillWidth:true;Layout.minimumWidth:75
                maximumLength:80;placeholderText:"搜索影片、剧集或别名";font.pixelSize:15;rightPadding:38
                onAccepted:root.submit()
                B.Btn {visible:!!term.text;symbol:"close";anchors.right:parent.right;anchors.rightMargin:3;anchors.verticalCenter:parent.verticalCenter
                    ink:B.Theme.dim;tip:"清空";onClicked:{term.clear();root.clear();root.focusTerm()}}
            }
            B.Btn {
                kind:"primary";Layout.fillHeight:true;implicitWidth:root.compact?74:95
                text:library.waiting?"停止":"搜索"
                enabled:!!term.text.trim()||library.waiting
                onClicked:{
                    if(library.waiting){library.request("cancel","",0);library.waiting=false;library.response="已停止搜索"}
                    else root.submit()
                }
            }
        }
    }
    Item {
        visible:!root.empty;anchors.top:form.bottom;anchors.bottom:parent.bottom;width:parent.width
        Rectangle {
            id:leftPanel;width:Math.min(Math.max(199,root.width*.28),300);height:parent.height;color:B.Theme.card
            RowLayout {
                id:filterLine;height:46;anchors.left:parent.left;anchors.right:parent.right;anchors.margins:12
                Fine {Layout.fillWidth:true;text:"作品   "+root.filtered.length}
                Pick {
                    id:category;implicitWidth:99;model:["全部类型","电影","动画","电视剧","纪录片"]
                    onActivated:root.changeWork("")
                }
            }
            ListView {
                id:list;objectName:"searchWorks";anchors.top:filterLine.bottom;anchors.bottom:parent.bottom
                onContentYChanged:if(root.visible)artDelay.restart()
                onHeightChanged:if(root.visible)artDelay.restart()
                width:parent.width;clip:true;spacing:4;boundsBehavior:Flickable.StopAtBounds
                model:StableRows {id:searchRows;entries:root.filtered}
                delegate:Rectangle {
                    id:entry;required property string rowKey
                    readonly property var modelData:searchRows.byKey[rowKey]||{id:"",title:"",caption:"",hue:0,rows:[]}
                    readonly property bool picked:!!root.work&&modelData.id===root.work.id
                    x:7;width:list.width-20;height:80;radius:7
                    color:picked?B.Theme.selected:hit.containsMouse?B.Theme.hover:"transparent"
                    Behavior on color {ColorAnimation{duration:B.Theme.fast}}
                    Rectangle {height:56;width:3;radius:2;color:B.Theme.brand;visible:entry.picked;y:12}
                    Art {id:poster;work:root.art(entry.modelData);x:10;y:9;width:44;height:62}
                    B.Marquee {x:64;y:14;width:parent.width-71;height:25;font.weight:Font.DemiBold
                        text:entry.modelData.caption;color:entry.picked?B.Theme.accent:B.Theme.ink}
                    Fine {x:64;y:42;width:parent.width-70;text:[entry.modelData.edition||entry.modelData.category,entry.modelData.year,entry.modelData.rows.length+" 条"].filter(Boolean).join(" · ")}
                    MouseArea {
                        id:hit;anchors.fill:parent;cursorShape:Qt.PointingHandCursor;hoverEnabled:true
                        onClicked:root.changeWork(entry.modelData.id)
                    }
                }
            }
            DragBar {view:list;day:library.day}
        }
        Item {
            id:rightPanel;anchors.left:leftPanel.right;anchors.right:parent.right;height:parent.height;clip:true
            Column {
                visible:!root.work;anchors.centerIn:parent;spacing:11;width:parent.width-36
                Searching {objectName:"searchWaiting";side:40;running:library.waiting&&!root.work;anchors.horizontalCenter:parent.horizontalCenter}
                B.Txt {objectName:"searchEmptyMessage";text:library.waiting?"正在搜索…":root.works.length?"当前分类没有匹配的作品":"未找到结果";anchors.horizontalCenter:parent.horizontalCenter;font.pixelSize:17}
                Fine {visible:library.waiting||!library.results.length;text:library.response;width:parent.width;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap;elide:Text.ElideNone}
                SearchButton {anchors.horizontalCenter:parent.horizontalCenter;visible:!library.waiting&&root.works.length>0;text:"清除分类";onClicked:category.currentIndex=0}
            }
            NumberAnimation {id:reveal;target:detail;property:"opacity";from:.72;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
            Flickable {
                id:detail;visible:!!root.work;anchors.fill:parent;anchors.bottomMargin:30
                contentHeight:contents.height+14;contentWidth:width;clip:true;boundsBehavior:Flickable.StopAtBounds
                Column {
                    id:contents;width:detail.width
                    Item {
                        width:parent.width;height:root.compact?104:136
                        Art {anchors.fill:parent;wide:true;work:root.art(root.work)}
                        Column {
                            anchors.left:parent.left;anchors.leftMargin:21;anchors.verticalCenter:parent.verticalCenter
                            width:parent.width-40;spacing:9
                            B.Marquee {width:parent.width;text:root.work?root.work.caption:"";font.pixelSize:root.compact?22:27;color:"#f0f4fc";font.bold:true}
                            B.Txt {width:parent.width;font.pixelSize:13;color:"#dde5ed";text:root.work?[root.work.category,root.work.edition,root.work.year,root.work.seasons.length>1?root.work.seasons.length+" 季":"",root.work.rows.length+" 条资源"].filter(Boolean).join("   ·   "):""}
                        }
                    }
                    Flow {
                        x:12;width:parent.width-26;spacing:6;visible:!!root.work&&root.work.seasons.length>1
                        Repeater {
                            model:root.work&&root.work.seasons.length>1?root.work.seasons:[]
                            SearchButton {required property var modelData;checked:root.currentSeason===modelData;text:"第 "+modelData+" 季";onClicked:{root.season=modelData;root.resetFilter()}}
                        }
                    }
                    RowLayout {
                        x:12;width:parent.width-29;height:54;spacing:7
                        Pick {
                            objectName:"searchGrouping"
                            model:root.work&&root.work.series?["按字幕组","按版本","按画质"]:["按版本","按画质"]
                            currentIndex:model.indexOf(root.field==="team"?"按字幕组":root.field==="quality"?"按画质":"按版本")
                            onActivated:{root.grouping=currentText==="按字幕组"?"team":currentText==="按版本"?"version":"quality";root.openGroup=""}
                        }
                        Fine {Layout.fillWidth:true;Layout.minimumWidth:0;visible:rightPanel.width>410;text:root.groups.length+" 组 · "+root.matches+" 条"}
                        Pick {model:["全部画质"].concat(Releases.unique(root.rows.map(r=>r.quality)));currentIndex:Math.max(0,model.indexOf(root.quality));onActivated:{root.quality=currentIndex?currentText:"";root.openGroup=""}}
                        Pick {model:["全部字幕"].concat(Releases.unique(root.rows.map(r=>r.sub)));currentIndex:Math.max(0,model.indexOf(root.subtitles));onActivated:{root.subtitles=currentIndex?currentText:"";root.openGroup=""}}
                    }
                    SearchButton {visible:!root.groups.length;anchors.horizontalCenter:parent.horizontalCenter;text:"无匹配资源 · 清除筛选";onClicked:root.resetFilter()}
                    Column {
                        x:12;width:parent.width-29;spacing:9
                        Repeater {
                            model:root.groups
                            delegate:Rectangle {
                                id:groupBox;required property var modelData;required property int index
                                readonly property bool expanded:root.openGroup?root.openGroup==="+"+modelData.name:index===0
                                width:parent.width;height:head.height+(expanded?body.height:0)
                                clip:true;radius:9;color:B.Theme.card;border.color:B.Theme.stroke
                                Behavior on height {NumberAnimation{duration:B.Theme.motion;easing.type:Easing.OutCubic}}
                                Rectangle {
                                    id:head;width:parent.width-2;x:1;y:1;height:48;radius:8
                                    color:toggle.containsMouse?B.Theme.hover:"transparent"
                                    Behavior on color {ColorAnimation{duration:B.Theme.fast}}
                                    RowLayout {
                                        anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:12;spacing:9
                                        B.Icon {name:"right";size:14;tint:groupBox.expanded?B.Theme.accent:B.Theme.dim;rotation:groupBox.expanded?90:0;Behavior on rotation {NumberAnimation{duration:B.Theme.motion;easing.type:Easing.OutCubic}}}
                                        B.Txt {text:groupBox.modelData.name;font.weight:Font.DemiBold;Layout.maximumWidth:head.width*.4}
                                        Fine {text:groupBox.modelData.hint;Layout.fillWidth:true;Layout.minimumWidth:0}
                                        Fine {text:groupBox.modelData.total+" 条"}
                                    }
                                    MouseArea {
                                        id:toggle;anchors.fill:parent;cursorShape:Qt.PointingHandCursor;hoverEnabled:true
                                        onClicked:root.openGroup=groupBox.expanded?"-":"+"+groupBox.modelData.name
                                    }
                                }
                                Loader {
                                    id:body;x:13;y:head.height;width:parent.width-26
                                    active:groupBox.expanded||groupBox.height>head.height
                                    sourceComponent:Versions {groupData:groupBox.modelData}
                                }
                            }
                        }
                    }
                }
            }
            DragBar {view:detail;day:library.day;visible:!!root.work&&detail.contentHeight>detail.height}
            Searching {id:more;objectName:"searchMore";side:18;running:library.waiting&&!!root.work;x:13;anchors.bottom:parent.bottom;anchors.bottomMargin:5}
            Fine {
                visible:!!root.work;anchors.bottom:parent.bottom;x:13+(more.visible?more.width*1.3:0);height:28;width:parent.width-12-x;text:library.response
                MouseArea {anchors.fill:parent;hoverEnabled:true;acceptedButtons:Qt.NoButton;ToolTip.visible:containsMouse;ToolTip.text:library.response}
            }
        }
    }
    component Versions:Column {
        id:vers
        required property var groupData
        readonly property int selected:groupData.episodes.includes(root.episode)?root.episode:groupData.episodes[0]
        readonly property bool series:!!root.work&&root.work.series
        readonly property var choices:groupData.items.filter(r=>r.episode===selected)
        Flow {
            width:parent.width;spacing:5
            visible:vers.series
            Repeater {
                model:vers.series?vers.groupData.episodes:[]
                SearchButton {
                    required property var modelData
                    objectName:"releaseEpisode"+modelData
                    text:modelData?String(modelData).padStart(2,"0"):vers.groupData.items.some(r=>r.pack)?"合集":"其他"
                    implicitHeight:30;implicitWidth:modelData?42:60
                    kind:checked?"outline":"normal";checked:vers.selected===modelData
                    onClicked:root.episode=modelData
                }
            }
        }
        Item {height:vers.series?10:0;width:1}
        Repeater {
            model:vers.choices
            delegate:Item {
                id:release;required property var modelData
                readonly property var r:modelData
                width:vers.width;height:root.compact?100:87
                Rectangle {width:parent.width;height:1;color:B.Theme.line}
                RowLayout {
                    id:tools;spacing:6;anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter
                    SearchButton {text:"详情";visible:!!release.r.raw.detail;onClicked:library.request("detail","",release.r.raw.index)}
                    SearchButton {
                        visible:library.downloadEnabled&&!!release.r.raw.available;kind:"primary";text:root.compact?"下载":"加入下载"
                        onClicked:library.request("get","",release.r.raw.index)
                    }
                }
                Column {
                    width:Math.max(0,parent.width-tools.width-9);spacing:5;anchors.verticalCenter:parent.verticalCenter
                    B.Txt {
                        width:parent.width;font.pixelSize:13;font.weight:Font.DemiBold
                        text:[release.r.hint||"",release.r.episode?"第 "+release.r.episode+" 集":release.r.pack?(release.r.span||"合集"):"",
                              release.r.quality,release.r.version,release.r.codec,release.r.sub].filter(Boolean).join("  ·  ")
                    }
                    B.Marquee {
                        width:parent.width;text:release.r.raw.title;color:B.Theme.dim;font.pixelSize:12
                    }
                    RowLayout {
                        width:parent.width;spacing:9
                        Fine {visible:!!text;text:release.r.raw.size||""}
                        Fine {visible:release.r.raw.seeds>=0;color:B.Theme.green;text:"↑ "+release.r.raw.seeds+" 做种"}
                        Fine {Layout.fillWidth:true;Layout.minimumWidth:0;text:[release.r.raw.provider,release.r.raw.date].filter(Boolean).join(" · ")}
                    }
                }
            }
        }
    }
}
