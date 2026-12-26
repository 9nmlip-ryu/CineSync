import QtQuick
import "Series.js" as Series

// What the page of the library and the list in the side bar share: the works, how they
// are sorted and narrowed, and which one is open. Whoever is shown first makes it, see
// `Library::shelf`. It costs nothing while nobody looks at it.
QtObject {
    id:shelf
    property var provider:null
    property int users:0
    readonly property bool live:users>0&&!!provider
    property var rows:live?provider.movies:[]
    property var aliases:live?provider.aliases:[]
    property var artwork:live?provider.artwork:({})
    property string query:""
    // 0 watched last, 1 name, 2 added last, 3 year
    property int sort:0
    property string kind:"全部"
    readonly property var kinds:["全部","番剧","剧集","电影"]
    property bool open:false          // only what is not seen to the end, together with a kind
    readonly property var sorts:["最近观看","作品名称","添加时间","年份"]
    property string chosen:""
    property string lit:""            // under the pointer in the list
    property string wish:""           // to be opened by a page that is not there yet
    property bool listed:false        // the list stands beside the page
    property bool atHome:true         // the page shows the wall of the works here
    property bool onDownloads:false   // the page of the downloads shows them already
    signal focusList()
    property var folded:({"已归档":true})
    property var cache:new Map()
    readonly property var works:Series.refresh(rows,aliases,cache)
    readonly property var matching:Series.filter(works,query,provider)
    // Works whose files are gone stand apart, see src/archive.h.
    readonly property var found:matching.filter(w=>!w.absent&&(kind==="全部"||groupOf(w)===kind)&&(!open||!!nowOf(w).left||isNew(w)))
    readonly property bool narrowed:kind!=="全部"||open||(provider?.filter||"全部影片")!=="全部影片"
    function widen(){kind="全部";open=false;if((provider?.filter||"全部影片")!=="全部影片")provider.action("clearFilter",0)}
    readonly property var items:sorted(found)
    readonly property var kept:open?[]:sorted(matching.filter(w=>w.absent&&(kind==="全部"||groupOf(w)===kind)))
    function sorted(list){return list.slice().sort((a,b)=>{
        const name=String(a.title).localeCompare(String(b.title))
        if(sort===1)return name
        if(sort===2)return b.added-a.added||name
        if(sort===3)return Number(b.year||0)-Number(a.year||0)||name
        return b.latest-a.latest||b.added-a.added||name
    })}
    readonly property var byId:{const m=({});for(const w of works)m[w.id]=w;return m}
    readonly property var diary:live&&provider.diary?provider.diary:null
    readonly property var news:{const r=diary?diary.revision:0;return diary&&typeof diary.news==="function"?diary.news():({rows:[]})}
    readonly property var fresh:{const m=({});for(const n of news.rows||[])if(n.how==="play")m[n.group]=n;return m}
    function isNew(w){return !!fresh[w.id]}
    function groupOf(w){
        if(w.web)return "其他"
        if(w.series)return w.category==="动画"?"番剧":"剧集"
        return w.category==="电影"||w.category==="动画"?"电影":"其他"
    }
    function artOf(w){
        const p=artwork[w?.id]||{}
        return {title:w?.title||"",hue:w?.hue||0,cover:p.poster||w?.cover||"",banner:p.banner||w?.banner||p.thumb||"",still:p.thumb||p.banner||w?.banner||""}
    }
    // Where a work was left: its episode, how far, and whether all of it was seen.
    function nowOf(w){
        const list=[]
        for(const s of w.seasons)if(s.id!==-2)for(const e of s.entries)if(!w.series||s.id>0&&!e.kind||w.seasons.length===1)list.push({season:s,episode:e})
        if(!list.length)return {episode:null,file:w.files[0],share:0,left:false,done:false,label:""}
        const at=list.findIndex(x=>x.episode.files.some(f=>f.ident===w.lastId))
        let n=at,file=at<0?null:list[at].episode.files.find(f=>f.ident===w.lastId)
        const open=f=>Number(f?.position)>0&&!f.seen
        if(at<0||!open(file)&&list[at].episode.seen){
            const next=list.findIndex((x,i)=>i>at&&!x.episode.seen)
            if(next>=0){n=next;file=list[n].episode.files[0]}
            else if(at<0){n=0;file=list[0].episode.files[0]}
        }
        const share=open(file)&&Number(file.duration)>0?Math.min(1,file.position/file.duration):0
        const s=list[n].season,e=list[n].episode,many=w.seasons.filter(x=>x.id>0).length>1
        return {season:s,episode:e,file:file,share:share,left:open(file)||w.series&&at>=0&&n!==at,resume:open(file),
            done:list.every(x=>x.episode.seen),label:w.series&&e.num>0?(many?"第 "+s.id+" 季":"")+(e.kind||"第 "+e.num+" 集"):""}
    }
    readonly property var states:live&&provider.watchStates?provider.watchStates:({})
    readonly property var followed:{const m=({});if(diary){const r=diary.revision,d=new Date();for(const f of diary.month(d.getFullYear(),d.getMonth()+1).follows||[])m[f.key.replace(/#\d+$/,"")]=f}return m}
    readonly property var stateNames:({none:"未观看",following:"正在追",watching:"正在看",done:"已看完",parked:"先放下"})
    function stateOf(w){
        if(!w)return "none"
        const said=states[w.id]
        if(said)return said
        const now=nowOf(w)
        if(now.done)return "done"
        if(w.series)return followed[w.id]?"following":"none"
        return now.left?"watching":"none"
    }
    // ---- what is coming in
    readonly property var jobs:live&&provider.jobs?provider.jobs:[]
    readonly property var loads:jobs.filter(j=>!j.completed)
    readonly property var running:loads.filter(j=>j.active)
    readonly property real loaded:{
        if(!loads.length)return 0
        let all=0,have=0
        for(const j of loads){const size=j.size||1;all+=size;have+=size*(j.fraction||0)}
        return have/all
    }
    function nameOf(job){
        const d=Series.parse(job.title||"","","",Series.clean(job.title||""),"",false)
        const n=d.number>0&&d.show?" 第 "+d.number+" 集":""
        const name=(d.title||job.title||"").replace(/[ .](?:(?:19|20)\d\d|\d{3,4}p)(?=[ .]|$).*/i,"").trim()||job.title||"",key=Series.key(name)
        const w=key?works.find(w=>w.names.some(s=>Series.key(s)===key)):null
        return {title:(w?w.title:name)+n,work:w||null}
    }
    // The one thing that matters most just now, for the folded card.
    readonly property string word:{
        const job=running[0]
        if(job)return "正在下载 "+nameOf(job).title+" "+Math.floor(100*(job.fraction||0))+"%"
        const today=(news.rows||[]).filter(n=>/^今天/.test(n.when)).length
        const count=works.filter(w=>!w.absent).length
        return today?"今天更新 "+today+" 部":count?count+" 部作品":"还没有作品"
    }
    // ---- words from the catalogues: year, country, length, kinds, what it is about
    property int told:0
    readonly property Connections listener:Connections {
        target:shelf.live?shelf.provider:null;ignoreUnknownSignals:true
        function onAboutChanged(){++shelf.told}
    }
    function about(w,ask){
        const again=told
        if(!w||!provider||typeof provider.aboutOf!=="function")return ({})
        if(ask)provider.needAbout(w.id)
        return provider.aboutOf(w.id)
    }
    // Who made it, and where the words come from if their licence asks for it.
    function creditOf(said){return [said?.by,said?.article?"简介摘自中文维基百科（CC BY-SA 4.0）":""].filter(t=>!!t).join(" · ")}
    function articleOf(said){return said?.article?"https://zh.wikipedia.org/wiki/"+encodeURIComponent(said.article):""}
    function lengthOf(file,said){
        const m=Number(file?.duration)>0?Math.round(file.duration/60):Number(said?.minutes)||0
        return m<=0?"":m>=60&&m%60===0?m/60+" 小时":m>=100?Math.floor(m/60)+" 小时 "+m%60+" 分":m+" 分钟"
    }
    function tagsOf(w,said){
        if(!w)return []
        const file=w.files[0],land=file?.countries?.length?file.countries:said.countries||[],now=nowOf(w)
        const count=w.series?"共 "+Math.max(w.seasons.length>1?0:Number(said.episodes)||0,w.episodes)+" 集":""
        return [w.year||said.year||"",land.slice(0,2).join(" / "),count,w.web?"":lengthOf(now.file,said)].concat(said.kinds?.length?said.kinds:[w.category]).filter(t=>!!t)
    }
    function playWord(w,brief){
        const now=nowOf(w),part=now.label
        if(brief)return part||(now.resume?"继续":"播放")
        return (now.resume?"继续"+(part?"":"播放"):now.done&&!w.series?"再看一遍":"播放")+(part?" "+part:"")
    }
    function play(w){
        const f=nowOf(w).file
        if(!f)return
        if(f.web){const part=(f.parts||[]).find(p=>p.url===f.recentUrl)||f.parts?.[0];if(part)provider.webPart(f.ident,part.url,"open");else provider.action("play",f.ident)}
        else provider.action(Number(f.position)>0?"resume":"play",f.ident)
    }
}
