.pragma library
// What a release can be asked for: read from its name, in the words the page shows.
var GROUPS=[["res","画质"],["src","版本"],["sub","字幕"],["aud","声音"],["cod","编码"],["team","发布组"]]
var MARKS=["HDR","Dolby Vision","Dolby Atmos","无损音轨","10bit","60 帧","导演剪辑版"]
var SORTS=["推荐","做种最多","最新","体积从小到大","体积从大到小"]
var SAME={"4k":"2160p","uhd":"2160p","dv":"Dolby Vision","杜比视界":"Dolby Vision","杜比":"Dolby Atmos","dolby":"Dolby Vision","atmos":"Dolby Atmos","全景声":"Dolby Atmos",
    "杜比全景声":"Dolby Atmos","蓝光":"BluRay","bd":"BluRay","原盘":"原盘","remux":"Remux","web":"WEB-DL","简中":"简体","繁中":"繁体","x265":"HEVC","h265":"HEVC","x264":"AVC","h264":"AVC","无损":"无损音轨","60fps":"60 帧"}
var SOURCES={"蓝光重封装":"Remux","蓝光原盘":"原盘","蓝光压制":"BluRay","其他版本":""}
var SUBS={"简中":["简体"],"繁中":["繁体"],"简繁中":["简体","繁体"],"中日双语":["简体","双语"],"中英双语":["简体","双语"],"中文":["中文"],"无字幕":["没有字幕"],"字幕未知":[]}
function bytes(text){
    var m=/([\d.,]+)\s*([KMGT])?i?B/i.exec(String(text||""))
    if(!m)return 0
    var n=Number(m[1].replace(/,(?=\d{3}(\D|$))/g,"").replace(",","."))
    return n*Math.pow(1024,"KMGT".indexOf((m[2]||" ").toUpperCase())+1)
}
function big(n){
    if(!(n>0))return ""
    var units=["B","KB","MB","GB","TB"],i=0
    while(n>=1000&&i<4){n/=1024;++i}
    return (n>=100||i<2?Math.round(n):n.toFixed(1))+" "+units[i]
}
function day(text){
    var p=String(text||"").split("-").map(Number)
    return p.length===3&&p[1]?p[1]+"月"+p[2]+"日":""
}
// The traits of a parsed release (Releases.js), worked out once.
function read(r){
    if(r.asks)return r.asks
    var t=String(r.raw.title),hdr=[],aud=[]
    if(/\b(?:DV|DoVi)\b|Dolby[ ._-]?Vision|杜比视界/i.test(t))hdr.push("Dolby Vision")
    if(/HDR10(?:\+|P(?:lus)?\b)/i.test(t))hdr.push("HDR10+")
    else if(/\bHDR(?:10)?\b/i.test(t))hdr.push("HDR10")
    if(/\bHLG\b/.test(t))hdr.push("HLG")
    if(/TrueHD/i.test(t))aud.push("TrueHD")
    if(/DTS[ ._-]?(?:HD|X\b)/i.test(t))aud.push("DTS-HD MA")
    else if(/\bDTS\b/i.test(t))aud.push("DTS")
    if(/\bDDP|DD\+|E-?AC-?3/i.test(t))aud.push("DDP")
    else if(/\bDD[ .]?[257]|\bAC-?3/i.test(t))aud.push("DD")
    if(/FLAC/i.test(t))aud.push("FLAC")
    if(/AAC/i.test(t))aud.push("AAC")
    if(/\bopus\b/i.test(t))aud.push("Opus")
    var on={}
    if(hdr.length)on["HDR"]=1
    if(hdr.indexOf("Dolby Vision")>=0)on["Dolby Vision"]=1
    if(/Atmos|全景声/i.test(t))on["Dolby Atmos"]=1
    if(/TrueHD|DTS[ ._-]?HD|FLAC|L?PCM/i.test(t))on["无损音轨"]=1
    if(/10[ -]?bits?\b|Hi10P|Ma10p|Main10/i.test(t))on["10bit"]=1
    if(/\b(?:59\.94|60)[ ._-]?fps|60\s*帧/i.test(t))on["60 帧"]=1
    if(/Director'?s?[ ._]?Cut|\bDC\b|导演剪辑/i.test(t))on["导演剪辑版"]=1
    var source=r.version in SOURCES?SOURCES[r.version]:r.version,sub=SUBS[r.sub]||[]
    var quality=r.quality==="4K"?"2160p":r.quality==="画质未知"?"":r.quality
    var pills=[]
    if(r.sub==="简繁中")pills.push("简繁");else if(sub.length)pills.push(sub[sub.length-1])
    for(var h of hdr)pills.push(h)
    for(var a of aud)if(a!=="AAC"&&a!=="DTS"&&a!=="Opus")pills.push(a)
    if(on["Dolby Atmos"])pills.push("Dolby Atmos")
    for(var m of ["导演剪辑版","60 帧","10bit"])if(on[m])pills.push(m)
    r.asks={res:quality?[quality]:[],src:source?[source]:[],sub:sub,aud:aud,cod:r.codec?[r.codec]:[],team:r.team&&r.team!=="其他发布"?[r.team]:[],
        on:on,pills:pills,size:bytes(r.raw.size),low:t.toLowerCase()}
    return r.asks
}
function named(r,word){return read(r).low.indexOf(String(word).toLowerCase())>=0}
function marked(r,m){return MARKS.indexOf(m)>=0?!!read(r).on[m]:named(r,m)}
// `st`: {ep "" all | 0 packs | number, by {group:[values]}, on [marks], words []}
function passes(r,st,but){
    if(but!=="ep"&&st.ep!==""&&(st.ep===0?!r.pack:r.episode!==st.ep))return false
    var a=read(r)
    for(var g of GROUPS){
        var k=g[0],wish=st.by[k]
        if(k!==but&&wish&&wish.length&&!a[k].some(function(v){return wish.indexOf(v)>=0}))return false
    }
    return st.on.every(function(m){return marked(r,m)})&&st.words.every(function(w){return named(r,w)})
}
// What is asked for, as [group, value] pairs.
function chosen(st){
    var out=[]
    for(var g of GROUPS)for(var v of st.by[g[0]]||[])out.push([g[0],v])
    for(var m of st.on)out.push(["on",m])
    for(var w of st.words)out.push(["word",w])
    return out
}
// Every group with its values and how many releases are left for each.
function groups(rows,st,own){
    var out=[]
    for(var g of GROUPS){
        var seen={},left={},pool=rows.filter(function(r){return passes(r,st,g[0])})
        for(var r of rows)for(var v of read(r)[g[0]])seen[v]=(seen[v]||0)+1
        for(var p of pool)for(var w of read(p)[g[0]])left[w]=(left[w]||0)+1
        var names=Object.keys(seen)
        if(g[0]==="res")names.sort(function(a,b){return parseInt(b)-parseInt(a)})
        else names.sort(function(a,b){return seen[b]-seen[a]||(a<b?-1:1)})
        if(names.length)out.push({key:g[0],name:g[1],items:names.map(function(n){return {value:n,left:left[n]||0,on:(st.by[g[0]]||[]).indexOf(n)>=0}})})
    }
    var now=rows.filter(function(r){return passes(r,st)})
    out.push({key:"on",name:"特性",items:MARKS.concat(own).map(function(m){return {value:m,left:now.filter(function(r){return marked(r,m)}).length,on:st.on.indexOf(m)>=0,own:MARKS.indexOf(m)<0}})})
    return out
}
// Words typed into the field: tags that fit, and the word as a part of the name.
function hints(text,rows,st,own){
    var q=String(text).trim(),l=q.toLowerCase(),eq=(SAME[l]||q).toLowerCase()
    if(!q)return []
    var out=[]
    for(var g of groups(rows,st,own))for(var i of g.items){
        var v=i.value.toLowerCase()
        if(!i.on&&(v.indexOf(l)>=0||v===eq))out.push({key:g.key,group:g.name,value:i.value,left:i.left,exact:v===eq})
    }
    out.sort(function(a,b){return b.exact-a.exact})
    var word={key:"word",group:"资源名",value:q,left:rows.filter(function(r){return passes(r,st)&&named(r,q)}).length}
    return out.length&&out[0].exact?out.slice(0,5).concat([word]):[word].concat(out.slice(0,5))
}
// How well a release fits: like what is here already or what 追番设置 asks for, then the ones who share it.
function fit(r,like){
    var a=read(r),sub=a.sub,n=0
    var wish=like.quality||"1080p"
    if(a.res[0]===wish)n+=40
    if(like.sub==="繁体"?sub.indexOf("繁体")>=0:like.sub===""||sub.indexOf("简体")>=0||sub.indexOf("双语")>=0)n+=26
    if(like.team&&r.team===like.team)n+=30
    if(like.source?a.src[0]===like.source:a.src[0]==="WEB-DL"||a.src[0]==="BluRay")n+=12
    if(!!like.hdr===!!a.on["HDR"])n+=6
    if(a.src[0]==="Remux"||a.src[0]==="原盘")n-=20
    if(!r.raw.available)n-=100
    return n+Math.min(10,Math.max(0,r.raw.seeds||0)/20)
}
function sorted(rows,how,like){
    var list=rows.slice(),seeds=function(r){return Math.max(0,r.raw.seeds||0)},tie=function(a,b){return seeds(b)-seeds(a)||(a.raw.index||0)-(b.raw.index||0)}
    if(how==="做种最多")return list.sort(tie)
    if(how==="最新")return list.sort(function(a,b){return String(b.raw.date||"").localeCompare(String(a.raw.date||""))||tie(a,b)})
    if(how==="体积从小到大")return list.sort(function(a,b){return (read(a).size||1e18)-(read(b).size||1e18)||tie(a,b)})
    if(how==="体积从大到小")return list.sort(function(a,b){return read(b).size-read(a).size||tie(a,b)})
    var fits=new Map();for(var r of list)fits.set(r,fit(r,like))
    return list.sort(function(a,b){return fits.get(b)-fits.get(a)||(b.episode||0)-(a.episode||0)||tie(a,b)})
}
// ---- words of the downloads
var MB=1048576
function rate(n){return n>=1000*1024?[(n/MB).toFixed(1),"MB/s"]:[String(Math.round(n/1024)),"KB/s"]}
function wait(s){
    if(!(s>=0))return ""
    if(s<60)return "不到 1 分钟"
    if(s<3600)return Math.round(s/60)+" 分钟"
    if(s>=86400)return "超过 1 天"
    var h=Math.floor(s/3600),m=Math.round(s%3600/60)
    if(m===60){++h;m=0}
    return h+" 小时"+(m?" "+m+" 分钟":"")
}
function when(ms){
    if(!(ms>0))return ""
    var d=new Date(ms),now=new Date(),days=Math.round((new Date(now.getFullYear(),now.getMonth(),now.getDate())-new Date(d.getFullYear(),d.getMonth(),d.getDate()))/864e5)
    return days===0?"今天":days===1?"昨天":(d.getFullYear()===now.getFullYear()?"":d.getFullYear()+" 年 ")+(d.getMonth()+1)+" 月 "+d.getDate()+" 日"
}
// The top of the axis, in MB/s: a round number a little above the highest speed.
function axis(most){
    var m=Math.max(most/MB,.01)
    for(var top of [.05,.1,.2,.5,1,2,5,10,20,30,50,80,120,200,400,1000])if(top>=m*1.08)return top
    return m
}
