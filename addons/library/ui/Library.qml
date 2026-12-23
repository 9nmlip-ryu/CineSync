import QtQuick
import "qrc:/ui" as B
import QtQuick.Layouts
import QtQuick.Controls.Basic as Controls
import "Series.js" as Series

Rectangle {
    id: page
    objectName: "library"
    property bool downloadEnabled:true
    property int downloadCount:0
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
    readonly property var captions:provider&&provider.captions?provider.captions:null
    readonly property int captionVersion:captions?captions.revision:0
    function subtitleStatus(entry){
        let rev=captionVersion
        if(!captions||!entry||!entry.files.length)return ({count:0})
        let f=entry.files.find(v=>v.ident===selectedId)||entry.files[0]
        return captions.status(f.ident)
    }
    function seasonLabel(s){
        if(s.id===-2)return "附加内容   ·   "+s.entries.length
        if(work&&!work.series)return "正片"
        let count=s.entries.filter(e=>subtitleStatus(e).chinese).length
        return s.label+"   ·   "+s.entries.length+" 集"+(captions?"   ·   中文 "+count:"")
    }
    DropArea {
        anchors.fill:parent
        enabled:page.visible&&!!page.provider
        onEntered:drag=>{drag.accepted=drag.hasUrls}
        onDropped:drop=>{
            if(drop.hasUrls&&page.provider.importDrop(drop.urls)){
                drop.accept(Qt.CopyAction);page.switchPage(1);query.clear();page.home=true
            }
        }
    }
    Rectangle {
        parent:trackingPopup.visible?trackingPopup.contentItem:page
        anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter;anchors.bottomMargin:16
        z:500;visible:!!page.provider?.undoText
        color:B.Theme.btn;radius:10;border.color:B.Theme.edge
        width:noticeRow.implicitWidth+32;height:48
        Row {
            id:noticeRow;anchors.centerIn:parent;spacing:16
            Label {anchors.verticalCenter:parent.verticalCenter;text:page.provider?.undoText||""}
            Btn {primary:true;label:"撤销";implicitHeight:30;onGo:page.provider.undoRemoval()}
        }
    }
    LibraryCaptions {id:captionPopup;service:page.captions}
    Tracking {id:trackingPopup;service:page.provider&&page.provider.tracking?page.provider.tracking:null
        onBrowseLocal:{close();page.switchPage(1);page.home=true}}
    property string chosen:""
    property int seasonId:-1
    property int fileId:0
    property string managedEpisode:""
    property int sortMode:0
    // Host theme first; the literals only serve hosts older than the v4 theme.
    readonly property color ink:B.Theme.ink||(day?"#1c2534":"#eef1f6")
    readonly property color dim:B.Theme.dim||(day?"#536073":"#9aa3b2")
    readonly property color panel:B.Theme.card||(day?"#ffffff":"#161920")
    readonly property color line:B.Theme.stroke||(day?"#d8dee6":"#2a2f3a")
    readonly property color seenBg:day?"#e1f2e9":"#192d26"
    readonly property color seenInk:day?"#08784d":"#5fd69a"
    readonly property color warnBg:day?"#fff4dc":"#2e2615"
    readonly property color warnInk:day?"#8a5a00":"#f3c66b"
    readonly property var progress:{
        if(!diary||!local||!visible||!work?.series)return ({})
        const revision=diary.revision
        return diary.progress()
    }
    readonly property color active:B.Theme.selected
    readonly property color accent:B.Theme.accent
    readonly property bool narrow:width<870
    // Below this width the detail card takes the whole page instead of sitting beside the works.
    readonly property bool stacked:width<760
    readonly property bool local:!online&&!downloading&&!calendar
    // savedListWidth / listWidth now size the detail card on the right (pref layout/libraryList).
    property int savedListWidth:0
    readonly property int minListWidth:330
    readonly property int maxListWidth:Math.max(minListWidth,Math.min(560,width-360))
    readonly property int defaultListWidth:Math.max(minListWidth,Math.min(400,Math.round(width*.34)))
    readonly property int listWidth:Math.min(maxListWidth,Math.max(minListWidth,savedListWidth||defaultListWidth))
    readonly property int detailsWidth:stacked?width-24:listWidth
    signal listResized(int value)
    function resetListWidth(){savedListWidth=0;listResized(0)}
    property var workCache: new Map()
    property string committedQuery:""
    readonly property var works:Series.refresh(rows,aliases,workCache)
    readonly property var found:Series.filter(works,committedQuery,provider)
    readonly property var items:found.slice().sort((a,b)=>{
        const cmp=String(a.title).localeCompare(String(b.title))
        if(sortMode===1)return cmp
        if(sortMode===2)return b.added-a.added||cmp
        return b.latest-a.latest||b.added-a.added||cmp
    })
    readonly property var work:chosen?found.filter(function(w){return w.id===chosen})[0]||null:null
    readonly property var picked:work?Series.pick(work,seasonId,fileId,managedEpisode):null
    readonly property var file:picked?picked.file:null
    readonly property int workCount:found.length
    readonly property int episodeCount:work?work.episodes:0
    readonly property int versionCount:picked?picked.episode.files.length:0
    signal action(string key,int ident)
    signal search(string query)
    color:day?"#f3f5f8":"#0e1014"
    property string webSelection:""
    readonly property var webParts:file?.parts||[]
    readonly property var webEntry:webParts.find(p=>p.url===webSelection)||webParts.find(p=>p.url===file?.recentUrl)||webParts[0]
    function showDiaryItem(id,code="",source="") {
        query.clear()
        if(filterName!=="全部影片")action("clearFilter",0)
        const match=works.find(w=>w.files.some(f=>f.ident===id))
        if(!match){missingEntry.open();return}
        switchPage(1);home=false;choose(match.id);fileId=id;reveal()
        if(id<0&&code){
            const m=/S(\d+)E(\d+)/i.exec(code)
            const part=m&&webParts.find(p=>p.order===Number(m[1])*10000+Number(m[2])&&(!source||p.sourceId===source))
            webSelection=part?.url||""
            if(!part&&webParts.length)missingEntry.open()
        }
        const index=items.findIndex(w=>w.id===match.id)
        if(index>=0)shelf.positionViewAtIndex(index,GridView.Contain)
    }
    Controls.ToolTip {id:missingEntry;text:"该作品已不在影视库中";timeout:2200;anchors.centerIn:parent}
    function choose(id) {
        if(id)detailClosed=false
        webSelection="";managedEpisode="";chosen=id;seasonId=-1;fileId=work?work.lastId:0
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
            if(n<0||!episodes.visible){detailScroll.contentY=0;return}
            const y=Math.floor(n/Math.max(1,Math.round(episodes.width/episodes.cellWidth)))*episodes.cellHeight
            detailScroll.contentY=Math.max(0,Math.min(detailScroll.contentHeight-detailScroll.height,y-episodes.cellHeight))
        })
    }
    function activate(w) {home=false;choose(w.id)}
    // Closed by hand, the card stays closed, also through a search, until a work is picked.
    property bool detailClosed:false
    function closeDetail() {shelf.keepCurrent=!stacked;home=true;choose("");detailClosed=true}
    // Works move when the card comes or goes. The second half of a double click then
    // belongs to the first, whatever is under the pointer by now.
    property double cardMoved:0
    onWorkChanged:if(!!work!==hadWork){hadWork=!!work;cardMoved=Date.now()}
    property bool hadWork:false
    // The work whose details are in sight: picking it again closes them.
    function toggleDetail(w) {
        if(Date.now()-cardMoved<Application.styleHints.mouseDoubleClickInterval)return
        if(work&&w.id===chosen)return closeDetail()
        shelf.keepCurrent=!work&&!stacked
        activate(w)
    }
    function manageWork(w){
        const key=w.id,id=w.files[0].ident
        Qt.callLater(()=>{
            const match=page.items.find(row=>row.id===key)
            if(match?.files.some(f=>f.ident===id))page.request("work",key,id)
        })
    }
    function manageFile(id,scope="manage") {
        if(!id || !picked)return
        managedEpisode=picked.episode.code||""
        fileId=id
        const key=chosen
        Qt.callLater(function(){if(page.chosen===key&&page.work?.files.some(f=>f.ident===id))page.request(scope,key,id)})
    }
    function openFromHome(section){
        if(section==="downloads"){
            if(downloadEnabled)switchPage(2)
            else provider.toast("下载管理不可用，请在设置 › 影视库开启资源搜索与下载",false)
            return
        }
        if(section==="track"&&!canTrack){
            provider.toast("管理追番需要搜索与下载功能，请检查影视库设置",false);return
        }
        if(!diary){provider.toast("观看记录不可用，请检查影视库模组",false);return}
        switchPage(3)
        if(section==="history"&&calendarLoader.item)calendarLoader.item.showLog()
        if(section==="track"&&canTrack)trackingPopup.present(0)
    }
    function play() {if(webEntry)provider.webPart(file.ident,webEntry.url,"open");else if(file) action(file.position?"resume":"play",file.ident)}
    component Label: Text {
        color:page.ink;font.family:Qt.platform.os==="osx"?"PingFang SC":"Microsoft YaHei UI";font.pixelSize:13
        textFormat:Text.PlainText;elide:Text.ElideRight;verticalAlignment:Text.AlignVCenter
    }
    component FilmTitle:B.Marquee {
        font.family:Qt.platform.os==="osx"?"PingFang SC":"Microsoft YaHei UI"
        font.pixelSize:13
        renderType:Text.QtRendering
    }
    component Hit:MouseArea {anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor}
    component Btn:Rectangle {
        id:b
        property string label
        property bool primary:false
        property bool selected:false
        property bool seen:false
        property bool menu:false
        signal go()
        signal doubleGo()
        Behavior on color {ColorAnimation{duration:B.Theme.fast}}
        implicitWidth:txt.implicitWidth+(menu?18:0)+(page.narrow?15:22);implicitHeight:32;radius:10
        color:seen?page.seenBg:primary?(hot.containsMouse?B.Theme.bright:B.Theme.brand):selected?page.active:hot.containsMouse?page.line:page.panel
        border.color:activeFocus||selected?page.accent:seen?page.seenBg:primary?color:page.line
        border.width:selected?2:1
        activeFocusOnTab:true
        Accessible.name:label;Accessible.role:Accessible.Button
        Keys.onReturnPressed:go()
        Row {
            anchors.centerIn:parent;spacing:6
            Label {id:txt;anchors.verticalCenter:parent.verticalCenter;text:b.label;font.weight:Font.DemiBold;color:b.seen?page.seenInk:b.primary?B.Theme.onBrand:b.selected?page.accent:page.ink}
            B.Icon {visible:b.menu;name:"down";size:12;tint:txt.color;opacity:.8;anchors.verticalCenter:parent.verticalCenter}
        }
        Hit {id:hot;onClicked:b.go();onDoubleClicked:b.doubleGo()}
    }
    property bool online:false
    property bool downloading:false
    property bool calendar:false
    readonly property var diary:provider&&provider.diary?provider.diary:null
    readonly property bool canTrack:!!trackingPopup.service&&searchEnabled&&downloadEnabled
    // 0 search, 1 local, 2 downloads, 3 calendar
    readonly property int pageIndex:downloading?2:online?0:calendar?3:1
    property Component downloadView
    NumberAnimation {id:tabFade;target:page;property:"opacity";from:.83;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
    function focusSearch(){
        if(online)resourceSearch.focusTerm()
        else if(downloading)downloadsLoader.item?.item?.focusSearch()
        else {if(calendar)switchPage(1);query.forceActiveFocus();query.selectAll()}
    }
    // Back (mouse back button, Alt+Left, the header arrow): the full-page detail first, then earlier pages.
    property var pageTrail:[]
    property bool backing:false
    readonly property bool canGoBack:(local&&stacked&&!!work)||pageTrail.length>0
    function goBack(){
        if(local&&stacked&&work){closeDetail();return true}
        if(!pageTrail.length)return false
        const trail=pageTrail.slice(),target=trail.pop()
        pageTrail=trail;backing=true;switchPage(target);backing=false
        return true
    }
    function switchPage(index) {
        if(index!==pageIndex&&!backing)pageTrail=pageTrail.filter(n=>n!==pageIndex).concat([pageIndex]).slice(-8)
        if(index!==pageIndex)tabFade.restart()
        downloading=index===2 && downloadEnabled
        online=index===0 && searchEnabled
        calendar=index===3 && !!diary
        if(online)resourceSearch.focusTerm()
    }
    property bool home:false
    property bool canOrganize:false
    property var artwork:({})
    property var results:[]
    property string response:""
    property bool waiting:false
    // The host keeps this small, session-only state while the QML tree is idle.
    readonly property bool canReleaseView:!waiting
    function saveView(){
        return {tab:pageIndex,trail:pageTrail.slice(),query:query.text,home:home,closed:detailClosed,work:chosen,season:seasonId,
            file:fileId,episode:managedEpisode,y:shelf.contentY-shelf.originY,results:results,response:response,
            search:resourceSearch.saveSearch()}
    }
    function restoreView(s){
        detailClosed=!!s.closed;query.text=s.query;home=s.home;chosen=s.work;seasonId=s.season;fileId=s.file;managedEpisode=s.episode
        results=s.results;response=s.response
        resourceSearch.restoreSearch(s.search)
        backing=true;switchPage(s.tab);backing=false;pageTrail=s.trail||[]
        Qt.callLater(function(){shelf.contentY=shelf.originY+Math.max(0,Math.min(s.y,shelf.contentHeight-shelf.height))})
    }
    property var selected:work?picked:null
    readonly property var pictures:work?(artwork[work.id]||{}):({})
    readonly property int selectedId:file?file.ident:0
    signal request(string op,string value,int index)
    function currentArt(w) {
        let p=artwork[w.id]||{}
        return {title:w.title,hue:w.hue,cover:p.poster||w.cover||"",banner:p.banner||w.banner||p.thumb||"",still:p.thumb||""}
    }
    function selectDefault() {
        if(!work && items.length && !home) choose(items[0].id)
    }
    onItemsChanged:Qt.callLater(function(){
        if(fileId>0&&chosen&&!home){
            for(let w of items)for(let s of w.seasons||[])for(let ep of s.entries)
                if(ep.files.some(f=>f.ident===fileId)){
                    if(chosen!==w.id){chosen=w.id;seasonId=s.id;managedEpisode=ep.code||""}
                    return
                }
        }
        selectDefault()
    })
    readonly property string selectedEpisode:picked?JSON.stringify([chosen,picked.season.id,picked.episode.key]):""
    onSelectedEpisodeChanged:if(picked) reveal()
    onSearchEnabledChanged:if(!searchEnabled&&!downloadEnabled)online=false
    onDownloadEnabledChanged:if(!searchEnabled&&!downloadEnabled)online=false
    ColumnLayout {
        anchors.fill:parent;spacing:0
        GridLayout {
            readonly property bool wrapHeader:page.local&&page.width<680
            columns:wrapHeader?2:6;columnSpacing:8;rowSpacing:4
            Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredHeight:wrapHeader?90:54;Layout.maximumHeight:wrapHeader?90:54;Layout.leftMargin:12;Layout.rightMargin:12
            Label {objectName:"workspaceTitle";text:"影视库";font.pixelSize:18;font.bold:true;visible:page.width>=920}
            Switcher {
                id:pages
                Layout.columnSpan:parent.wrapHeader?2:1;Layout.fillWidth:parent.wrapHeader;Layout.minimumWidth:0
                day:page.day
                // Order follows use: local first, then search and downloads. Indices map to switchPage().
                readonly property var entries:[{label:"本地资源",name:"localTab",page:1},
                    {label:"追番日历",name:"calendarTab",page:3,on:!!page.diary},
                    {label:"搜索资源",name:"searchTab",page:0,on:page.searchEnabled},
                    {label:"下载管理",name:"openDownloads",page:2,on:page.downloadEnabled,count:page.downloadCount}].filter(e=>e.on!==false)
                model:entries
                implicitWidth:entries.length*(page.narrow?82:96)+6
                currentIndex:entries.findIndex(e=>e.page===page.pageIndex)
                onPicked:index=>{page.switchPage(entries[index].page);currentIndex=Qt.binding(()=>entries.findIndex(e=>e.page===page.pageIndex))}
            }
            Item {Layout.fillWidth:true;visible:!parent.wrapHeader}
            Rectangle {
                visible:page.local;Layout.fillWidth:parent.wrapHeader;Layout.minimumWidth:0
                Layout.preferredWidth:Math.max(112,Math.min(208,page.width-(page.narrow?510:666)));implicitHeight:34
                color:page.day?"#ffffff":"#0b0d11";radius:10;border.color:query.activeFocus?page.accent:page.line
                Canvas {
                    x:10;anchors.verticalCenter:parent.verticalCenter;width:14;height:14
                    property color tint:page.dim
                    onTintChanged:requestPaint()
                    onPaint:{
                        let c=getContext("2d");c.reset();c.strokeStyle=tint;c.lineWidth=1.6;c.lineCap="round"
                        c.beginPath();c.arc(6,6,4.6,0,Math.PI*2);c.moveTo(9.6,9.6);c.lineTo(13,13);c.stroke()
                    }
                }
                TextInput {
                    id:query;objectName:"libraryQuery";anchors.fill:parent;anchors.leftMargin:30;anchors.rightMargin:24
                    clip:true;font.pixelSize:13;color:page.ink;verticalAlignment:TextInput.AlignVCenter
                    selectByMouse:true;selectionColor:B.Theme.deep
                    function commit(){
                        searchDelay.stop()
                        if(inputMethodComposing||page.committedQuery===text)return
                        if(!page.detailClosed)page.home=false
                        page.committedQuery=text
                        Qt.callLater(page.selectDefault)
                    }
                    Timer {id:searchDelay;interval:130;onTriggered:query.commit()}
                    onInputMethodComposingChanged:if(inputMethodComposing)searchDelay.stop();else searchDelay.restart()
                    onTextChanged:if(!inputMethodComposing){if(!activeFocus||!text)commit();else searchDelay.restart()}
                    onAccepted:{
                        if(inputMethodComposing)return
                        commit()
                        if(page.found.length)page.activate(page.found[0])
                    }
                    Label {anchors.fill:parent;text:"搜索作品或网站";color:page.dim;visible:!query.text&&!query.preeditText}
                }
                Label {anchors.right:parent.right;width:23;height:parent.height;text:"×";visible:!!query.text;Hit {onClicked:query.clear()}}
            }
            Btn {visible:page.closable;label:"×";onGo:page.action("close",0)}
        }
        Rectangle {Layout.fillWidth:true;implicitHeight:1;color:page.line}
        Loader {
            id:downloadsLoader;objectName:"downloadPane"
            Layout.fillWidth:true;Layout.fillHeight:true
            visible:page.downloading
            sourceComponent:page.downloadView
        }
        Loader {
            // Built only while shown: the month is computed from the whole library.
            id:calendarLoader
            Layout.fillWidth:true;Layout.fillHeight:true;visible:active
            active:page.calendar&&!page.online&&!page.downloading
            sourceComponent:Calendar {
                library:page;service:page.diary;tracking:trackingPopup.service;canTrack:page.canTrack
                onManageTracking:trackingPopup.present(0)
            }
        }
        Search {
            id:resourceSearch;library:page
            Layout.fillWidth:true;Layout.fillHeight:true;visible:page.online&&!page.downloading
        }
        RowLayout {
            visible:page.local;Layout.fillHeight:true;Layout.fillWidth:true;Layout.minimumWidth:0;spacing:0
            ColumnLayout {
                objectName:"workArea"
                visible:!(page.stacked&&page.work)
                Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumWidth:0;Layout.leftMargin:15;Layout.topMargin:12;spacing:10
                RowLayout {
                    Layout.fillWidth:true;Layout.rightMargin:page.work?0:12;spacing:6
                    Btn {
                        label:"≡  ·  "+(page.filterName==="全部影片"?"全部作品":page.filterName)+"  "+page.workCount
                        implicitHeight:28;onGo:page.action("filter",0)
                    }
                    Btn {
                        label:"排序 · "+["最近","名称","添加时间"][page.sortMode];menu:true;implicitHeight:28;onGo:orderMenu.popup()
                        B.ActionMenu {
                            id:orderMenu
                            Controls.MenuItem {text:"最近观看";onTriggered:page.sortMode=0}
                            Controls.MenuItem {text:"作品名称";onTriggered:page.sortMode=1}
                            Controls.MenuItem {text:"添加时间";onTriggered:page.sortMode=2}
                        }
                    }
                    Item {Layout.fillWidth:true}
                    Switcher {
                        objectName:"viewSwitch";visible:page.local
                        day:page.day
                        model:[{label:"海报墙",name:"wallView"},{label:"列表",name:"listView"}]
                        implicitWidth:page.narrow?124:150
                        currentIndex:page.posters?0:1
                        onPicked:index=>{if((index===0)!==page.posters)page.action("view",0);currentIndex=Qt.binding(()=>page.posters?0:1)}
                    }
                    Btn {label:"管理目录";implicitHeight:28;onGo:page.action("manage",0)}
                }
                    Item {
                        Layout.fillWidth:true;Layout.fillHeight:true
                        GridView {
                            id:shelf;anchors.fill:parent;clip:true;boundsBehavior:Flickable.StopAtBounds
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
                            // Opening or closing the card changes the columns. Keep the picked work in sight.
                            property bool keepCurrent:false
                            onWidthChanged:{
                                if(!entered)Qt.callLater(reveal)
                                if(!keepCurrent)return
                                keepCurrent=false
                                Qt.callLater(()=>{if(currentIndex>=0){forceLayout();positionViewAtIndex(currentIndex,GridView.Contain)}})
                            }
                            onMovementStarted:{appear.stop();arrival=1}
                            NumberAnimation{id:appear;target:shelf;property:"arrival";from:0;to:1;duration:B.Theme.motion*2}
                            activeFocusOnTab:true
                            Keys.onPressed:e=>{
                                const w=page.items[currentIndex];if(!w)return
                                if(e.key===Qt.Key_Menu||(e.key===Qt.Key_F10&&(e.modifiers&Qt.ShiftModifier)))page.manageWork(w)
                                else if(e.key===Qt.Key_Enter||e.key===Qt.Key_Return)page.toggleDetail(w)
                                else return
                                e.accepted=true
                            }
                            onModelChanged:Qt.callLater(()=>{if(page.chosen)currentIndex=page.items.findIndex(w=>w.id===page.chosen)})
                            model:StableRows {id:posterRows;entries:page.items}
                            cellWidth:page.posters?width/Math.max(2,Math.floor(width/150)):width
                            cellHeight:page.posters?Math.round(cellWidth*1.25)+55:76
                            delegate:Item {
                                id:tile;required property string rowKey;required property int index
                                readonly property var modelData:posterRows.byKey[rowKey]||{id:"",title:"",hue:0,caption:"",meta:"",favorite:false}
                                objectName:"tile"+index;width:shelf.cellWidth;height:shelf.cellHeight
                                readonly property int offset:index-shelf.firstShown
                                readonly property real shown:offset<0||offset>15?1:Math.max(0,Math.min(1,shelf.arrival*2-offset*.064))
                                opacity:.30+.70*shown
                                transform:Translate {y:6*(1-tile.shown)}
                                Rectangle {
                                    anchors.fill:parent;anchors.rightMargin:14;anchors.bottomMargin:page.posters?12:6;radius:10
                                    readonly property bool chosen:tile.modelData.id===page.chosen
                                    color:!page.posters&&chosen?page.active:hover.containsMouse&&!page.posters?page.line:page.posters?"transparent":page.panel
                                    Behavior on color {ColorAnimation {duration:B.Theme.fast}}
                                    Art {id:cover
                                        transform:Translate {y:page.posters&&hover.containsMouse?-2:0;Behavior on y {NumberAnimation {duration:B.Theme.fast}}}
                                        work:page.currentArt(tile.modelData);x:page.posters?0:8;y:page.posters?0:6;width:page.posters?parent.width:38;height:page.posters?parent.height-46:parent.height-12}
                                    Rectangle {
                                        visible:page.posters&&(parent.chosen||hover.containsMouse);transform:Translate {y:hover.containsMouse?-2:0;Behavior on y {NumberAnimation {duration:B.Theme.fast}}}
                                        width:cover.width;height:cover.height;radius:4
                                        color:"transparent";border.width:2;border.color:parent.chosen?page.accent:"#80ffffff"
                                    }
                                    Rectangle {
                                        visible:page.posters && tile.modelData.favorite
                                        anchors.right:parent.right;anchors.rightMargin:7;y:7;width:24;height:24;radius:12;color:"#b00e1624"
                                        Label {anchors.centerIn:parent;text:"★";color:"#ffc27e"}
                                    }
                                    FilmTitle {
                                        objectName:"tileTitle"+tile.index
                                        x:page.posters?2:58;y:page.posters?cover.height+6:12;width:parent.width-x-4
                                        font.pixelSize:14;font.bold:true;text:tile.modelData.caption
                                        color:parent.chosen||hover.containsMouse?page.accent:page.ink
                                    }
                                    Label {
                                        x:page.posters?2:58;y:page.posters?cover.height+27:36;width:parent.width-x-4
                                        text:tile.modelData.meta+(tile.modelData.files?.[0]?.countries?.length?" · "+tile.modelData.files[0].countries.join(" / "):"")+(tile.modelData.latest?"    ·    最近看过":"");color:page.dim;font.pixelSize:12
                                    }
                                    Hit {
                                        id:hover;acceptedButtons:Qt.LeftButton|Qt.RightButton
                                        onClicked:m=>{
                                            shelf.currentIndex=tile.index;shelf.forceActiveFocus()
                                            if(m.button===Qt.RightButton)page.manageWork(tile.modelData)
                                            else page.toggleDetail(tile.modelData)
                                        }
                                        // Between two works nothing moves: here the second click must not close the card.
                                        onDoubleClicked:{}
                                    }
                                }
                            }
                        }
                        DragBar {objectName:"libraryBar";view:shelf;day:page.day}
                        Column {
                            anchors.centerIn:parent;visible:!page.workCount;spacing:12
                            Label {anchors.horizontalCenter:parent.horizontalCenter;text:query.text||page.filterName!=="全部影片"?"没有匹配的作品":"还没有作品";font.pixelSize:20;font.bold:true}
                            Btn {anchors.horizontalCenter:parent.horizontalCenter
                                label:query.text?"清除搜索":page.filterName!=="全部影片"?"清除筛选":"＋ 添加目录"
                                onGo:if(query.text)query.clear();else if(page.filterName!=="全部影片")page.action("clearFilter",0);else page.action("add",0)}
                        }
                    }
                Label {Layout.fillWidth:true;Layout.bottomMargin:8;font.pixelSize:12;color:page.dim;text:page.summary+(page.status?"    ·    "+page.status:"")}
            }
            MouseArea {
                id:divider;objectName:"workListDivider"
                visible:!!page.work&&!page.stacked
                Layout.fillHeight:true;Layout.preferredWidth:12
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
                    let delta=Math.round(initialX-mapToGlobal(event.x,0).x)
                    if(!moved&&Math.abs(delta)<2)return
                    moved=true
                    page.savedListWidth=Math.max(page.minListWidth,Math.min(page.maxListWidth,initialWidth+delta))
                }
                onReleased:if(moved)page.listResized(page.savedListWidth)
                onDoubleClicked:page.resetListWidth()
                Rectangle {
                    anchors.centerIn:parent;width:3;height:44;radius:2
                    color:divider.containsMouse||divider.pressed?page.accent:page.dim
                    opacity:divider.containsMouse||divider.pressed?1:.3
                }
            }
            Rectangle {
                id:detailCard;objectName:"workDetail"
                visible:!!page.work
                Layout.fillHeight:true;Layout.topMargin:12;Layout.bottomMargin:12;Layout.rightMargin:12
                Layout.leftMargin:page.stacked?12:0
                Layout.fillWidth:page.stacked
                Layout.preferredWidth:page.stacked?-1:page.listWidth;Layout.maximumWidth:page.stacked?100000:page.listWidth
                radius:14;color:page.panel;border.color:page.line;clip:true
                Btn {
                    z:2;visible:page.stacked;label:"‹ 全部作品";x:10;y:10;implicitHeight:28
                    onGo:page.closeDetail()
                }
                Btn {
                    objectName:"closeDetail"
                    z:6;visible:!page.stacked;label:"×";anchors.right:parent.right;anchors.rightMargin:10;y:10
                    width:28;implicitHeight:28;Accessible.name:"关闭影片详情"
                    onGo:page.closeDetail()
                }
                // Rounds the hero picture's corners: Rectangle.clip only clips to the square bounds.
                Canvas {
                    anchors.fill:parent;z:5;enabled:false
                    property color outside:page.color
                    property color edge:page.line
                    onOutsideChanged:requestPaint()
                    onEdgeChanged:requestPaint()
                    onWidthChanged:requestPaint()
                    onHeightChanged:requestPaint()
                    onPaint:{
                        let c=getContext("2d"),r=detailCard.radius,w=width,h=height
                        c.reset()
                        function shape(i){
                            c.beginPath();c.moveTo(r,i);c.arcTo(w-i,i,w-i,h-i,r-i);c.arcTo(w-i,h-i,i,h-i,r-i)
                            c.arcTo(i,h-i,i,i,r-i);c.arcTo(i,i,w-i,i,r-i);c.closePath()
                        }
                        c.fillStyle=outside;c.fillRect(0,0,w,h)
                        c.globalCompositeOperation="destination-out";shape(0);c.fill()
                        c.globalCompositeOperation="source-over";c.strokeStyle=edge;c.lineWidth=1;shape(.5);c.stroke()
                    }
                }
                    ColumnLayout {
                        id:localDetail
                        anchors.fill:parent;spacing:0
                        transform:Translate {id:detailMove}
                        ParallelAnimation {
                            id:workFade
                            NumberAnimation {target:localDetail;property:"opacity";from:.76;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
                            NumberAnimation {target:detailMove;property:"x";from:6;to:0;duration:B.Theme.motion;easing.type:Easing.OutCubic}
                        }
                        Connections {target:page;function onChosenChanged(){if(page.visible&&page.chosen&&!B.Theme.still)workFade.restart()}}
                        Art {
                            Layout.fillWidth:true;Layout.preferredHeight:Math.max(98,Math.min(220,page.height*.295))
                            work:page.work?page.currentArt(page.work):null;wide:true
                            Column {
                                z:1;x:21;width:parent.width-42;anchors.bottom:parent.bottom;anchors.bottomMargin:16;spacing:6
                                Label {text:(page.work?page.work.category:"")+(page.file?.countries?.length?"  ·  "+page.file.countries.join(" / "):"");width:parent.width;elide:Text.ElideRight;font.pixelSize:12;color:"#c4d4e8"}
                                Image {id:logo;visible:status===Image.Ready&&(!page.work||!/[\u3400-\u9fff]/.test(page.work.title)||page.pictures.userLogo);source:page.pictures.logo||"";width:Math.min(parent.width*.64,240);height:Math.min(78,page.height*.1);fillMode:Image.PreserveAspectFit;horizontalAlignment:Image.AlignLeft;asynchronous:true}
                                FilmTitle {objectName:"detailTitle";visible:!logo.visible;text:page.work?page.work.caption:"";width:parent.width;color:"white";font.pixelSize:page.detailsWidth<420?23:32;minimumPixelSize:16;fontSizeMode:Text.HorizontalFit;font.letterSpacing:1;font.bold:true}
                                Label {text:page.work&&page.work.web?page.work.meta+"  ·  "+page.file.folder:page.work?page.work.meta+"   ·   "+page.work.files.length+" 个文件   "+(page.file.quality||""):"";color:"#d4dfeb";width:parent.width}
                            }
                            Hit {acceptedButtons:Qt.RightButton;onClicked:page.request("art",page.chosen,page.selectedId)}
                        }
                        RowLayout {
                            Layout.fillWidth:true;Layout.margins:11;spacing:7
                            Btn {
                                visible:!!page.file?.web
                                enabled:page.webEntry?page.webEntry.order>0:!page.file?.watched
                                label:page.webEntry?.watched?"撤销已看过":!page.webEntry&&page.file?.watched?"已看过":"标为已看过"
                                onGo:page.webEntry?page.provider.webPart(page.file.ident,page.webEntry.url,page.webEntry.watched?"undo":"mark"):page.provider.markWeb(page.file.ident,1,0)
                            }
                            Btn {objectName:"playSelection";primary:true;label:page.file&&page.file.web?"打开网页":page.file?(page.file.position?"继续观看":"播放 "+(page.work.series?page.picked.episode.label:"")):"播放";onGo:page.play()}
                            Label {visible:!!page.file&&!!page.file.position&&page.detailsWidth>510;text:page.file?page.picked.episode.label+" · "+page.file.badge:"";color:page.dim}
                            Btn {visible:page.syncEnabled&&!(page.file&&page.file.web);label:"一起看";onGo:if(page.file)page.action("together",page.file.ident)}
                            Item {Layout.fillWidth:true}
                            Btn {
                                objectName:"subtitleEntry";label:"字幕"
                                visible:!!page.captions&&!!page.file&&!page.file.web&&!page.file.extraKind
                                onGo:{
                                    let ids=page.work.series?page.picked.season.entries.filter(e=>!e.kind).map(e=>
                                        e===page.picked.episode?page.selectedId:e.files[0].ident):[]
                                    captionPopup.present(page.selectedId,page.work.title,ids)
                                }
                            }
                            Btn {label:"管理";onGo:page.manageFile(page.selectedId)}
                        }
                        Rectangle {Layout.fillWidth:true;implicitHeight:1;color:page.line}
                        Item {
                            Layout.fillWidth:true;Layout.preferredHeight:seasons.visible&&seasons.contentWidth>seasons.width?53:42;Layout.leftMargin:12
                            visible:!!page.work&&(page.work.series||page.work.extraCount>0)
                            Label {
                                visible:!!page.work&&page.work.seasons.length===1
                                anchors.verticalCenter:parent.verticalCenter
                                width:Math.max(0,parent.width-(seasonTools.visible?seasonTools.width+18:0))
                                text:visible&&page.work?page.seasonLabel(page.work.seasons[0]):"";color:page.dim
                            }
                            ListView {
                                visible:!!page.work&&page.work.seasons.length>1
                                id:seasons;anchors.fill:parent;anchors.rightMargin:seasonTools.visible?seasonTools.width+18:0;clip:true;orientation:ListView.Horizontal;spacing:6
                                model:page.work?page.work.seasons:[]
                                delegate:Btn {
                                    required property var modelData
                                    y:5;label:page.seasonLabel(modelData)
                                    selected:page.picked?page.picked.season.id===modelData.id:false
                                    onGo:{page.seasonId=modelData.id;page.fileId=0;detailScroll.contentY=0}
                                }
                            }
                            DragBar {view:seasons;day:page.day;horizontal:true}
                            Btn {
                                id:seasonTools;objectName:"trackSeason";label:"补集 / 自动下载"
                                anchors.right:parent.right;anchors.rightMargin:11;anchors.verticalCenter:parent.verticalCenter
                                visible:!!trackingPopup.service&&page.searchEnabled&&page.downloadEnabled&&!!page.work&&page.work.series&&!!page.file&&!page.file.web&&!!page.picked&&page.picked.season.id>0
                                onGo:trackingPopup.present(page.selectedId)
                            }
                        }
                        Flickable {
                            id:detailScroll;Layout.fillWidth:true;Layout.fillHeight:true
                            clip:true;boundsBehavior:Flickable.StopAtBounds
                            contentWidth:width;contentHeight:detailBody.implicitHeight
                            Controls.ScrollBar.vertical:Controls.ScrollBar {}
                            ColumnLayout {
                                id:detailBody;width:detailScroll.width;spacing:4
                                Label {
                                    visible:page.webParts.length>0;Layout.fillWidth:true;Layout.leftMargin:12
                                    text:"已发现 "+page.webParts.length+" 个入口 · "+new Set(page.webParts.filter(p=>p.order>0).map(p=>p.order)).size+" 集正片"+
                                         (page.file?.claimed?" · 标题标注 "+page.file.claimed+" 集":"")
                                }
                                Flow {
                                    Layout.fillWidth:true;Layout.margins:10;spacing:5;visible:page.webParts.length>0
                                    Repeater {
                                        model:page.webParts
                                        Btn {
                                            required property var modelData
                                            label:(modelData.episode|| (modelData.extra?"附加":modelData.candidate?"第"+modelData.candidate+"集候选":"待核对"))+" · P"+modelData.part
                                            selected:page.webEntry?.url===modelData.url;seen:modelData.watched
                                            onGo:page.webSelection=modelData.url
                                            onDoubleGo:page.provider.webPart(page.file.ident,modelData.url,"open")
                                        }
                                    }
                                }
                                Btn {visible:!!page.webEntry;Layout.leftMargin:10;label:"修正分集…";onGo:page.provider.webPart(page.file.ident,page.webEntry.url,"edit")}
                        Item {
                            Layout.fillWidth:true;Layout.preferredHeight:episodes.contentHeight;Layout.leftMargin:12
                            visible:!!page.picked&&(page.work.series||page.picked.season.id===-2)
                            GridView {
                                id:episodes;interactive:false;anchors.fill:parent;anchors.rightMargin:3;clip:true;boundsBehavior:Flickable.StopAtBounds
                                cellWidth:(width-12)/Math.max(2,Math.min(7,Math.floor((width-12)/78)));cellHeight:45
                                model:StableRows {id:episodeRows;entries:page.picked?page.picked.season.entries:[];keyField:"key"}
                                delegate:Item {
                                    id:ep;required property string rowKey;required property int index
                                    readonly property var modelData:episodeRows.byKey[rowKey]||{files:[],num:0,label:""}
                                    objectName:"episode"+index;width:episodes.cellWidth;height:episodes.cellHeight
                                    Btn {
                                        width:ep.width-6;height:ep.height-6
                                        readonly property var caption:page.subtitleStatus(ep.modelData)
                                        HoverHandler {id:ccHover}
                                        Controls.ToolTip.visible:ccHover.hovered&&!!caption.tip
                                        Controls.ToolTip.text:caption.tip||""
                                        Controls.ToolTip.delay:400
                                        Label {
                                            visible:parent.caption.count>0
                                            text:"CC";font.pixelSize:9;font.bold:true;color:parent.caption.chinese?page.accent:page.dim
                                            anchors.bottom:parent.bottom;anchors.right:parent.right;anchors.margins:3
                                        }
                                        selected:!!page.picked&&page.picked.episode.num===ep.modelData.num&&page.picked.episode.kind===ep.modelData.kind
                                        label:(page.picked&&page.picked.season.id===-2?ep.modelData.label:(ep.modelData.kind?ep.modelData.kind+" ":"")+Series.pad(ep.modelData.num))
                                        seen:!!ep.modelData.seen
                                        Rectangle {
                                            objectName:"episodeProgress"+ep.index
                                            readonly property real ratio:ep.modelData.files.reduce((max,f)=>Math.max(max,page.progress[f.ident]||0),0)
                                            visible:!parent.seen&&ratio>0
                                            x:4;y:parent.height-5;height:3;radius:1.5;width:Math.max(0,parent.width-8)*ratio;color:page.warnInk
                                        }
                                        onGo:page.fileId=ep.modelData.files[0].ident
                                        onDoubleGo:{page.fileId=ep.modelData.files[0].ident;page.play()}
                                        Rectangle {visible:ep.modelData.files.length>1;width:5;height:5;radius:3;color:page.accent;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:5}
                                    }
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth:true;Layout.leftMargin:14;Layout.rightMargin:14;Layout.preferredHeight:37
                            Label {Layout.fillWidth:true;text:page.file&&page.file.web?"已收藏的观看入口":page.picked?page.picked.episode.label+" · "+page.versionCount+" 个版本":""}
                            Btn {label:page.file&&page.file.web?"复制地址":"文件位置";onGo:page.webEntry?page.provider.webPart(page.file.ident,page.webEntry.url,"copy"):page.action("folder",page.selectedId)}
                        }
                        Item {
                            Layout.fillWidth:true;Layout.leftMargin:12
                            Layout.preferredHeight:page.versionCount*51
                            ListView {
                                id:versions;interactive:false;anchors.fill:parent;clip:true;boundsBehavior:Flickable.StopAtBounds
                                model:StableRows {id:fileRows;entries:page.picked?page.picked.episode.files:[];keyField:"ident"}
                                delegate:Rectangle {
                                    id:version;required property string rowKey;required property int index
                                    readonly property var modelData:fileRows.byKey[rowKey]||{ident:0,title:"",filename:"",folder:""}
                                    objectName:"version"+index;width:versions.width-14;height:51
                                    readonly property bool selected:!!page.file && page.file.ident===modelData.ident
                                    color:selected?page.active:fileHit.containsMouse?page.line:page.panel
                                    Behavior on color {ColorAnimation {duration:B.Theme.motion}}
                                    Rectangle {x:8;y:7;width:3;height:parent.height-14;radius:1.5;visible:version.selected;color:page.accent}
                                    FilmTitle {x:20;y:5;width:parent.width-32;text:version.modelData.filename;color:version.selected?page.accent:page.ink;elide:Text.ElideMiddle}
                                    Label {
                                        x:20;y:27;font.pixelSize:12;width:parent.width-32;color:page.dim;elide:Text.ElideMiddle
                                        text:(version.modelData.size||"")+"   ·   "+
                                             (version.modelData.retainedDownload?"保留的下载原件   ·   ":version.modelData.downloadSource?"下载原件   ·   ":"")+
                                             (version.modelData.location||version.modelData.folder)
                                    }
                                    Hit {
                                        id:fileHit;acceptedButtons:Qt.LeftButton|Qt.RightButton
                                        property int pressedId:0
                                        onPressed:pressedId=version.modelData.ident
                                        onClicked:m=>{
                                            if(pressedId!==version.modelData.ident)return
                                            page.fileId=pressedId
                                            if(m.button===Qt.RightButton)page.manageFile(pressedId,"version")
                                        }
                                        onDoubleClicked:m=>{if(m.button===Qt.LeftButton){page.fileId=version.modelData.ident;page.play()}}
                                    }
                                }
                            }
                        }
                            }
                        }
                        Item {Layout.preferredHeight:10}
                    }
            }
        }
    }
}
