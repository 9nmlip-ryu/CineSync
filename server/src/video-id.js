// Only public watch URLs leave a browser-only room. Never forward arbitrary query strings.
globalThis.movie = function movie(href) {
  let u;
  try { u = new URL(href); } catch { return null; }
  if (!/^https?:$/.test(u.protocol)) return null;
  const h = u.hostname, q = u.searchParams;
  if (/(^|\.)bilibili\.com$/.test(h)) {
    let m = u.pathname.match(/^\/video\/(BV[a-zA-Z0-9]+|av\d+)(?:\/|$)/);
    if (m) {
      const p = /^\d{1,5}$/.test(q.get('p')) ? Math.max(1,+q.get('p')) : 1;
      return {id:'bili:'+m[1]+':p'+p,url:'https://www.bilibili.com/video/'+m[1]+'/?p='+p};
    }
    m = u.pathname.match(/^\/bangumi\/play\/(ep\d+|ss\d+)(?:\/|$)/);
    if (m) return {id:'bili:'+m[1],url:'https://www.bilibili.com/bangumi/play/'+m[1]};
  }
  if (/(^|\.)youtube\.com$/.test(h) || h==='youtu.be') {
    const v = h==='youtu.be' ? u.pathname.slice(1) : u.pathname==='\/watch' ? q.get('v') :
      u.pathname.match(/^\/(?:shorts|live|embed)\/([\w-]+)/)?.[1];
    if (v && /^[\w-]{5,32}$/.test(v)) return {id:'yt:'+v,url:'https://www.youtube.com/watch?v='+v};
  }
  return null;
};
