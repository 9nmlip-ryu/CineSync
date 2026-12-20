import {openFixture} from './local-extension-profile.mjs';
// Synthetic room service and desktop on loopback. Never bind production ports
// or reuse browser profiles. Only the test copy of the extension is instrumented.
import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {once} from 'node:events';
import {createServer} from 'node:http';
import {createRequire} from 'node:module';
import {mkdtempSync,cpSync,readFileSync,writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join,resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
import {start,config} from '../server/src/server.js';
const {WebSocketServer}=createRequire(new URL('../server/package.json',import.meta.url))('ws');
if(process.argv.length!==3)throw Error('Browser executable required');
const work=mkdtempSync(join(tmpdir(),'cine-panel-')),ext=join(work,'extension');
const service=start(config({PUBLIC_ORIGIN:'http://127.0.0.1',PORT:'0',REQUIRE_CODE:'false',QUIET:'true',CODES_FILE:join(work,'codes.json')}));
await once(service.server,'listening');
service.cfg.origin+=':'+service.server.address().port;
const results=[],bindings=[];
let available=false,finished=false;
const page=createServer((req,res)=>{
  if(req.url.startsWith('/step/')){
    const step=decodeURIComponent(req.url.slice(6));
    results.push(step);
    if(step==='start')available=true;
    if(step==='stop'){
      available=false;
      for(const client of bridge.clients)client.close();
    }
    if(step==='done'||step.startsWith('fail'))finished=true;
    res.end('ok');return;
  }
  res.end('<!doctype html><title>Fixture</title><video width="400" height="260"></video>');
});
const bridge=new WebSocketServer({noServer:true});
page.on('upgrade',(req,socket,head)=>{
  if(!available||req.url!=='/desktop')return socket.destroy();
  bridge.handleUpgrade(req,socket,head,ws=>{
    const send=m=>ws.send(JSON.stringify(m));
    let connected=false,tab=null;
    ws.on('message',data=>{
      const m=JSON.parse(data);
      if(['status_req','ext_hello'].includes(m.t))
        send({t:'status',ok:true,rid:m.rid,version:'1.1.0',connected,nickname:'00000000000',bound_tab:tab});
      if(m.t==='bind'){
        bindings.push(m);connected=true;tab=m.tab;
        send({t:'bound',tab});
        send({t:'bind_result',rid:m.rid,ok:true});
      }
      if(m.t==='unbind'){
        tab=null;send({t:'bound',tab});
        send({t:'unbind_result',rid:m.rid,ok:true});
      }
    });
  });
});
page.listen(0,'127.0.0.1');await once(page,'listening');
const host='127.0.0.1:'+page.address().port;
cpSync(new URL('../extension/',import.meta.url),ext,{recursive:true});
for(const name of ['background.js','server.js','bookmark.js']){
  const file=join(ext,name);
  writeFileSync(file,readFileSync(file,'utf8').replaceAll('127.0.0.1:52521',host+'/desktop')
    .replaceAll('127.0.0.1:52522',host+'/library').replaceAll('https://cinesync.9nmlip.workers.dev',service.cfg.origin));
}
async function exercise(){
  const send=msg=>fetch('/step/'+encodeURIComponent(msg));
  const sleep=ms=>new Promise(r=>setTimeout(r,ms));
  const check=(v,text)=>{if(!v)throw Error(text);};
  const host=document.createElement('div');
  document.body.append(host);
  const root=host.attachShadow({mode:'closed'});
  const $=s=>root.querySelector(s);
  const refresh=cinePanel(root,null,document.title);
  async function waitFor(test,stage){
    for(let i=0;i<25;i++){
      await sleep(140);await refresh();
      if(test())return;
    }
    throw Error(stage+' '+$('#error').textContent);
  }
  try{
    await waitFor(()=>$('#status').textContent.includes('独立网页'),'offline default');
    check(!$('input')&&!$('#manage')&&!$('textarea[aria-label="房间昵称"]'),'login controls on video page');
    check(!$('#nodesk').hidden,'no desktop warning');
    await send('start');
    await waitFor(()=>$('#status').textContent.includes('桌面版'),'desktop discovery');
    check($('#aliasText').textContent==='朋友','phone-like desktop name exposed');
    $('#editAlias').click();
    $('textarea[aria-label="房间昵称"]').value='00000000000';$('#editAlias').click();
    check($('#error').textContent.includes('手机号'),'phone-like alias allowed');
    $('textarea[aria-label="房间昵称"]').value='Viewer';$('#editAlias').click();
    check(!$('textarea[aria-label="房间昵称"]'),'editor persisted');
    $('#create').click();
    await waitFor(()=>!$('#live').hidden&&!$('#unbind').hidden,'desktop room');
    check($('#modes').hidden&&!$('#roomSummary').hidden,'room mode or summary');
    $('#webMode').click();
    check($('#error').textContent.includes('解除网页绑定'),'overrode a bound desktop room');
    $('#unbind').click();
    await waitFor(()=>!$('#live').hidden&&$('#unbind').hidden&&!$('#bind').hidden,'preserve desktop room');
    check(!$('#separate').hidden,'standalone access');$('#separate').click();
    await waitFor(()=>!$('#start').hidden&&$('#create').textContent==='独立网页建房','independent option after unbind');
    $('#desktopMode').click();
    await waitFor(()=>!$('#live').hidden,'return to desktop room');
    $('#bind').click();
    await waitFor(()=>!$('#unbind').hidden,'rebind');
    await send('stop');
    await waitFor(()=>$('#status').textContent.includes('独立网页')&&!$('#start').hidden,'offline after bind');
    await send('start');
    await waitFor(()=>$('#status').textContent.includes('桌面版')&&!$('#start').hidden,'restart after bind');
    $('#webMode').click();
    await waitFor(()=>$('#create').textContent==='独立网页建房','manual web after restart');
    $('#desktopMode').click();
    await waitFor(()=>$('#create').textContent==='通过桌面版建房','manual desktop');
    $('#webMode').click();await refresh();
    refresh.reset();await refresh();
    check($('#create').textContent==='通过桌面版建房','sticky route after reopen');
    $('#webMode').click();await refresh();
    $('#create').click();
    await waitFor(()=>!$('#live').hidden&&!$('#copy').hidden,'independent room');
    check(getComputedStyle($('#modes')).display==='none','mode buttons visible while in a room');
    $('#stop').click();
    await waitFor(()=>$('#status').textContent.includes('桌面版')&&!$('#start').hidden,'return after exit');
    await send('stop');
    await waitFor(()=>$('#status').textContent.includes('独立网页'),'automatic fallback');
    await send('done');
  }catch(e){await send('fail '+e.message);}
}
writeFileSync(join(ext,'content.js'),'\nif (window===top) ('+exercise.toString()+')();',{flag:'a'});
const browser=spawn(resolve(process.argv[2]),['--headless=new','--no-first-run','--no-default-browser-check',
  '--disable-sync','--disable-background-networking','--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1','--user-data-dir='+join(work,'profile'),
  '--disable-extensions-except='+ext,'--load-extension='+ext,'--remote-debugging-pipe','chrome://extensions/'],{windowsHide:true,stdio:['ignore','ignore','ignore','pipe','pipe']});
try{
    await openFixture(browser,'http://'+host+'/watch');
  for(let i=0;i<200&&!finished&&browser.exitCode===null;i++)await delay(100);
  assert.deepEqual(results,['start','stop','start','stop','done']);
  assert.equal(bindings.length,2);assert.equal(bindings[0].name,'Viewer');assert.equal(bindings[0].create,true);
  assert.equal(bindings[1].tab,bindings[0].tab);assert.equal(bindings[1].create,undefined);
  assert.equal(service.rooms.size,1);
  console.log('Edge panel: no login fields, protected alias, desktop-first, explicit standalone and fallback passed');
}finally{
  if(browser.exitCode===null)browser.kill();
  for(const client of bridge.clients)client.terminate();
  page.close();bridge.close();await service.stop();
  console.log('Isolated profile:',work);
}
