import QtQuick
import QtQuick.Controls.Basic as C
import "qrc:/ui" as B
import "Releases.js" as Releases

// 资源搜索: one field, the sources below it and what was found as a wall of posters. One
// of them opens Result.qml over the page.
Item {
    id:root;objectName:"resourceSearch"
    required property var library
    readonly property var provider:library.provider
    property string submittedQuery:""
    readonly property bool empty:!submittedQuery&&!library.waiting&&!library.results.length
    readonly property var sites:provider?.searchSites||[]
    readonly property var live:sites.filter(s=>s.enabled!==false)
    readonly property var offNames:sites.filter(s=>s.enabled===false).map(s=>s.name)
    property var asked:({asked:[],failed:({})})
    function ask(){asked=provider&&typeof provider.searchState==="function"?provider.searchState():({asked:[],failed:({})})}
    Connections {target:root.library;function onResultsChanged(){root.ask()}function onWaitingChanged(){root.ask()}}
    // What a source that is switched off brought is left out, without another search.
    readonly property var given:offNames.length?library.results.filter(r=>!r.provider||r.provider.split(" · ").some(n=>!offNames.includes(n))):library.results
    readonly property var works:Releases.group(given,library.aliases,provider,submittedQuery,provider?provider.titleRevision:0)
    readonly property int workCount:works.length
    // ---- the wall
    property string kind:"全部"
    property string order:"相关性"
    readonly property var orders:["相关性","做种最多","最近更新","资源最多","年份从新到旧","片名"]
    function kindOf(w){return w.category==="动画"?"番剧":w.category==="电视剧"?"剧集":w.category||(w.series?"剧集":"电影")}
    readonly property var kinds:["番剧","剧集","电影","纪录片"].filter(k=>works.some(w=>kindOf(w)===k))
    function seeds(w){return w.rows.reduce((n,r)=>Math.max(n,r.raw.seeds||0),0)}
    function newest(w){return w.rows.reduce((n,r)=>String(r.raw.date||"")>n?String(r.raw.date):n,"")}
    readonly property var filtered:{
        const list=works.filter(w=>kind==="全部"||!kinds.includes(kind)||kindOf(w)===kind)
        // They come sorted by how close the name is, see Releases.js.
        if(order==="相关性")return list.map((w,i)=>[w,i]).sort((a,b)=>b[0].relevant-a[0].relevant||seeds(b[0])-seeds(a[0])||a[1]-b[1]).map(p=>p[0])
        const by=({"做种最多":(a,b)=>seeds(b)-seeds(a),"最近更新":(a,b)=>newest(b).localeCompare(newest(a)),"资源最多":(a,b)=>b.rows.length-a.rows.length,
            "年份从新到旧":(a,b)=>Number(b.year||0)-Number(a.year||0),"片名":(a,b)=>a.title.localeCompare(b.title,"zh")})[order]
        return by?list.slice().sort(by):list
    }
    // ---- the open result. Without one `work` is the first, for those who ask what fits best.
    property string selected:""
    readonly property bool opened:!!selected&&!!openWork
    readonly property var openWork:works.find(w=>w.id===selected)||null
    readonly property var work:openWork||filtered[0]||null
    readonly property int matches:work?work.rows.length:0
    property var wish:null           // {title, season, episode, group}: come from a known work
    property var asks:({})           // the filter of every result that was open
    // The same work in the library, when there is one, with or without its files.
    function localOf(w){
        if(!w)return null
        return library.works.find(x=>x.series===w.series&&!x.web&&x.names.some(n=>[w.title,w.original,w.lookup].some(t=>t&&Releases.key(n)===Releases.key(t)))
            &&(x.edition||"")===(w.edition||"")&&(!w.distinct||x.caption===w.caption)&&(w.series||!w.year||!x.year||String(w.year)===String(x.year)))||null
    }
    Covers {id:covers;desk:root.provider?.covers??null}
    function found(w){return covers.look(w?.lookup||w?.original||w?.title||"","",!!w?.series)}
    function saidOf(w){return w?covers.about(w.lookup||w.original||w.title):({})}
    // The picture of the library, the one kept from an earlier search, the one that is looked for.
    function art(w){
        if(!w)return ({title:"",hue:0,cover:"",banner:"",still:""})
        const match=localOf(w),local=match?library.currentArt(match):({}),kept=library.artwork["search/"+w.id]||({})
        const cover=local.cover||kept.poster||""
        const more=cover||w.edition==="版本待确认"?({state:"none"}):found(w)
        return {title:w.title,hue:w.hue,cover:cover||more.cover||"",banner:local.banner||kept.banner||"",still:local.still||"",waiting:more.state==="wait"}
    }
    function requestArt(w,first){
        if(!w||!w.rows.length||w.edition==="版本待确认")return
        const a=art(w)
        if(a.cover&&a.banner)return
        library.request("searchArt",JSON.stringify({id:w.id,title:w.lookup||w.original||w.title,year:w.year,series:w.series,anime:w.category==="动画",priority:first}),w.rows[0].raw.index)
    }
    Timer {id:artDelay;interval:240;onTriggered:if(root.visible&&root.work){
        root.requestArt(root.work,true)
        for(const w of root.filtered.slice(0,12))if(w.id!==root.work.id)root.requestArt(w,false)}}
    onVisibleChanged:if(visible&&work)artDelay.restart()
    onFilteredChanged:if(visible)artDelay.restart()
    onSelectedChanged:if(selected&&visible)artDelay.restart()
    onWorksChanged:Qt.callLater(meet)
    // Come from a known work: straight to its releases, without the wall between.
    // The number in a catalogue settles it, where both have one of the same catalogue.
    function meet(){
        if(!wish||!works.length)return
        const from=id=>id.split(":")[0],ids=wish.ids||[]
        const other=x=>(x.ids||[]).length>0&&!x.ids.some(id=>ids.includes(id))&&x.ids.some(id=>ids.some(n=>from(n)===from(id)))
        const alike=x=>wish.series===undefined||x.series===wish.series
        const fits=works.filter(x=>!other(x)).sort((a,b)=>alike(b)-alike(a))
        const named=fits.filter(x=>wish.names.some(n=>Releases.key(n)===Releases.key(x.title)))
        const w=fits.find(x=>(x.ids||[]).some(id=>ids.includes(id)))||named.find(x=>!!wish.year&&String(x.year)===String(wish.year))||named[0]||(!library.waiting&&works.length===1?fits[0]:null)
        if(!w)return
        const st=stateOf(w)
        st.season=w.seasons.includes(wish.season)?wish.season:0
        if(wish.episode&&w.series)st.ep=w.rows.some(r=>r.episode===wish.episode)?wish.episode:st.ep
        put(w,st);selected=w.id;wish=null
    }
    Connections {target:root.library;function onWaitingChanged(){if(!root.library.waiting)Qt.callLater(root.meet)}}
    function stateOf(w){return Object.assign({ep:"",season:0,by:{},on:[],words:[],sort:"推荐"},asks[w?.id]||{})}
    function put(w,st){asks=Object.assign({},asks,{[w.id]:st})}
    // ---- searching
    property var recent:[]
    Component.onCompleted:if(provider&&typeof provider.words==="function")recent=provider.words("recent")
    function remember(q){
        if(!provider||typeof provider.keepWords!=="function")return
        provider.keepWords("recent",q?[q].concat(recent.filter(t=>t!==q)):[]);recent=provider.words("recent")
    }
    function look(title,season,episode,group){
        const known=library.shelf?.byId[group||""]
        const ids=known&&!known.web?known.files.reduce((l,f)=>l.concat(f.providerIds||[],f.autoId||[]),[]).filter(t=>/:/.test(t)):[]
        wish={ids:ids,year:known&&!known.series?known.year:"",series:known?known.series:undefined,names:known?known.names.concat([title]):[title],season:season||0,episode:episode||0}
        term.text=title;submit(true)
    }
    function focusTerm(){if(!opened)term.forceActiveFocus()}
    function saveSearch(){return {text:term.text,submitted:submittedQuery,id:selected,kind:kind,order:order,asks:asks,y:wall.contentY}}
    function restoreSearch(s){
        term.text=s.text;submittedQuery=s.submitted;kind=s.kind||"全部";order=s.order||"相关性";asks=s.asks||({});selected=s.id||""
        Qt.callLater(()=>wall.contentY=Math.max(0,Math.min(s.y||0,wall.contentHeight-wall.height)))
    }
    function stop(){library.request("cancel","",0);library.waiting=false}
    function clear(){
        stop();library.results=[];library.response="";submittedQuery="";kind="全部";selected="";asks=({});wall.contentY=0
    }
    function submit(keep){
        const q=term.text.trim(),w=wish
        if(!q)return
        clear();wish=keep===true?w:null
        submittedQuery=q;remember(q)
        if(!live.some(s=>s.kind!=="web"))return
        library.waiting=true;library.response="正在搜索…";library.request("lookup",q,0)
    }
    function flick(site){
        if(site.kind==="web"){provider.browseSite(site.name,submittedQuery||term.text);return}
        const on=site.enabled===false
        provider.useSite(site.name,on)
        // One that was not asked yet has nothing to show.
        if(on&&submittedQuery&&!asked.asked.includes(site.name))Qt.callLater(submit)
    }
    // ---- the head
    readonly property bool compact:width<600
    Column {
        id:head;z:2;spacing:10
        width:root.empty?Math.min(parent.width-36,640):parent.width-44;anchors.horizontalCenter:parent.horizontalCenter
        y:root.empty?Math.max(8,(root.height-height)*.32):6
        Behavior on y {enabled:!B.Theme.still&&root.visible;NumberAnimation {duration:B.Theme.motion;easing.type:Easing.OutCubic}}
        Row {
            width:parent.width;spacing:10
            B.Field {
                id:term;objectName:"searchTerm";width:parent.width-go.width-10;height:44;maximumLength:80;placeholderText:"搜索影片、剧集或别名";font.pixelSize:15;leftPadding:42;rightPadding:38
                onAccepted:root.submit()
                Keys.onEscapePressed:e=>{if(!activeFocus)e.accepted=false;else focus=false}
                B.Icon {x:14;anchors.verticalCenter:parent.verticalCenter;name:"chatFind";size:18;tint:B.Theme.dim}
                B.Btn {visible:!!term.text;symbol:"close";size:14;width:30;height:30;anchors.right:parent.right;anchors.rightMargin:6;anchors.verticalCenter:parent.verticalCenter
                    ink:B.Theme.dim;tip:"清空";onClicked:{term.clear();root.wish=null;root.clear();root.focusTerm()}}
            }
            B.Btn {
                id:go;objectName:"searchGo";width:root.compact?72:92;height:44;rounding:11;kind:root.library.waiting?"normal":"primary";text:root.library.waiting?"停止":"搜索"
                enabled:!!term.text.trim()||root.library.waiting
                onClicked:if(root.library.waiting){root.stop();root.library.response=""}else root.submit()
            }
        }
        Item {
            width:parent.width;height:32
            LineView {
                width:parent.width-manage.width-10;height:32
                Row {
                    spacing:8
                    Repeater {
                        model:root.sites.filter(s=>s.kind!=="web"||s.enabled!==false)
                        C.AbstractButton {
                            id:chip
                            required property var modelData
                            readonly property bool web:modelData.kind==="web"
                            readonly property bool on:modelData.enabled!==false
                            readonly property string fault:on&&!web&&!root.library.waiting&&!!root.submittedQuery?root.asked.failed[modelData.name]||"":""
                            objectName:"site-"+modelData.name
                            height:32;width:word.implicitWidth+(web?42:36);hoverEnabled:true
                            Accessible.name:modelData.name+(web?"，在浏览器里打开":fault?"，没有回应":on?"，正在使用":"，已停用")
                            C.ToolTip.visible:hovered;C.ToolTip.delay:500;C.ToolTip.text:web?"在浏览器里打开":fault?fault:on?"停用":"启用"
                            HoverHandler {cursorShape:Qt.PointingHandCursor}
                            background:Rectangle {radius:16;color:chip.hovered?B.Theme.hover:chip.on?B.Theme.btn:"transparent";border.color:chip.visualFocus?B.Theme.accent:B.Theme.edge}
                            contentItem:Item {
                                Rectangle {visible:!chip.web;x:12;anchors.verticalCenter:parent.verticalCenter;width:7;height:7;radius:4;color:!chip.on?"transparent":chip.fault?"#efb547":"#3fcf8e";border.color:B.Theme.dim;border.width:chip.on?0:1.5}
                                B.Icon {visible:chip.web;x:11;anchors.verticalCenter:parent.verticalCenter;name:"browser";size:14;tint:B.Theme.dim}
                                B.Txt {id:word;x:chip.web?31:26;height:parent.height;text:chip.modelData.name+(chip.fault?"  没有回应":"");font.pixelSize:13;color:chip.on?B.Theme.ink:B.Theme.dim}
                            }
                            onClicked:if(fault)faults.show(chip,modelData);else root.flick(modelData)
                        }
                    }
                }
            }
            B.Btn {id:manage;objectName:"manageSites";anchors.right:parent.right;height:32;kind:"normal";symbol:"settings";size:15;pixels:13;text:root.compact?"":"管理来源";tip:root.compact?"管理来源":"";onClicked:siteBox.open()}
        }
        Flow {
            objectName:"recentSearches";visible:root.empty&&root.recent.length>0;width:parent.width;spacing:8;topPadding:10
            B.Txt {text:"最近搜索";height:30;color:B.Theme.dim;font.pixelSize:13;rightPadding:4}
            Repeater {model:root.recent;B.Btn {required property string modelData;height:30;kind:"normal";pixels:13;text:modelData;onClicked:{term.text=modelData;root.submit()}}}
            B.Btn {width:30;height:30;symbol:"trash";size:15;ink:B.Theme.dim;tip:"清除最近搜索";onClicked:root.remember("")}
        }
    }
    B.ActionMenu {
        id:faults
        property var site:({})
        function show(at,s){site=s;popup(at,0,at.height+4)}
        C.MenuItem {text:"重试";onTriggered:root.submit()}
        C.MenuItem {text:"停用";onTriggered:root.provider.useSite(faults.site.name,false)}
    }
    Sites {id:siteBox;provider:root.provider}
    // ---- what was found
    readonly property alias wallView:wall
    Flickable {
        id:wall;objectName:"searchWorks"
        readonly property int count:root.filtered.length
        visible:!root.empty;x:22;y:head.y+head.height+8;width:parent.width-30;height:parent.height-y
        contentHeight:sheet.height+22;clip:true;boundsBehavior:Flickable.StopAtBounds
        C.ScrollBar.vertical:B.Scroll {}
        Column {
            id:sheet;width:wall.width-14;spacing:10
            Item {
                visible:root.works.length>0;width:parent.width;height:36
                B.Txt {id:headline;height:36;text:"搜索结果";font.pixelSize:15;font.bold:true}
                B.Txt {x:headline.implicitWidth+8;height:36;text:String(root.filtered.length);color:B.Theme.dim}
                Row {
                    anchors.right:parent.right;spacing:8;height:36
                    B.LoadingMark {visible:root.library.waiting;running:visible;side:22;anchors.verticalCenter:parent.verticalCenter}
                    B.Btn {id:orderKey;objectName:"searchOrder";anchors.verticalCenter:parent.verticalCenter;height:32;kind:"normal";pixels:13;text:root.order;onClicked:orders.popup(0,height+4)
                        B.ActionMenu {id:orders;Repeater {model:root.orders;C.MenuItem {required property string modelData;text:modelData+(modelData===root.order?"   ✓":"");onTriggered:{root.order=modelData;wall.contentY=0}}}}
                    }
                    B.Segmented {objectName:"searchKind";visible:root.kinds.length>1&&sheet.width>430;anchors.verticalCenter:parent.verticalCenter;height:32;width:54*model.length+6;model:["全部"].concat(root.kinds);currentIndex:Math.max(0,model.indexOf(root.kind));onPicked:i=>{root.kind=model[i];wall.contentY=0}}
                }
            }
            Item {
                id:tiles;width:parent.width
                readonly property int columns:Math.max(2,Math.floor((width+14)/152))
                readonly property real cell:(width-14*(columns-1))/columns
                readonly property real rowH:Math.round(cell*1.5)+46+14
                height:Math.ceil(root.filtered.length/columns)*rowH
                // Only the lines in sight and one more on each side. A poster keeps its place while
                // the page scrolls; only the line that has left comes back at the other end.
                readonly property int count:Math.min(root.filtered.length,(Math.max(0,Math.ceil(wall.height/rowH))+3)*columns)
                readonly property int first:count===root.filtered.length?0:Math.max(0,Math.floor((wall.contentY-y)/rowH)-1)*columns
                Repeater {
                    id:shown;model:tiles.count
                    Poster {
                        required property int index
                        readonly property int place:index+Math.ceil(Math.max(0,tiles.first-index)/tiles.count)*tiles.count
                        visible:place<root.filtered.length
                        readonly property var w:root.filtered[place]||({id:"",title:"",rows:[],hue:0})
                        readonly property var local:root.localOf(w)
                        readonly property var picture:root.art(w)
                        objectName:"found"+place
                        x:(place%tiles.columns)*(tiles.cell+14);y:Math.floor(place/tiles.columns)*tiles.rowH;width:tiles.cell
                        art:picture;waiting:!!picture.waiting;name:w.caption||w.title;say:name
                        sub:[root.kindOf(w),w.edition,w.rows.length+" 个资源"].filter(t=>!!t).join(" · ");mark:!local?"":local.absent?"已归档":"已有"
                        peek:root.library.peek;subject:({found:w,local:local})
                        onPicked:root.library.openResult(w,this)
                    }
                }
            }
            Item {
                visible:!root.works.length;width:parent.width;height:Math.max(180,wall.height-60)
                Column {
                    anchors.centerIn:parent;spacing:14;width:parent.width
                    B.LoadingMark {objectName:"searchWaiting";visible:root.library.waiting;running:visible;side:52;anchors.horizontalCenter:parent.horizontalCenter}
                    B.Txt {
                        objectName:"searchEmptyMessage";anchors.horizontalCenter:parent.horizontalCenter;font.pixelSize:16;font.bold:!root.library.waiting;color:root.library.waiting?B.Theme.dim:B.Theme.ink
                        readonly property bool dead:!root.library.waiting&&root.asked.asked.length>0&&Object.keys(root.asked.failed).length>=root.asked.asked.length
                        text:root.library.waiting?"正在搜索":!root.live.some(s=>s.kind!=="web")&&root.sites.length?"没有启用的来源":dead?"连不上搜索来源":"没有找到资源"
                    }
                    B.Txt {visible:!root.library.waiting&&!/来源/.test(parent.children[1].text);anchors.horizontalCenter:parent.horizontalCenter;text:"换原名或英文名再试试";color:B.Theme.dim;font.pixelSize:13}
                    B.Btn {
                        visible:!root.library.waiting&&/来源/.test(parent.children[1].text);anchors.horizontalCenter:parent.horizontalCenter;kind:"normal";height:34
                        text:parent.children[1].dead?"重试":"管理来源";onClicked:if(parent.children[1].dead)root.submit();else siteBox.open()
                    }
                }
            }
        }
    }
    function tileOf(id){for(let i=0;i<shown.count;++i)if(shown.itemAt(i)?.w.id===id)return shown.itemAt(i);return null}
    // The larger poster on the wall.
    function cardOf(hit){
        const w=hit.found,said=hit.local?library.shelf.about(hit.local,true):saidOf(w)
        return {title:w.caption||w.title,tags:hit.local?library.shelf.tagsOf(hit.local,said):[w.year||said.year||"",kindOf(w),w.edition].concat(said.kinds||[]).filter(t=>!!t).map(String),text:said.text||"",
            symbol:"drops",act:w.rows.length+" 个资源",run:()=>library.openResult(w,null)}
    }
}
