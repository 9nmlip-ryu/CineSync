import QtQuick
import "qrc:/ui" as B
import QtQuick.Layouts
import QtQuick.Controls.Basic as Controls
import "Series.js" as Series

// The page of the library. The list of the works stands in the side bar (SideList.qml),
// both look at the same Shelf.qml.
Rectangle {
    id: page
    objectName: "library"
    property bool downloadEnabled:true
    property int downloadCount:0
    property bool day:false
    property bool syncEnabled:true
    property bool searchEnabled:true
    property var rows:[]
    property var aliases:[]
    property string filterName:"全部影片"
    property string status
    property bool working:false      // `status` tells about something that still goes on
    property var provider:null
    readonly property var captions:provider&&provider.captions?provider.captions:null
    readonly property int captionVersion:captions?captions.revision:0
    function subtitleStatus(entry){
        let rev=captionVersion
        if(!captions||!entry||!entry.files.length)return ({count:0})
        let f=entry.files.find(v=>v.ident===selectedId)||entry.files[0]
        return captions.status(f.ident)
    }
    function openCaptions(){
        const ids=work.series?picked.season.entries.filter(e=>!e.kind).map(e=>e===picked.episode?selectedId:e.files[0].ident):[]
        captionPopup.present(selectedId,work.title,ids)
    }
    DropArea {
        anchors.fill:parent
        enabled:page.visible&&!!page.provider
        onEntered:drag=>{drag.accepted=drag.hasUrls}
        onDropped:drop=>{
            if(drop.hasUrls&&page.provider.importDrop(drop.urls)){
                drop.accept(Qt.CopyAction);page.switchPage(1);page.committedQuery="";page.chosen=""
            }
        }
    }
    Rectangle {
        parent:trackingPopup.visible?trackingPopup.contentItem:page
        anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter;anchors.bottomMargin:16
        objectName:"libraryUndo";z:500;visible:!!page.provider?.undoText
        color:B.Theme.btn;radius:10;border.color:B.Theme.edge
        width:noticeRow.implicitWidth+32;height:48
        Row {
            id:noticeRow;anchors.centerIn:parent;spacing:16
            B.Txt {anchors.verticalCenter:parent.verticalCenter;text:page.provider?.undoText||""}
            B.Btn {kind:"primary";text:"撤销";height:30;onClicked:page.provider.undoRemoval()}
        }
    }
    LibraryCaptions {id:captionPopup;service:page.captions}
    Tracking {id:trackingPopup;service:page.provider&&page.provider.tracking?page.provider.tracking:null
        onBrowseLocal:{close();page.switchPage(1);page.chosen=""}}
    // ---- the works. The shelf is shared with the list in the side bar.
    property QtObject shelf:null
    property bool counted:false
    function attach(){
        if(shelf)return
        if(provider&&provider.shelf)shelf=provider.shelf
        else{
            const made=Qt.createComponent("Shelf.qml").createObject(provider||page,{provider:provider})
            if(provider&&"shelf" in provider)provider.shelf=made
            shelf=made
        }
        chosen=shelf.chosen;committedQuery=shelf.query;sortMode=shelf.sort
    }
    readonly property bool wants:!!shelf&&visible
    onWantsChanged:if(shelf&&wants!==counted){counted=wants;shelf.users+=wants?1:-1}
    onProviderChanged:{if(shelf&&shelf.provider!==provider){if(counted){--shelf.users;counted=false}shelf=null}attach();wantsChanged()}
    Component.onCompleted:{attach();wantsChanged()}
    Component.onDestruction:if(shelf){if(counted)--shelf.users;shelf.atHome=true;shelf.onDownloads=false}
    Binding {target:page.shelf;when:!!page.shelf;property:"rows";value:page.rows}
    Binding {target:page.shelf;when:!!page.shelf;property:"aliases";value:page.aliases}
    Binding {target:page.shelf;when:!!page.shelf;property:"artwork";value:page.artwork}
    Binding {target:page.shelf;when:!!page.shelf;property:"onDownloads";value:page.downloading&&!page.work}
    Binding {target:page.shelf;when:!!page.shelf;property:"atHome";value:page.local}
    Connections {
        target:page.shelf
        function onChosenChanged(){if(page.chosen!==page.shelf.chosen)page.chosen=page.shelf.chosen}
        function onQueryChanged(){page.committedQuery=page.shelf.query}
        function onSortChanged(){page.sortMode=page.shelf.sort}
    }
    property string chosen:""
    property string committedQuery:""
    property int sortMode:0
    onChosenChanged:if(shelf&&shelf.chosen!==chosen)shelf.chosen=chosen
    onCommittedQueryChanged:if(shelf)shelf.query=committedQuery
    onSortModeChanged:if(shelf)shelf.sort=sortMode
    property int seasonId:-1
    property int fileId:0
    property string managedEpisode:""
    readonly property var works:shelf?shelf.works:[]
    readonly property var found:shelf?shelf.found:[]
    readonly property var items:shelf?shelf.items:[]
    readonly property var work:chosen&&shelf?shelf.byId[chosen]||null:null
    readonly property var picked:work?Series.pick(work,seasonId,fileId,managedEpisode):null
    readonly property var file:picked?picked.file:null
    readonly property int workCount:found.length
    readonly property int episodeCount:work?work.episodes:0
    readonly property int versionCount:picked?picked.episode.files.length:0
    readonly property int selectedId:file?file.ident:0
    readonly property color ink:B.Theme.ink
    readonly property color dim:B.Theme.dim
    readonly property color panel:B.Theme.card
    readonly property color line:B.Theme.stroke
    readonly property color seenBg:day?"#e1f2e9":"#192d26"
    readonly property color seenInk:day?"#08784d":"#5fd69a"
    readonly property color warnBg:day?"#fff4dc":"#2e2615"
    readonly property color warnInk:day?"#8a5a00":"#f3c66b"
    readonly property var progress:{
        if(!diary||!visible||!work?.series)return ({})
        const revision=diary.revision
        return diary.progress()
    }
    readonly property color active:B.Theme.selected
    readonly property color accent:B.Theme.accent
    readonly property bool narrow:width<870
    readonly property bool local:!online&&!downloading&&!calendar
    signal action(string key,int ident)
    signal search(string query)
    signal request(string op,string value,int index)
    // The ground of the window shines through, as on every other page.
    color:B.Theme.veil!==undefined?"transparent":day?"#f3f5f8":"#0e1014"
    property string webSelection:""
    readonly property var webParts:file?.parts||[]
    readonly property var webEntry:webParts.find(p=>p.url===webSelection)||webParts.find(p=>p.url===file?.recentUrl)||webParts[0]
    function showDiaryItem(id,code="",source="") {
        const match=works.find(w=>w.files.some(f=>f.ident===id))
        if(!match){missingEntry.open();return}
        choose(match.id);fileId=id;origin=pageIndex
        if(id<0&&code){
            const m=/S(\d+)E(\d+)/i.exec(code)
            const part=m&&webParts.find(p=>p.order===Number(m[1])*10000+Number(m[2])&&(!source||p.sourceId===source))
            webSelection=part?.url||""
            if(!part&&webParts.length)missingEntry.open()
        }
    }
    Controls.ToolTip {id:missingEntry;text:"该作品已不在影视库中";timeout:2200;anchors.centerIn:parent}
    // Opens a work over the page that is shown; leaving it comes back there.
    property int origin:1
    function choose(id) {
        webSelection="";managedEpisode="";seasonId=-1;origin=pageIndex;chosen=id
        const now=work?shelf.nowOf(work):null
        fileId=now?.file?.ident||0
        if(work&&committedQuery){
            const code=/S\d+E\d+/i.exec(committedQuery)
            if(code)for(const s of work.seasons)for(const e of s.entries)if(e.code===code[0].toUpperCase())fileId=e.files[0].ident
        }
        reveal()
    }
    function reveal(){Qt.callLater(()=>details.item?.reveal())}
    function activate(w,poster) {
        const from=poster?peek.tile===poster?Qt.rect(peek.box.x+(peek.toRight?0:peek.box.width-peek.pw),peek.box.y,peek.pw,peek.box.height):poster.mapToItem(page,0,0,poster.width,poster.posterH):null
        peek.off();choose(w.id)
        if(from&&details.item)travel.go(currentArt(w),from,details.item.poster)
    }
    // Back to the wall, or to the page the work was opened from.
    function leaveWork(){
        if(!work)return false
        const id=chosen,from=details.item?details.item.poster.mapToItem(page,0,0,details.item.poster.width,details.item.poster.height):null,art=currentArt(work)
        chosen=""
        if(local)wall.reveal(id)
        const to=local&&from?wall.tileOf(id):null
        if(to)travel.go(art,from,to)
        return true
    }
    // One result of the search, over the wall it was found on.
    readonly property bool results_:online&&resourceSearch.opened
    function openResult(w,tile){
        const from=tile?peek.tile===tile?Qt.rect(peek.box.x+(peek.toRight?0:peek.box.width-peek.pw),peek.box.y,peek.pw,peek.box.height):tile.mapToItem(page,0,0,tile.width,tile.posterH):null
        const art=resourceSearch.art(w)
        peek.off();resourceSearch.selected=w.id
        if(from&&resultPage.item)travel.go(art,from,resultPage.item.poster)
    }
    function leaveResult(){
        if(!results_)return false
        const w=resourceSearch.openWork,item=resultPage.item,from=item?item.poster.mapToItem(page,0,0,item.poster.width,item.poster.height):null
        resourceSearch.selected=""
        const to=from?resourceSearch.tileOf(w.id):null
        if(to)travel.go(resourceSearch.art(w),from,to)
        return true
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
    function setState(name){
        const id=chosen,had=shelf.stateOf(work)
        provider.setWatchState(id,name)
        if(name==="following"&&had!=="following"&&canTrack&&!web_&&!(provider.tracking?.state.rules||[]).some(r=>r.group===id))track()
    }
    readonly property bool web_:!!file?.web
    function track(){if(work)trackWork(work.id)}
    // The settings of a followed series, its newest season.
    function trackWork(id){
        const w=shelf?.byId[id]
        const here=w===work?picked?.season:null,s=here?.id>0?here:w?.seasons.filter(s=>s.id>0).slice(-1)[0]
        const file=s?.entries.find(e=>!e.kind&&e.num>0)?.files[0]
        if(file)trackBox.present(w,s.id,file.ident)
        else provider.toast("没有找到可以追的集数",false)
    }
    Track {
        id:trackBox;service:trackingPopup.service;diary:page.diary;provider:page.provider
        onMore:id=>trackingPopup.present(id)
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
    // Called by the shell when a row of the side bar is clicked, "" for the start page.
    function openWork(id){
        if(pageIndex!==1){pageTrail=[];backing=true;switchPage(1);backing=false}
        if(!id){leaveWork();return}
        if(chosen!==id||!work)choose(id)
        origin=1
    }
    function play() {if(webEntry)provider.webPart(file.ident,webEntry.url,"open");else if(file) action(file.position?"resume":"play",file.ident)}
    function playEpisode(group,id,season,episode){if(id<0)showDiaryItem(id,"S"+season+"E"+episode);else action("play",id)}
    // Resources for a work, or for one episode of it.
    function seek(title,season,episode,group){
        if(!searchEnabled)return
        chosen="";switchPage(0)
        resourceSearch.look(title,season||0,episode||0,group||"")
    }
    function seekWork(){
        const n=picked?.episode
        seek(work.title,work.series?picked.season.id:0,work.series&&n.num>0&&!n.kind?n.num:0,work.id)
    }
    property bool online:false
    readonly property bool showsLoads:downloading
    property bool downloading:false
    property bool calendar:false
    readonly property var diary:provider&&provider.diary?provider.diary:null
    readonly property bool canTrack:!!trackingPopup.service&&searchEnabled&&downloadEnabled
    // 0 search, 1 local, 2 downloads, 3 calendar
    readonly property int pageIndex:downloading?2:online?0:calendar?3:1
    property Component downloadView
    NumberAnimation {id:tabFade;target:pagesArea;property:"opacity";from:.6;to:1;duration:B.Theme.motion;easing.type:Easing.OutCubic}
    signal wantsList()               // the search field stands in the side bar
    function focusSearch(){
        if(online)resourceSearch.focusTerm()
        else if(downloading)downloadsLoader.item?.forceActiveFocus()
        else {
            if(calendar)switchPage(1)
            if(shelf?.listed)shelf.focusList();else{query.forceActiveFocus();query.selectAll()}
        }
    }
    // Back (mouse back button, Alt+Left, the header arrow): the open work first, then earlier pages.
    property var pageTrail:[]
    property bool backing:false
    readonly property bool canGoBack:!!work||results_||pageTrail.length>0
    function goBack(){
        if(leaveWork()||leaveResult())return true
        if(!pageTrail.length)return false
        const trail=pageTrail.slice(),target=trail.pop()
        pageTrail=trail;backing=true;switchPage(target);backing=false
        return true
    }
    function switchPage(index) {
        if(index!==pageIndex&&!backing)pageTrail=pageTrail.filter(n=>n!==pageIndex).concat([pageIndex]).slice(-8)
        if(index!==pageIndex)tabFade.restart()
        peek.off();chosen=""
        downloading=index===2 && downloadEnabled
        online=index===0 && searchEnabled
        calendar=index===3 && !!diary
        if(online)resourceSearch.focusTerm()
    }
    Shortcut {sequence:"Escape";enabled:page.visible&&(!!page.work||page.results_)&&!page.Window.window?.sideOver&&!(page.Controls.Overlay.overlay?.children||[]).some(c=>c.visible&&c.modal);onActivated:page.leaveWork()||page.leaveResult()}
    property bool canOrganize:false
    property var artwork:({})
    property var results:[]
    property string response:""
    property bool waiting:false
    // The host keeps this small, session-only state while the QML tree is idle.
    readonly property bool canReleaseView:!waiting
    function saveView(){
        return {tab:pageIndex,trail:pageTrail.slice(),query:committedQuery,work:chosen,season:seasonId,
            file:fileId,episode:managedEpisode,y:wall.view.contentY-wall.view.originY,results:results,response:response,
            search:resourceSearch.saveSearch()}
    }
    function restoreView(s){
        results=s.results;response=s.response
        resourceSearch.restoreSearch(s.search)
        backing=true;switchPage(s.tab);backing=false;pageTrail=s.trail||[]
        committedQuery=s.query;chosen=s.work;seasonId=s.season;fileId=s.file;managedEpisode=s.episode
        Qt.callLater(function(){const v=wall.view;v.contentY=v.originY+Math.max(0,Math.min(s.y,v.contentHeight-v.height))})
    }
    readonly property var pictures:work?(artwork[work.id]||{}):({})
    function currentArt(w){return shelf?shelf.artOf(w):({title:w?.title||"",hue:0,cover:"",banner:"",still:""})}
    // A film that is filed under another work takes the open page along.
    onItemsChanged:Qt.callLater(function(){
        if(!(fileId>0)||!chosen||work)return
        for(const w of works)for(const s of w.seasons||[])for(const ep of s.entries)
            if(ep.files.some(f=>f.ident===fileId)){chosen=w.id;seasonId=s.id;managedEpisode=ep.code||"";return}
    })
    readonly property string selectedEpisode:picked?JSON.stringify([chosen,picked.season.id,picked.episode.key]):""
    onSelectedEpisodeChanged:if(picked)reveal()
    onSearchEnabledChanged:if(!searchEnabled&&!downloadEnabled)online=false
    onDownloadEnabledChanged:if(!searchEnabled&&!downloadEnabled)online=false
    // Words that come in while the larger poster is out already.
    Connections {target:page.provider;ignoreUnknownSignals:true;function onAboutChanged(){peek.renew()}}
    Connections {target:page.provider?.covers??null;ignoreUnknownSignals:true;function onTold(){peek.renew()}}
    // What the larger poster says about a work, and its one key.
    function cardOf(w){
        if(w?.found)return resourceSearch.cardOf(w)
        if(w?.plain)return newCard(w)
        if(!w?.files)return null
        const said=shelf.about(w,true),n=shelf.fresh[w.id]
        return {title:w.title,tags:shelf.tagsOf(w,said),text:said.text||"",waiting:!!said.waiting,symbol:"play",
            act:shelf.playWord(w,true),run:()=>shelf.play(w)}
    }
    // A work that is not on this computer: a new show of the season, or a followed one.
    function newCard(w){
        const known=provider.covers?.about(w.title)||({}),card={title:w.title,tags:w.tags||[known.year,known.kind].filter(t=>!!t).map(String),text:known.text||""}
        if(!w.show)return Object.assign(card,searchEnabled?{symbol:"chatFind",act:"搜索",run:()=>seek(w.title,1,0,"")}:{})
        const kept=(diary.followed()||[]).find(f=>f.wanted===w.show.id)
        return Object.assign(card,w.followed&&!kept?{}:kept?{symbol:"check",act:"不再追",run:()=>diary.unwant(w.show.id)}:{symbol:"plus",act:"追番",run:()=>diary.want(w.show)})
    }
    // The page is a card of its own, in line with the one in the side bar.
    readonly property int gutter:width<560?8:15
    readonly property int rim:Math.min(gutter,11)
    Rectangle {
        anchors {fill:parent;leftMargin:page.gutter;rightMargin:page.gutter;topMargin:page.rim;bottomMargin:page.rim}
        visible:B.Theme.sheet!==undefined;color:B.Theme.sheet||"transparent";radius:18;border.color:B.Theme.edge
    }
    ColumnLayout {
        id:pagesArea;anchors {fill:parent;leftMargin:page.gutter;rightMargin:page.gutter;topMargin:page.rim;bottomMargin:page.rim+1}
        spacing:0
        GridLayout {
            id:header;objectName:"libraryHeader"
            readonly property bool own:page.local&&!page.shelf?.listed
            readonly property bool wrapHeader:own&&page.width<720
            columns:wrapHeader?2:5;columnSpacing:8;rowSpacing:4
            Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredHeight:wrapHeader?92:56;Layout.maximumHeight:wrapHeader?92:56;Layout.leftMargin:14;Layout.rightMargin:16
            Switcher {
                id:pages
                Layout.columnSpan:parent.wrapHeader?2:1;Layout.fillWidth:parent.wrapHeader;Layout.minimumWidth:0
                day:page.day
                // Order follows use: local first, then search and downloads. Indices map to switchPage().
                readonly property var entries:[{label:"本地资源",name:"localTab",page:1},
                    {label:"观影日历",name:"calendarTab",page:3,on:!!page.diary},
                    {label:"资源搜索",name:"searchTab",page:0,on:page.searchEnabled},
                    {label:"下载中心",name:"openDownloads",page:2,on:page.downloadEnabled,count:page.downloadCount}].filter(e=>e.on!==false)
                model:entries
                implicitWidth:entries.length*(page.narrow?82:96)+6
                currentIndex:entries.findIndex(e=>e.page===page.pageIndex)
                onPicked:index=>{page.switchPage(entries[index].page);currentIndex=Qt.binding(()=>entries.findIndex(e=>e.page===page.pageIndex))}
            }
            Item {Layout.fillWidth:true;visible:!parent.wrapHeader}
            FindBox {
                id:query;objectName:"libraryFind";visible:header.own;shelf:page.shelf
                Layout.fillWidth:header.wrapHeader;Layout.preferredWidth:Math.max(150,Math.min(230,page.width*.34))
                onAccepted:if(page.found.length)page.choose(page.items[0].id)
                onDown:wall.view.forceActiveFocus()
            }
            B.Btn {objectName:"libraryAdd";visible:header.own;kind:"normal";symbol:"plus";size:16;text:"添加";implicitHeight:36;onClicked:addMenu.popup(0,height+5)
                AddMenu {id:addMenu;provider:page.provider}}
        }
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
            readonly property var host:page
            sourceComponent:Calendar {
                library:calendarLoader.host;service:page.diary;tracking:trackingPopup.service;canTrack:page.canTrack
                onManageTracking:trackingPopup.present(0)
            }
        }
        Search {
            id:resourceSearch;library:page
            Layout.fillWidth:true;Layout.fillHeight:true;visible:page.online&&!page.downloading
        }
        Wall {id:wall;page:page;visible:page.local;Layout.fillWidth:true;Layout.fillHeight:true}
        // The open work lies over all of it.
        opacity:1;enabled:!page.work&&!page.results_
    }
    states:State {
        name:"work";when:!!page.work||page.results_
        PropertyChanges {pagesArea.visible:false}
    }
    property alias peek:peek
    Peek {id:peek;page:page;view:page.calendar?calendarLoader.item?.sheetView??null:page.online?resourceSearch.wallView:wall.view;enabled_:!page.work&&!page.results_&&page.visible;card:w=>page.cardOf(w)}
    Loader {
        id:resultPage;anchors {fill:parent;leftMargin:page.gutter;rightMargin:page.gutter;topMargin:page.rim;bottomMargin:page.rim+1}
        active:page.results_;visible:active&&!page.work
        readonly property var host:page
        readonly property var desk:resourceSearch
        sourceComponent:Result {page:resultPage.host;search:resultPage.desk;onLeave:resultPage.host.leaveResult()}
        onLoaded:if(!B.Theme.still)appear.restart()
        NumberAnimation {id:appear;target:resultPage;property:"opacity";from:0;to:1;duration:260;easing.type:Easing.OutCubic}
    }
    Loader {
        id:details;anchors {fill:parent;leftMargin:page.gutter;rightMargin:page.gutter;topMargin:page.rim;bottomMargin:page.rim+1}
        active:!!page.work;visible:active
        readonly property var host:page
        sourceComponent:Detail {page:details.host;fromPage:["资源搜索","主页","下载中心","观影日历"][details.host.pageIndex];onLeave:details.host.leaveWork()}
        onLoaded:if(!B.Theme.still)arrive.restart()
        NumberAnimation {id:arrive;target:details;property:"opacity";from:0;to:1;duration:260;easing.type:Easing.OutCubic}
    }
    // The poster is one object: it goes from its place on the wall into the page of its work.
    Picture {
        id:travel
        property rect from
        property rect to
        property Item target:null
        property real t:1
        visible:flight.running;z:70;radius:11
        x:from.x+(to.x-from.x)*t;y:from.y+(to.y-from.y)*t;width:to.width;height:to.height;transformOrigin:Item.TopLeft
        scale:to.width?(from.width+(to.width-from.width)*t)/to.width:1
        function go(picture,rect,item){
            if(B.Theme.still)return
            Qt.callLater(()=>{
                if(!item?.visible)return
                art=picture;from=rect;target=item
                to=item.mapToItem(page,0,0,item.width,item.posterH||item.height);item.opacity=0;flight.restart()
            })
        }
        NumberAnimation {id:flight;target:travel;property:"t";from:0;to:1;duration:360;easing.type:Easing.BezierSpline;easing.bezierCurve:[.3,0,.1,1,1,1];onStopped:if(travel.target)travel.target.opacity=1}
    }
}
