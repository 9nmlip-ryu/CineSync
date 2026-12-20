// The toolbar and the playback observer must derive exactly the same series key.
async function bookmarkKey(host,title){
  const bytes=new TextEncoder().encode(host+'|'+title.toLowerCase());
  return Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',bytes)),b=>b.toString(16).padStart(2,'0')).join('');
}
function libraryCall(data){
  return new Promise((resolve,reject)=>{
    const s=new WebSocket('ws://127.0.0.1:52522');
    const finish=r=>{clearTimeout(timer);s.close();r?resolve(r):reject(Error('请在桌面版启用影视库'))};
    const timer=setTimeout(()=>finish(),3000);
    s.onopen=()=>s.send(JSON.stringify(data));s.onerror=()=>finish();
    s.onmessage=e=>{try{finish(JSON.parse(e.data))}catch{finish()}};
  });
}

// Keep navigation parameters, never add player time or copy signed/login links
// into the library automatically. Manual and automatic saves share this policy.
function episodeAddress(href){
  if(typeof href!=='string'||href.length>8192)return '';
  let url;
  try{url=new URL(href);}catch{return '';}
  if(!/^https?:$/.test(url.protocol)||url.username||url.password)return '';
  const clean=params=>{
    for(const key of [...params.keys()]){
      if(/token|secret|password|passwd|credential|session|ticket|auth|signature|(?:api|pass|access)[_-]?key|^key$|^sig$|^code$|^pwd$/i.test(key))return false;
      if(!/^(?:p|part|id|vid|v|aid|bvid|cid|season|sid|nid|ji|ep|episode|episodeNumber|episode_number|episode_no)$/i.test(key)||
         !/^[\w-]{1,80}$/.test(params.get(key)))params.delete(key);
      else params.set(key,params.get(key));
    }
    return true;
  };
  if(!clean(url.searchParams))return '';
  if(url.hash){
    const hash=url.hash.slice(1);
    if(/^!?\//.test(hash)){
      const [path,query]=hash.split(/\?(.*)/s);
      const params=new URLSearchParams(query);
      if(!clean(params))return '';
      url.hash=path+(params.size?'?'+params:'');
    }else if(hash.includes('=')){
      const params=new URLSearchParams(hash);
      if(!clean(params))return '';
      url.hash=params.toString();
    }else if(!/^(?:ep(?:isode)?[-_]?|play[-_]?)?\d{1,5}$/i.test(hash))url.hash='';
  }
  return url.href;
}
const episodePattern=/(?:第\s*[零〇一二两三四五六七八九十百千\d]{1,7}\s*[话話集回期]|(?:\bS\d{1,2}[ ._-]*)?\b(?:Ep(?:isode)?|E)[ ._-]*\d{1,4}\b|\bS\d{1,2}E\d{1,4}\b|(?:\s[-–—]\s*|\[)\d{1,3}(?:v\d+)?(?=$|\]|\s|[-_]))/i;
function episodeLabel(value,numeric=false){
  const s=String(value||'').normalize('NFKC').trim().slice(0,300);
  if(numeric&&/^\d{1,4}$/.test(s))return '第'+s+'集';
  const part=s.match(episodePattern)?.[0]?.replace(/^[\s\[-]+/,'').replace(/v\d+$/i,'')||'';
  return /^\d+$/.test(part)?'第'+part+'集':part;
}
function episodeFromUrl(href){
  let u;
  try{u=new URL(href);}catch{return '';}
  for(const q of [u.searchParams,new URLSearchParams(u.hash.split('?')[1]||u.hash.slice(1))]){
    for(const key of ['episode','ep','episodeNumber','episode_number','episode_no','ji','nid']){
      const n=q.get(key);
      if(n&&/^\d{1,4}$/.test(n))return episodeLabel(n,true);
    }
  }
  for(const path of [u.pathname,u.hash.slice(1).split('?')[0]]){
    const m=path.match(/(?:^|\/)(?:episodes?|ep)[\/_-]?(\d{1,4})(?:\.html?)?\/?$/i)||
      path.match(/\/(?:vodplay|play|dongmanplay|tvplay)\/[\w-]+[-_]\d+[-_](\d{1,4})(?:\.html?)?\/?$/i)||
      path.match(/\/(?:vodplay|play)\/(?:id\/)?[\w-]+\/(?:sid\/)?\d+\/(?:nid\/)?(\d{1,4})(?:\.html?)?\/?$/i);
    if(m)return episodeLabel(m[1],true);
  }
  return '';
}
function inferBookmark(page,tabTitle){
  const compact=x=>String(x||'').replace(/[０-９]/g,d=>String.fromCharCode(d.charCodeAt(0)-65248)).replace(/\s+/g,' ').trim().slice(0,300);
  const raw=compact(page.title||tabTitle);
  const tab=compact(tabTitle),heading=compact(page.heading);
  const bili=biliTitle(heading||raw,page.href);
  if(bili)return {...bili,episode:page.activePart||bili.episode};
  const explicit=episodeLabel(tab)||episodeLabel(heading)||episodeLabel(raw);
  const selected=episodeLabel(page.selected,true);
  const part=/^S\d/i.test(explicit)?explicit:selected||episodeLabel(page.episode,true)||explicit||episodeFromUrl(page.href);
  let title=compact(page.series||raw);
  if(!page.series&&heading&&(!title||/^(?:正在播放|在线播放|在线观看|播放页)?\s*(?:第.{1,6}[话話集回期]|[Ee][Pp]?\d+)?\s*(?:[-_|].*)?$/.test(title)))title=heading;
  const quoted=/《([^》]+)》/.exec(title);
  if(quoted)title=quoted[1];
  else {
    title=title.replace(/^(?:正在播放|在线观看|線上看|播放中|番剧|动漫|动画|电影|电视剧|纪录片)\s*[:：\-]\s*/,'')
      .replace(/^(?:正在播放|正在觀看|在线观看)\s*/,'')
      .replace(/^(?:【(?:新番|动漫|番剧|动画|电影|电视剧|纪录片|高清|中字|[0-9]+月新番)】|\[(?:1080p|4K|高清|中字)\])\s*/i,'');
    if(episodePattern.test(title))title=title.slice(0,title.search(episodePattern));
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

function biliTitle(raw,href){
  let u;
  try{u=new URL(href)}catch{return null}
  if(!/(^|\.)bilibili\.com$/i.test(u.hostname))return null;
  const source=u.pathname.match(/^\/video\/(BV[\w]+|av\d+)/i)?.[1];
  const quoted=raw.match(/【([^【】]{2,140})】/);
  if(!source||!quoted)return null;
  const digits='零一二三四五六七八九十';
  const sn=quoted[1].match(/第\s*([一二三四五六七八九十\d]+)\s*季/);
  const n=sn?.[1]||'1',a=n.split('十');
  const season=Number(n)||(a.length===2?(digits.indexOf(a[0])||1)*10+digits.indexOf(a[1]):digits.indexOf(n));
  return {source,season:Math.max(1,season),title:quoted[1].replace(/第\s*[一二三四五六七八九十\d]+\s*季/,'').trim(),
    quality:raw.match(/4K|2160p|1080p|720p/i)?.[0]||'',subtitles:raw.match(/简中|繁中|简日双语|繁日双语/)?.[0]||'',
    claimed:Number(raw.match(/全\s*(\d{1,4})\s*[集话話]/)?.[1]||0),raw:raw.slice(0,240),episode:'',basis:'投稿标题，分集待核对',category:'动画'};
}

async function syncParts(row,key,meta,check){
  if(row.parts!==1||!row.tracking||!meta?.parts?.length)return;
  const info=biliTitle(meta.heading||meta.title,meta.href);
  if(!info)return;
  const batch=crypto.randomUUID(),parts=meta.parts.slice(0,500),total=Math.ceil(parts.length/10);
  for(let i=0;i<total;i++){
    if(!await check())throw Error('页面已变化，分集未保存');
    const packet={op:'parts',v:1,batch,i,total,key,id:row.id,source:info.source,season:info.season,
      claimed:info.claimed,raw:info.raw,quality:info.quality,subtitles:info.subtitles,items:parts.slice(i*10,i*10+10)};
    if(new TextEncoder().encode(JSON.stringify(packet)).length>31000||!(await libraryCall(packet)).ok)
      throw Error('部分链接未通过核对，请刷新后重试');
  }
}
