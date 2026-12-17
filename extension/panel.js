function cinePanel(root,tab,title,toolbar=false){
  const $=s=>root.querySelector(s);
  root.innerHTML='<style>'+
    '*{box-sizing:border-box}section{font:14px/1.6 "Microsoft YaHei",system-ui,sans-serif;width:322px;background:#191b22;color:#f1f1f4;padding:17px;border-radius:15px;max-height:min(88vh,565px);overflow:auto;scrollbar-width:thin;color-scheme:dark}'+
    'header,.row{display:flex;align-items:center;gap:9px}header{font-weight:650;font-size:18px;letter-spacing:.2px}img{width:29px}small{font-size:12px;color:#a9aebc}span{flex:1;overflow-wrap:anywhere}p{margin:9px 0;color:#b7bdcc;font-size:13px}input,button{border:0;font:inherit;border-radius:8px;color:#f7f7fb;padding:8px 12px;background:#30333f}button{cursor:pointer;font-weight:550}button:hover{filter:brightness(1.2)}button:disabled{opacity:.6}input,select{width:100%;background:#101218;margin:4px 0;outline-color:#73b6ff}select{border:0;font:inherit;border-radius:8px;color:#f7f7fb;padding:8px 10px}summary{cursor:pointer}details{margin:15px 0 3px}.row{margin:7px 0}.row button{padding:4px 9px;font-size:13px}.primary{background:#5aa7ff;color:#07192e}.full{width:100%;margin-top:8px}.danger,#error{color:#ff9987}#error:empty{display:none}#online{color:#86e2b4}#members{margin-top:11px;max-height:215px;overflow:auto;scrollbar-width:thin}hr{border:0;border-top:1px solid #323542;margin:13px 0}'+
    '#tabs{background:#101218;border-radius:10px;padding:3px;gap:3px}#tabs button{padding:7px 4px;background:transparent;color:#b9c1cf}#tabs button.selected{background:#30333e;color:#fff}'+
    '</style><section><header><img alt="">CineSync<span></span><small>'+chrome.runtime.getManifest().version+'</small></header><p id="status">连接中…</p><p id="manual" hidden>各自打开同一集，再绑定本页。普通网站仅同步播放，不分享网址。</p><hr>'+
    '<div id="start" hidden><input id="name" autocomplete="off" maxlength="20" placeholder="你的昵称"><div class="row" id="tabs"><button id="makeTab" style="flex:1">创建房间</button><button id="joinTab" style="flex:1">加入房间</button></div><select id="server" hidden title="在哪台同步服务器上建房"></select><button id="create" class="primary full">创建房间</button><input id="link" autocomplete="off" placeholder="粘贴房间邀请链接"><button class="primary full" id="join">加入网页房间</button></div>'+
    '<div id="live" hidden><div id="members"></div><button class="full" id="ctrl"></button><button class="primary full" id="bind">绑定本页</button><button class="full" id="copy">复制邀请链接</button><button class="danger full" id="stop">退出房间</button></div><p id="error" role="status"></p>'+
    '<details id="manage" hidden><summary>同步服务器</summary><div id="slist"></div><input id="sorigin" autocomplete="off" placeholder="服主提供的地址，如 sync.example.com">'+
    '<input id="scode" autocomplete="off" type="password" placeholder="建房码（没有可留空）"><button id="sadd" class="full">保存</button>'+
    '<div id="sconfirm" hidden><p id="sconfirmText"></p><button id="strust" class="primary full">确认信任并添加</button></div></details></section>';
  $('img').src=chrome.runtime.getURL('icon48.png');
  const api=(op,v={})=>chrome.runtime.sendMessage({t:'ui',op,tab,title,...v});
  let s={},busy=false,first=true,lastList='',confirmReplace=false;
  function error(msg=''){$('#error').textContent=msg;}
  async function run(op,v={}){
    if(busy)return;
    busy=true;error('');$('#join').disabled=true;
    try{
      const r=await api(op,v);
      if(!r.ok){
        confirmReplace=!!(r.confirm||r.need_confirm);
        error(r.text);return;
      }
      confirmReplace=false;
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
  $('#create').onclick=()=>run('create',{name:$('#name').value,server:$('#server').value});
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
  $('#join').onclick=()=>run('join',{name:$('#name').value,link:$('#link').value.trim(),force:confirmReplace});
  $('#link').onkeydown=e=>{if(e.key==='Enter')$('#join').click();};
  $('#bind').onclick=()=>run(s.active?'rebind':'bind',{force:true});
  $('#stop').onclick=()=>run('stop');
  $('#copy').onclick=async()=>{
    try{await navigator.clipboard.writeText(s.link);$('#copy').textContent='已复制';setTimeout(()=>$('#copy').textContent='复制邀请链接',1800);}
    catch{error('请在工具栏弹窗里复制邀请链接');}
  };
  $('#ctrl').onclick=()=>s.me===s.leader?run('control',{all:!s.all}):run('request',{on:!s.members.find(x=>x.id===s.me)?.request});
  async function refresh(){
    if(busy)return;
    try{s=await api('status');}catch{return error('扩展已更新，请刷新网页');}
    if(!s.ok)return error(s.text);
    if(first){$('#name').value=s.name||'';first=false;}
    const live=s.active||s.desktop&&(s.inRoom||s.cloudDesktop);
    const lead=s.me&&s.me===s.leader;
    $('#start').hidden=live;$('#live').hidden=!live;
    $('#manual').hidden=!live||!s.localRoom;
    $('#join').textContent='加入房间';
    $('#create').disabled=busy;
    await loadServers();
    $('#server').hidden=s.desktop||servers.length<2;
    $('#status').textContent=s.error || ((s.desktop?'桌面版':'独立网页')+' · '+
      (!live?'未进房':!s.here?'尚未绑定本页':!s.connected?'连接中':s.waiting?'等待成员就绪':!s.video?'等待视频':'已绑定')+(s.rtt?' · '+s.rtt+' ms':''));
    $('#bind').hidden=s.here;
    $('#stop').hidden=!s.active&&!s.here&&!s.cloudDesktop;
    $('#stop').textContent=s.active||s.cloudDesktop?'退出房间':'解除绑定';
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
  refresh();return refresh;
}
