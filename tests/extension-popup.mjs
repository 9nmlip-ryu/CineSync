// Run the shipped toolbar with a fake tab, desktop and library. No production sockets.
import assert from 'node:assert/strict';
import {mkdtempSync,readFileSync,writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {pathToFileURL} from 'node:url';
import {spawnSync} from 'node:child_process';

const dir=mkdtempSync(join(tmpdir(),'cine-toolbar-'));
const source=name=>readFileSync(new URL('../extension/'+name,import.meta.url),'utf8');
async function test(){
  const $=s=>document.querySelector(s);
  const check=(ok,label)=>{if(!ok)throw Error(label)};
  const primary=()=>[...document.querySelectorAll('.primary')].filter(e=>e.getClientRects().length);
  async function until(test,stage){
    const end=performance.now()+4000;
    while(!test()){
      if(performance.now()>end)throw Error('Timeout '+stage);
      await new Promise(done=>setTimeout(done,40));
    }
  }
  const state={ok:true,desktop:false,active:false,here:false,bound:null};
  const tab={id:42,title:'Example S01E12',url:'https://www.example.org:8443/watch/12'};
  let refresh,lookups=0;
  window.setInterval=fn=>{refresh=fn};
  const runtime={getManifest:()=>({version:'test'}),getURL:()=>'data:,',
    sendMessage:async m=>m.op==='servers'?{ok:true,servers:[]}:{...state}};
  Object.assign(window.chrome,{runtime,tabs:{query:async()=>[tab],sendMessage:async()=>({})}});
  window.libraryCall=async()=>{++lookups;throw Error('请在桌面版启用影视库')};
  try{
    await until(()=>typeof refresh==='function'&&$('#nodesk')&&!$('#nodesk').hidden&&$('#save button')?.disabled&&$('#save span').textContent==='example.org','offline warning');
    const save=$('#save button');
    check(!$('#nodesk').hidden&&save.disabled&&$('#save small').hidden&&!lookups,'offline warning');
    check(primary().length===1&&primary()[0]===$('#together summary'),'offline action');
    check($('#save span').textContent==='example.org','hostname');
    state.desktop=true;await refresh();await until(()=>!save.disabled&&$('#save small').textContent==='请在桌面版启用影视库','desktop lookup');
    check(!save.disabled&&primary().length===1&&primary()[0]===save,'desktop action');
    check($('#save small').textContent==='请在桌面版启用影视库','library unavailable');
    state.inRoom=true;state.memberCount=3;await refresh();
    check(primary().length===1&&primary()[0]===$('#bind'),'room action');
    check($('#roomSummary').textContent==='同步观影 · 3 人'&&$('#roomSummary').title,'room hint');
    check($('#separate')===$('#live').lastElementChild,'secondary action');
    state.here=true;state.bound=tab.id;await refresh();
    check(!primary().length,'bound actions');
    Object.assign(state,{desktop:false,inRoom:false,bound:null,here:false});await refresh();
    check(save.disabled&&$('#save small').hidden,'disconnect');
    document.title='PASS';
  }catch(e){document.title='FAIL '+e.message;}
}
const page=join(dir,'popup.html');
writeFileSync(page,source('popup.html').replace(/<script src="([^"]+)"><\/script>/g,
  (_,file)=>(file==='popup.js'?'<script>('+test.toString()+')();</script>':'')+'<script>'+source(file)+'</script>'));
const result=spawnSync(process.argv[2],['--headless=new','--no-first-run','--disable-background-networking','--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1',
  '--user-data-dir='+join(dir,'profile'),'--virtual-time-budget=10000','--dump-dom',pathToFileURL(page).href],
  {encoding:'utf8',timeout:25000,windowsHide:true});
assert.equal(result.status,0,result.error?.message);
assert.equal(result.stdout.match(/<title>(.*?)<\/title>/)?.[1],'PASS');
console.log('Popup offline, idle, room, bound and disconnect states passed');
