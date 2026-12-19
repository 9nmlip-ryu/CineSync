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
    series,episode,selected,heading,title:tag('og:title')||document.title.slice(0,250),site:tag('og:site_name'),href:location.href};
}

// Finished episodes of saved web entries: progress stays in the extension, the
// library only hears "episode N finished" (see background.js finishEpisode).
function watchProgress(){
  let key='',item=null,furthest=0,watched=0,duration=0,lastPos=-1,reported=false,askAt=0;
  function report(entry,next){
    reported=true;
    const active=item;
    chrome.runtime.sendMessage({t:'episodeDone',title:entry.item.title,episode:entry.item.episode,href:entry.href,
      furthest:entry.furthest,watched:entry.watched,duration:entry.duration,next}).catch(()=>null).then(r=>{if(!r?.done&&!next&&active===item)reported=false;});
  }
  return function(signature,entry,progress){
    if(signature!==key){
      // Moving on to the next episode counts the previous one at 70%.
      if(key&&item&&!reported&&duration>60&&furthest>=duration*.7&&watched>=duration*.5)
        report({item,href:item.href,furthest,watched,duration},true);
      key=signature;item=entry;furthest=0;watched=0;duration=0;lastPos=-1;reported=false;askAt=0;
    }
    const pos=Number(progress?.pos),dur=Number(progress?.dur);
    if(!Number.isFinite(pos)||!Number.isFinite(dur)||dur<=60||dur>6*3600||reported)return;
    const cross80=furthest<dur*.8&&pos>=dur*.8;
    duration=dur;
    const step=pos-lastPos;
    // Only continuous playback counts; a seek moves the cursor without adding time.
    if(lastPos>=0&&step>0&&step<=5){watched+=step;furthest=Math.max(furthest,pos);}
    lastPos=pos;
    const now=performance.now();
    if(furthest>=dur*.5&&watched>=dur*.4&&(now>=askAt||cross80)){askAt=now+30000;report({item,href:item.href,furthest,watched,duration},false);}
  };
}
function watchObserver(){
  let last=0,since=0,signature='',retryAt=0,inFlight=false;
  const progress=watchProgress();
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
    progress(next,{title:item.title,episode:item.episode,href:address},position);
    if(next!==signature||gap>3200){
      if(next!==signature)retryAt=0;
      signature=next;since=now;return;
    }
    // Wall-clock dwell filters previews and transient SPA labels. Playback
    // positions never leave the extension.
    if(inFlight||now-since<6000||now<retryAt)return;
    inFlight=true;
    retryAt=now+30000;
    try{
      const result=await chrome.runtime.sendMessage({t:'episode',title:item.title,episode:item.episode,href:address});
      if(result?.done&&signature===next)retryAt=Infinity;
    }catch{}finally{inFlight=false;}
  };
}
