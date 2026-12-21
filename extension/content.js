(()=>{
  const main=window===top;
  const observe=main?watchObserver():null;
  if(main)chrome.runtime.onMessage.addListener((m,sender,reply)=>{
    if(sender.id!==chrome.runtime.id||sender.tab)return;
    if(m?.op==='hasVideo')reply(!!vid||Date.now()-frameSeen<5000);
    if(m?.op==='bookmarkMeta')reply(watchMetadata());
    if(m?.op==='watchCheck'&&!document.hidden)reply({...inferBookmark(watchMetadata(),document.title),href:episodeAddress(location.href)});
  });
  let port,bound=false,desktop=false,vid=null,connected=false,corner,button,box,refresh,open=false;
  let lastId='',lastPage='',lastUser=0,expected={},lastEvent='',timer,calib=false;
  let base=1,tuning=0,releaseTimer,ac=null,track=null,attempt=0,bufferStart=0,ad=false,rateRefused=0;
  let binding=0;
  function post(m){if(connected)try{port.postMessage({...m,binding});}catch{}}
  function connect(){
    if(!chrome.runtime?.id)return;
    port=chrome.runtime.connect({name:'cinesync'});connected=true;
    port.onMessage.addListener(command);
    port.onDisconnect.addListener(()=>{connected=false;unbind();setTimeout(connect,2200);});
  }
  let indicator,roomOnline=false;
  function panel(){
    if(!main||corner)return;
    const size=40,margin=10;
    let drag=null,skipClick=false,pos=null,placed=false,refreshTimer;
    corner=document.createElement('div');
    corner.style.cssText='all:initial;position:fixed;z-index:2147483647;display:block;width:40px;height:40px;isolation:isolate';
    const sh=corner.attachShadow({mode:'closed'});
    const css=document.createElement('style');
    css.textContent=`
      button#dock{position:relative;display:grid;place-items:center;border:0;padding:0;width:40px;height:40px;
        user-select:none;touch-action:none;cursor:grab;background:none;outline-offset:4px;border-radius:13px}
      #dock img{width:40px;height:40px;display:block;border-radius:12px;pointer-events:none;
        box-shadow:0 3px 14px #0005;opacity:.38;transition:opacity .35s ease .5s,transform .17s ease}
      #dock:hover img,#dock:focus-visible img,#dock[aria-expanded=true] img,#dock.moving img{opacity:1;transition-delay:0s}
      #dock.moving{cursor:grabbing}#dock.moving img{transform:scale(1.06)}
      #dock i{position:absolute;right:-2px;top:-2px;display:block;box-sizing:border-box;width:13px;height:13px;
        background:#5fd69a;border:2px solid #161920;border-radius:50%;box-shadow:0 0 9px #62f79777;pointer-events:none}
      #dock i[hidden],#popover[hidden]{display:none}
      #popover{position:fixed;max-width:calc(100vw - 20px);border-radius:16px;
        box-shadow:0 8px 36px #0006;overflow:hidden;animation:reveal .15s ease-out}
      #popover section{max-width:calc(100vw - 20px);max-height:min(565px,calc(100vh - 20px))}
      @keyframes reveal{from{opacity:0;transform:translateY(4px)}to{opacity:1;transform:none}}
      @media(prefers-reduced-motion:reduce){#popover,#dock img{transition:none;animation:none}}`;
    button=document.createElement('button');
    button.id='dock';button.type='button';button.setAttribute('aria-expanded','false');
    button.setAttribute('aria-controls','popover');
    const mark=document.createElement('img');
    mark.alt='';mark.draggable=false;mark.src=chrome.runtime.getURL('icon48.png');
    indicator=document.createElement('i');
    button.append(mark,indicator);
    box=document.createElement('div');box.id='popover';box.hidden=true;
    sh.append(css,box,button);
    document.documentElement.append(corner);
    light(roomOnline);
    const clamp=(v,hi)=>Math.max(margin,Math.min(v,hi-margin));
    function position(x,y){
      const w=innerWidth,h=innerHeight;
      const left=clamp(x,w-size),top=clamp(y,h-size);
      corner.style.left=Math.round(left)+'px';corner.style.top=Math.round(top)+'px';
      return {x:left,y:top};
    }
    function layout(){
      const {x,y}=position(pos?pos.x*(innerWidth-size):innerWidth-size-18,
        pos?pos.y*(innerHeight-size):innerHeight-size-80);
      if(!open)return;
      const w=box.offsetWidth,h=box.offsetHeight;
      let left=x-w-10,top=y+size-h;
      if(left<margin){
        if(x+size+10+w<=innerWidth-margin)left=x+size+10;
        else{
          left=x+size-w;
          top=y>=h+margin+10?y-h-10:y+size+10;
        }
      }
      box.style.left=Math.round(clamp(left,innerWidth-w))+'px';
      box.style.top=Math.round(clamp(top,innerHeight-h))+'px';
    }
    function toggle(show){
      clearInterval(refreshTimer);
      open=show;box.hidden=!open;
      button.setAttribute('aria-expanded',String(open));
      light(roomOnline);
      if(!open)refresh?.reset();
      if(open){
        if(!refresh)refresh=cinePanel(box,null,document.title);
        else refresh();
        refreshTimer=setInterval(refresh,1600);
        layout();
      }
    }
    function save(point){
      placed=true;
      pos={x:point.x/Math.max(1,innerWidth-size),y:point.y/Math.max(1,innerHeight-size)};
      chrome.runtime.sendMessage({t:'ui',op:'dockSave',pos}).catch(()=>{});
    }
    layout();
    chrome.runtime.sendMessage({t:'ui',op:'dockRead'}).then(r=>{
      if(!placed&&!drag&&r?.pos){pos=r.pos;layout();}
    }).catch(()=>{});
    addEventListener('resize',layout);
    new ResizeObserver(()=>{if(open&&!drag)layout();}).observe(box);
    button.onpointerdown=e=>{
      if(!e.isPrimary||e.button!==0)return;
      skipClick=false;
      const r=button.getBoundingClientRect();
      drag={id:e.pointerId,x:e.clientX,y:e.clientY,dx:e.clientX-r.left,dy:e.clientY-r.top};
      button.setPointerCapture(e.pointerId);
    };
    button.onpointermove=e=>{
      if(!drag||drag.id!==e.pointerId)return;
      if(!skipClick&&Math.hypot(e.clientX-drag.x,e.clientY-drag.y)<5)return;
      skipClick=true;button.classList.add('moving');
      if(open)toggle(false);
      drag.point=position(e.clientX-drag.dx,e.clientY-drag.dy);
    };
    button.onpointerup=button.onpointercancel=button.onlostpointercapture=e=>{
      if(!drag||drag.id!==e.pointerId)return;
      if(drag.point)save(drag.point);
      drag=null;button.classList.remove('moving');
    };
    button.onclick=e=>{
      if(skipClick&&e.detail){skipClick=false;return;}
      toggle(!open);
    };
    document.addEventListener('pointerdown',e=>{if(open&&!e.composedPath().includes(corner))toggle(false);},true);
    document.addEventListener('keydown',e=>{if(open&&e.key==='Escape')toggle(false);},true);
    for(const k of ['keydown','keyup','keypress','pointerdown','pointermove','pointerup','click','dblclick','wheel'])
      sh.addEventListener(k,e=>e.stopPropagation());
  }
  function light(on){
    roomOnline=!!on;
    if(!indicator)return;
    indicator.hidden=!roomOnline;
    button.title='CineSync · '+(roomOnline?'已连接':'未连接')+' · 可拖动';
    button.ariaLabel=(open?'收起':'展开')+' CineSync，'+(roomOnline?'已连接':'未连接');
  }
  function stopSample(){
    attempt=0;track?.stop();track=null;ac?.close().catch(()=>{});ac=null;
  }
  async function sample(v){
    if(!desktop||!bound||!v.captureStream||v.paused||ad||v.readyState<3||ac&&track?.readyState==='live'||Date.now()<attempt)return;
    stopSample();attempt=Date.now()+12000;
    let context;
    try{
      const stream=v.captureStream();
      stream.getVideoTracks().forEach(t=>t.stop());
      track=stream.getAudioTracks()[0];
      if(!track)return;
      context=ac=new AudioContext({sampleRate:8000});
      await context.audioWorklet.addModule(chrome.runtime.getURL('sampler.js'));
      if(ac!==context)return;
      const node=new AudioWorkletNode(ac,'cine-sampler');
      node.port.onmessage=({data})=>{
        if(context!==ac||!desktop||!bound||ad||v.paused||v.seeking||v.playbackRate!==1)return;
        const pcm=btoa(String.fromCharCode(...new Uint8Array(data.buffer)));
        post({t:'audio',pcm,sr:context.sampleRate,pos:v.currentTime-data.length/context.sampleRate});
      };
      ac.createMediaStreamSource(new MediaStream([track])).connect(node);node.connect(ac.destination);
      await ac.resume();
    }catch{if(context===ac){stopSample();attempt=Date.now()+30000;}}
  }
  function unbind(){
    stopSample();restore();bound=desktop=calib=false;lastId=lastPage='';light(false);
    clearTimeout(timer);lastEvent='';expected={};
  }
  function restore(){
    clearTimeout(releaseTimer);
    if(tuning&&vid&&Math.abs(vid.playbackRate-tuning)<.001){expected.rate=base;vid.playbackRate=base;}
    tuning=0;
  }
  function setRate(rate){
    if(rate>=.1&&rate<=16){
      expected.rate=rate;
      try{vid.playbackRate=rate;}catch{}
    }
  }
  function command(m){
    if(m.t==='watchPulse'&&main){observe({pos:m.pos,dur:m.dur});return;}
    if(m.t==='frameVideo'&&main){frameSeen=Date.now();return;}
    if(m.t==='light'){light(bound && (m.online??m.state==='ok'));return;}
    if(m.t!=='cmd')return;
    if(m.op==='bound'){
      if(binding!==m.binding){
        stopSample();restore();clearTimeout(timer);lastUser=0;lastEvent='';expected={};bufferStart=0;
        binding=m.binding;
      }
      bound=true;desktop=!!m.desktop;lastId=lastPage='';scan();return;
    }
    if(m.op==='unbound'||m.op==='offline'){unbind();return;}
    if(m.op==='calib'){calib=!!m.value;return;}
    const v=vid;
    if(!v||!bound||ad)return;
    if(m.op==='localVolume'){
      if(desktop&&Number.isInteger(m.value)&&m.value>=0&&m.value<=100){
        v.volume=m.value/100;
        if(m.value>0&&v.muted)v.muted=false;
      }
      return;
    }
    const sync=m.op==='sync',s=m.value;
    const pos=sync?s.pos:m.op==='seek'?s:null;
    const play=sync?s.playing:m.op==='play'?true:m.op==='pause'?false:null;
    const diff=Number.isFinite(pos)?pos-v.currentTime:0;
    if(sync){
      const rate=Number.isFinite(s.rate)&&s.rate>=.1&&s.rate<=16?s.rate:1;
      if(base!==rate){restore();base=rate;setRate(base);}
      // Catch up on small drift by speed, in proportion to the error and for as
      // long as the error should take to close; the next sync re-plans. Seeking
      // makes many streaming players rebuffer. Pages that keep resetting the
      // speed fall back to the seek below.
      if(!s.force&&play&&(v.seeking||v.readyState<3||isAd())){restore();return;}
      if(!s.force&&play&&!v.paused&&Math.abs(diff)<.8&&rateRefused<2){
        if(Math.abs(diff)<.04){restore();return;}
        const step=Math.max(-.05,Math.min(.05,diff*.5));
        tuning=base*(1+step);setRate(tuning);
        clearTimeout(releaseTimer);releaseTimer=setTimeout(restore,Math.min(2500,diff/(base*step)*1000));return;
      }
      if(tuning&&(s.force||!play||Math.abs(diff)<.10))restore();
    }
    if(Number.isFinite(pos)&&(!sync||Math.abs(diff)>(s.force?.10:.30))){
      restore();expected.seek=pos;
      try{v.currentTime=Math.max(0,pos);}catch{}
    }
    if(play!==null&&v.paused===play){
      expected.play=play;
      if(play){
        const epoch=binding,identity=lastId;
        v.play().catch(()=>{
          if(!bound||epoch!==binding||identity!==lastId||vid!==v||expected.play!==true)return;
          delete expected.play;post({t:'failed'});
        });
      }
      else v.pause();
    }
  }
  function event(e){
    if(e.target!==vid||!bound||ad)return;
    const user=Date.now()-lastUser<1500;
    const v=vid;
    let op=e.type;
    if(op==='ratechange'){
      if(Math.abs(v.playbackRate-expected.rate)<.001)return;
      if(tuning&&!user)rateRefused++;
      tuning=0;base=v.playbackRate;
    }else if(op==='seeked'){
      if(Math.abs(v.currentTime-expected.seek)<.35){delete expected.seek;return;}
      delete expected.seek;
    }else{
      if(expected.play===!v.paused){delete expected.play;return;}
      delete expected.play;
    }
    if(!user&&op!=='seeked'&&op!=='ratechange')return;
    if(!user&&performance.now()<1500)return;
    lastEvent=op;clearTimeout(timer);
    timer=setTimeout(()=>{if(bound&&vid===v)report();},100);
  }
  for(const name of ['click','pointerdown','pointerup','keydown','touchend'])
    document.addEventListener(name,()=>{lastUser=Date.now();if(ac?.state==='suspended')ac.resume().catch(()=>{});},true);
  const videoEvents=['play','pause','seeked','ratechange'];
  let lastPulse=0,frameSeen=0,lastFrameNotice=0;
  function isAd(){
    return !!document.querySelector('#movie_player.ad-showing,.html5-video-player.ad-interrupting,.bpx-player-container.bpx-state-ad,.bilibili-player-video-wrap.bilibili-player-video-ad,.vjs-ad-playing,.jw-flag-ads,.dplayer-ad-playing')||
      !!vid?.closest('[data-ad-slot],.video-ad,.ad-player,.preroll');
  }
  function onTimeUpdate(e){
    const v=e.target,now=Date.now();
    if(v!==vid||v.paused||v.ended||v.seeking||v.readyState<2||document.hidden||v.loop&&v.muted||
       chrome.extension.inIncognitoContext||now-lastPulse<1100||isAd())return;
    const box=v.getBoundingClientRect();
    if(box.width<180||box.height<90||box.bottom<=0||box.right<=0||box.top>=innerHeight||box.left>=innerWidth||
       getComputedStyle(v).visibility==='hidden')return;
    lastPulse=now;
    const progress={pos:v.currentTime,dur:v.duration};
    if(main)observe(progress);else post({t:'watchPulse',...progress});
  }
  function identity(){
    const m=movie(location.href);
    if(m)return m;
    return {id:'local',url:''};
  }
  function report(){
    const v=vid;if(!v||!bound||!Number.isFinite(v.currentTime))return;
    const i=identity(),now=Date.now();
    const advert=isAd();
    if(advert!==ad){restore();ad=advert;lastEvent='';}
    if(v.readyState<3&&!v.paused&&!v.seeking&&!v.ended){if(!bufferStart)bufferStart=now;}
    else bufferStart=0;
    const buffering=!!bufferStart&&now-bufferStart>700;
    if(buffering&&tuning)restore();
    const action=!v.seeking&&!ad&&!buffering&&now-lastUser<2400?lastEvent:'';
    post({t:'state',pos:v.currentTime,dur:Number.isFinite(v.duration)?v.duration:0,playing:!v.paused&&!v.ended,
      ...(desktop?{localVolume:v.muted?0:Math.round(v.volume*100)}:{}),
      rate:tuning?base:v.playbackRate,buffering,ad,seeking:v.seeking,action,user:!!action,
      pageId:i.id,url:i.url,title:document.title.slice(0,160),size:videoScore(v)});
    if(!v.seeking)lastEvent='';
    if(desktop)sample(v);
  }
  let roots=[],nextRoots=0;
  function videoScore(v){
    const area=v.clientWidth*v.clientHeight;
    return area*(v.paused?1:1.4)*(v.muted&&v.loop ? 0.1 : 1);
  }
  function mainVideo(){
    // Traverse open shadow trees sparingly. Ordinary pages need no full DOM
    // traversal on each playback tick.
    if(Date.now()>=nextRoots){
      nextRoots=Date.now()+(bound?3000:10000);
      roots=[document];
      let budget=6000;
      for(const root of roots){
        const walk=document.createTreeWalker(root,NodeFilter.SHOW_ELEMENT);
        while(budget>0&&walk.nextNode()){
          budget--;
          if(walk.currentNode.shadowRoot)roots.push(walk.currentNode.shadowRoot);
        }
      }
    }
    let best=null,score=-1;
    for(const root of roots)for(const v of root.querySelectorAll('video')){
      if(!v.isConnected)continue;
      const weight=videoScore(v);
      if(weight>score){best=v;score=weight;}
    }
    return best;
  }
  function scan(){
    const i=identity();
    const choice=mainVideo();
    if(choice!==vid){
      if(vid&&bound)post({t:'gone'});
      for(const k of videoEvents)vid?.removeEventListener(k,event);
      vid?.removeEventListener('timeupdate',onTimeUpdate);
      restore();stopSample();vid=choice;ad=false;expected={};lastEvent='';base=vid?.playbackRate||1;rateRefused=0;
      for(const k of videoEvents)vid?.addEventListener(k,event);
      vid?.addEventListener('timeupdate',onTimeUpdate);
    }
    if(main){
      const show=vid||bound||movie(location.href)||Date.now()-frameSeen<5000;
      if(show)panel();
      if(corner)corner.style.display=document.fullscreenElement||!show?'none':'block';
    }else if(vid&&vid.clientWidth>=180&&vid.clientHeight>=90&&Date.now()-lastFrameNotice>2500){
      lastFrameNotice=Date.now();post({t:'frameVideo'});
    }
    if(!bound)return;
    if(main&&(lastId!==i.id||lastPage!==document.title)){
      if(i.id!==lastId){stopSample();lastEvent='';}
      lastId=i.id;lastPage=document.title;
      post({t:'page',pageId:i.id,url:i.url,title:lastPage.slice(0,160)});
    }
    report();
  }
  // A bound tab follows its video closely. Elsewhere a slower scan still notices
  // new players, at a fraction of the cost on every page and frame.
  function loop(){scan();setTimeout(loop,bound?300:document.hidden?2500:1000);}
  document.addEventListener('fullscreenchange',()=>{if(corner)scan();});
  connect();loop();
  if(main && location.pathname==='/join' && /^#[a-f0-9]{32}\.[a-f0-9]{32}$/.test(location.hash)){
    const note=document.querySelector('#note'), info=document.querySelector('#info');
    if(!note||!info)return;
    const invite=location.href;
    const ui=op=>chrome.runtime.sendMessage({t:'ui',op,link:invite,title:'CineSync 邀请'});
    async function enter(){
      const t=await chrome.runtime.sendMessage({t:'ui',op:'trusted',origin:location.origin});
      if(!t?.trusted){
        note.textContent='这台同步服务器还没有在扩展中确认：'+location.origin;
        info.textContent='请点击浏览器工具栏的 CineSync 图标，在「同步服务器」里确认后刷新本页。';
        return;
      }
      note.textContent='正在加入房间…';
      await new Promise(r=>setTimeout(r,450));
      const s=await ui('status');
      if(s.active||s.inRoom){
        if(s.link!==invite){note.textContent='已在其他房间，请先退出原房间。';return;}
        await ui(s.active?'rebind':'bind');
      }else{
        const res=await chrome.runtime.sendMessage({t:'ui',op:'join',name:s.name,link:invite,title:'CineSync 邀请'});
        if(!res.ok){note.textContent=res.text;return;}
      }
      for(let i=0;i<36;i++){
        await new Promise(r=>setTimeout(r,650));
        const r=await ui('status');
        if(r.error){note.textContent=r.error;return;}
        if(r.inRoom||r.active&&r.me){
          note.textContent=r.localRoom?'已加入房间，请自行打开同一集':'已加入房间，等待主控选择视频…';
          info.textContent=r.localRoom?'请在此标签页打开同一影片，或在其他视频页点击「绑定本页」。':'';
          if(r.localRoom)return;
        }else if(i>14&&!r.active){note.textContent='未能加入，请检查邀请链接或网络。';return;}
      }
    }
    enter().catch(()=>{note.textContent='扩展无法连接，请刷新重试。';});
  }
})();
