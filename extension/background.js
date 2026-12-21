importScripts('video-id.js','server.js','bookmark.js','local-update.js');
let joiningNow=false;
const ports=new Map(), requests=new Map();
let mode=null,bound=null,desktop=null,ds={},active=null,ws=null,room=null,me=null,lastError='',rtt=0,delta=0;
let serial=0,page=null,local=null,lastSend=0,lastNav='',lastNavAt=0,lastHold='',pending=0,lastMsg=0;
// Content ports outlive SPA navigation. Never stamp an old child sample with
// the current watch page's identity. A new binding requires a fresh report.
let mainEpoch=1,childEpoch=1;
const retiredFrames=new WeakSet();
function frameEpoch(key){return key===bound+':0'?mainEpoch:childEpoch;}
function announce(key,p){
  if(!key.startsWith(bound+':')||retiredFrames.has(p))return;
  try{p.postMessage({t:'cmd',op:'bound',desktop:mode==='desktop',binding:frameEpoch(key)});}catch{}
}
function invalidatePage(replaced=false){
  clearFrame(local?.tab);
  if(replaced)for(const [key,p] of ports){
    if(key.startsWith(bound+':')&&key!==bound+':0')retiredFrames.add(p);
  }
  ++mainEpoch;++childEpoch;
  page=null;lastHold='';lastSend=pending=0;
}
// Recent [round trip, server clock offset] pairs. The fastest one gives the offset.
let clock=[];
// Half the leader's round trip: its positions reach the server this much late.
let leadLag=0;
let manualRequested=0;
const random=()=>crypto.randomUUID().replaceAll('-','');
// ---- 可信同步服务器与建房码（建房码用不可导出的 AES-GCM 密钥加密后保存）
let trusted=[],lastUntrusted='',vaultKey=null;
const b64=buf=>btoa(String.fromCharCode(...new Uint8Array(buf)));
const unb64=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0));
async function cryptoKey(){
  if(vaultKey)return vaultKey;
  const make=()=>crypto.subtle.generateKey({name:'AES-GCM',length:256},false,['encrypt','decrypt']);
  if(typeof indexedDB==='undefined')return vaultKey=await make();
  const db=await new Promise((ok,bad)=>{const r=indexedDB.open('cinesync',1);
    r.onupgradeneeded=()=>r.result.createObjectStore('keys');r.onsuccess=()=>ok(r.result);r.onerror=()=>bad(r.error);});
  let key=await new Promise((ok,bad)=>{const q=db.transaction('keys').objectStore('keys').get('codes');q.onsuccess=()=>ok(q.result);q.onerror=()=>bad(q.error);});
  if(!key){
    key=await make();
    await new Promise((ok,bad)=>{const t=db.transaction('keys','readwrite');t.objectStore('keys').put(key,'codes');t.oncomplete=ok;t.onerror=()=>bad(t.error);});
  }
  return vaultKey=key;
}
async function seal(text){
  const iv=crypto.getRandomValues(new Uint8Array(12));
  return {iv:b64(iv),data:b64(await crypto.subtle.encrypt({name:'AES-GCM',iv},await cryptoKey(),new TextEncoder().encode(text)))};
}
async function unseal(box){
  try{return new TextDecoder().decode(await crypto.subtle.decrypt({name:'AES-GCM',iv:unb64(box.iv)},await cryptoKey(),unb64(box.data)));}
  catch{return '';}
}
async function loadServers(){
  const {servers=[]}=await prefs.get('servers');
  trusted=Array.isArray(servers)?servers.filter(x=>x&&normalOrigin(x.origin)===x.origin&&x.origin!==DEFAULT_SERVER):[];
}
const saveServers=()=>prefs.set({servers:trusted});
const isTrusted=origin=>origin===DEFAULT_SERVER||trusted.some(x=>x.origin===origin);
const serverList=()=>[{origin:DEFAULT_SERVER,title:'Cloudflare',builtin:true},
  ...trusted.map(x=>({origin:x.origin,title:x.title,needsCode:!!x.needsCode,hasCode:!!x.code}))];
