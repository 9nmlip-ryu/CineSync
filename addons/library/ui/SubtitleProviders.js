// Pure response parsers. The host owns HTTPS, URL policy, cancellation and disk I/O.
// Each step returns at most one next request. Service responses are never evaluated.
function cleanName(value) {
    return String(value || "").replace(/&amp;/g, "&").replace(/&quot;/g, '"')
        .replace(/&#39;|&apos;/g, "'").replace(/&nbsp;/g, " ").trim().slice(0, 260)
}
function fmt(name) {
    var m = /\.(ass|ssa|srt|vtt|sup|sub|idx|zip|rar|7z)$/i.exec(name)
    return m ? m[1].toLowerCase() : ""
}
function iso(value, name) {
    var code = String(value || "").toLowerCase()
    if (/^(chi|zho|zh|chs|cht|zht|zhs|zh[-_].*)$/.test(code)) {
        var hint = code + " " + (name || "")
        if (/\b(?:cht|zht|zh[-_](?:tw|hk|hant))\b|繁体|繁體/i.test(hint)) return "zh-Hant"
        if (/\b(?:chs|zhs|zh[-_](?:cn|hans))\b|简体|簡體/i.test(hint)) return "zh-Hans"
        return "zh"
    }
    var known = {eng:"en",jpn:"ja",kor:"ko",ger:"de",deu:"de",fra:"fr",fre:"fr",spa:"es",rus:"ru",ita:"it",por:"pt",pob:"pt"}
    return known[code] || (/^[a-z]{2,3}$/.test(code) ? code : "und")
}
function textKey(s) {
    return String(s || "").toLowerCase().replace(/[\s._:!"'?()【】「」《》！？，。·\-\/]+/g,"")
}
function xunlei(ctx, last, body) {
    if (!last) {
        return {next:"https://api-shoulei-ssl.xunlei.com/oracle/subtitle?gcid=&cid=&name=" + encodeURIComponent(ctx.query)}
    }
    var data = JSON.parse(body)
    if (Number(data.code) !== 0) return {error:"查询暂不可用"}
    var hits = []
    for (var entry of (data.data || []).slice(0,100)) {
        var name = cleanName(entry.name || entry.simple_name)
        if (!name || !entry.url) continue
        var desc = Array.isArray(entry.languages) ? entry.languages.join(" ") : ""
        var lang = /简|簡/.test(desc) ? "zh-Hans" : /繁/.test(desc) ? "zh-Hant" : /中文|汉语/.test(desc) ? "zh" : /英文|英语/.test(desc) ? "en" : /日语|日文/.test(desc) ? "ja" : "und"
        // The service's duration can be the last cue. Never treat it as the movie runtime.
        hits.push({id:entry.url,name:name,lang:lang,languageHint:desc,format:fmt(name)||fmt(entry.url),group:"网友上传"})
    }
    return {hits:hits}
}
function stremio(ctx, last, body) {
    var series = ctx.season >= 0
    function subtitles(id,title) {
        var target = series ? "series/"+id+":"+ctx.season+":"+ctx.episode : "movie/"+id
        return {next:"https://opensubtitles-v3.strem.io/subtitles/"+target+".json",stage:"subs",title:title}
    }
    function resolveTitle(name,alt) {
        var first = /^[a-z0-9]/i.test(name) ? name[0].toLowerCase() : "x"
        return {next:"https://v3.sg.media-imdb.com/suggestion/"+first+"/"+encodeURIComponent(name)+".json",stage:"title",title:name,alt:alt}
    }
    if (!last) {
        if (/^tt\d{5,12}$/.test(ctx.title)) return subtitles(ctx.title,ctx.title)
        return resolveTitle(ctx.title,false)
    }
    var result = JSON.parse(body)
    if (last.stage === "title") {
        var best = null, bestScore = -1
        var requested = textKey(last.title)
        for (var candidate of (result.d || []).slice(0,20)) {
            if (!/^tt\d{5,12}$/.test(candidate.id)) continue
            var type = String(candidate.qid || candidate.q || "")
            if (series !== /series|miniSeries|tvSeries/i.test(type)) continue
            if (!series && ctx.year && candidate.y && ctx.year !== candidate.y) continue
            var exact = [candidate.l,candidate.aka,candidate.originalTitle].some(function(n){return textKey(n)===requested})
            if (!exact && !/[一-龥ぁ-ヿ]/.test(last.title)) continue
            var score = (exact ? 10:0) + (ctx.year && candidate.y === ctx.year ? 4:0)
            if (score > bestScore) {bestScore=score;best=candidate}
        }
        if ((!best || bestScore<10) && !last.alt && ctx.alias) return resolveTitle(ctx.alias,true)
        if (!best || (bestScore===0 && (result.d || []).filter(function(c){return /^tt/.test(c.id)}).length>1)) return {hits:[]}
        return subtitles(best.id,cleanName(best.l))
    }
    var hits = []
    for (var sub of (result.subtitles || []).slice(0,500)) {
        if (!sub.url) continue
        if (series && ((sub.season>0 && Number(sub.season)!==ctx.season) || (sub.episode>0 && Number(sub.episode)!==ctx.episode))) continue
        var name = cleanName(sub.subtitleFileName || sub.movieReleaseName || last.title)
        if (!name) continue
        hits.push({id:sub.url,name:name,group:last.title,lang:iso(sub.lang,name),format:fmt(name)||"srt",
            fps:Number(sub.fpsMilli || 0)/1000,season:ctx.season,episode:ctx.episode})
    }
    return {hits:hits}
}
function subtitleCat(ctx, last, body) {
    var base="https://www.subtitlecat.com/"
    if (!last) return {next:base+"index.php?search="+encodeURIComponent(ctx.query),stage:"search"}
    var queue=[], hits=[]
    if (last.stage==="search") {
        var re=/<a\s[^>]{0,300}?href=["']\/?(subs\/\d+\/[^"'<>]{1,420}\.html)["'][^>]{0,400}>([^<]{1,400})<\/a>/gi
        var m
        while (queue.length<25 && (m=re.exec(body))!==null) {
            var name=cleanName(m[2])
            if (!name || m[1].indexOf("..")!==-1) continue
            if (ctx.year && ctx.season<0) {
                var y=name.match(/\b((?:19|20)\d\d)\b/)
                if (y && Number(y[1])!==ctx.year) continue
            }
            if (ctx.episode>=0 && !ctx.batch) {
                var ep=/S(\d+)E(\d+)/i.exec(name)
                if (!ep || Number(ep[1])!==ctx.season || Number(ep[2])!==ctx.episode) continue
            }
            queue.push({url:base+m[1].replace(/&amp;/g,"&"),name:name,priority:/(?:^|[ ._-])(?:eng?|chs|cht|zho|zh)(?:$|[ ._-])/i.test(name)?1:0})
        }
        queue.sort(function(a,b){return b.priority-a.priority})
        queue=queue.slice(0,ctx.auto?1:2)
    } else {
        queue=last.queue
        // Only links to existing SRTs. Never trigger a translation job or fetch scripts.
        var anchors=body.match(/<a\s[^>]{1,950}>/gi)||[]
        for(var a of anchors) {
            var language=/\bid=["']download_([a-z]{2,3}(?:-[a-z]{2,4})?)["']/i.exec(a)
            var link=/\bhref=["']\/?(subs\/\d+\/[^"'<>]{1,500}\.srt)["']/i.exec(a)
            if(!language || !link || link[1].indexOf("..")!==-1)continue
            hits.push({id:base+link[1].replace(/&amp;/g,"&"),name:last.name,group:"社区译本",lang:iso(language[1],""),format:"srt"})
        }
    }
    if(!queue.length)return {hits:hits}
    var target=queue.shift()
    return {next:target.url,stage:"detail",queue:queue,name:target.name,hits:hits}
}
function subtitleStep(ctx, last, body) {
    if(ctx.source==="xunlei")return xunlei(ctx,last,body)
    if(ctx.source==="stremio")return stremio(ctx,last,body)
    if(ctx.source==="cat")return subtitleCat(ctx,last,body)
    return {error:"未支持的来源"}
}
