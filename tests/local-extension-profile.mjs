import {setTimeout as delay} from 'node:timers/promises';

// New Chromium profiles can defer an unpacked extension until developer
// mode is enabled. Only operate on this test's inherited browser pipes.
export async function openFixture(browser,url){
  if (!/^http:\/\/127\.0\.0\.1:\d+\//.test(url))throw Error('Local fixture required');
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
    const timer=setTimeout(()=>reject(Error('Timeout '+method)),15000);
    calls.set(id,r=>{clearTimeout(timer);r.error?reject(Error(r.error.message)):resolve(r.result);});
    browser.stdio[3].write(JSON.stringify({id,method,params,sessionId})+'\0');
  });
}
  const {targetId}=await call('Target.createTarget',{url:'chrome://extensions/'});
  const {sessionId}=await call('Target.attachToTarget',{targetId,flatten:true});
  let enabled=false;
  for(let i=0;i<45&&!enabled;i++){
    await delay(120);
    const {result}=await call('Runtime.evaluate',{expression:'(()=>{const b=document.querySelector("extensions-manager")?.shadowRoot?.querySelector("extensions-toolbar")?.shadowRoot?.querySelector("#devMode"); if(!b)return false; if(!b.checked){b.click();return false;} return true;})()'},sessionId);
    enabled=result.value;
  }
  if(!enabled)throw Error('Unable to enable developer mode in test profile');
  await call('Target.createTarget',{url});
}
