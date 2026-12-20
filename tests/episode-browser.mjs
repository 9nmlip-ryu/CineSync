// node tests/episode-browser.mjs <Chromium executable>
// Run production content scripts with a synthetic video and a loopback library.
// Use an isolated profile and never access an installed client's sockets.
import {spawn} from 'node:child_process';
import {createServer} from 'node:http';
import {mkdtempSync,readFileSync,writeFileSync,cpSync} from 'node:fs';
import {join,resolve} from 'node:path';
import {once} from 'node:events';
import {tmpdir} from 'node:os';
import {setTimeout as delay} from 'node:timers/promises';
import {createHash} from 'node:crypto';
import assert from 'node:assert/strict';
import {createRequire} from 'node:module';
import {start,config} from '../server/src/server.js';
import {openFixture} from './local-extension-profile.mjs';
const {WebSocketServer}=createRequire(new URL('../server/package.json',import.meta.url))('ws');
if(!process.argv[2])throw Error('Browser executable required');
const work=mkdtempSync(join(tmpdir(),'cinesync-episodes-')),ext=join(work,'extension');
const requests=[],events=[];
// The optional finite WebM fixture exercises continuous viewing at high playback speed.
const fixture=process.argv[3]?readFileSync(process.argv[3]):null;
const host='127.0.0.1';
const player=createServer((req,res)=>{
  if(fixture&&req.url==='/clip.webm'){res.writeHead(200,{'content-type':'video/webm','content-length':fixture.length});res.end(fixture);return;}
  res.writeHead(200,{'content-type':'text/html;charset=utf-8'});
  res.end(`<div id="root"></div><script>
    const target=document.querySelector('#root').attachShadow({mode:'open'});
    const canvas=document.createElement('canvas'),v=document.createElement('video');
    canvas.width=480;canvas.height=270;
    target.append(v); v.muted=true;
    if(${!!fixture}){v.src="/clip.webm";v.playbackRate=2;}
    else v.srcObject=canvas.captureStream(12);
    setInterval(()=>canvas.getContext('2d').fillRect(0,0,480,270),80);
    v.play().then(()=>parent.postMessage('playing','*'));
  </script>`);
});
player.listen(0,host);await once(player,'listening');
const server=createServer((req,res)=>{
  if(req.url.startsWith('/event/')){events.push(decodeURIComponent(req.url));res.end('ok');return;}
  res.writeHead(200,{'content-type':'text/html;charset=utf-8'});
  res.end(`<!doctype html><meta charset="UTF-8"><title>示例剧集 - 影视站</title>
    <div class="playlist"><button class="active">第2集</button></div>
    <script>addEventListener('message',e=>{
      if(e.data!=='playing')return;
      fetch('/event/playing');
      function switchTo(n){
        document.querySelector('.active').textContent='第'+n+'集';
        history.replaceState({},'','/vodplay/12-1-'+n+'.html?t=60&utm_source=test');
        fetch('/event/'+n);
      }
      if(${!!fixture})return;
      setTimeout(()=>switchTo(3),2000);
      setTimeout(()=>switchTo(4),13500);
    });</script>
    <iframe width="560" height="330" src="http://127.0.0.1:${player.address().port}/player"></iframe>`);
});
server.listen(0,host);await once(server,'listening');
const address=host+':'+server.address().port;
const key=createHash('sha256').update(address+'|示例剧集').digest('hex');
const library=new WebSocketServer({server});
library.on('connection',socket=>socket.on('message',data=>{
  const request=JSON.parse(data);
  requests.push(request);
  socket.send(JSON.stringify(request.op==='lookup'?{id:-42,tracking:true,parts:fixture?1:0}:{ok:true}));
}));
const service=start(config({PUBLIC_ORIGIN:'http://127.0.0.1',PORT:'0',QUIET:'true',REQUIRE_CODE:'false',
  CODES_FILE:join(work,'codes.json')}));
await once(service.server,'listening');
service.cfg.origin+=':'+service.server.address().port;
cpSync(new URL('../extension/',import.meta.url),ext,{recursive:true});
for(const file of ['background.js','bookmark.js','server.js']){
  const path=join(ext,file);
  writeFileSync(path,readFileSync(path,'utf8').replaceAll('127.0.0.1:52521',host+':'+player.address().port)
    .replaceAll('127.0.0.1:52522',address).replaceAll('https://cinesync.9nmlip.workers.dev',service.cfg.origin));
}
// Start a room after verifying that the first episode update works unbound.
if(!fixture)writeFileSync(join(ext,'content.js'),`
  if(window===top)setTimeout(async()=>{
    const r=await chrome.runtime.sendMessage({t:'ui',op:'create',name:'Loopback'});
    fetch('/event/'+encodeURIComponent(r.ok?'created':r.text));
  },12000);
`,{flag:'a'});
const browser=spawn(resolve(process.argv[2]),['--headless=new','--no-first-run','--no-default-browser-check',
  '--disable-sync','--disable-background-networking','--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1','--user-data-dir='+join(work,'profile'),
  '--remote-debugging-pipe','--disable-extensions-except='+ext,'--load-extension='+ext,'chrome://extensions/'],
  {windowsHide:true,stdio:['ignore','ignore','ignore','pipe','pipe']});
try{
  await openFixture(browser,'http://'+address+'/vodplay/12-1-2.html');
  if(fixture){
    for(let i=0;i<240&&!requests.some(r=>r.op==='viewed')&&browser.exitCode===null;i++)await delay(200);
    await delay(4000);
    assert.deepEqual(requests.filter(r=>r.op==='viewed'),[{op:'viewed',id:-42,key,episode:'第2集',url:'http://'+address+'/vodplay/12-1-2.html'}]);
    assert(!requests.some(r=>'dur' in r||'pos' in r||'watched' in r||'furthest' in r));
    console.log('Single viewing from finite cross-origin video, no progress leakage passed');
  }else{
  for(let i=0;i<140&&requests.length<4&&browser.exitCode===null;i++)await delay(200);
  console.log('Synthetic player events',events,'library requests',requests);
  assert.deepEqual(requests,[3,4].flatMap(n=>[{op:'lookup',key},
    {op:'track',key,id:-42,episode:'第'+n+'集',url:'http://'+address+'/vodplay/12-1-'+n+'.html'}]));
  assert.ok(events.includes('/event/created'));
  const [room]=service.rooms.values();
  assert.deepEqual(room.r.page,{id:'local',url:''});
  assert.equal(room.r.state.playing,true);
  assert.equal(room.snapshot().members[0].pc,false);
  console.log('Cross-origin iframe, open shadow player, SPA updates and episode-only payloads passed');
  }
}finally{
  if(browser.exitCode===null)browser.kill();
  for(const ws of library.clients)ws.terminate();
  library.close();server.close();player.close();
  await service.stop();
  console.log('Isolated test files:',work);
}
