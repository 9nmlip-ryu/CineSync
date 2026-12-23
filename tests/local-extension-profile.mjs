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
  // Edge can load the fixture without the Chromium developer-mode toolbar.
  const loaded=async()=> (await call('Target.getTargets')).targetInfos.some(t=>
    t.type==='service_worker'&&/^chrome-extension:\/\/[a-p]{32}\/background\.js$/.test(t.url));
  if(await loaded())return call('Target.createTarget',{url});
  const {targetId}=await call('Target.createTarget',{url:'chrome://extensions/'});
  const {sessionId}=await call('Target.attachToTarget',{targetId,flatten:true});
  let enabled=false;
  for(let i=0;i<45&&!enabled;i++){
    await delay(120);
    // The switch on the page shows "on" before the setting is stored, and the page can still
    // put it back while it loads. Set the profile value and read it back where possible.
    const {result}=await call('Runtime.evaluate',{awaitPromise:true,returnByValue:true,expression:`(async()=>{
      const api=globalThis.chrome?.developerPrivate;
      if(api?.updateProfileConfiguration&&api.getProfileConfiguration){
        await api.updateProfileConfiguration({inDeveloperMode:true});
        return (await api.getProfileConfiguration()).inDeveloperMode;
      }
      const b=document.querySelector("extensions-manager")?.shadowRoot?.querySelector("extensions-toolbar")?.shadowRoot?.querySelector("#devMode");
      if(!b)return false;
      if(!b.checked){b.click();return false;}
      return true;
    })()`},sessionId);
    enabled=result.value||await loaded();
  }
  if(!enabled)throw Error('Unable to enable developer mode in test profile');
  await call('Target.createTarget',{url});
}
