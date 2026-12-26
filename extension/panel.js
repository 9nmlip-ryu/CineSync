function cinePanel(root,tab,title,toolbar=false){
  const $=s=>root.querySelector(s);
  const modes='<div id="modes" class="row" hidden><button id="desktopMode">桌面版</button><button id="webMode">独立网页</button></div>';
  root.innerHTML=`<style>\n*{box-sizing:border-box}
[hidden]{display:none!important}
section,#save{
  color-scheme:dark;--bg:#0e1014;--card:#161920;--field:#0b0d11;--btn:#1f232c;--hover:#272c36;
  --stroke:#2a2f3a;--line:#232833;--ink:#eef1f6;--dim:#9aa3b2;--green:#5fd69a;--red:#ff9386;--accent:#72b7ff;--on:#07192e;
  color:var(--ink);font:14px/1.5 "Microsoft YaHei UI",system-ui,sans-serif;
  background:var(--bg);width:356px;padding:16px;scrollbar-width:thin;scrollbar-color:var(--stroke) transparent
}
@media(prefers-color-scheme:light){section,#save{color-scheme:light;--bg:#f3f5f8;--card:#fff;--field:#edf1f6;--btn:#e6eaf1;--hover:#dce4ed;--stroke:#cfd7e1;--line:#dee4eb;--ink:#192232;--dim:#536174;--green:#087343;--red:#ad382e;--accent:#236acb;--on:#fff}}
section{border-radius:16px;max-height:min(88vh,565px);overflow:auto}
main section{max-height:none;border-radius:0}
#save{background:var(--card);border-top:1px solid var(--line)}
#save.inline{width:auto;padding:0;background:none;border:0;margin:4px 0 16px}#save.inline h2{font-size:14px;margin:0 0 4px}
#save span{display:block;margin-top:8px;color:var(--dim);font-size:12px}#save h2{margin:0 0 12px;font-size:15px}
header,.row,#save label,.pair{display:flex;align-items:center;gap:8px}
header{min-height:30px}img{height:29px;display:block}
small,#save label{font-size:12px;color:var(--dim)}#save label{margin-top:12px}
#save small{display:block;overflow-wrap:anywhere}#save small:not(:empty){margin-top:8px}
#save button{width:100%;margin-top:12px}
#save select{width:100px;flex:none}#save input[type=checkbox]{width:16px;height:16px;margin:0;flex:none;accent-color:var(--accent)}
span{flex:1;min-width:0;overflow-wrap:anywhere}p{margin:8px 0;color:var(--dim);font-size:13px}
input,button,select,textarea{border:1px solid var(--stroke);font:inherit;border-radius:10px;color:inherit;padding:6px 12px;min-width:0;background:var(--btn);min-height:32px}
button{cursor:pointer;font-weight:550;transition:background .105s, opacity .105s}
button:hover{background:var(--hover)}button:active{opacity:.78}button:disabled{opacity:.52;cursor:default}
input,select,textarea{width:100%;background:var(--field);margin:4px 0;padding:8px 10px}
:focus-visible{outline:2px solid var(--accent);outline-offset:1px}
summary{cursor:pointer}details{margin-top:16px}details[open]>summary{margin-bottom:8px}
.row{margin:8px 0}.row button{padding:4px 8px;font-size:13px}
.primary,details#together>summary.primary{background:var(--accent);color:var(--on);border-color:transparent;font-weight:600}
.primary:hover{filter:brightness(1.06)}
.full{width:100%;margin-top:8px;min-height:40px}.danger,#error{color:var(--red)}
summary{cursor:pointer}summary:focus-visible,button:focus-visible,select:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
#nodesk>summary{list-style:none}#nodesk p{margin-bottom:0}
#server,#save select{appearance:none;padding-right:24px;background-image:linear-gradient(45deg,transparent 50%,var(--dim) 51%),linear-gradient(135deg,var(--dim) 50%,transparent 51%);background-size:5px 5px;background-position:right 13px center,right 8px center;background-repeat:no-repeat}
#roomSummary{color:var(--ink);font-weight:600}
details>summary{display:flex;align-items:center;justify-content:space-between;list-style:none}
details>summary::-webkit-details-marker{display:none}
details>summary::after{content:"⌄";margin-left:6px;transition:transform .12s}
details[open]>summary::after{transform:rotate(180deg)}
#separate{background:none;border:none;color:var(--dim);font-size:13px}
#separate:hover{color:var(--accent)}
#error:empty{display:none}#error{background:var(--card);padding:8px 12px;border-radius:10px}
.warn{background:color-mix(in srgb,#f2b56b 16%,var(--card));color:var(--warn,#f2b56b);border-radius:10px;padding:8px 12px;font-size:13px;margin:8px 0}
@media(prefers-color-scheme:light){.warn{--warn:#9a5410}}
details#together>summary{list-style:none;display:flex;align-items:center;justify-content:center;min-height:40px;border:1px solid var(--stroke);border-radius:10px;background:var(--btn);font-weight:550}
details#together>summary::-webkit-details-marker{display:none}details#together[open]>summary{margin-bottom:12px}
#online{color:var(--green)}#members{margin-top:12px;max-height:200px;overflow:auto;scrollbar-width:thin}
hr{border:0;border-top:1px solid var(--line);margin:12px 0}
#tabs,#modes{background:var(--field);border:1px solid var(--stroke);border-radius:10px;padding:4px;gap:4px}
#tabs button,#modes button{flex:1;padding:6px 4px;background:transparent;border:0;color:var(--dim)}
#tabs button.selected,#modes button.selected{background:var(--hover);color:var(--accent)}
textarea{display:block;resize:none}#aliasText{white-space:nowrap;text-overflow:ellipsis;overflow:hidden}
#state{display:flex;align-items:center;gap:8px;margin:8px 0;position:relative}#state p{margin:0}
#state i{width:8px;height:8px;border-radius:50%;background:var(--stroke);flex:none;transition:opacity .12s,margin .18s}
#state.on i{background:var(--green)}#state.wait i{opacity:0;margin-right:10px}
#state canvas{position:absolute;left:-1px;top:50%;width:20px;height:20px;margin-top:-10px}
#save .saving{display:flex;align-items:center;gap:6px;margin-top:8px}#save .saving:has(small[hidden]){display:none}
#save .saving small{margin:0!important}#save .saving canvas{width:18px;height:18px;flex:none}
@media(prefers-reduced-motion:reduce){button,#state i{transition:none}}\n`+
    '</style><section><header><img alt="M&amp;C"><span></span><small>'+chrome.runtime.getManifest().version+'</small></header><div id="state" class="wait"><i></i><canvas></canvas><p id="status">连接中</p></div><details id="nodesk" class="warn" hidden><summary>未检测到 M&amp;C 桌面版　如何开启</summary><p>启动 M&amp;C，在「设置 → 浏览器扩展」开启扩展连接。也可以独立使用网页影厅。</p></details><p id="manual" hidden>仅同步播放 · 不分享网址</p><hr>'+
    (toolbar?'':modes)+
    '<div id="start" hidden>'+(toolbar?'<details id="together"><summary>一起看…</summary>'+modes:'')+'<div class="row" id="aliasRow"><small>影厅昵称</small><span id="aliasText"></span><button id="editAlias" type="button">修改</button></div>'+
    '<div class="row" id="tabs"><button id="makeTab">创建影厅</button><button id="joinTab">加入影厅</button></div><select aria-label="同步服务器" id="server" hidden title="在哪台同步服务器上建房"></select><button id="create" class="primary full">创建影厅</button><textarea rows="2" id="link" aria-label="影厅邀请链接" autocomplete="off" spellcheck="false" placeholder="粘贴影厅邀请链接"></textarea><button class="primary full" id="join">加入网页影厅</button>'+(toolbar?'</details>':'')+'</div>'+
    '<div id="live" hidden><p id="roomSummary"></p><div id="members"></div><button class="full" id="ctrl"></button><button class="primary full" id="bind">绑定本页</button><button class="full" id="unbind">解除网页绑定</button><button class="full" id="copy">复制邀请链接</button><button class="danger full" id="stop">离开影厅</button><button class="full" id="separate" hidden>单独创建或加入网页影厅</button></div><p id="error" role="status"></p>'+
    (toolbar?
    '<details id="manage" hidden><summary>管理同步服务器</summary><div id="slist"></div><input id="sorigin" autocomplete="off" placeholder="服主提供的地址，如 sync.example.com">'+
    '<input id="scode" autocomplete="off" type="password" placeholder="建房码（没有可留空）"><button id="sadd" class="full">保存</button>'+
    '<div id="sconfirm" hidden><p id="sconfirmText"></p><button id="strust" class="primary full">确认信任并添加</button></div></details>':'')+'</section>';
  $('img').src=chrome.runtime.getURL('logo.svg');
  const sign=cineSign($('#state canvas'));
  function wait(on,text){
    $('#state').classList.toggle('wait',!!on);sign(on);
    if(text)$('#status').textContent=text;
  }
  wait(true);
  // The toolbar popup leads with the page's own actions; room buttons stay secondary there.
  if(toolbar){
    const prefs=document.createElement('details'),title=document.createElement('summary');
    title.textContent='影厅设置';
    prefs.id='roomOptions';prefs.append(title,$('#aliasRow'),$('#server'));
    $('#tabs').before(prefs);
  }
  const api=(op,v={})=>chrome.runtime.sendMessage({t:'ui',op,tab,title,...v});
  let s={},busy=false,lastList='',confirmReplace=false,manualWeb=false,alias=null,editor=null,revision=0;
  function error(msg=''){$('#error').textContent=msg;}
  const desktopMode=()=>!!s.desktop&&!manualWeb;
  function showAlias(){
    $('#aliasText').textContent=alias??(s.name||(desktopMode()?'使用桌面昵称':'朋友'));
  }
  // No account/password pair on the video site. Only create an editor after
  // an explicit click. Submissions use the confirmed alias, never a form value.
  function finishEdit(save){
    if(!editor)return true;
    const value=roomAlias(editor.value);
    if(save&&phoneAlias(value)){
      error('昵称疑似手机号，请改用其他昵称');
      editor.value='';editor.focus();return false;
    }
    if(save)alias=value||'朋友';
    editor.remove();editor=null;$('#editAlias').textContent='修改';showAlias();
    error();return true;
  }
  $('#editAlias').onclick=()=>{
    if(editor){finishEdit(true);return;}
    editor=document.createElement('textarea');
    editor.rows=1;editor.maxLength=20;editor.autocomplete='off';editor.spellcheck=false;
    editor.setAttribute('aria-label','影厅昵称');editor.placeholder='输入影厅昵称';
    editor.value=alias??(s.name||'');
    editor.onkeydown=e=>{
      if(e.isComposing)return;
      if(e.key==='Enter'||e.key==='Escape'){e.preventDefault();finishEdit(e.key==='Enter');}
    };
    $('#tabs').before(editor);$('#editAlias').textContent='确定';editor.focus();editor.select();
  };
  function enter(op,params){
    if(!finishEdit(true))return;
    const route=manualWeb?'web':s.desktop?'desktop':'auto';
    return run(op,{name:alias??s.name,route,...params});
  }
  async function run(op,v={}){
    if(busy)return;
    busy=true;revision++;error('');
    wait(true,{create:'正在创建影厅',join:'正在加入影厅',stop:'正在离开影厅',bind:'正在绑定本页',rebind:'正在绑定本页'}[op]||'正在处理');$('#join').disabled=$('#create').disabled=true;
    try{
      const r=await api(op,v);
      if(!r.ok){
        confirmReplace=!!(r.confirm||r.need_confirm);
        error(r.text);return;
      }
      confirmReplace=false;
      if(op==='create'||op==='join'||op==='stop'){manualWeb=false;alias=null;}
      $('#link').value='';
      if(op==='stop')lastList='';
    }catch{error('扩展连接已断开，请刷新网页');}
    finally{busy=false;$('#join').disabled=false;await refresh();}
  }
  function select(join){
    $('#makeTab').className=join?'':'selected';
    $('#joinTab').className=join?'selected':'';
    $('#link').hidden=$('#join').hidden=!join;
    $('#create').hidden=join;
    error();
  }
  select(false);
  $('#makeTab').onclick=()=>select(false);
  $('#joinTab').onclick=()=>{select(true);$('#link').focus();};
  $('#desktopMode').onclick=async()=>{
    if(busy)return;
    manualWeb=false;error();await refresh();
    if(!s.desktop)error('未连接桌面版。请启动 M&C，启用同步观影，在「设置 → 浏览器扩展」开启扩展连接。');
  };
  $('#separate').onclick=()=>{
    $('#webMode').click();
    if(toolbar)$('#together').open=true;
  };
  $('#webMode').onclick=()=>{
    if(busy)return;
    if(s.desktop&&s.bound!=null)return error('请先解除网页绑定，桌面影厅会保留。');
    manualWeb=true;error();refresh();
  };
  $('#create').onclick=()=>enter('create',{server:$('#server').value});
  $('#server').onchange=()=>api('pick',{origin:$('#server').value});
  let serverKey='',servers=[];
  async function loadServers(){
    let r;try{r=await api('servers');}catch{return;}
    if(!r?.ok)return;
    servers=r.servers;
    const key=JSON.stringify([r.servers,r.pick]);
    if(key===serverKey)return;
    serverKey=key;
    $('#server').replaceChildren(...servers.map(x=>{const o=document.createElement('option');o.value=x.origin;
      o.textContent='在「'+x.title+'」建房'+(x.needsCode&&!x.hasCode?'（需建房码）':'');return o;}));
    $('#server').value=r.pick;
    if(!toolbar)return;
    if(r.untrusted&&!$('#sorigin').value){$('#sorigin').value=r.untrusted;$('#manage').open=true;}
    $('#slist').replaceChildren(...servers.map(x=>{
      const row=document.createElement('div'),name=document.createElement('span');
      row.className='row';name.textContent=x.title+' · '+new URL(x.origin).host+(x.builtin?'（内置）':x.needsCode?(x.hasCode?'（已存建房码）':'（未填建房码）'):'');
      row.append(name);
      if(!x.builtin){
        const b=document.createElement('button');b.textContent='移除';
        b.onclick=async()=>{const r=await api('removeServer',{origin:x.origin});serverKey='';error(r.ok?'':r.text);loadServers();};
        row.append(b);
      }
      return row;
    }));
  }
  if(toolbar){
    $('#manage').hidden=false;
    $('#sadd').onclick=async()=>{
      error('');$('#sconfirm').hidden=true;
      const origin=normalOrigin($('#sorigin').value);
      if(!origin)return error('地址应形如 https://sync.example.com，不带路径');
      if(servers.some(x=>x.origin===origin)){
        if(!$('#scode').value.trim())return error('这台服务器已在列表中');
        const r=await api('setCode',{origin,code:$('#scode').value});
        if(!r.ok)return error(r.text);
        $('#scode').value='';serverKey='';return loadServers();
      }
      $('#sconfirmText').textContent='首次使用 '+origin+'。创建或加入它上面的影厅时，你的昵称、播放进度和网页地址会经过这台服务器。只信任你认识的服主提供的地址。';
      $('#sconfirm').hidden=false;$('#strust').dataset.origin=origin;
    };
    $('#strust').onclick=async()=>{
      const r=await api('addServer',{origin:$('#strust').dataset.origin,code:$('#scode').value});
      if(!r.ok)return error(r.text);
      $('#sconfirm').hidden=true;$('#sorigin').value=$('#scode').value='';serverKey='';loadServers();
    };
  }
  $('#join').onclick=()=>enter('join',{link:$('#link').value.trim(),force:confirmReplace});
  $('#link').onkeydown=e=>{if(e.key==='Enter'&&!e.isComposing){e.preventDefault();$('#join').click();}};
  $('#bind').onclick=()=>run(s.active?'rebind':'bind',{force:true});
  $('#stop').onclick=()=>run('stop');
  $('#unbind').onclick=()=>run('unbind');
  $('#copy').onclick=async()=>{
    try{await navigator.clipboard.writeText(s.link);$('#copy').textContent='已复制';setTimeout(()=>$('#copy').textContent='复制邀请链接',1800);}
    catch{error('请在工具栏弹窗里复制邀请链接');}
  };
  $('#ctrl').onclick=()=>s.me===s.leader?run('control',{all:!s.all}):run('request',{on:!s.members.find(x=>x.id===s.me)?.request});
  async function refresh(){
    if(busy)return;
    const current=++revision;
    try{const next=await api('status');if(current!==revision)return;s=next;}catch{wait(false);return error('扩展已更新，请刷新网页');}
    if(!s.ok){wait(false);return error(s.text);}
    if(s.active||s.desktop&&s.bound!=null)manualWeb=false;
    const desktop=desktopMode(),live=s.active||desktop&&(s.inRoom||s.cloudDesktop);
    $('#modes').hidden=!!s.active||(desktop&&live);
    $('#separate').hidden=!(desktop&&live&&!s.active&&s.bound==null);
    $('#nodesk').hidden=!!s.desktop||!!s.active;
    $('#desktopMode').className=desktop?'selected':'';
    $('#webMode').className=desktop?'':'selected';
    showAlias();
    const lead=s.me&&s.me===s.leader;
    $('#start').hidden=live;$('#live').hidden=!live;
    $('#manual').hidden=!live||!s.localRoom;
    $('#join').textContent=desktop?'通过桌面版加入':'加入独立网页影厅';
    $('#create').textContent=desktop?'通过桌面版建房':'独立网页建房';
    $('#create').disabled=busy;
    await loadServers();
    if(current!==revision)return;
    $('#server').hidden=desktop||servers.length<2;
    $('#status').textContent=(!manualWeb&&s.error) || ((desktop?'桌面版':'独立网页')+' · '+
      (!live?'未进房':!s.here?'尚未绑定本页':!s.connected?'连接中':s.waiting?'等待成员就绪':!s.video?'等待视频':'已绑定')+(s.rtt?' · '+s.rtt+' ms':''));
    wait(live&&s.here&&!s.connected&&!s.error);$('#state').classList.toggle('on',!!(s.desktop||s.active));
    $('#bind').hidden=s.here;
    $('#unbind').hidden=!desktop||s.bound==null;
    const count=s.active?s.members?.length:s.memberCount;
    const label=s.active?'独立网页影厅':s.roomLabel||'同步观影';
    $('#roomSummary').title=desktop&&live&&!s.cloudDesktop?'请在桌面版离开影厅':'';
    $('#roomSummary').textContent=live?label+(count?' · '+count+' 人':''):'';
    if(toolbar){
      const section=$('section');
      section.dataset.desktop=s.desktop?'yes':'no';
      section.dataset.live=live?'yes':'no';
      $('#bind').classList.toggle('primary',!!live&&!s.here);
      $('#together summary').classList.toggle('primary',!s.desktop&&!live);
      section.dispatchEvent(new Event('roomstatus'));
    }
    $('#stop').hidden=!s.active&&!s.cloudDesktop;
    $('#stop').textContent='离开影厅';
    $('#copy').hidden=!s.link;
    $('#ctrl').hidden=!s.active||!s.me;
    $('#ctrl').textContent=lead?(s.all?'所有人可控制进度  ·  点击锁定':'仅主控可操作  ·  点击解锁'):
      s.members?.find(x=>x.id===s.me)?.request?'撤销主控申请':'申请主控';
    const list=JSON.stringify([s.members,s.me,s.host,s.leader]);
    if(lastList!==list){
      lastList=list;$('#members').replaceChildren();
      for(const member of s.members||[]){
        const row=document.createElement('div'),label=document.createElement('span');
        label.textContent=member.name+(member.id===s.me?'（我）':'')+(member.id===s.host?' · 房主':'')+
          (member.id===s.leader?' · 主控':'')+(member.hold==='ad'?' · 广告':member.hold?' · 缓冲':'');
        row.className='row';row.append(label);
        if(lead&&member.id!==s.me){
          for(const op of member.request?['give','deny']:['give']){
            const b=document.createElement('button');b.textContent=op==='deny'?'拒绝':member.request?'同意':'转交';
            b.onclick=()=>run(op,{to:member.id});row.append(b);
          }
        }
        $('#members').append(row);
      }
    }
  }
  refresh.reset=()=>{revision++;manualWeb=false;alias=null;finishEdit(false);error();};
  refresh();return refresh;
}
