// Test the worker's real frame routing without opening sockets or a browser.
import {readFileSync} from 'node:fs';
import {runInNewContext} from 'node:vm';
import assert from 'node:assert/strict';
const script=readFileSync(new URL('../extension/background.js',import.meta.url),'utf8');
function section(start,end){
  const begin=script.indexOf(start),finish=script.indexOf(end,begin+1);
  assert(begin>=0&&finish>begin);
  return script.slice(begin,finish);
}
const fixture=[
  section('const ports=', '// Recent [round trip'),
  section('const online=', 'function ready('),
  section('function bind(id)', 'function navigate('),
  section('function safeRate(', 'function roomMessage('),
  section('function clearFrame(', 'const init='),
  `
  mode='cloud';me='viewer';bound=5;ws={readyState:1,send:text=>sent.push(JSON.parse(text))};
  const main='5:0',child='5:2',top={postMessage:m=>commands.push(m)},frame={postMessage:m=>commands.push(m)};
  ports.set(main,top);ports.set(child,frame);
  const open=id=>{room={leader:'lead',page:{id},revision:4};
    fromPage(top,{t:'page',url:id,binding:mainEpoch},5,main);};
  const report=(epoch,more={})=>fromPage(frame,{t:'state',pos:4,playing:true,binding:epoch,...more},5,child);
  open('A');report(childEpoch,{ad:true});
  assert.equal(lastHold,'ad');
  const old=childEpoch;
  open('B');
  assert.equal(sent.filter(m=>m.t==='hold'&&!m.reason).length,1);
  report(old,{ad:true});assert.equal(local,null);
  report(childEpoch);assert.equal(local.pageId,'B');assert.equal(local.rate,1);
  fromPage(frame,{t:'gone',binding:old},5,child);assert.equal(local.pageId,'B');
  const previous=childEpoch;bind(5);open('B');
  report(previous,{ad:true});assert.equal(local,null);
  report(childEpoch);
  for(const rate of [undefined,null,NaN,0,-1,Infinity,0.75,1,1.5,2]){
    room.state={pos:10,rate,at:8000,playing:true};
    const actual=Number.isFinite(rate)&&rate>0?rate:1;
    apply(true);assert.equal(commands.at(-1).value.pos,10+actual*2);
    assert.equal(commands.at(-1).value.rate,actual);
    room.waiting=true;apply(true);assert.equal(commands.at(-1).value.pos,10);
    assert.equal(commands.at(-1).value.playing,false);
    room.waiting=false;room.state.playing=false;apply(true);assert.equal(commands.at(-1).value.pos,10);
  }
  report(childEpoch,{buffering:true});assert.equal(lastHold,'buffering');
  clearFrame(child);clearFrame(child);assert.equal(lastHold,'');
  assert.equal(sent.filter(m=>m.t==='hold'&&!m.reason).length,2);
  invalidatePage(true);open('C');report(childEpoch);assert.equal(local,null);
  `
].join('\n');
runInNewContext(fixture,{assert,sent:[],commands:[],movie:id=>({id,url:id}),Date:{now:()=>10000},
  leadLag:0,setInterval(){},paint(){},pushPage(){}});
const content=readFileSync(new URL('../extension/content.js',import.meta.url),'utf8');
const handlers=content.slice(content.indexOf('  function restore()'),content.indexOf('  function event(e)'));
runInNewContext(handlers+`
  let expected={},playRejected,base=1.5,vid={paused:true,currentTime:10,playbackRate:1.5,
    play:()=>({catch:callback=>playRejected=callback})};
  let bound=true,binding=1,ad=false,tuning=0,releaseTimer,lastId='A',reports=[];
  function post(message){reports.push(message);}
  command({t:'cmd',op:'sync',value:{pos:10,playing:true,force:true}});
  assert.equal(vid.playbackRate,1);
  binding=2;playRejected();assert.equal(reports.length,0);
  command({t:'cmd',op:'sync',value:{pos:10,rate:2,playing:true,force:true}});
  assert.equal(vid.playbackRate,2);
  playRejected();assert.equal(reports[0].t,'failed');
`,{assert,clearTimeout(){}});
console.log('PASS frame lifetime, stale child reports, late rejection, same-tab rebind, wait release, rate fallback and projection');
