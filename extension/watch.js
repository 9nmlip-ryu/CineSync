// Read metadata only on an explicit toolbar request or while video is playing.
// The player may be in a different origin. Only the top document supplies the
// series name, episode and watch address. A child sends a playback pulse only.
function watchMetadata(){
  const tag=name=>document.querySelector('meta[property="'+name+'"],meta[name="'+name+'"]')?.content?.slice(0,240)||'';
  const tags=[tag('video:tag'),tag('og:video:tag'),tag('genre'),tag('video:class')],types=[tag('og:type')];
  let series='',episode='',selected='';
  for(const n of [...document.querySelectorAll('script[type="application/ld+json"]')].slice(0,8)){
    try{
      if(n.textContent.length>160000)continue;
      const doc=JSON.parse(n.textContent);
      for(const x of [].concat(doc['@graph']||doc).slice(0,40)){
        tags.push(String(x.genre||'').slice(0,100));
        types.push(String(x['@type']||'').slice(0,40));
        const name=x.partOfSeries?.name||x.partOfTVSeries?.name;
        if(typeof name==='string'&&!series)series=name.slice(0,180);
        if(!episode&&/^\d{1,4}$/.test(String(x.episodeNumber)))episode=String(x.episodeNumber);
      }
    }catch{}
  }
  const selector=':is([class*="episode" i],[id*="episode" i],[class*="playlist" i],[id*="playlist" i],'+
    '[class*="play-list" i],[class*="anthology" i],[class*="playitem" i],[class*="play_list" i],.stui-content__playlist,.module-play-list) '+
    ':is(.active,.current,.selected,.on,[aria-current="true"],[aria-current="page"],[aria-selected="true"]),'+
    '[data-episode].active,[data-episode][aria-current="true"],[data-current-episode]';
  for(const el of [...document.querySelectorAll(selector)].slice(0,24)){
    if(!el.getClientRects().length)continue;
    const label=el.dataset.currentEpisode||el.dataset.episode||el.textContent.trim().slice(0,60);
    selected=episodeLabel(label,true);
    if(selected)break;
  }
  const heading=document.querySelector('h1,[itemprop="name"]')?.textContent?.trim().slice(0,180)||'';
  return {tags:tags.join(' ').slice(0,1500),types:types.join(' ').slice(0,500),keywords:tag('keywords'),
    ...collectParts(heading||document.title),series,episode,selected,heading,title:tag('og:title')||document.title.slice(0,250),site:tag('og:site_name'),href:location.href};
}

// Only use the current submission's real links. Never synthesize missing P URLs.
function collectParts(heading){
  const info=biliTitle(heading,location.href);
  if(!info)return {};
  const parts=[],seen=new Set();
  let activePart='',activeUrl='',selected=false;
  for(const el of document.querySelectorAll('.video-pod__list a[href],#multi_page a[href],.multi-page a[href],.video-section-list a[href],.anthology-list a[href]')){
    if(parts.length>=500||!el.getClientRects().length||el.closest('aside,.recommend,.ad-report,[hidden]'))continue;
    const url=episodeAddress(el.href);
    if(!url||url.length>1024)continue;
    const link=new URL(url);
    if(link.origin!==location.origin||link.pathname.split('/')[2]!==info.source)continue;
    const part=Number(link.searchParams.get('p'));
    if(!Number.isInteger(part)||part<1||part>9999||seen.has(part))continue;
    const label=(el.title||el.textContent).trim().slice(0,120);
    const extra=/预告|花絮|访谈|特典|\bPV\d*\b|trailer/i.test(label);
    const explicit=label.match(/第\s*(\d{1,4})\s*[集话話]|(?:^|\s)EP?(\d{1,4})\b/i);
    const number=Number(explicit?.[1]||explicit?.[2]||0);
    const candidate=Number(label.match(/^P\s*(\d{1,4})(?:\s|$)/i)?.[1]||0);
    const episode=number&&!extra?'S'+info.season+'E'+number:'';
    seen.add(part);parts.push({part,label,episode,url,extra,candidate:extra||episode?0:candidate});
    const highlighted=!!el.closest('.active,.on,.playing,[aria-current="true"]');
    if(highlighted||(!selected&&part===Number(new URL(location.href).searchParams.get('p')||1))){
      selected=highlighted;activePart=episode;activeUrl=url;
    }
  }
  return {parts,activePart,activeUrl};
}
function watchObserver(){
  let last=0,since=0,signature='',retryAt=0,inFlight=false;
  let previous=-1,continuous=0;
  return async function pulse(position){
    const now=performance.now();
    if(document.hidden||chrome.extension.inIncognitoContext||!/^https?:$/.test(location.protocol)||now-last<950)return;
    const gap=now-last;
    last=now;
    const item=inferBookmark(watchMetadata(),document.title);
    if(!item.episode||!item.title||/^(?:正在播放|在线观看|播放页|视频播放|播放|player|watch)$/i.test(item.title)){
      signature='';return;
    }
    const address=episodeAddress(location.href);
    if(!address){signature='';return;}
    const next=JSON.stringify([item.title,item.episode,address]);
    const pos=Number(position?.pos),delta=pos-previous;
    if(next!==signature||gap>3200||previous<0||!(delta>0&&delta<=gap/1000*3+.3))continuous=0;
    else continuous+=gap;
    previous=Number.isFinite(pos)?pos:-1;
    if(next!==signature||gap>3200){
      if(next!==signature)retryAt=0;
      signature=next;since=now;return;
    }
    // Wall-clock dwell filters previews and transient SPA labels. Playback
    // positions never leave the extension.
    if(inFlight||now-since<6000||now<retryAt||continuous<6000)return;
    inFlight=true;
    retryAt=now+30000;
    try{
      const result=await chrome.runtime.sendMessage({t:'episode',title:item.title,episode:item.episode,href:address});
      if(result?.done&&signature===next)retryAt=item.source?now+60000:Infinity;
    }catch{}finally{inFlight=false;}
  };
}
