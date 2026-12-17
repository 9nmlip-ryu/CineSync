function key(s) {
    return String(s||"").toLowerCase().replace(/[\s._·:：!！，,?？()（）【】\[\]'’\-—]/g,"")
}
function unique(list) {
    var out=[],seen={}
    for(var x of list)if(x&&!seen["#"+x]){seen["#"+x]=1;out.push(x)}
    return out
}
function parse(raw) {
    var t=raw.title.replace(/【/g,"[").replace(/】/g,"]").replace(/[_]/g," ").trim()
    var prefix=/^\[([^\]]{1,55})\]\s*/.exec(t)
    var team=raw.author||""
    if(prefix&&!/^\d{1,2}月|^\d{4}$|^(?:720|1080|2160)p/i.test(prefix[1])){
        team=prefix[1].trim();t=t.slice(prefix[0].length)
    }
    var year=/(?:^|[\s.(\[])(19\d\d|20[0-3]\d)(?=$|[\s.)\[\]])/.exec(t)
    var se=/\bS(\d{1,2})[. -]*E(\d{1,4})\b/i.exec(t)
    var season=/(?:\bS(?:eason)?[. -]*(\d{1,2})\b|第\s*([一二三四五六七八九十\d]{1,2})\s*季)/i.exec(t)
    var seasonText=season?(season[1]||season[2]):"1"
    var sn=se?+se[1]:Number(seasonText)||"〇一二三四五六七八九十".indexOf(seasonText)
    var range=/(?:^|[\s\[\-第])(?:E|EP)?(\d{1,3})\s*[-~～–至]\s*(?:E|EP)?(\d{1,3})(?!\d|[pP])/i.exec(t)
    var bulk=range||/全集|合集|合輯|合订|全\s*\d+\s*[集话話]|\b(?:batch|complete)\b/i.exec(t)
    var num=se||/第\s*(\d{1,4})\s*[集话話回]|(?:^|[\s.\[])(?:ep?|episode)[ .-]*(\d{1,4})(?!\d)|(?:\[| [–—-] )(\d{1,3})(?:v\d+)?(?=$|[\] .])|(?:\s)(\d{2,3})(?:v\d+)?(?=$|\s*[\[(])/i.exec(t)
    var ep=bulk?0:se?+se[2]:num?Number(num[1]||num[2]||num[3]||num[4]):0
    var q=/\b(?:2160[pi]?|4k|uhd|3840x2160)\b/i.test(t)?"4K":/1080|1920x/i.test(t)?"1080p":/720p|1280x/i.test(t)?"720p":/480p/i.test(t)?"480p":"画质未知"
    var ver=/remux/i.test(t)?"蓝光重封装":/(?:bdmv|bd50|bd25|原盘)/i.test(t)?"蓝光原盘":/blu[. -]?ray|bd(?:rip|[ .\]])/i.test(t)?"蓝光压制":/web[. -]?dl/i.test(t)?"WEB-DL":/webrip/i.test(t)?"WEBRip":/hdtv/i.test(t)?"HDTV":"其他版本"
    var sc=/简|簡|\b(?:chs|zh-hans|gb|gb2312|sc)\b/i.test(t),tc=/繁|\b(?:cht|zh-hant|big5|tc)\b/i.test(t)
    var sub=/中日|日中|简日|簡日|繁日|双语日/.test(t)?"中日双语":/中英|英中/.test(t)?"中英双语":sc&&tc?"简繁中":sc?"简中":tc?"繁中":/中字|中文/.test(t)?"中文":/无字|無字|raws?\b/i.test(t)?"无字幕":"字幕未知"
    var codec=/hevc|[xh][. ]?265/i.test(t)?"HEVC":/avc|[xh][. ]?264/i.test(t)?"AVC":/av1/i.test(t)?"AV1":""
    var tech=/(?:^|[. \[(\-])(?:[1248]k\b|(?:2160|1080|720|480)[pi]|[1-4]\d{3}x\d{3,4}|BD(?:Rip|MV|50|25)?\b|Blu[. -]?Ray|REMUX|WEB[.-]?(?:DL|Rip)|HEVC|[XH]\.?26[45]|UHD|HDR10?|HDTV|简体|簡體|繁體|简中|繁中|内封|内嵌|中日|CHS|CHT|全集|合集|合輯|全\d+集|complete|batch)/i.exec(t)
    var end=t.length
    for(var marker of [num,range,year,season,tech])if(marker&&marker.index>0)end=Math.min(end,marker.index)
    var title=t.slice(0,end).replace(/^\[?\d{1,2}月(?:新番|番)?\]?\s*/,"").replace(/\.(?:mkv|mp4|avi)$/i,"").replace(/[.]+/g," ")
    var primary=title.replace(/^\s*\[/,"").split(/[\[\]]/)[0].trim().replace(/^[\s(（\-]+|[\s(（\-]+$/g,"")
    var names=title.split(/[\[\]\/／|]/).map(function(x){return x.replace(/^[\s(（\-]+|[\s(（\-]+$/g,"").trim()}).filter(function(x){return x&&!/^\d+月/.test(x)})
    title=names.filter(function(s){return /[\u3400-\u9fff]/.test(s)})[0]||names[0]||t
    var category=/纪录片|紀錄片|documentary/i.test(t)?"纪录片":raw.category||""
    if(category!=="纪录片"&&/剧场版|劇場版|the movie/i.test(t))category="电影"
    var isSeries=!!(ep||bulk||season||category==="电视剧")
    if(!category)category=isSeries?"电视剧":"电影"
    if(category==="电影"&&ep){category="电视剧"}
    return {title:title,primary:primary||title,names:names,season:Math.max(1,sn),episode:ep,pack:!!bulk,series:isSeries,
        span:range?range[1]+"–"+range[2]+" 集":"",year:year?year[1]:"",category:category,
        sub:sub,quality:q,codec:codec,version:ver,team:team||"其他发布",raw:raw}
}
function group(rows,aliases,provider,query) {
    var byId={},results=[],years={}
    var parsed=rows.map(parse)
    var matches=provider&&provider.resolveTitles?provider.resolveTitles(parsed.map(function(r){
        return {title:r.primary,series:r.series,year:r.year}
    })):[]
    var known={}
    if(!matches.length)for(var set of aliases)for(var name of set)known["#"+key(name)]=set
    for(var i=0;i<parsed.length;i++){
        var row=parsed[i],match=matches[i]
        row.original=row.title
        if(match&&match.display){
            row.title=match.display
            row.providerId=match.providerId
            row.aliases=match.names
            row.lookup=match.lookup
            if(match.animated&&row.category==="电视剧")row.category="动画"
        }else for(var alias of row.names){
            var family=known["#"+key(alias)]
            if(!family)continue
            row.title=family.find(s=>/[\u3400-\u9fff]/.test(s)&&!/[ぁ-ヿ]/.test(s))||family[0]
            row.lookup=family[0]
            break
        }
        row.key="#"+(row.providerId?"@"+row.providerId:key(row.title))+(row.series?"/s":"/m")
        if(row.year)years[row.key]=years[row.key]&&years[row.key]!==row.year?"?":row.year
    }
    for(var r of parsed){
        var year=r.year||(years[r.key]==="?"?"":years[r.key])||""
        var id=r.key+(r.series?"":"/"+year)
        if(!byId[id]){
            var hash=0
            for(var j=0;j<id.length;j++)hash=(hash*31+id.charCodeAt(j))%65521
            byId[id]={id:id,title:r.title,original:r.original,category:r.category,year:year,series:r.series,hue:hash%8,rows:[],seasons:[],cover:"",banner:""}
            results.push(byId[id])
        }
        var w=byId[id]
        // A Chinese release title often carries its original title after a slash.
        // Use that title for matching, keeping the localized title on screen.
        if(!w.lookup)w.lookup=r.lookup||r.names.find(s=>/^[A-Za-z0-9]/.test(s)&&/[a-zA-Z]{3}/.test(s)&&!/^(?:v\d|vost|uncensored|unrated|multi|raw|web|bdrip|sub|hdtv|chs|cht|gb|big5|hevc|avc|1080|2160|720)/i.test(s))
        if(w.seasons.indexOf(r.season)<0)w.seasons.push(r.season)
        w.rows.push(r)
    }
    for(var item of results){
        item.seasons.sort(function(a,b){return a-b})
        item.relevant=0
        if(query&&provider&&provider.matchesTitle){
            var labels=item.rows[0].aliases||[item.title,item.original]
            if(provider.matchesTitle(item.title+" "+item.year,query,labels))item.relevant=2
            else if(provider.matchesTitle(item.rows.map(r=>r.raw.title).join(" "),query,labels))item.relevant=1
        }
    }
    return results.sort(function(a,b){return b.relevant-a.relevant||b.rows.length-a.rows.length||a.title.localeCompare(b.title)})
}
function groups(rows,field,q,sub){
    var table={},out=[]
    for(var r of rows){
        if((q&&r.quality!==q)||(sub&&r.sub!==sub))continue
        var label=r[field],k="#"+label
        if(!table[k]){table[k]={name:label,items:[],episodes:[],total:0};out.push(table[k])}
        var g=table[k]
        g.items.push(r);g.total++
        if(g.episodes.indexOf(r.episode)<0)g.episodes.push(r.episode)
    }
    for(var bucket of out){
        bucket.episodes.sort(function(a,b){return a-b})
        bucket.items.sort(function(a,b){return b.raw.seeds-a.raw.seeds})
        bucket.hint=unique(bucket.items.map(function(r){return field==="quality"?r.version:r.quality})).join(" / ")+" · "+unique(bucket.items.map(function(r){return r.sub})).join(" / ")
    }
    return out.sort(function(a,b){return b.total-a.total||b.items[0].raw.seeds-a.items[0].raw.seeds})
}
