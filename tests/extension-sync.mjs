import {openFixture} from './local-extension-profile.mjs';
// node tests/extension-sync.mjs <Chrome for Testing or Edge executable>
// Drive the production content script with a stand-in worker and a synthetic
// video on loopback. Small drift must close by playback speed without a seek,
// large drift by a seek, and pages that reset the speed fall back to seeking.
// Isolated profile, no network, no installed client or room service.
import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {once} from 'node:events';
import {createServer} from 'node:http';
import {mkdtempSync,cpSync,writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join,resolve} from 'node:path';
import {setTimeout as delay} from 'node:timers/promises';
if(process.argv.length!==3)throw Error('Browser executable required');
const work=mkdtempSync(join(tmpdir(),'cine-sync-'));
const rate=8000,seconds=90;
const media=Buffer.alloc(44+rate*seconds*2);
media.write('RIFF',0);media.writeUInt32LE(media.length-8,4);media.write('WAVEfmt ',8);
media.writeUInt32LE(16,16);media.writeUInt16LE(1,20);media.writeUInt16LE(1,22);
media.writeUInt32LE(rate,24);media.writeUInt32LE(rate*2,28);media.writeUInt16LE(2,32);media.writeUInt16LE(16,34);
media.write('data',36);media.writeUInt32LE(rate*seconds*2,40);
for(let i=0;i<rate*seconds;i++)media.writeInt16LE(Math.round(800*Math.sin(i*.35)),44+2*i);
const steps=[];
const page=createServer((req,res)=>{
  if(req.url.startsWith('/step/')){steps.push(decodeURIComponent(req.url.slice(6)));res.end('ok');return;}
  if(req.url==='/tone.wav'){
    const range=/bytes=(\d+)-(\d*)/.exec(req.headers.range||'');
    const from=range?+range[1]:0,to=range&&range[2]?+range[2]:media.length-1;
    res.writeHead(range?206:200,{'Content-Type':'audio/wav','Accept-Ranges':'bytes','Content-Length':to-from+1,
      ...(range?{'Content-Range':`bytes ${from}-${to}/${media.length}`}:{})});
    res.end(media.subarray(from,to+1));return;
  }
  // The second fixture stands in for players that reset any speed they did not set.
  const fight=req.url.includes('fight')?`<script>const v=document.querySelector('video');
    v.addEventListener('ratechange',()=>{if(v.playbackRate!==1)setTimeout(()=>{v.playbackRate=1;},20);});</script>`:'';
  const advert=req.url.includes('advert')?'<script>const v=document.querySelector("video");'+
    'v.addEventListener("ratechange",()=>{if(v.playbackRate>1&&!document.body.className){'+
    'document.body.className="vjs-ad-playing";const until=performance.now()+5000;'+
    'function verify(){if(v.playbackRate===1)fetch("/step/advert%20ok");else if(performance.now()>until)fetch("/step/fail%20advert");else setTimeout(verify,80)}verify();}});</script>':'';
  res.writeHead(200,{'Content-Type':'text/html'});
  res.end(`<!doctype html><title>Fixture</title><video width="400" height="260" src="/tone.wav" muted autoplay></video>${fight}${advert}`);
});
page.listen(0,'127.0.0.1');await once(page,'listening');
const base='http://127.0.0.1:'+page.address().port;
// Stand-in for background.js: bind the tab, play the room 0.4 s ahead and
// send a sync every 900 ms like room heartbeats. Report through the fixture.
function worker(base){
  const step=s=>fetch(base+'/step/'+encodeURIComponent(s),{mode:'no-cors'}).catch(()=>{});
  chrome.runtime.onConnect.addListener(port=>{
    if(port.name!=='cinesync'||port.sender.frameId)return;
    const fight=port.sender.url.includes('fight');
    port.postMessage({t:'cmd',op:'bound',desktop:true});
    const trace=[];
    let origin=null,last=null,steady=0,ahead=.4,phase=fight?'fight':'soft',since=0,jumps=0,before=0,calm=0,done=false;
    const room=now=>origin.pos+ahead+(now-origin.at)/1000;
    const tick=()=>{
      if(done)return;
      port.postMessage({t:'cmd',op:'sync',value:{pos:room(Date.now()),playing:true,rate:1,force:false}});
      setTimeout(tick,900);
    };
    port.onMessage.addListener(m=>{
      if(m.t!=='state'||!m.playing||m.seeking||done)return;
      const now=Date.now();
      if(!origin){
        // The media clock can stand still for a moment after play. Counted into the
        // gap, that made the room 0.7 s ahead on a slow machine instead of 0.4 s.
        steady=last&&Math.abs(m.pos-last.pos-(now-last.at)/1000*m.rate)<.03?steady+1:0;
        last={pos:m.pos,at:now};
        if(steady<3)return;
        origin={pos:m.pos,at:now};since=now;tick();return;
      }
      if(last&&Math.abs(m.pos-last.pos-(now-last.at)/1000*m.rate)>.25)jumps++;
      last={pos:m.pos,at:now};
      const error=room(now)-m.pos;
      trace.push(error.toFixed(3)+'@'+m.rate);if(trace.length>30)trace.shift();
      calm=Math.abs(error)<.08?calm+1:0;
      if(phase==='soft'){
        if(jumps){done=true;step('fail soft drift seeked');return;}
        if(calm>=2){
          step('soft ok '+(now-since)+' ms');
          phase='hard';ahead+=2;before=jumps;since=now;calm=0;
        }else if(now-since>12000){done=true;step('fail soft error '+error.toFixed(3)+' '+trace.join(','));}
      }else if(phase==='hard'){
        if(jumps>before&&Math.abs(error)<.3){done=true;step('hard ok '+(now-since)+' ms');}
        else if(now-since>3000){done=true;step('fail hard error '+error.toFixed(3));}
      }else{
        if(jumps&&Math.abs(error)<.3){done=true;step('fight ok '+(now-since)+' ms');}
        else if(now-since>6000){done=true;step('fail fight error '+error.toFixed(3));}
      }
    });
  });
}
async function run(path,expected){
  const ext=join(work,path.replace(/\W/g,'')||'watch');
  cpSync(new URL('../extension/',import.meta.url),ext,{recursive:true});
  writeFileSync(join(ext,'background.js'),'('+worker.toString()+')('+JSON.stringify(base)+');');
  const before=steps.length;
  const browser=spawn(resolve(process.argv[2]),['--headless=new','--no-first-run','--no-default-browser-check',
    '--disable-sync','--disable-background-networking','--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1','--autoplay-policy=no-user-gesture-required',
    '--user-data-dir='+join(ext,'..',path.replace(/\W/g,'')+'-profile'),
    '--disable-extensions-except='+ext,'--load-extension='+ext,'--remote-debugging-pipe','chrome://extensions/'],{windowsHide:true,stdio:['ignore','ignore','ignore','pipe','pipe']});
  try{
    await openFixture(browser,base+path);
    for(let i=0;i<300&&steps.length<before+expected.length&&!steps.slice(before).some(s=>s.startsWith('fail'))&&browser.exitCode===null;i++)
      await delay(100);
    const seen=steps.slice(before);
    assert.deepEqual(seen.map(s=>s.split(' ')[0]+' '+s.split(' ')[1]),expected,seen.join(' | '));
    return seen;
  }finally{if(browser.exitCode===null)browser.kill();}
}
try{
  const plain=await run('/watch',['soft ok','hard ok']);
  const fight=await run('/watch?fight',['fight ok']);
  await run('/watch?advert',['advert ok']);
  console.log('Ad restoration passed');
  console.log('Drift by speed without a seek, large drift by seek, speed resets fall back to seek passed:',[...plain,...fight].join(', '));
}finally{
  page.close();
  console.log('Isolated test files:',work);
}
