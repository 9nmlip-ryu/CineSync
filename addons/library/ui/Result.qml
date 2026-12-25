import QtQuick
import QtQuick.Controls.Basic as C
import CineSync.Frames 1.0
import "qrc:/ui" as B
import "Releases.js" as Releases
import "Asks.js" as Asks

// One work of the search over the whole page: poster and what is here already at the
// left, they stay while the page is scrolled; what it is about and its releases at the right.
Item {
    id:result;objectName:"resultPage"
    required property var page       // Library.qml
    required property var search     // Search.qml
    readonly property var shelf:page.shelf
    readonly property var provider:page.provider
    readonly property var work:search.openWork
    readonly property var local:search.localOf(work)
    readonly property var said:local?shelf.about(local,true):search.saidOf(work)
    readonly property bool series:!!work?.series
    readonly property color soft:B.Theme.mix(B.Theme.card,B.Theme.ink,.74)
    readonly property color plate:B.Theme.over?B.Theme.over(B.Theme.btn,.78):B.Theme.btn
    // ---- sizes
    readonly property bool tight:width<760
    readonly property bool low:height<560
    readonly property int pad:tight||low?18:28
    readonly property int gap:low?10:16
    readonly property int titleH:low?36:46
    readonly property int leftW:tight?146:width<960?200:236
    readonly property int posterW:Math.round(Math.min(leftW,(height-2*pad-112)/1.5))
    readonly property int posterH:Math.round(posterW*1.5)
    property alias poster:poster
    signal leave()
    // ---- what is asked for
    readonly property var st:search.stateOf(work)
    function change(o){page.peek.off();shown=24;search.put(work,Object.assign({},st,o))}
    readonly property int season:!series?0:work.seasons.includes(st.season)?st.season:local&&work.seasons.includes(local.seasons.filter(s=>s.id>0).slice(-1)[0]?.id)?local.seasons.filter(s=>s.id>0).slice(-1)[0].id:work.seasons[work.seasons.length-1]
    readonly property var all:!work?[]:series?work.rows.filter(r=>r.season===season):work.rows
    readonly property var episodes:[...new Set(all.map(r=>r.pack?0:r.episode).filter(n=>n>0))].sort((a,b)=>b-a)
    readonly property bool packs:all.some(r=>r.pack)
    readonly property var base:all.filter(r=>Asks.passes(r,st))
    property var own:[]
    // What is here already, or else what 追番设置 wants.
    readonly property var like:{
        const files=(local?.seasons||[]).flatMap(s=>s.entries).filter(e=>!e.kind).slice(-1)[0]?.files||local?.files||[]
        const f=files.find(f=>f.filename)
        const out={}
        if(f){
            const a=Asks.read(Releases.parse({title:f.filename}))
            Object.assign(out,{quality:a.res[0]||"",sub:a.sub[0]||"",team:a.team[0]||"",source:a.src[0]||"",hdr:!!a.on["HDR"]})
        }
        const rule=local&&(provider?.tracking?.state.rules||[]).find(r=>r.group===local.id)
        if(rule){
            const q=rule.target_quality||rule.quality,s=rule.target_sub||rule.sub
            if(q)out.quality=q==="4K"?"2160p":q
            if(s)out.sub=/繁/.test(s)&&!/简/.test(s)?"繁体":"简体"
            if(rule.team||rule.target_team)out.team=rule.team||rule.target_team
        }
        return out
    }
    readonly property var ranked:Asks.sorted(base,"推荐",like)
    // The best one that is still missing here.
    readonly property var best:ranked.find(r=>!owns(r)&&!loads[r.raw.identity])||ranked[0]||null
    readonly property var list:st.sort!=="推荐"?Asks.sorted(base,st.sort,like):best?[best].concat(ranked.filter(r=>r!==best)):[]
    readonly property int asked:Asks.chosen(st).filter(c=>c[0]!=="word").length
    readonly property bool any:asked>0||st.words.length>0
    property int shown:24
    onSeasonChanged:shown=24
    function has(k,v){return k==="on"?st.on.includes(v):(st.by[k]||[]).includes(v)}
    function turn(k,v){
        if(k==="word"){if(!st.words.includes(v))change({words:st.words.concat([v])});return}
        const old=k==="on"?st.on:st.by[k]||[],now=old.includes(v)?old.filter(x=>x!==v):old.concat([v])
        change(k==="on"?{on:now}:{by:Object.assign({},st.by,{[k]:now})})
    }
    function groupOf(v,r){
        if(Asks.MARKS.includes(v))return "on"
        const a=Asks.read(r)
        for(const g of Asks.GROUPS)if(a[g[0]].includes(v))return g[0]
        return v==="简繁"?"sub":"word"
    }
    function wipe(){change({by:{},on:[],words:[]})}
    function addOwn(t){
        t=t.trim();if(!t)return
        const known=Asks.SAME[t.toLowerCase()]||t
        if(!Asks.MARKS.includes(known)&&!own.includes(known)){own=own.concat([known]);provider.keepWords?.("tags",own)}
        if(!st.on.includes(known))turn("on",known)
    }
    function dropOwn(t){own=own.filter(x=>x!==t);provider.keepWords?.("tags",own);if(st.on.includes(t))turn("on",t)}
    Component.onCompleted:own=provider?.words?.("tags")||[]
    // ---- downloads of these releases, by their identity
    readonly property var loads:{
        const out={}
        for(const j of provider?.downloads?.rows||[])if(j.identity&&j.state!=="stop")out[j.identity]=j
        return out
    }
    property var sent:({})           // just asked for, not in the list yet
    Timer {id:forget;interval:9000;onTriggered:result.sent=({})}
    function get(r){sent=Object.assign({},sent,{[r.raw.index]:true});forget.restart();page.request("get","",r.raw.index)}
    function owns(r){
        if(!local)return false
        if(!series)return true
        return !!r.episode&&!!local.seasons.find(s=>s.id===r.season)?.entries.some(e=>!e.kind&&e.num===r.episode)
    }
    TextEdit {id:clip_;visible:false;function put(t){text=t;selectAll();copy()}}
    // ---- the picture behind
    RoundPicture {
        anchors.fill:parent;radius:18;melt:true;keep:.4;source:result.work?result.search.art(result.work).banner:"";opacity:ready?1:0
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:420}}
        Rectangle {
            anchors.fill:parent;radius:18
            gradient:Gradient {
                GradientStop {position:0;color:B.Theme.day?"#c8ffffff":"#a60c1016"}GradientStop {position:.3;color:B.Theme.day?"#a0ffffff":"#730c1016"}
                GradientStop {position:.6;color:B.Theme.day?"#e6ffffff":"#d00c1016"}GradientStop {position:1;color:B.Theme.day?"#f5ffffff":"#f20c1016"}
            }
        }
    }
    MouseArea {id:bare;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor;onClicked:result.leave()}
    Flickable {
        id:scroll;objectName:"resultScroll";anchors.fill:parent;contentHeight:Math.max(left.height,right.height)+titleH+gap+2*pad
        readonly property int titleH:result.titleH
        readonly property int gap:result.gap
        readonly property int pad:result.pad
        boundsBehavior:Flickable.StopAtBounds;clip:contentHeight>height;interactive:contentHeight>height
        C.ScrollBar.vertical:B.Scroll {}
        B.Marquee {
            objectName:"resultTitle";x:scroll.pad;y:scroll.pad;width:Math.min(implicitWidth,scroll.width-2*scroll.pad-back.width-12);height:scroll.titleH
            text:result.work?.caption||result.work?.title||"";font.pixelSize:result.low?27:34;font.bold:true;font.letterSpacing:.5
        }
        Column {
            id:left;x:scroll.pad;width:result.leftW;spacing:10
            readonly property int home:scroll.pad+scroll.titleH+scroll.gap
            // Stays in sight, unless it is higher than the page.
            y:Math.max(home,Math.min(scroll.contentY+Math.min(scroll.pad,scroll.height-height-scroll.pad),scroll.contentHeight-height-scroll.pad))
            Picture {id:poster;objectName:"resultPoster";width:result.posterW;height:result.posterH;radius:12;art:result.work?result.search.art(result.work):null
                Rectangle {anchors.fill:parent;visible:!!poster.art?.waiting;radius:12;color:B.Theme.btn;Loader {anchors.centerIn:parent;active:parent.visible;sourceComponent:B.LoadingMark {running:true;side:44}}}
            }
            Rectangle {
                width:result.posterW;height:box.height+(result.local?39:0);radius:11;color:result.plate;border.color:B.Theme.edge
                B.Btn {
                    id:box;objectName:"resultLocal";width:parent.width;height:52;rounding:11;quiet:!result.local;enabled:!!result.local
                    readonly property var file:result.local?result.shelf.nowOf(result.local).file||result.local.files[0]:null
                    readonly property real bulk:result.local?result.local.files.reduce((n,f)=>n+Asks.bytes(f.size),0):0
                    Accessible.name:result.local?"打开本地资源":"还没有本地资源";tip:result.local?"打开本地资源":""
                    onClicked:result.page.choose(result.local.id)
                    contentItem:Item {
                        Column {
                            x:12;width:parent.width-x-(result.local?30:10);anchors.verticalCenter:parent.verticalCenter
                            B.Txt {width:parent.width;text:result.local?box.file?.quality||"本地资源":"还没有本地资源";font.weight:Font.DemiBold;font.pixelSize:result.local?14:13;color:result.local?B.Theme.ink:result.soft}
                            B.Txt {visible:!!result.local;width:parent.width;font.pixelSize:12;color:result.soft
                                text:[result.series?(result.local?.episodes||0)+" 集":"",Asks.big(box.bulk)].filter(t=>!!t).join(" · ")}
                        }
                        B.Icon {visible:!!result.local;anchors.right:parent.right;anchors.rightMargin:10;anchors.verticalCenter:parent.verticalCenter;name:"right";size:15;tint:B.Theme.dim}
                    }
                }
                Rectangle {visible:!!result.local;y:box.height;width:parent.width;height:1;color:B.Theme.edge}
                Row {
                    visible:!!result.local;y:box.height+1;height:38
                    B.Btn {
                        id:stateKey
                        readonly property string now:result.local?result.shelf.stateOf(result.local):"none"
                        width:result.posterW-(cal.visible?39:0);height:38;rounding:11;menu:true;pixels:13;text:result.shelf?.stateNames[now]||"";ink:now==="following"?B.Theme.accent:B.Theme.ink
                        onClicked:states.popup(0,height+4)
                        B.ActionMenu {id:states;Repeater {
                            model:result.series?["none","following","done","parked"]:["none","watching","done","parked"]
                            C.MenuItem {required property string modelData;text:result.shelf.stateNames[modelData]+(modelData===stateKey.now?"   ✓":"");onTriggered:result.provider.setWatchState(result.local.id,modelData)}
                        }}
                    }
                    Rectangle {visible:cal.visible;width:1;height:38;color:B.Theme.edge}
                    B.Btn {id:cal;visible:result.series&&result.page.canTrack&&!!result.local;width:38;height:38;rounding:11;symbol:"calendar";size:18;tip:"追番设置";ink:stateKey.now==="following"?B.Theme.accent:B.Theme.ink;onClicked:result.page.trackWork(result.local.id)}
                }
            }
        }
        Column {
            id:right;x:scroll.pad+result.posterW+(result.tight?16:24);y:scroll.pad+scroll.titleH+scroll.gap;width:scroll.width-x-scroll.pad;spacing:10
            Tags {width:parent.width;rows:2;tags:result.local?result.shelf.tagsOf(result.local,result.said):[result.work?.year||result.said.year||"",(result.said.countries||[]).slice(0,2).join(" / "),result.said.episodes?"共 "+result.said.episodes+" 集":"",result.said.minutes?result.said.minutes+" 分钟":"",result.work?.edition||""].concat(result.said.kinds?.length?result.said.kinds:[result.search.kindOf(result.work||{})]).filter(t=>!!t)}
            B.Txt {objectName:"resultAbout";visible:!!text;width:Math.min(parent.width,640);text:result.said.text||"";wrapMode:Text.Wrap;maximumLineCount:result.low?2:4;elide:Text.ElideRight;font.pixelSize:15;lineHeight:26;lineHeightMode:Text.FixedHeight}
            B.Txt {
                objectName:"resultCredit";visible:!!text;width:parent.width;text:result.shelf.creditOf(result.said);font.pixelSize:13;color:result.soft
                MouseArea {anchors.fill:parent;enabled:!!result.said.article;cursorShape:Qt.PointingHandCursor;onClicked:Qt.openUrlExternally(result.shelf.articleOf(result.said))}
            }
            Item {
                width:parent.width;height:34
                B.Txt {id:head;height:34;text:"下载资源";font.pixelSize:15;font.bold:true}
                B.Txt {objectName:"releaseCount";x:head.implicitWidth+8;height:34;text:result.list.length||"";color:result.soft}
                Row {
                    anchors.right:parent.right;height:34;spacing:10
                    B.LoadingMark {visible:result.page.waiting;running:visible;side:20;anchors.verticalCenter:parent.verticalCenter}
                    B.Btn {
                        visible:result.series&&(result.work?.seasons.length||0)>1;height:32;anchors.verticalCenter:parent.verticalCenter;kind:"normal";pixels:13;menu:true;text:"第 "+result.season+" 季";onClicked:seasons.popup(0,height+4)
                        B.ActionMenu {id:seasons;Repeater {model:result.series?result.work.seasons:[];C.MenuItem {required property int modelData;text:"第 "+modelData+" 季"+(modelData===result.season?"   ✓":"");onTriggered:result.change({season:modelData,ep:""})}}}
                    }
                }
            }
            LineView {
                objectName:"releaseEpisodes";visible:result.series&&result.episodes.length+(result.packs?1:0)>1;width:parent.width;height:32
                Row {
                    spacing:6
                    Repeater {
                        model:[""].concat(result.packs?[0]:[]).concat(result.episodes)
                        B.Btn {
                            required property var modelData
                            objectName:"releaseEpisode"+modelData;height:32;pixels:13;kind:"normal";checked:result.st.ep===modelData
                            text:modelData===""?"全部":modelData===0?"合集":"第 "+modelData+" 集";onClicked:result.change({ep:modelData})
                        }
                    }
                }
            }
            Row {
                z:5;width:parent.width;height:36;spacing:8
                B.Field {
                    id:field;objectName:"releaseFind";width:parent.width-filterKey.width-sortKey.width-16;height:36;maximumLength:60;placeholderText:"标签或资源名";font.pixelSize:14;leftPadding:36
                    property int at:0
                    readonly property var options:activeFocus?Asks.hints(text,result.all,result.st,result.own):[]
                    onTextEdited:at=0
                    function lock(o){if(!o)return;clear();result.turn(o.key,o.value)}
                    onAccepted:lock(options[at])
                    Keys.onUpPressed:at=(at+options.length-1)%Math.max(1,options.length)
                    Keys.onDownPressed:at=(at+1)%Math.max(1,options.length)
                    Keys.onEscapePressed:if(text)clear();else result.forceActiveFocus()
                    Keys.onPressed:e=>{if(e.key===Qt.Key_Backspace&&!text&&result.st.words.length){result.change({words:result.st.words.slice(0,-1)});e.accepted=true}}
                    B.Icon {x:12;anchors.verticalCenter:parent.verticalCenter;name:"chatFind";size:16;tint:B.Theme.dim}
                    Rectangle {
                        objectName:"releaseHints";visible:field.options.length>0;y:field.height+5;width:Math.max(field.width,240);height:hintList.height+12;radius:12;color:B.Theme.card;border.color:B.Theme.edge
                        Column {
                            id:hintList;x:6;y:6;width:parent.width-12
                            Repeater {
                                model:field.options
                                Rectangle {
                                    required property var modelData
                                    required property int index
                                    width:hintList.width;height:34;radius:8;color:index===field.at?B.Theme.hover:"transparent"
                                    B.Txt {id:kind;x:10;height:34;width:56;text:modelData.group;font.pixelSize:12;color:B.Theme.dim}
                                    B.Txt {x:68;height:34;width:parent.width-x-50;text:modelData.value;font.pixelSize:14}
                                    B.Txt {anchors.right:parent.right;anchors.rightMargin:10;height:34;text:modelData.left;font.pixelSize:12;color:B.Theme.dim}
                                    MouseArea {anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.PointingHandCursor;onEntered:field.at=index;onPressed:field.lock(modelData)}
                                }
                            }
                        }
                    }
                }
                B.Btn {id:filterKey;objectName:"releaseFilter";height:36;kind:"normal";symbol:"drops";size:15;pixels:13;text:"筛选"+(result.asked?" "+result.asked:"");onClicked:filter.open()}
                B.Btn {id:sortKey;objectName:"releaseSort";height:36;kind:"normal";pixels:13;menu:true;text:result.st.sort==="推荐"?"推荐优先":result.st.sort;onClicked:sorts.popup(0,height+4)
                    B.ActionMenu {id:sorts;Repeater {model:Asks.SORTS;C.MenuItem {required property string modelData;text:modelData+(modelData===result.st.sort?"   ✓":"");onTriggered:result.change({sort:modelData})}}}
                }
            }
            Flow {
                objectName:"releaseAsks";visible:result.any;width:parent.width;spacing:6
                Repeater {
                    model:Asks.chosen(result.st)
                    B.Btn {
                        required property var modelData
                        height:28;rounding:14;kind:"outline";pixels:12;text:(modelData[0]==="word"?"“"+modelData[1]+"”":modelData[1])+"  ×";Accessible.name:"去掉 "+modelData[1]
                        onClicked:if(modelData[0]==="word")result.change({words:result.st.words.filter(w=>w!==modelData[1])});else result.turn(modelData[0],modelData[1])
                    }
                }
                B.Btn {height:28;pixels:12;ink:B.Theme.dim;text:"清除筛选";onClicked:result.wipe()}
            }
            Rectangle {
                visible:result.list.length>0;width:parent.width;height:rows.height;radius:12;color:result.plate
                MouseArea {anchors.fill:parent}
                Column {
                    id:rows;width:parent.width
                    Repeater {
                        model:Math.min(result.shown,result.list.length)
                        Release {width:rows.width}
                    }
                }
            }
            B.Btn {objectName:"moreReleases";visible:result.list.length>result.shown;width:parent.width;height:36;kind:"normal";pixels:13;text:"再显示 "+Math.min(24,result.list.length-result.shown)+" 个";onClicked:result.shown+=24}
            Column {
                visible:!result.list.length&&!result.page.waiting;width:parent.width;topPadding:26;spacing:12
                B.Txt {anchors.horizontalCenter:parent.horizontalCenter;text:"没有符合的资源";font.bold:true;font.pixelSize:15}
                B.Btn {visible:result.any;anchors.horizontalCenter:parent.horizontalCenter;kind:"normal";height:32;pixels:13;text:"清除筛选";onClicked:result.wipe()}
            }
        }
    }
    component Release:Item {
        id:line
        required property int index
        readonly property var r:result.list[index]||null
        readonly property var a:r?Asks.read(r):({pills:[],res:[],src:[]})
        readonly property bool prime:!!r&&r===result.best&&!result.any&&!!r.raw.available
        readonly property var job:r?.raw.identity?result.loads[r.raw.identity]||null:null
        readonly property bool here:!!r&&result.owns(r)
        readonly property bool slim:width<520
        objectName:"release"+index;height:slim?66:58
        Rectangle {visible:line.index>0;width:parent.width;height:1;color:B.Theme.line}
        Rectangle {anchors.fill:parent;radius:12;color:B.Theme.hover;visible:over.hovered;opacity:.6}
        HoverHandler {id:over}
        TapHandler {acceptedButtons:Qt.RightButton;onTapped:more.show(line.r)}
        Item {
            x:14;width:tail.x-x-10;height:parent.height
            Row {
                id:upper;y:line.slim?12:8;height:22;spacing:6;width:parent.width;clip:true
                B.Txt {
                    height:22;font.pixelSize:14;font.weight:Font.DemiBold
                    text:[!line.r||!result.series?"":line.r.pack?(line.r.span?"第 "+line.r.span.replace(/\b0+(?=\d)/g,"").replace("–"," 至 "):"合集"):result.st.ep===""&&line.r.episode?"第 "+line.r.episode+" 集":"",line.a.res[0]||"",line.a.src[0]||""].filter(t=>!!t).join(" · ")||"画质未知"
                }
                Rectangle {
                    objectName:"bestRelease";visible:line.prime;opacity:x+width<=upper.width?1:0;height:19;anchors.verticalCenter:parent.verticalCenter;width:bestWord.implicitWidth+12;radius:6;color:B.Theme.brand
                    B.Txt {id:bestWord;anchors.centerIn:parent;text:"推荐";font.pixelSize:11;font.bold:true;color:B.Theme.onBrand}
                    HoverHandler {id:bestOver}
                    C.ToolTip.visible:bestOver.hovered;C.ToolTip.delay:500;C.ToolTip.text:result.local?"和已有的资源最接近":"画质、字幕和做种人数最合适"
                }
                Repeater {
                    model:line.a.pills
                    B.Btn {
                        required property string modelData
                        readonly property string group:line.r?result.groupOf(modelData,line.r):""
                        readonly property bool on:modelData==="简繁"?result.has("sub","简体")&&result.has("sub","繁体"):result.has(group,modelData)
                        // Half a tag says nothing.
                        opacity:x+width<=upper.width?1:0;enabled:opacity>0
                        height:20;implicitWidth:tagWord.implicitWidth+14;anchors.verticalCenter:parent.verticalCenter;rounding:6;focusPolicy:Qt.NoFocus
                        fill:on?B.Theme.selected:Qt.rgba(B.Theme.ink.r,B.Theme.ink.g,B.Theme.ink.b,.1);tip:(on?"不再只看 ":"只看 ")+modelData
                        contentItem:Item {B.Txt {id:tagWord;anchors.centerIn:parent;text:modelData;font.pixelSize:12;color:on?B.Theme.accent:B.Theme.ink}}
                        onClicked:if(modelData==="简繁"){const old=result.st.by.sub||[];result.change({by:Object.assign({},result.st.by,{sub:on?old.filter(v=>v!=="简体"&&v!=="繁体"):[...new Set(old.concat(["简体","繁体"]))]})})}else result.turn(group,modelData)
                    }
                }
            }
            B.Txt {
                y:upper.y+22;height:20;width:parent.width;text:line.r?.raw.title||"";font.pixelSize:12;color:result.soft
                HoverHandler {id:nameOver}
                C.ToolTip.visible:nameOver.hovered;C.ToolTip.delay:650;C.ToolTip.text:text
            }
        }
        Row {
            id:tail;anchors.right:parent.right;anchors.rightMargin:10;height:parent.height;spacing:6
            Column {
                anchors.verticalCenter:parent.verticalCenter;width:line.slim?66:104
                B.Txt {width:parent.width;horizontalAlignment:Text.AlignRight;text:line.a.size?Asks.big(line.a.size):line.r?.raw.size||"";font.pixelSize:14;font.weight:Font.DemiBold}
                Row {
                    anchors.right:parent.right;spacing:8
                    B.Txt {visible:(line.r?.raw.seeds??-1)>=0;text:"↑ "+(line.r?.raw.seeds??0);font.pixelSize:12;color:B.Theme.green}
                    B.Txt {visible:!line.slim&&!!text;text:Asks.day(line.r?.raw.date);font.pixelSize:12;color:result.soft}
                    HoverHandler {id:seedOver}
                    C.ToolTip.visible:seedOver.hovered&&!!line.r;C.ToolTip.delay:500;C.ToolTip.text:((line.r?.raw.seeds??-1)>=0?line.r.raw.seeds+" 人做种，":"")+"来自 "+(line.r?.raw.provider||"")
                }
            }
            B.Btn {id:moreKey;objectName:"releaseMore"+line.index;anchors.verticalCenter:parent.verticalCenter;width:30;height:32;symbol:"more";size:16;ink:result.soft;tip:"更多";onClicked:more.show(line.r,moreKey)}
            B.Btn {
                id:getKey;objectName:"getRelease"+line.index;anchors.verticalCenter:parent.verticalCenter;width:86;height:34;pixels:13;size:15
                visible:result.page.downloadEnabled
                readonly property bool busy:!!line.job&&["run","queue","pause"].includes(line.job.state)
                readonly property bool asked:!line.job&&!!result.sent[line.r?.raw.index]
                enabled:!!line.r?.raw.available&&!asked;quiet:asked
                kind:line.prime&&!line.job&&!line.here?"primary":"normal";symbol:line.job||line.here||asked?"":"importFile"
                text:asked?"":busy?hovered?"取消":line.job.state==="pause"?"已暂停":line.job.state==="queue"?"等待":Math.floor(100*line.job.fraction)+"%"
                    :line.job?.state==="done"&&!hovered?"已下载":line.job?.state==="fail"?"重试":line.here&&!hovered?"已有":"下载"
                tip:asked?"":busy?"取消下载":line.here?"再下载一份":""
                onClicked:if(busy)result.provider.downloads.cancel(line.job.id);else if(line.job?.state==="fail")result.provider.downloads.again(line.job.id);else result.get(line.r)
                Row {
                    visible:getKey.asked;anchors.centerIn:parent;spacing:4
                    B.LoadingMark {running:getKey.asked;side:18;anchors.verticalCenter:parent.verticalCenter}
                    B.Txt {text:"正在添加";font.pixelSize:12;color:result.soft;anchors.verticalCenter:parent.verticalCenter}
                }
                Rectangle {visible:getKey.busy;x:8;y:parent.height-6;width:parent.width-16;height:3;radius:1.5;color:B.Theme.line;Rectangle {height:3;radius:1.5;width:parent.width*(line.job?.fraction||0);color:B.Theme.brand}}
            }
        }
    }
    // One menu for all releases.
    B.ActionMenu {
        id:more;objectName:"releaseMenu"
        property var r:null
        readonly property var a:r?Asks.read(r):({})
        function show(release,at){r=release;if(at)popup(at,0,at.height+2);else popup()}
        C.MenuItem {text:"打开来源页面";enabled:!!more.r?.raw.detail;onTriggered:result.page.request("detail","",more.r.raw.index)}
        C.MenuItem {text:"复制磁力链接";enabled:/^[0-9a-f]{40}$/i.test(more.r?.raw.identity||"");onTriggered:clip_.put("magnet:?xt=urn:btih:"+more.r.raw.identity)}
        C.MenuItem {text:"复制资源名";onTriggered:clip_.put(more.r.raw.title)}
        C.MenuSeparator {}
        C.MenuItem {readonly property string team:more.a.team?.[0]||"";enabled:!!team;text:result.has("team",team)?"显示全部发布组":"只看这个发布组";onTriggered:result.change({by:Object.assign({},result.st.by,{team:result.has("team",team)?[]:[team]})})}
    }
    Filter {id:filter;host:result}
    Rectangle {
        id:back;anchors {right:parent.right;top:parent.top;margins:result.pad}
        width:backWord.implicitWidth+38;height:34;radius:10;color:"#b80c1016";border.color:"#2bffffff";opacity:bare.containsMouse?1:0
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:B.Theme.motion}}
        B.Icon {x:9;anchors.verticalCenter:parent.verticalCenter;name:"left";size:15;tint:"white"}
        B.Txt {id:backWord;x:28;height:parent.height;text:"返回搜索结果";color:"white";font.pixelSize:13}
    }
}
