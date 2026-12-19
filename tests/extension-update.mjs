import {readFileSync} from 'node:fs';
import vm from 'node:vm';
import assert from 'node:assert/strict';
const running=JSON.parse(readFileSync(new URL('../extension/manifest.json',import.meta.url)));
let next={...running}, busy=false, reloads=0, memory={}, delayed=false;
const chrome={
  runtime:{getManifest:()=>running,getURL:path=>'chrome-extension://test/'+path,reload:()=>reloads++},
  storage:{local:{get:async()=>memory,set:async v=>Object.assign(memory,v),remove:async k=>delete memory[k]}}
};
const fetch=async(url,opts)=>{
  assert.equal(url,'chrome-extension://test/manifest.json');
  assert.equal(opts.cache,'no-store');
  if(delayed)busy=true;
  return {ok:true,json:async()=>next};
};
const source=readFileSync(new URL('../extension/local-update.js',import.meta.url),'utf8');
const check=vm.runInNewContext(source+';localUpdateChecker(isBusy)',{chrome,fetch,isBusy:()=>busy});
for(const version of [running.version,'1.1.0','1.0.0','x','3.0.65536']){
  next={...running,version};await check();assert.equal(reloads,0);
}
const newer=running.version.split('.');newer[2]=Number(newer[2])+1;
next={...running,version:newer.join('.'),key:'other'};await check();assert.equal(reloads,0);
next.key=running.key;busy=true;await check();assert.equal(reloads,0);
busy=false;delayed=true;await check();assert.equal(reloads,0);
busy=false;delayed=false;await Promise.all([check(),check()]);assert.equal(reloads,1);
await check();assert.equal(reloads,1);
console.log('Extension version, identity, busy-state races and reload deduplication passed');
