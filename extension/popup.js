chrome.tabs.query({active:true,currentWindow:true}).then(([tab])=>{
  const refresh=cinePanel(document.querySelector('main'),tab.id,tab.title,true);
  setInterval(refresh,1200);
  bookmarkToolbar(tab).catch(()=>{});

});
function libraryCall(data){
  return new Promise((resolve,reject)=>{
    const s=new WebSocket('ws://127.0.0.1:52522');
    const finish=r=>{clearTimeout(timer);s.close();r?resolve(r):reject(Error('请打开原生版 CineSync 并启用影视库'))};
    const timer=setTimeout(()=>finish(),3000);
    s.onopen=()=>s.send(JSON.stringify(data));s.onerror=()=>finish();
    s.onmessage=e=>{try{finish(JSON.parse(e.data))}catch{finish()}};
  });
}
async function bookmarkToolbar(tab){
  if(!/^https?:\/\//i.test(tab.url)||tab.url.length>8192||tab.incognito)return;
  const panel=document.querySelector('#save'),title=panel.querySelector('input'),cat=panel.querySelector('select'),
        note=panel.querySelector('small'),btn=panel.querySelector('button');
  const meta=await chrome.tabs.sendMessage(tab.id,{op:'bookmarkMeta'},{frameId:0}).catch(()=>({}));
  const proposed=inferBookmark(meta||{},tab.title),host=new URL(tab.url).host;
  panel.hidden=false;title.value=proposed.title;cat.value=proposed.category;
  panel.querySelector('span').textContent=proposed.episode+'  '+host.slice(0,26);
  note.textContent=proposed.basis+' · 仅保存当前页面链接';
  const key=Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',new TextEncoder().encode(host+'|'+proposed.title.toLowerCase()))),b=>b.toString(16).padStart(2,'0')).join('');
  let existing=0;
  btn.disabled=true;
  try{
    const r=await libraryCall({op:'lookup',key,title:proposed.title});
    if(r.id<0){
      existing=r.id;title.value=r.title;cat.value=r.category;
      btn.textContent='更新观看入口';note.textContent='已收藏 · 更新到当前页，保留原片名和分类';
    }else if(r.suggested&&proposed.basis!=='网页类型'&&cat.value===proposed.category){
      cat.value=r.suggested;note.textContent=r.basis+' · 仅保存当前页面链接';
    }
  }catch(e){note.textContent=e.message;}
  btn.disabled=false;
  btn.onclick=async()=>{
    if(!title.value.trim()||!cat.value){note.textContent='请确认片名和分类';return;}
    btn.disabled=true;
    try{
      const current=await chrome.tabs.get(tab.id);
      if(current.url!==tab.url)throw Error('页面已经切换，请重新打开弹窗');
      const data={op:'save',key,id:existing,title:title.value.trim(),category:cat.value,url:tab.url,episode:proposed.episode};
      let r=await libraryCall(data);
      if(r.conflict&&confirm('已有同名作品，更新它的观看地址？'))r=await libraryCall({...data,id:r.conflict});
      if(!r.ok)throw Error(r.error||'未保存，可修改作品名后重试');
      existing=r.id;note.textContent='已保存到影视库 · 本地资源';btn.textContent='更新观看入口';
    }catch(e){note.textContent=e.message;}finally{btn.disabled=false}
  };
}
