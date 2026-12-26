function key(s) {
    return String(s||"").toLowerCase().replace(/[\s._・·,，:：!！?？()（）【】\[\]'’\-—_]/g,"")
}
function pad(n) { return (n<10?"0":"")+n }
function number(s) {
    if (!s) return 1
    if (/^\d+$/.test(s)) return Number(s)
    var table="〇一二三四五六七八九", a=s.split("十")
    if (a.length===1) return Math.max(1,table.indexOf(s))
    return (a[0]?table.indexOf(a[0]):1)*10+(a[1]?table.indexOf(a[1]):0)
}
// What a release puts in brackets around the film: quality, language, the group or
// its site. Only what is certainly not a title is listed, so that 【我推的孩子】 and
// [Rec] stay. Everything below works on both kinds of brackets.
var technical=/^(?:(?:480|540|576|720|1080|1440|2160|4320)[pi]?|[48]k|\d{3,4}\s?x\s?\d{3,4}|[uf]?hd|hdr(?:10)?\+?|dolby|vision|(?:8|10)[ -]?bit|(?:hi|ma)10p?|bd(?:rip|mv|remux)?|blu-?ray|web-?(?:dl|rip)?|dvd(?:rip)?|hdtv(?:rip)?|remux|hevc|avc|av1|[xh]\.?26[45]|(?:flac|e?ac3|aac|dts|truehd|atmos)(?:x?\d)?|mp4|mkv|big5|gb|ch[st]|蓝光|藍光|原盘|原盤|高清|超清|正片|电影|電影|影片|(?:修复|修復|未删减|未刪減|完整)版?|(?:\d{1,2}月)?新番|[简簡繁中日英粤粵国國韩韓多]{0,3}(?:[体體文]|[语語]|[双雙][语語字]|中字|字幕|音[轨軌]|配音|内封|內封|内嵌|內嵌|外挂|外掛)+|[简簡繁][简簡繁中日英]{0,2}|[中日英]{2})$/i
var publisher=/字幕[组組社团團]|(?:压制|壓制|发布|發布|發佈|工作室|影视|影視|电影天堂|電影天堂|阳光电影|陽光電影|电影港|[影视視清漫源]之家)[组組页頁站网網]?(?:$|\s)|www[. ]|[\w-]+[. ](?:com|net|org|cc)(?:$|\W)|[ -]raws$/i
function noise(s) {
    s=String(s).trim()
    return publisher.test(s)||/^(?:18[89]|19\d|20[0-3])\d$/.test(s)||
        s!==""&&s.split(/[\s_&+,，、\/]+/).every(function(part){return !part||technical.test(part)})
}
// Takes the known tags off the front. "site" says that a download site was among them.
function front(s) {
    var text=String(s||""),site=false,m
    while(true){
        m=/^\s*(?:\[([^\]]+)\]|【([^】]+)】)[\s._-]*(?=[^\s._-])/.exec(text)
        // 【组名】★剧场版[片名]: the star starts a second part of the release name.
        if(!m||!noise(m[1]||m[2])&&text.charAt(m[0].length)!=="★")
            m=/^\s*[\u3400-\u9fff]{0,8}\s*www[. ][\w-]+[. ](?:com|net|org|cc|cn|tv|me|vip|xyz|top)[\s._-]+(?=\S)/i.exec(text)||
              text!==s&&/^\s*★(?:(?:\d{1,2}月)?新番|剧场版|劇場版)★?\s*(?=\S)/.exec(text)
        if(!m)return {text:text,site:site,cut:text!==String(s||"")}
        site=site||/www[. ]|[. ](?:com|net|org|cc)(?:$|\W)/i.test(m[0])
        text=text.slice(m[0].length)
    }
}
// How much of a file name is only that. Used where the year or quality ends the title.
parse.lead=function(name){return String(name).length-front(name).text.length}
function tail(text,site) {
    var m
    text=text.replace(/[\s(（\[【]+$/,"")
    while((m=/^(.*\S)\s*(?:\[([^\]]+)\]|【([^】]+)】)$/.exec(text))&&noise(m[2]||m[3]))text=m[1].replace(/[\s(（\[【]+$/,"")
    // Films from a download site end in "HD" or "BD国语中字".
    return site&&text.replace(/(?:[\s._-]*(?:HD|BD|DVD))?[\s._-]*(?:[国國粤粵英日韩韓中双雙]{0,2}[语語字])*$/i,"")||text
}
// The first of several brackets with nothing between them.
function alone(text) {
    var m=/^(?:\[([^\]]+)\]|【([^】]+)】)\s*(?:$|[\[【])/.exec(text)
    return m&&!/^rec$/i.test(m[1]||m[2])?m[1]||m[2]:""
}
function clean(s) {
    var bracketed=/^\s*\[[^\]]+\]\s*\[([^\]]+)\]/.exec(String(s||""))
    if(bracketed&&!/^(?:\d{1,4}|(?:720|1080|2160)p|BDRip|WEB-DL)$/i.test(bracketed[1]))
        return bracketed[1].replace(/[._]+/g," ").trim()
    return String(s||"").replace(/^\s*\[[^\]]+\]\s*(?=[^\[])/,"")
        .replace(/^\s*\[[^\]]+\]\[([^\]]+)\].*$/,"$1")
        .replace(/\s*\[.*$/,"").replace(/[._]+/g," ").replace(/^[\s\-–—(]+|[\s\-–—(]+$/g,"").trim()
}
function parse(filename,parent,ancestor,title,ep,filmYear) {
    var name=String(filename||"").replace(/\.[a-zA-Z0-9]{2,5}$/,"")
    // Known tags in front would hide what follows them: "[1080p] Show - 02".
    var lead=front(name)
    name=lead.text.replace(/【/g,"[").replace(/】/g,"]")
    var fallback=/^S(\d{1,2})E(\d{1,4})$/i.exec(ep||"")
    var sm=/(?:^|[\s.\-_[(])(?:S(?:eason)?[ ._-]*|第)([0-9一二三四五六七八九十]{1,2})(?:季|期|(?=$|[ ._\-\])]|E\d))/i
    var chinese=/第\s*([0-9一二三四五六七八九十]{1,2})\s*[季期]/
    var m=/S(\d{1,2})[\s._-]*E(\d{1,4})(?!\d)/i.exec(name)
    var ordinal=/(?:^|[\s.\-_[(])(\d{1,2})(?:st|nd|rd|th)[ ._-]+season\b/i
    var ss=sm.exec(name)||chinese.exec(name)||ordinal.exec(name),folderSeason=sm.exec(parent)||chinese.exec(parent)||ordinal.exec(parent)
    var season=m?Number(m[1]):ss?number(ss[1]):folderSeason?number(folderSeason[1]):fallback?Number(fallback[1]):1
    var special=/(?:^|[\s._\[\-])(NCOP|NCED|OVA|OAD|SP|PV|OP|ED|特典|特别篇|特别编)[ ._-]*(\d{1,3})?(?=$|[\s._\]\-])/i.exec(name)
    // Bare numbers in a release suffix are often channel counts or codec IDs.
    // Explicit episode codes stay valid even after a quality tag.
    var stem=name.replace(/(?:^|[\s._\[(\-])(?:truehd|dts(?:[. -]?hd)?(?:[. -]?ma)?|ddp?|e?ac[. -]?3|aac|flac|atmos)[. \-]*[125678][. ][01](?:[. ][24])?|(?:[xh][. ]?26[45]|10[ .]?bit|8[ .]?bit)(?!\d)/gi,
                          function(tag){return "x".repeat(tag.length)})
    // Release suffixes can contain unlabelled channel counts (x265.5.1).
    // A fractional sequel number (2.1.2, 33.1.3) is part of a film's name.
    // Do not discard explicit SxxExx, EP or bracketed episode markers.
    var release=/(?:^|[ ._(\[-])(?:[48]k|(?:480|720|1080|2160)[pi]|blu[ ._-]?ray|web[ ._-]?dl|hevc|avc|[xh][. ]?26[45])(?=$|[ ._\])\-])/i.exec(name)
    var year=/(?:[ ._(\[-])(?:18[89]|19\d|20[0-3])\d(?=$|[ ._\])\-])/.exec(name)
    var limit=release&&release.index>0?release.index:name.length
    if(year)limit=Math.min(limit,year.index)
    stem=stem.slice(0,limit)
    stem=stem.replace(/([ ._-])\d{1,3}(?:[ ._-]1[ ._-][234]|[½⅓¼])(?=$|[ ._-])/g,
        function(token){return "x".repeat(token.length)})
    if(year&&!ss&&!folderSeason){
        stem=stem.replace(/([ ._-])\d{1,3}(?=$|[ ._-])/g,
            function(token){return "x".repeat(token.length)})
    }
    var explicitMarker=m || special || /第\s*(\d{1,4})\s*[话話集回]/.exec(name) ||
        /(?:^|[\s.\-_\[])(?:EP?|Episode)[ ._-]*(\d{1,4})(?!\d)/i.exec(name) ||
        /\[\s*(\d{1,3})(?:v\d+)?\s*\]/i.exec(name)
    var numbered=!!filmYear&&!explicitMarker&&!fallback&&!ss&&!folderSeason
    var marker=numbered?null:explicitMarker ||
        /(?:^|\[\s*| [–—-] |[_\.])(\d{1,3})(?:v\d+)?(?=$|[\s.\]_\-])/i.exec(stem) ||
        /\s(\d{2,3})(?:v\d+)?(?=\s*(?:$|\[|\())/i.exec(stem)
    var n=m?Number(m[2]):special?Number(special[2]||1):marker?Number(marker[1]):fallback?Number(fallback[2]):0
    var kind=special?special[1].toUpperCase():""
    if (special) season=0
    var show=!!(marker||fallback)
    var work=String(title||"").replace(/[\s(（\[]+$/,"")
    if (show) {
        var end=marker?marker.index:name.length
        if (ss && ss.index<end) end=ss.index
        var prefix=name.slice(0,end).replace(/\s*[(\[]?(?:19|20)\d\d[)\]]?\s*$/,"")
        work=(lead.cut&&alone(prefix)||clean(prefix)).replace(/(?:\s+S(?:eason)?\s*\d{1,2}|第\s*[0-9一二三四五六七八九十]{1,2}\s*[季期]|\s+\d{1,2}(?:st|nd|rd|th)\s+season)$/i,"").trim()
        if (!work || /^\[[^\]]+\]$/.test(work)) {
            var folder=folderSeason?String(parent).slice(0,folderSeason.index):parent
            work=clean(folder)||clean(ancestor)||title
        }
    }
    if(!show){
        var own=front(work),text=tail(own.text,own.site)
        // Without an unknown group in front, a bracket is part of the title: 【我推的孩子】 最终幕.
        if(own.cut)text=text.replace(/\s*(?:\[([^\]]+)\]|【([^】]+)】)\s*/g,function(all,a,b,at){return at&&noise(a||b)?" ":all}).trim()
        if(own.cut)work=alone(text)||name.indexOf("][")>0&&text.replace(/(\S)\s*\[.*$/,"$1")||text||work
        else if(name.indexOf("][")>0&&(work.indexOf("][")>=0||work.indexOf("[")===0))work=clean(name)||work
        else{
            work=text||work
            // [Group] Film, [Group]Film [1080p] and [Group] [Film] [1080p].
            var group=/^\[([^\]]+)\](\s*)(?=(\[)?([^\s\[]))/.exec(work)
            if(group&&!/^rec$/i.test(group[1])){
                var stripped=group[3]?group[2]&&alone(work.slice(group[0].length)):
                    group[2]?clean(work):/^[A-Za-z\u3040-\u30ff\u3400-\u9fff]/.test(group[4])&&/\[[^\]]+\]\s*$/.test(name)?clean(work.replace("]","] ")):""
                // The bracketed part of "[Rec] 2" belongs to the title.
                if(stripped&&!/^\d+$/.test(stripped))work=stripped
            }
        }
    }
    return {title:work||name,numberedFilm:numbered,show:show,season:season,number:n,kind:kind,
            ep:show?"S"+pad(season)+"E"+pad(n):""}
}
// Keep the objects for untouched works. A playback or chapter update
// invalidates only the group containing the changed stable row ID.
function refresh(rows,aliases,cache) {
    var signatures=new Map(),changed=[],result=[],keep=new Set()
    for(let r of rows){
        // Bookmarks have independent web/ IDs and no file revision. Refresh
        // just those rows so they cannot invalidate the local catalogue.
        if(r.web&&r.groupId&&r.groupId.indexOf("web/")===0)continue
        if(!r.groupId||!r._revision){cache.clear();return group(rows,aliases)}
        signatures.set(r.groupId,(signatures.get(r.groupId)||"")+r.ident+":"+r._revision+";")
    }
    signatures.forEach(function(stamp,id){
        var old=cache.get(id)
        if(old&&old.stamp===stamp){keep.add(id);result.push(old.work)}
    })
    for(let r of rows)if(!keep.has(r.groupId))changed.push(r)
    for(let w of group(changed,aliases)){
        if(signatures.has(w.id))cache.set(w.id,{stamp:signatures.get(w.id),work:w})
        result.push(w)
    }
    cache.forEach(function(value,id){if(!signatures.has(id))cache.delete(id)})
    return result.sort(function(a,b){return a.title.localeCompare(b.title)})
}
function group(rows,aliases) {
    var lookup={}, byKey={}, works=[]
    for (var a=0;a<aliases.length;a++) {
        var set=aliases[a]
        for (var b=0;b<set.length;b++) lookup["#"+key(set[b])]=set
    }
    for(var i=0;i<rows.length;i++) {
        var r=rows[i], desc=parse(r.filename,r.folder,r.ancestor,r.title,r.ep,r.numberedFilm)
        if (r.customTitle) desc.title=r.title
        if (r.customEpisode) {
            var ep=/^S(\d+)E(\d+)$/i.exec(r.ep)
            desc.show=!!ep;desc.season=ep?Number(ep[1]):1;desc.number=ep?Number(ep[2]):0;desc.kind=""
        }
        if(r.extraKind){
            desc.show=!!r.extraSeries;desc.season=-2;desc.kind=r.extraKind;desc.ep="extra/"+r.ident
        }
        var known=lookup["#"+key(desc.title)]
        var title=r.seriesName || (known?known[0]:desc.title)
        var id=r.groupId||(desc.show?"series/":"film/")+key(title)+(desc.show?"":"/"+(r.year||""))
        var w=byKey[id]
        if (!w) {
            var preferred=known?known.filter(function(s){return /[\u3400-\u9fff]/.test(s) && !/[\u3040-\u30ff]/.test(s)})[0]:""
            var display=r.displayTitle || (r.customTitle||r.seriesName?title:preferred||title)
            w={id:id,web:!!r.web,absent:!!r.absent,title:display,caption:r.bilingualTitle||display,edition:r.edition,series:desc.show,year:r.year||"",cover:"",banner:"",logo:"",seasons:[],seasonMap:{},episodes:0,extraCount:0,
               files:[],favorite:false,added:0,latest:0,lastId:0,
               names:[display,title],words:[display,title,r.year||"",known?known.join(" "):"",desc.show?"剧集 电视剧":"电影"],category:r.category||(known?"动画":desc.show?"电视剧":"电影")}
            byKey[id]=w;works.push(w)
        }
        var season=w.seasonMap[desc.season]
        if(!season) {
            season={id:desc.season,label:r.extraKind?"附加内容":!desc.show?"正片":desc.season===0?"特别篇":"第 "+desc.season+" 季",entries:[],map:{}}
            w.seasonMap[desc.season]=season;w.seasons.push(season)
        }
        if(r.extraKind)desc.number=++w.extraCount
        var episodeKey=desc.kind+"."+desc.number, item=season.map[episodeKey]
        if (!item) {
            item={num:desc.number,kind:desc.kind,label:r.extraKind?desc.kind+" "+pad(desc.number):desc.show?(desc.kind?desc.kind+" "+pad(desc.number):"第 "+pad(desc.number)+" 集"):"正片",
                  files:[],seen:false,code:desc.ep}
            item.key=JSON.stringify([w.id,season.id,episodeKey])
            season.map[episodeKey]=item;season.entries.push(item);if(!r.extraKind)w.episodes++
        }
        item.files.push(r);item.seen=item.seen||!!r.seen
        w.files.push(r)
        w.absent=w.absent&&!!r.absent
        if (!r.extraKind&&Number(r.played)>w.latest) {w.latest=Number(r.played);w.lastId=r.ident}
        if(r.aliases)for(var alias of r.aliases)if(w.names.indexOf(alias)<0)w.names.push(alias)
        if(w.names.indexOf(r.title)<0)w.names.push(r.title)
        w.words.push([r.category,r.title,r.edition,r.displayTitle,r.filename,r.aliases,r.sub,desc.ep,r.folder].join(" "))
        if(!r.extraKind && !w.cover && r.poster) w.cover=r.poster
        if(!r.extraKind && !w.banner && r.banner) w.banner=r.banner
        if(!r.extraKind && !w.logo && r.logo) w.logo=r.logo
        w.favorite=w.favorite||!!r.favorite
        w.added=Math.max(w.added,r.ident)
    }
    for (var j=0;j<works.length;j++) {
        var g=works[j]
        g.seasons.sort(function(a,b){return (a.id===-2?1000:a.id||999)-(b.id===-2?1000:b.id||999)})
        for (var k=0;k<g.seasons.length;k++) {
            var s=g.seasons[k]
            s.entries.sort(function(a,b){return a.num-b.num || a.kind.localeCompare(b.kind)})
            for (var q=0;q<s.entries.length;q++) s.entries[q].files.sort(function(a,b){
                return Number(!!b.preferred)-Number(!!a.preferred) || (Number(b.played)||0)-(Number(a.played)||0) || a.ident-b.ident
            })
        }
        var count=g.seasons.length-(g.extraCount?1:0), versions=g.files.length-g.extraCount
        g.meta=g.series?((count>1?count+" 季   ·   ":"")+g.episodes+" 集"):
             (g.edition?g.edition+"   ·   ":"")+(g.year || "电影")+(versions>1?"   ·   "+versions+" 个版本":"")
        if(g.extraCount)g.meta+="   ·   "+g.extraCount+" 项附加内容"
        if(g.web)g.meta="在线  ·  "+(g.files[0].quality||g.files[0].folder)
        g.search=key(g.words.join(" "))
        var h=0
        for (var c=0;c<g.title.length;c++) h=(h*31+g.title.charCodeAt(c))%65521
        g.hue=h%8
    }
    works.sort(function(a,b){return a.title.localeCompare(b.title)})
    return works
}
function filter(works,query,provider) {
    if(!query.trim())return works
    if(provider&&provider.matchesTitle){
        const compact=key(query)
        return works.filter(w=>(compact&&w.search.indexOf(compact)>=0)||provider.matchesTitle(w.search,query,w.names))
    }
    var tokens=String(query).toLowerCase().trim().split(/\s+/).map(key)
    return works.filter(function(w){return tokens.every(function(t){return w.search.indexOf(t)>=0})})
}
function pick(work,seasonId,fileId,fallbackCode) {
    var fallback=null
    var season=work.seasons[0]
    for(var i=0;i<work.seasons.length;i++) {
        var s=work.seasons[i]
        if(s.id===seasonId) season=s
        if(fileId) for(var j=0;j<s.entries.length;j++) {
            var e=s.entries[j]
            if(fallbackCode && e.code===fallbackCode)fallback={season:s,episode:e,file:e.files[0]}
            for(var k=0;k<e.files.length;k++) if(e.files[k].ident===fileId) return {season:s,episode:e,file:e.files[k]}
        }
    }
    return fallback||{season:season,episode:season.entries[0],file:season.entries[0].files[0]}
}
