// node tests/extension-browser.mjs <Chrome for Testing or Edge executable>
// Exercise the production update checker with an isolated unpacked MV3 worker.
import {spawn} from 'node:child_process';
import {createServer} from 'node:http';
import {mkdtempSync,readFileSync,writeFileSync,renameSync,mkdirSync,copyFileSync} from 'node:fs';
import {join,resolve} from 'node:path';
import {once} from 'node:events';
import {tmpdir} from 'node:os';
import {setTimeout as delay} from 'node:timers/promises';
if(process.argv.length!==3)throw Error('Browser executable required');
const work=mkdtempSync(join(tmpdir(),'cinesync-mv3-'));
const live=join(work,'extension'),next=join(work,'next');
const {key,version:current}=JSON.parse(readFileSync(new URL('../extension/manifest.json',import.meta.url)));
const previous='1.1.0';
let seen='';
const server=createServer((req,res)=>{
  if(['/'+previous,'/'+current].includes(req.url))seen=req.url.slice(1);
  res.writeHead(200,{'Content-Type':'text/html'});res.end('<meta http-equiv=refresh content=1>');
});
server.listen(0,'127.0.0.1');await once(server,'listening');
const base='http://127.0.0.1:'+server.address().port;
for(const [dir,version] of [[live,previous],[next,current]]){
  mkdirSync(dir);
  writeFileSync(join(dir,'manifest.json'),JSON.stringify({name:'CineSync local test',version,key,
    manifest_version:3,content_scripts:[{matches:['http://127.0.0.1/*'],js:['ping.js']}],background:{service_worker:'worker.js'},permissions:['storage'],host_permissions:['http://127.0.0.1/*']}));
  writeFileSync(join(dir,'ping.js'),"chrome.runtime.sendMessage('ping').catch(()=>{});");
  copyFileSync(new URL('../extension/local-update.js',import.meta.url),join(dir,'local-update.js'));
  writeFileSync(join(dir,'worker.js'),`importScripts('local-update.js');
    const report=()=>fetch('${base}/'+chrome.runtime.getManifest().version);
    chrome.runtime.onMessage.addListener(()=>{report();});
    report(); // fixture ${version}
    setInterval(localUpdateChecker(()=>false),500);`);
}
// Reproduce a user loading an unpacked extension in developer mode. Without
// it Chromium disables the extension on the first reload (1 << 24).
const browser=spawn(resolve(process.argv[2]),['--headless=new','--no-first-run','--no-default-browser-check',
  '--remote-debugging-pipe','--disable-sync','--disable-background-networking','--user-data-dir='+join(work,'profile'),
  '--disable-extensions-except='+live,'--load-extension='+live,'chrome://extensions/'],{windowsHide:true,stdio:['ignore','ignore','ignore','pipe','pipe']});
// Only control this isolated child through inherited pipes. No debugging port.
let seq=0, incoming='';
const calls=new Map();
browser.stdio[4].setEncoding('utf8').on('data',data=>{
  const frames=(incoming+data).split('\0');incoming=frames.pop();
  for(const frame of frames){
    const message=JSON.parse(frame);
    calls.get(message.id)?.(message);calls.delete(message.id);
  }
});
function call(method,params={},sessionId){
  const id=++seq;
  return new Promise((resolve,reject)=>{
    const timer=setTimeout(()=>reject(Error('Timeout '+method)),5000);
    calls.set(id,r=>{clearTimeout(timer);r.error?reject(Error(r.error.message)):resolve(r.result);});
    browser.stdio[3].write(JSON.stringify({id,method,params,sessionId})+'\0');
  });
}
try {
  const {targetId}=await call('Target.createTarget',{url:'chrome://extensions/'});
  const {sessionId}=await call('Target.attachToTarget',{targetId,flatten:true});
  let enabled=false;
  for(let i=0;i<45&&!enabled;i++){
    await delay(120);
    const {result}=await call('Runtime.evaluate',{expression:'(()=>{const b=document.querySelector("extensions-manager")?.shadowRoot?.querySelector("extensions-toolbar")?.shadowRoot?.querySelector("#devMode"); if(!b)return false; if(!b.checked){b.click();return false;} return true;})()'},sessionId);
    enabled=result.value;
  }
  if(!enabled)throw Error('Unable to enable developer mode in test profile');
  await call('Target.createTarget',{url:base+'/fixture'});
  for(const expected of [previous,current]){
    for(let n=0;n<100&&seen!==expected&&browser.exitCode===null;n++)await delay(150);
    if(seen!==expected)throw Error('Browser did not activate '+expected+' (saw '+(seen||'no extension')+')');
    console.log('Browser activated',seen);
    if(seen===previous){renameSync(live,join(work,'previous'));renameSync(next,live);}
  }
}finally{
  server.close();
  if(browser.exitCode===null)browser.kill();
  console.log('Isolated test files:',work);
}
