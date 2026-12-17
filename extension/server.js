// 内置同步服务器与地址规范化。用户添加的服务器保存在扩展存储里，只能在工具栏弹窗中确认添加。
const DEFAULT_SERVER="https://cinesync.9nmlip.workers.dev";
const CODE_PATTERN=/^CS(-[2-9A-HJ-NP-Z]{5}){4}$/;
function normalOrigin(text){
  let t=String(text||'').trim();
  if(!t)return '';
  if(!t.includes('://'))t='https://'+t;
  let u;try{u=new URL(t);}catch{return '';}
  const loop=['127.0.0.1','localhost','[::1]'].includes(u.hostname);
  if(!(u.protocol==='https:'||u.protocol==='http:'&&loop)||u.username||u.password||
     (u.pathname!=='/'&&u.pathname!=='')||u.search||u.hash||!u.hostname)return '';
  return u.origin;
}
function normalCode(text){return String(text||'').trim().toUpperCase().replace(/[\s_]+/g,'-');}
function validServer(origin){return origin===DEFAULT_SERVER;}

function roomAlias(value){
  return String(value||'').replace(/\s+/g,' ').trim().slice(0,20);
}
function phoneAlias(value){
  const digits=String(value||'').normalize('NFKC').replace(/[\s().\-‐‑–—\u200b-\u200f]/g,'');
  return /^\+?\d{10,15}$/.test(digits);
}
