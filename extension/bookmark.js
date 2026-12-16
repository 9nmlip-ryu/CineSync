// Only called by the toolbar popup. No cookies, media stream URLs or page HTML.
function inferBookmark(page,tabTitle){
  const compact=x=>String(x||'').replace(/\s+/g,' ').trim().slice(0,300);
  const raw=compact(page.title||tabTitle);
  let title=compact(page.series||raw);
  const ep=/(?:第\s*([零〇一二两三四五六七八九十百\d]+)\s*[话話集回]|\b(?:S\d{1,2}[ ._-]*)?(?:Ep(?:isode)?|E)[ ._-]*\d{1,4}\b|(?:\s[-–—]\s*|\[)(\d{1,3})(?:v\d+)?(?=$|\]|\s|[-_]))/i;
  const part=(raw.match(ep)||compact(tabTitle).match(ep))?.[0]?.replace(/^[\s\[-]+/,'')||'';
  const quoted=/《([^》]+)》/.exec(title);
  if(quoted)title=quoted[1];
  else {
    title=title.replace(/^(?:正在播放|在线观看|線上看|播放中|番剧|动漫|动画|电影|电视剧|纪录片)\s*[:：\-]\s*/,'')
      .replace(/^(?:正在播放|正在觀看|在线观看)\s*/,'')
      .replace(/^(?:【(?:新番|动漫|番剧|动画|电影|电视剧|纪录片|高清|中字|[0-9]+月新番)】|\[(?:1080p|4K|高清|中字)\])\s*/i,'');
    if(ep.test(title))title=title.slice(0,title.search(ep));
    if(page.site&&title.endsWith(page.site))title=title.slice(0,-page.site.length);
    title=title.replace(/\s*(?:[|｜_]| [-–—] )\s*[^|｜_]{1,45}$/,'')
      .replace(/(?:[ _\-|｜]*(?:高清在线|免费|全集|完整版|在线观看|在线播放|在线收看|播放页|线上看|線上看|高清|中字|1080[pP]|2160[pP]|4[Kk]|哔哩哔哩|bilibili|YouTube))+.*$/,'')
      .replace(/[【《\[（(]?\s*(?:高清|中字|1080p|4K|蓝光|无修)[】》\]）)]?$/i,'')
      .replace(/[\s:：\-_|｜—–（(【\[]+$/,'').trim();
  }
  let kind='',basis='';
  const hints=[[page.tags,'网页类型'],[raw,'页面标题'],[compact(tabTitle),'标签页标题'],[page.types,'网页结构'],[page.keywords,'网页关键词'],[page.site,'站点名称']];
  for(const [source,label] of hints){
    const matches=[
      [/纪录片|紀錄片|documentar(?:y|ies)/i,'纪录片'],
      [/番剧|番劇|新番|动漫|動漫|动画|動畫|アニメ|\banime\b|animation|国漫|日漫|卡通/i,'动画'],
      [/电视剧|電視劇|日剧|韩剧|美剧|英剧|国产剧|连续剧|陸劇|臺劇|TVSeries|TVEpisode|tv_show|(?:^|[. :])(?:video\.)?episode\b|\bdrama\b/i,'电视剧'],
      [/電影|电影|\bmovie\b|featurefilm/i,'电影']
    ].filter(([pattern])=>pattern.test(source||''));
    if(!matches.length||(matches.length>1&&label==='网页关键词'))continue;
    kind=matches[0][1];
    if(kind){basis=label;break;}
  }
  if(!kind&&part){kind=/[话話]/.test(part)?'动画':'电视剧';basis='集号推测，请确认';}
  return {title:(title||raw).slice(0,140),category:kind,basis:basis||'请确认分类',episode:part.slice(0,36)};
}
