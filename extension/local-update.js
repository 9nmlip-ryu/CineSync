// Unpacked installation only. CineSync stages the entire verified package
// before swapping the directory. getManifest() remains the running version.
function localUpdateChecker(busy) {
  let pending=false;
  return async function check() {
    if(pending || busy())return;
    pending=true;
    try {
      const running=chrome.runtime.getManifest();
      const r=await fetch(chrome.runtime.getURL('manifest.json'),{cache:'no-store'});
      if(!r.ok)return;
      const next=await r.json();
      if(!running.key || next.key!==running.key || next.manifest_version!==3 ||
         !/^\d{1,5}(\.\d{1,5}){2}$/.test(next.version))return;
      const parts=next.version.split('.').map(Number);
      const now=running.version.split('.').map(Number);
      const diff=parts.findIndex((n,i)=>n!==now[i]);
      if(diff<0 || parts[diff]<=now[diff] || parts.some(n=>n>65535))return;
      const id=running.version+'>'+next.version;
      const last=(await chrome.storage.local.get('lastReload')).lastReload;
      if(busy() || (last?.id===id && Date.now()-last.time<300000))return;
      await chrome.storage.local.set({lastReload:{id,time:Date.now()}});
      if(!busy())chrome.runtime.reload();
      else await chrome.storage.local.remove('lastReload');
    } catch {
      // Directory replacement, browser shutdown or an unavailable extension
      // resource. Keep the running version and retry when next awake and idle.
    } finally {pending=false;}
  };
}
