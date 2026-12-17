function cinePanel(root,tab,title,toolbar=false){
  const $=s=>root.querySelector(s);
  root.innerHTML='<style>'+
    '*{box-sizing:border-box}section{font:14px/1.6 "Microsoft YaHei",system-ui,sans-serif;width:322px;background:#191b22;color:#f1f1f4;padding:17px;border-radius:15px;max-height:min(88vh,565px);overflow:auto;scrollbar-width:thin;color-scheme:dark}'+
    'header,.row{display:flex;align-items:center;gap:9px}header{font-weight:650;font-size:18px;letter-spacing:.2px}img{width:29px}small{font-size:12px;color:#a9aebc}span{flex:1;overflow-wrap:anywhere}p{margin:9px 0;color:#b7bdcc;font-size:13px}input,button{border:0;font:inherit;border-radius:8px;color:#f7f7fb;padding:8px 12px;background:#30333f}button{cursor:pointer;font-weight:550}button:hover{filter:brightness(1.2)}button:disabled{opacity:.6}input,select{width:100%;background:#101218;margin:4px 0;outline-color:#73b6ff}select{border:0;font:inherit;border-radius:8px;color:#f7f7fb;padding:8px 10px}summary{cursor:pointer}details{margin:15px 0 3px}.row{margin:7px 0}.row button{padding:4px 9px;font-size:13px}.primary{background:#5aa7ff;color:#07192e}.full{width:100%;margin-top:8px}.danger,#error{color:#ff9987}#error:empty{display:none}#online{color:#86e2b4}#members{margin-top:11px;max-height:215px;overflow:auto;scrollbar-width:thin}hr{border:0;border-top:1px solid #323542;margin:13px 0}'+
    '#tabs,#modes{background:#101218;border-radius:10px;padding:3px;gap:3px}#tabs button,#modes button{flex:1;padding:7px 4px;background:transparent;color:#b9c1cf}#tabs button.selected,#modes button.selected{background:#30333e;color:#fff}#modes button.selected{color:#93c8ff}'+
    'textarea{width:100%;display:block;resize:none;font:inherit;background:#101218;color:inherit;border:0;border-radius:8px;outline-color:#73b6ff;padding:8px 10px}textarea[hidden],#modes[hidden]{display:none}#aliasText{white-space:nowrap;text-overflow:ellipsis;overflow:hidden}'+
    '</style><section><header><img alt="">CineSync<span></span><small>'+chrome.runtime.getManifest().version+'</small></header><p id="status">连接中…</p><p id="manual" hidden>各自打开同一集，再绑定本页。普通网站仅同步播放，不分享网址。</p><hr>'+
    '<div id="modes" class="row" hidden><button id="desktopMode">桌面版</button><button id="webMode">独立网页</button></div>'+
    '<div id="start" hidden><div class="row"><small>房间昵称</small><span id="aliasText"></span><button id="editAlias" type="button">修改</button></div>'+
    '<div class="row" id="tabs"><button id="makeTab">创建房间</button><button id="joinTab">加入房间</button></div><select id="server" hidden title="在哪台同步服务器上建房"></select><button id="create" class="primary full">创建房间</button><textarea rows="2" id="link" autocomplete="off" spellcheck="false" placeholder="粘贴房间邀请链接"></textarea><button class="primary full" id="join">加入网页房间</button></div>'+
    '<div id="live" hidden><div id="members"></div><button class="full" id="ctrl"></button><button class="primary full" id="bind">绑定本页</button><button class="full" id="unbind">解除网页绑定</button><button class="full" id="copy">复制邀请链接</button><button class="danger full" id="stop">退出房间</button></div><p id="error" role="status"></p>'+
    (toolbar?
    '<details id="manage" hidden><summary>同步服务器</summary><div id="slist"></div><input id="sorigin" autocomplete="off" placeholder="服主提供的地址，如 sync.example.com">'+
    '<input id="scode" autocomplete="off" type="password" placeholder="建房码（没有可留空）"><button id="sadd" class="full">保存</button>'+
    '<div id="sconfirm" hidden><p id="sconfirmText"></p><button id="strust" class="primary full">确认信任并添加</button></div></details>':'')+'</section>';
  $('img').src=chrome.runtime.getURL('icon48.png');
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
    editor.setAttribute('aria-label','房间昵称');editor.placeholder='输入房间昵称';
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
    busy=true;revision++;error('');$('#join').disabled=$('#create').disabled=true;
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
    if(!s.desktop)error('未连接桌面版。请启动 CineSync，启用同步观影，在「设置 → 浏览器扩展」开启扩展连接。');
  };
  $('#webMode').onclick=()=>{
    if(busy)return;
    if(s.desktop&&s.bound!=null)return error('请先解除网页绑定，桌面房间会保留。');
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
      $('#sconfirmText').textContent='首次使用 '+origin+'。创建或加入它上面的房间时，你的昵称、播放进度和网页地址会经过这台服务器。只信任你认识的服主提供的地址。';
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
    try{const next=await api('status');if(current!==revision)return;s=next;}catch{return error('扩展已更新，请刷新网页');}
    if(!s.ok)return error(s.text);
    if(s.active||s.desktop&&s.bound!=null)manualWeb=false;
    const desktop=desktopMode(),live=s.active||desktop&&(s.inRoom||s.cloudDesktop);
    $('#modes').hidden=!!s.active;
    $('#desktopMode').className=desktop?'selected':'';
    $('#webMode').className=desktop?'':'selected';
    showAlias();
    const lead=s.me&&s.me===s.leader;
    $('#start').hidden=live;$('#live').hidden=!live;
    $('#manual').hidden=!live||!s.localRoom;
    $('#join').textContent=desktop?'通过桌面版加入':'加入独立网页房间';
    $('#create').textContent=desktop?'通过桌面版建房':'独立网页建房';
    $('#create').disabled=busy;
    await loadServers();
    if(current!==revision)return;
    $('#server').hidden=desktop||servers.length<2;
    $('#status').textContent=(!manualWeb&&s.error) || ((desktop?'桌面版':'独立网页')+' · '+
      (!live?'未进房':!s.here?'尚未绑定本页':!s.connected?'连接中':s.waiting?'等待成员就绪':!s.video?'等待视频':'已绑定')+(s.rtt?' · '+s.rtt+' ms':''));
    $('#bind').hidden=s.here;
    $('#unbind').hidden=!desktop||s.bound==null;
    $('#stop').hidden=!s.active&&!s.cloudDesktop;
    $('#stop').textContent='退出房间';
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
