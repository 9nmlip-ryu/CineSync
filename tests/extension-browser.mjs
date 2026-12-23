import {openFixture} from './local-extension-profile.mjs';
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
const activated=new Set();
const server=createServer((req,res)=>{
  if(['/'+previous,'/'+current].includes(req.url))activated.add(req.url.slice(1));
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
  '--remote-debugging-pipe','--disable-sync','--disable-background-networking','--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1','--user-data-dir='+join(work,'profile'),
  '--disable-extensions-except='+live,'--load-extension='+live,'chrome://extensions/'],{windowsHide:true,stdio:['ignore','ignore','ignore','pipe','pipe']});
try {
  await openFixture(browser,base+'/fixture');
  for(const expected of [previous,current]){
    const deadline=Date.now()+30000;
    while(!activated.has(expected)&&browser.exitCode===null&&Date.now()<deadline)await delay(100);
    if(!activated.has(expected))throw Error('Browser did not activate '+expected+' (saw '+([...activated].join(', ')||'no extension')+', exit '+browser.exitCode+')');
    console.log('Browser activated',expected);
    if(expected===previous){renameSync(live,join(work,'previous'));renameSync(next,live);}
  }
}finally{
  server.close();
  if(browser.exitCode===null)browser.kill();
  console.log('Isolated test files:',work);
}