const prefs=chrome.storage.local;
const session=chrome.storage.session;
const online=s=>s?.readyState===1;
const send=(sock,m)=>{if(!online(sock))return false;sock.send(JSON.stringify(m));return true;};
function tabPost(id,m){
  for(const [k,p] of ports) if(k.startsWith(id+':'))try{p.postMessage(m);}catch{}
}
function ready(){
  return !!(mode==='cloud' ? room && online(ws) && me : online(desktop)&&ds.connected && ds.source==='browser');
}
let badgeKey="";
function paint(){
  const connected=ready();
  const good=connected && bound!=null && !!local && Date.now()-local.rx<4000 &&
    (mode!=='cloud'||(room?.page?.id===local.pageId||room?.page?.id==="local")&&room?.state&&!room.waiting) && !local.ad&&!local.buffering;
  const state=good?'ok':bound!=null?(lastError?'err':'wait'):'off';
  const key=bound+':'+state+':'+connected;
  if(key===badgeKey)return;
  badgeKey=key;
  if(bound!=null){
    chrome.action.setBadgeText({tabId:bound,text:'●'}).catch(()=>{});
    chrome.action.setBadgeBackgroundColor({tabId:bound,color:good?'#228356':lastError?'#D45353':'#DC8A2E'}).catch(()=>{});
    tabPost(bound,{t:'light',state,online:connected});
  }
}
function bind(id){
  invalidatePage();
  if(bound!==id){
    if(bound!=null){
      tabPost(bound,{t:'cmd',op:'unbound'});
      chrome.action.setBadgeText({tabId:bound,text:''}).catch(()=>{});
    }
    bound=id; local=page=null;lastHold='';lastNav='';lastSend=manualRequested=0;
    session.set({bound:id});
  }
  if(id!=null)for(const [key,p] of ports)announce(key,p);
  paint();
}
function navigate(url,force=false){
  let u;try{u=new URL(url);}catch{return;}
  if(!['https:','http:'].includes(u.protocol)||u.username||u.password)return;
  const watch=movie(url);
  if(!watch)return;
  url=watch.url;
  if(bound==null)return;
  if(!force && lastNav===url&&Date.now()-lastNavAt<5500)return;
  lastNav=url;lastNavAt=Date.now();invalidatePage();
  const epoch=mainEpoch;
  chrome.tabs.update(bound,{url}).catch(()=>{
    if(epoch!==mainEpoch)return;
    lastError='无法跳转，请重新绑定网页';
    for(const [key,p] of ports)announce(key,p);
    paint();
  });
}
function statusDesktop(r){
  ds=r;
  if(mode==='cloud')return;
  // A restored worker may still remember a tab from a previous desktop process.
  if(r.bound_tab===null&&mode==='desktop'){mode=null;bind(null);}
  if(r.bound_tab!=null && (bound!==+r.bound_tab || mode!=='desktop')){
    mode='desktop';bind(+r.bound_tab);
  }
  paint();
}
function desktopCall(m){
  return new Promise(resolve=>{
    const rid=++serial;
    if(!send(desktop,{...m,rid}))return resolve({ok:false,text:'桌面版未连接'});
    requests.set(rid,resolve);
    setTimeout(()=>{if(requests.delete(rid))resolve({ok:false,text:'桌面版响应超时'});},4500);
  });
}
function connectDesktop(){
  if(mode==='cloud'||desktop)return;
  const s=desktop=new WebSocket('ws://127.0.0.1:52521');
  s.onopen=()=>{send(s,{t:'ext_hello',bound,version:chrome.runtime.getManifest().version});send(s,{t:'status_req'});};
  s.onclose=()=>{
    if(s!==desktop)return;
    desktop=null;ds={};
    for(const resolve of requests.values())resolve({ok:false,text:'桌面版已断开，请重新确认建房方式'});
    requests.clear();
    if(mode==='desktop'){mode=null;lastError='';bind(null);}
    paint();
    // The periodic check below already reconnects, also while the panel is closed.
  };
  s.onmessage=e=>{
    if(s!==desktop||mode==='cloud')return;
    const m=JSON.parse(e.data);
    if(requests.has(m.rid)){requests.get(m.rid)(m);requests.delete(m.rid);}
    if(m.t==='status')statusDesktop(m);
    if(m.t==='bound'){mode=m.tab==null?null:'desktop';lastError='';bind(m.tab==null?null:+m.tab);}
    if(m.t==='open'&&bound==null&&movie(m.url)){
      chrome.tabs.create({url:movie(m.url).url}).then(t=>{mode='desktop';bind(t.id);send(s,{t:'ext_bound',tab:String(t.id)});});
    }
    if(m.t==='cmd'&&String(m.tab).split(':')[0]===String(bound)){
      if(m.op==='navigate')navigate(m.value);
      else ports.get(m.tab)?.postMessage(m);
    }
  };
}
// Discovery must wait for a CineSync reply, not just an open TCP socket.
async function findDesktop(){
  if(active||mode==='cloud')return false;
  if(!desktop)connectDesktop();
  const socket=desktop;
  for(let n=0;n<40&&socket===desktop&&!ds.ok;n++)
    await new Promise(resolve=>setTimeout(resolve,25));
  return socket===desktop&&online(socket)&&!!ds.ok;
}
function invite(link){
  let u;try{u=new URL(link);}catch{}
  if(!u || normalOrigin(u.origin)!==u.origin || u.pathname!=='/join'||u.username||u.password||u.search||
     !/^#[a-f0-9]{32}\.[a-f0-9]{32}$/.test(u.hash))throw Error('请粘贴完整的网页房间邀请链接');
  if(!isTrusted(u.origin)){
    lastUntrusted=u.origin;
    throw Error('邀请来自尚未确认的同步服务器 '+u.origin+'。请点击工具栏的 CineSync 图标，在「同步服务器」里确认后再加入');
  }
  return u;
}
function leaveCloud(error=''){
  const old=ws;
  send(old,{t:'leave'});ws=null;old?.close();
  room=me=active=mode=null;delta=rtt=pending=leadLag=0;clock=[];lastError=error;
  session.remove('cloud');bind(null);connectDesktop();
}
function pushPage(){
  if(!room||!me)return;
  if(!page){
    if(room.page?.url && me!==room.leader)navigate(room.page.url);
    return;
  }
  if(me===room.leader){
    if(room.page?.id===page.id){manualRequested=0;return;}
    if(page.id==='local'){
      if(!manualRequested)manualRequested=Date.now();
      send(ws,{t:'page',local:true});
    }else{
      manualRequested=0;
      send(ws,{t:'page',url:page.url});
    }
  }else if(room.page&&page.id!==room.page.id)navigate(room.page.url);
}
function safeRate(rate){return Number.isFinite(rate)&&rate>=.1&&rate<=16?rate:1;}
function apply(force=false){
  if(!room||!me||me===room.leader&&!force&&!room.waiting)return;
  const s=room.state;
  if(room.page?.url&&page?.id!==room.page.id){
    if(me!==room.leader)navigate(room.page.url);
    return;
  }
  if(!s||!room.page||!Number.isFinite(s.pos)||!local||(room.page.id!=='local'&&local.pageId!==room.page.id)||local.ad||local.buffering||local.seeking||pending>Date.now())return;
  const playing=!!s.playing&&!room.waiting,rate=safeRate(s.rate);
  const elapsed=playing&&Number.isFinite(s.at)?Math.max(0,Date.now()+delta-s.at)/1000+leadLag:0;
  const pos=s.pos+elapsed*rate;
  if(!Number.isFinite(pos))return;
  ports.get(local.tab)?.postMessage({t:'cmd',op:'sync',value:{...s,pos,playing,rate,force}});
}
function roomMessage(m){
  lastMsg=Date.now();
  if(m.t==='error')return leaveCloud(m.text);
  if(m.t==='welcome'){me=m.id;return;}
  if(m.t==='pong'){
    const dt=Date.now()-m.ts;rtt=Math.round(rtt?0.75*rtt+0.25*dt:dt);
    // NTP style: the fastest recent exchange is the least distorted by queueing.
    clock.push([dt,m.at-Date.now()+dt/2]);if(clock.length>8)clock.shift();
    delta=clock.reduce((a,b)=>b[0]<a[0]?b:a)[1];return;
  }
  if(m.t==='room'){
    const before=room;
    room=m;
    if(!before){if(!clock.length)delta=m.at-Date.now();lastError='';}
    if(!before||before.revision!==room.revision){lastHold='';lastSend=pending=0;}
    if(before?.leader!==room.leader)leadLag=0;
    if(me===room.leader&&before?.leader!==me&&before&&room.page?.url&&room.page.id!==page?.id)navigate(room.page.url);
    else pushPage();
    if(!before || before.waiting!==room.waiting || before.leader!==room.leader || before.all!==room.all || before.seq!==room.seq){
      pending=0;apply(true);
    }
    paint();
  }
  if((m.t==='state'||m.t==='hb')&&room&&m.rev===room.revision&&m.seq>=room.seq){
    room.state=m.state;room.seq=m.seq;
    if(m.t==='hb'&&m.from===room.leader&&Number.isFinite(m.rtt))leadLag=Math.min(Math.max(m.rtt,0),2)/2;
    if(m.from===me){pending=0;return;}
    apply(m.t==='state');
  }
}
let scheduled='',prepared='';
function runSchedule(){
  const plan=room?.schedule;
  if(!active||!plan||!room.page||!local||local.ad||local.buffering||room.waiting || room.page.id!=='local'&&local.pageId!==room.page.id)return;
  const key=active.token+':'+plan.utc+':'+plan.start;
  const left=plan.utc*1000-Date.now()-delta;
  if(scheduled===key||left>10000||left< -5000)return;
  if(left>0&&prepared===key)return;
  if(left>0)prepared=key;else scheduled=key;
  const value={pos:plan.start+Math.max(0,-left/1000),playing:left<=0,rate:1,force:true};
  ports.get(local.tab)?.postMessage({t:'cmd',op:'sync',value});
  if(me===room.leader)send(ws,{t:'state',rev:room.revision,pageId:room.page.id,action:'schedule',...value});
}
setInterval(runSchedule,100);
function connectCloud(){
  if(!active)return;
  const u=invite(active.link),[id,key]=u.hash.slice(1).split('.');
  const sock=ws=new WebSocket(u.origin.replace(/^http/,'ws')+'/ws/'+id+'?tz='+(-new Date().getTimezoneOffset())+'&n='+encodeURIComponent(active.name),
    ['cinesync',key,active.token]);
  lastMsg=Date.now();clock=[];
  // A few quick pings give the clock offset a minimum round trip to choose from.
  sock.onopen=()=>{for(const wait of [0,700,1600])setTimeout(()=>{if(sock===ws)send(sock,{t:'ping',ts:Date.now()});},wait);};
  sock.onmessage=e=>{if(sock===ws)roomMessage(JSON.parse(e.data));};
  sock.onclose=e=>{
    if(sock!==ws)return;
    room=me=null;paint();
    if([4001,4003].includes(e.code))return leaveCloud('房间已结束或会话已被替换');
    lastError='网络中断，正在重连';paint();
    setTimeout(()=>{if(sock===ws&&active)connectCloud();},2500);
  };
}
async function beginCloud(msg,id){
  function checkRoute(){
    if(online(desktop)&&msg.route!=='web')throw Error('已切换到桌面版，请重新点击');
    if(online(desktop)&&(bound!=null||ds.bound_tab!=null))throw Error('请先解除桌面版的网页绑定');
  }
  checkRoute();
  if(mode==='cloud')throw Error('请先退出当前房间');
  const name=(msg.name||'').trim().slice(0,20)||'朋友';
  let link=(msg.link||'').trim();
  const token=random();
  if(msg.op==='create'){
    const {pick}=await prefs.get('pick');
    const origin=isTrusted(msg.server)?msg.server:isTrusted(pick)?pick:DEFAULT_SERVER;
    const entry=trusted.find(x=>x.origin===origin);
    const headers={'X-Member':token};
    if(entry?.needsCode){
      const code=entry.code&&await unseal(entry.code);
      if(!code)throw Error('这台服务器需要建房码，请点击工具栏的 CineSync 图标，在「同步服务器」里填写');
      headers['X-Create-Code']=code;
    }
    let res;
    try{
      res=await fetch(origin+'/rooms',{method:'POST',headers,signal:AbortSignal.timeout(9000),redirect:'error'});
    }catch{throw Error('无法连接同步服务器，请检查网络');}
    if(!res.ok){
      const body=await res.json().catch(()=>({}));
      if(res.status===403&&entry){entry.code=null;await saveServers();}
      throw Error(res.status===429?'创建过于频繁，请稍后再试':String(body.error||'暂时无法创建房间').slice(0,60));
    }
    link=(await res.json()).link;
    if(typeof link!=='string'||!link.startsWith(origin+'/join#'))throw Error('服务器返回的邀请地址不一致');
  }
  invite(link);
  await prefs.set({name});
  if(active)throw Error('当前模式已变化，请重试');
  checkRoute();
  mode='cloud';lastError='';
  if(desktop){const old=desktop;desktop=null;old.close();}
  ds={};
  active={link,token,name,tab:id};await session.set({cloud:active});
  bind(id);connectCloud();
}
function clearFrame(key){
  if(!local||local.tab!==key)return;
  local=null;
  if(mode==='cloud'&&lastHold){
    lastHold='';send(ws,{t:'hold',reason:'',rev:room?.revision});
  }
  if(mode==='desktop')send(desktop,{t:'gone',tab:key});
  paint();
}
setInterval(()=>{if(local&&Date.now()-local.rx>6000)clearFrame(local.tab)},1000);
function fromPage(p,msg,tab,key){
  if(retiredFrames.has(p))return;
  if((msg.t==='watchPulse'||msg.t==='frameVideo')&&key!==tab+':0'){
    if(msg.t==='watchPulse'&&p.sender.tab.incognito)return;
    const pulse={t:msg.t};
    if(msg.t==='watchPulse'&&Number.isFinite(msg.pos))pulse.pos=msg.pos;
    ports.get(tab+':0')?.postMessage(pulse);
    return;
  }
  if(tab!==bound||msg.binding!==frameEpoch(key))return;
  if(msg.t==='audio'&&local?.tab!==key)return;
  if(msg.t==='page'){
    if(key!==bound+':0')return;
    const next=movie(msg.url)||{id:'local',url:''};
    if(next.id!==page?.id){
      clearFrame(local?.tab);lastHold='';lastSend=pending=0;lastNav='';
      ++childEpoch;
      for(const [k,child] of ports)if(k!==key)announce(k,child);
    }
    page=next;
    if(mode==='cloud'){
      if(page)pushPage();
      else if(room?.page&&me!==room.leader)navigate(room.page.url);
    }
  }
  if(msg.t==='state'){
    if(!page||!Number.isFinite(msg.pos))return;
    msg={...msg,rate:safeRate(msg.rate)};
    // Embedded players use their parent watch page for room identity.
    if(key!==tab+':0')msg={...msg,pageId:page.id,url:page.url};
    if(msg.pageId!==page.id)return;
    if(local&&local.tab!==key){
      if(local.size>=msg.size&&Date.now()-local.rx<1600)return;
      if(mode==='desktop')send(desktop,{t:'gone',tab:local.tab});
      local=null;
    }
    const initial=!local;local={...msg,tab:key,rx:Date.now()};
    if(mode==='cloud'&&room&&room.page&&(page?.id===room.page.id||room.page.id==="local"&&page)){
      const reason=msg.ad?'ad':msg.buffering&&msg.playing?'buffering':'';
      if(!reason&&me!==room.leader&&Date.now()-lastSend>2400){
        send(ws,{t:'presence',pos:msg.pos,rate:msg.rate,playing:msg.playing});
        lastSend=Date.now();
      }
      if(reason!==lastHold){lastHold=reason;send(ws,{t:'hold',reason,rev:room.revision});}
      if(!reason&&!room.waiting&&!msg.seeking){
        const lead=me===room.leader, user=msg.user&&!initial;
        if(user&&(!room.all&&!lead))apply(true);
        else if(user && room.state || lead&&Date.now()-lastSend>=900){
          if(user)pending=Date.now()+1800;
          lastSend=Date.now();
          send(ws,{t:user?'state':'hb',seq:room.seq,rev:room.revision,pageId:room.page.id,
            playing:msg.playing,rate:msg.rate,pos:msg.pos,action:msg.action,rtt:rtt/1000});
        }else if(initial)apply(true);
      }
    }
    paint();
  }
  if(msg.t==='failed'){lastError='浏览器阻止播放，请点击视频一次';paint();}
  if(msg.t==='gone'){clearFrame(key);return;}
  if(mode==='desktop'&&['state','page','gone','audio'].includes(msg.t))send(desktop,{...msg,tab:key});
}
const init=(async()=>{
  await prefs.setAccessLevel({accessLevel:'TRUSTED_CONTEXTS'});
  await prefs.remove('createKey');
  await loadServers();
  const old=await session.get(['bound','cloud']);
  if(old.bound!=null){
    try{await chrome.tabs.get(old.bound);bound=old.bound;}catch{await session.clear();}
  }
  if(old.cloud&&bound===old.cloud.tab){
    mode='cloud';active=old.cloud;
    if(phoneAlias(active.name)){active.name='朋友';await session.set({cloud:active});}
    connectCloud();
  }
  else {if(bound!=null)mode='desktop';connectDesktop();}
})();
// This is only a local version check. No website or WebSocket peer can
// supply a path, script, download URL or reload command.
const checkLocalUpdate = localUpdateChecker(() =>
  joiningNow || !!active || mode==='cloud' || bound!=null || !!ds.connected || requests.size>0);
init.then(checkLocalUpdate);
chrome.runtime.onStartup.addListener(()=>init.then(checkLocalUpdate));
setInterval(()=>init.then(checkLocalUpdate),30000);
chrome.runtime.onConnect.addListener(p=>{
  if(p.name!=='cinesync'||!p.sender?.tab)return;
  const tab=p.sender.tab.id,key=tab+':'+(p.sender.frameId||0);
  if(ports.has(key)&&bound===tab){
    if(key===bound+':0')invalidatePage(true);
    else clearFrame(key);
  }
  ports.set(key,p);
  init.then(()=>{
    if(ports.get(key)===p&&tab===bound){
      announce(key,p);
      badgeKey='';paint();
    }
  });
  p.onMessage.addListener(m=>{if(ports.get(key)===p)fromPage(p,m,tab,key)});
  p.onDisconnect.addListener(()=>{
    if(ports.get(key)!==p)return;
    ports.delete(key);
    if(bound!==tab)return;
    if(key===bound+':0')invalidatePage(true);
    else clearFrame(key);
  });
});
chrome.tabs.onRemoved.addListener(id=>{
  if(id!==bound)return;
  if(mode==='cloud')leaveCloud();else {send(desktop,{t:'unbind'});mode=null;bind(null);}
});
async function manage(m){
  // 只有扩展自己的弹窗可以修改可信服务器和建房码
  if(m.op==='addServer'){
    const origin=normalOrigin(m.origin);
    if(!origin)return {ok:false,text:'地址应形如 https://sync.example.com，不带路径'};
    if(isTrusted(origin))return {ok:false,text:'这台服务器已在列表中'};
    let info;
    try{
      const res=await fetch(origin+'/health',{signal:AbortSignal.timeout(8000),redirect:'error'});
      info=await res.json();
    }catch{return {ok:false,text:'无法连接该服务器，请检查地址或网络'};}
    if(info?.service!=='CineSync'||!info.ready)return {ok:false,text:'该地址不是可用的 CineSync 同步服务'};
    const code=normalCode(m.code);
    if(code&&!CODE_PATTERN.test(code))return {ok:false,text:'建房码格式不对，应形如 CS-XXXXX-XXXXX-XXXXX-XXXXX'};
    trusted.push({origin,title:String(m.title||'').trim().slice(0,24)||new URL(origin).host,needsCode:!!info.requireCode,
      code:code?await seal(code):null,added:Date.now()});
    if(lastUntrusted===origin)lastUntrusted='';
    await saveServers();return {ok:true};
  }
  const entry=trusted.find(x=>x.origin===m.origin);
  if(!entry)return {ok:false,text:'找不到这台服务器'};
  if(m.op==='removeServer'){trusted=trusted.filter(x=>x!==entry);await saveServers();return {ok:true};}
  if(m.op==='setCode'){
    const code=normalCode(m.code);
    if(!CODE_PATTERN.test(code))return {ok:false,text:'建房码格式不对，应形如 CS-XXXXX-XXXXX-XXXXX-XXXXX'};
    entry.code=await seal(code);await saveServers();return {ok:true};
  }
  return {ok:false};
}
async function handle(m,sender){
  await init;
  const id=sender.tab?.id??m.tab;
  const privileged=!sender.tab&&sender.id===chrome.runtime.id&&String(sender.url||'').startsWith(chrome.runtime.getURL(''));
  if(['addServer','removeServer','setCode'].includes(m.op))
    return privileged?manage(m):{ok:false,text:'请在工具栏的 CineSync 弹窗中管理服务器'};
  if(m.op==='servers'){
    const {pick}=await prefs.get('pick');
    return {ok:true,servers:serverList(),pick:isTrusted(pick)?pick:DEFAULT_SERVER,untrusted:privileged?lastUntrusted:''};
  }
  if(m.op==='pick'){if(isTrusted(m.origin))await prefs.set({pick:m.origin});return {ok:true};}
  if(m.op==='trusted'){
    const origin=normalOrigin(m.origin);
    if(origin&&!isTrusted(origin))lastUntrusted=origin;
    return {ok:true,trusted:!!origin&&isTrusted(origin)};
  }
  if(m.op==='dockRead')return {ok:true,pos:(await prefs.get('dock')).dock};
  if(m.op==='dockSave'){
    const {x,y}=m.pos||{};
    if(![x,y].every(Number.isFinite))return {ok:false};
    const unit=n=>Math.max(0,Math.min(1,n));
    await prefs.set({dock:{x:unit(x),y:unit(y)}});
    return {ok:true};
  }
  if(m.op==='status'){
    if(await findDesktop()){
      const info=await desktopCall({t:'status_req'});
      if(info.ok)statusDesktop(info);
    }
    const {name}=await prefs.get(['name']);
    const alias=roomAlias(name||ds.nickname);
    const unsupported=active&&me===room?.leader&&manualRequested&&Date.now()-manualRequested>5000;
    return {ok:true,bound,here:id===bound,desktop:online(desktop)&&!!ds.ok,connected:ready()&&!unsupported,inRoom:ds.connected,roomLabel:ds.roomLabel,memberCount:ds.memberCount,
      active:!!active,name:phoneAlias(alias)?'朋友':alias,cloudDesktop:ds.cloud,localRoom:(room?.page?.id==='local'||ds.localRoom),link:active?.link||ds.room_link||'',
      me,leader:room?.leader,host:room?.host,all:room?.all,members:room?.members,waiting:room?.waiting,
      error:unsupported?'此服务器尚不支持普通网页建房，请使用桌面版建房或升级同步服务':lastError||ds.error,
      rtt:mode==='cloud'?rtt:0,video:!!local&&Date.now()-local.rx<4000};
  }
  if(m.op==='create'||m.op==='join'){
    if(active)return {ok:false,text:'请先退出独立网页房间'};
    m.name=roomAlias(m.name);
    if(phoneAlias(m.name))return {ok:false,text:'昵称疑似手机号，请改用其他昵称'};
    const useDesktop=m.route!=='web'&&await findDesktop();
    if(!useDesktop&&m.route==='desktop')return {ok:false,text:'桌面版已断开，请重新确认建房方式'};
    if(m.op==='join'&&!useDesktop)invite(m.link);
    if(m.op==='create'){
      const url=sender.tab?sender.url:(await chrome.tabs.get(id)).url;
      if(!/^https?:\/\//i.test(url))return {ok:false,text:'请在普通网页的视频播放页创建房间'};
      if(!movie(url)){
        const video=await chrome.tabs.sendMessage(id,{op:'hasVideo'},{frameId:0}).catch(()=>false);
        if(!video)return {ok:false,text:'未发现网页视频，请播放正片或刷新网页后重试'};
      }
    }
    if(useDesktop){
      if(ds.version&&ds.version.startsWith('2.3.'))throw Error('请同步更新桌面版至 2.5，或退出桌面版使用网页房间');
      lastError='';
      const result=await desktopCall({t:'bind',tab:String(id),title:m.title,
         create:m.op==='create',name:m.name,link:m.link||''});
      if(result.ok&&m.name)await prefs.set({name:m.name});
      return result;
    }
    await beginCloud(m,id);
  }
  else if(m.op==='bind'){
    const res=await desktopCall({t:'bind',tab:String(id),title:m.title,link:m.link,force:m.force});
    if(!res.ok)return res;
  }else if(m.op==='unbind'&&!active){
    return desktopCall({t:'unbind'});
  }else if(m.op==='stop'){
    if(ds.cloud && online(desktop))return desktopCall({t:'leave_cloud'});
    if(mode==='cloud')leaveCloud();
    else {await desktopCall({t:'unbind'});mode=null;bind(null);}
  }
  else if(m.op==='rebind'&&active){active.tab=id;await session.set({cloud:active});bind(id);}
  else if(['request','control','give','deny'].includes(m.op))send(ws,{t:m.op,on:m.on,all:m.all,to:m.to});
  return {ok:true};
}
async function trackEpisode(m,s){
  if(!s.tab||s.tab.incognito||s.frameId!==0||s.id!==chrome.runtime.id||!m.title||m.title.length>140||
     !m.episode||m.episode.length>36||!s.url||!s.documentId)return {};
  // sender.url can still point at the initial document after pushState.
  const url=episodeAddress(m.href);
  if(!url)return {done:true};
  if(new URL(s.url).origin!==new URL(url).origin)return {};
  const key=await bookmarkKey(new URL(url).host,m.title);
  // The local client only sees a hash unless this is an existing, followed title.
  const row=await libraryCall({op:'lookup',key});
  if(!(row.id<0)||!row.tracking)return {done:true};
  const tab=await chrome.tabs.get(s.tab.id);
  if(!tab.active||tab.incognito)return {};
  const current=await chrome.tabs.sendMessage(tab.id,{op:'watchCheck'},{documentId:s.documentId});
  if(episodeAddress(current?.href)!==url||current.title!==m.title||current.episode!==m.episode)return {};
  let watchedUrl=url;
  if(row.parts===1){
    const meta=await chrome.tabs.sendMessage(tab.id,{op:'bookmarkMeta'},{documentId:s.documentId});
    if(meta?.activeUrl){
      if(meta.activePart!==m.episode||!episodeAddress(meta.activeUrl))return {};
      watchedUrl=episodeAddress(meta.activeUrl);
    }
    await syncParts(row,key,meta,async()=>{
      const now=await chrome.tabs.get(tab.id);
      const live=await chrome.tabs.sendMessage(tab.id,{op:'watchCheck'},{documentId:s.documentId});
      return now.active&&!now.incognito&&episodeAddress(live?.href)===url&&live.episode===m.episode&&live.title===m.title;
    });
  }
  const final=await chrome.tabs.sendMessage(tab.id,{op:'watchCheck'},{documentId:s.documentId});
  if(!(await chrome.tabs.get(tab.id)).active||episodeAddress(final?.href)!==url||final.title!==m.title||final.episode!==m.episode)return {};
  const result=await libraryCall({op:row.parts===1?'viewed':'track',id:row.id,key,url:watchedUrl,episode:m.episode});
  return {done:!!result.ok};
}
chrome.runtime.onMessage.addListener((m,s,cb)=>{
  if(m.t==='episode'){
    trackEpisode(m,s).then(cb).catch(()=>cb({}));
    return true;
  }
  if(m.t!=='ui')return;
  const joining=m.op==='create'||m.op==='join';
  if(joining && joiningNow){cb({ok:false,text:'正在连接房间'});return;}
  if(joining)joiningNow=true;
  handle(m,s).then(cb).catch(e=>cb({ok:false,text:e.message||'操作失败'})).finally(()=>{if(joining)joiningNow=false;});return true;
});
setInterval(()=>{
  if(online(desktop))send(desktop,{t:'status_req'});
  if(ws&&Date.now()-lastMsg>39000)ws.close();
  else if(ws)send(ws,{t:'ping',ts:Date.now()});
  if(!active)connectDesktop();
  paint();
},12000);
setInterval(()=>{
  if(online(desktop)&&bound!=null)send(desktop,{t:'status_req'});
  if(!active&&!desktop)connectDesktop();
  if(active&&room?.page?.url&&me!==room.leader&&room.page.id!==page?.id)navigate(room.page.url);
  if(bound!=null)paint();
},2000);
