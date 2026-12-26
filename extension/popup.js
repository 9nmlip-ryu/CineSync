chrome.tabs.query({active:true,currentWindow:true}).then(([tab])=>{
  const refresh=cinePanel(document.querySelector('main'),tab.id,tab.title,true);
  setInterval(refresh,1200);
  bookmarkToolbar(tab).catch(()=>{});

});
async function bookmarkToolbar(tab){
  // No page to save: open the room controls directly.
  if(!/^https?:\/\//i.test(tab.url||'')){const t=document.querySelector('#together');if(t)t.open=true;}
  if(!/^https?:\/\//i.test(tab.url)||tab.url.length>8192||tab.incognito)return;
  const panel=document.querySelector('#save'),title=panel.querySelector('input'),cat=panel.querySelector('select'),
        note=panel.querySelector('small'),btn=panel.querySelector('button');
  const meta=await chrome.tabs.sendMessage(tab.id,{op:'bookmarkMeta'},{frameId:0}).catch(()=>({}));
  const tracking=panel.querySelector('input[type=checkbox]');
  const proposed=inferBookmark({...meta,href:tab.url},tab.title),host=new URL(tab.url).host;
  panel.hidden=false;title.value=proposed.title;cat.value=proposed.category;
  // The page's own action comes first: right under the status, above the room controls.
  const section=document.querySelector('main section'),rule=section?.querySelector('hr');
  rule.after(panel);panel.classList.add('inline');
  for(const id of ['#create','#join'])section.querySelector(id).classList.remove('primary');
  panel.querySelector('span').textContent=new URL(tab.url).hostname.replace(/^www\./i,'');
  const key=await bookmarkKey(host,proposed.title);
  const line=document.createElement('div'),canvas=document.createElement('canvas');
  line.className='saving';note.before(line);line.append(canvas,note);canvas.hidden=true;
  const sign=cineSign(canvas);
  let existing=0,connected=false,busy=false,generation=0;
  function render(){
    btn.disabled=tracking.disabled=!connected||busy;
    btn.classList.toggle('primary',connected&&section.dataset.live!=='yes');
    note.hidden=!connected;
  }
  async function changed(){
    const online=section.dataset.desktop==='yes';
    if(connected===online){render();return;}
    connected=online;
    const request=++generation;
    busy=online;
    render();
    if(!online)return;
    note.textContent=proposed.basis+' · 仅更新集数和观看链接';
    try{
      const r=await libraryCall({op:'lookup',key,title:proposed.title});
      if(request!==generation)return;
      if(r.id<0){
        existing=r.id;if(title.value===proposed.title)title.value=r.title;
        if(cat.value===proposed.category)cat.value=r.category;
        tracking.checked=r.tracking!==false;
        btn.textContent='更新观看入口';note.textContent='已收藏'+(r.episode?' · '+r.episode:'')+' · 回看旧集不会自动回退';
      }else if(r.suggested&&proposed.basis!=='网页类型'&&cat.value===proposed.category){
        cat.value=r.suggested;note.textContent=r.basis+' · 仅保存当前页面链接';
      }
    }catch(e){if(request===generation)note.textContent=e.message;}
    finally{if(request===generation){busy=false;render();}}
  }
  section.addEventListener('roomstatus',changed);
  void changed();
  tracking.onchange=async()=>{
    if(!existing)return;
    busy=true;render();
    try{
      const r=await libraryCall({op:'tracking',id:existing,key,tracking:tracking.checked});
      if(!r.ok)throw Error('设置未保存，请检查桌面版是否已更新');
      note.textContent=tracking.checked?'已开启自动追集 · 仅在桌面影视库运行时更新':'已关闭自动追集';
    }catch(e){tracking.checked=!tracking.checked;note.textContent=e.message;}
    finally{busy=false;render();;}
  };
  btn.onclick=async()=>{
    if(!title.value.trim()||!cat.value){note.textContent='请确认片名和分类';return;}
    busy=true;render();canvas.hidden=false;sign(true);note.textContent='正在保存到影视库';
    try{
      const current=await chrome.tabs.get(tab.id);
      if(!current.active||current.incognito||current.url!==tab.url)throw Error('页面已经切换，请重新打开弹窗');
      const data={op:'save',key,id:existing,title:title.value.trim(),category:cat.value,url:episodeAddress(tab.url),episode:proposed.episode,tracking:tracking.checked};
      let r=await libraryCall(data);
      if(r.conflict&&confirm('已有同名作品，更新它的观看地址？'))r=await libraryCall({...data,id:r.conflict});
      if(!r.ok)throw Error(r.error||'未保存，可修改作品名后重试');
      if(tracking.checked&&meta.parts?.length){
        const row=await libraryCall({op:'lookup',key});
        if(row.id===r.id)await syncParts(row,key,meta,async()=>{
          const t=await chrome.tabs.get(tab.id);
          const check=await chrome.tabs.sendMessage(t.id,{op:'bookmarkMeta'},{frameId:0});
          return t.active&&!t.incognito&&t.url===tab.url&&check.href===meta.href&&check.heading===meta.heading;
        });
      }
      existing=r.id;note.textContent='已保存到影视库 · 本地资源';btn.textContent='更新观看入口';
    }catch(e){note.textContent=e.message;}finally{busy=false;render();sign(false);canvas.hidden=true;}
  };
}
