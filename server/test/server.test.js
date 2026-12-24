// node --test test/  —— 只在 127.0.0.1 随机端口上运行
import test from 'node:test';
import assert from 'node:assert/strict';
import {mkdtempSync, readFileSync, existsSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {randomBytes} from 'node:crypto';
import {once} from 'node:events';
import WebSocket from 'ws';
import {start, config} from '../src/server.js';
import {CodeBook} from '../src/codes.js';

const hex = () => randomBytes(16).toString('hex');

async function boot(env = {}, opts = {}) {
  const dir = mkdtempSync(join(tmpdir(), 'cs-'));
  const cfg = config({PUBLIC_ORIGIN: 'https://sync.example.com', PORT: '0', QUIET: '1',
    CODES_FILE: join(dir, 'codes.json'), ...env});
  const svc = start(cfg, opts);
  await once(svc.server, 'listening');
  const base = 'http://127.0.0.1:' + svc.server.address().port;
  return {...svc, dir, base, book: new CodeBook(cfg.codesFile)};
}

async function create(base, code, token = hex(), headers = {}) {
  const res = await fetch(base + '/rooms', {method: 'POST', headers: {'X-Member': token,
    ...(code ? {'X-Create-Code': code} : {}), ...headers}});
  return {status: res.status, body: await res.json(), token};
}

function connect(base, link, token = hex(), query = 'pc=1&n=甲&tz=540') {
  const [id, key] = link.split('#')[1].split('.');
  const ws = new WebSocket(base.replace('http', 'ws') + '/ws/' + id + '?' + query, ['cinesync', key, token]);
  ws.inbox = [];
  ws.on('message', d => ws.inbox.push(JSON.parse(d)));
  return ws;
}

async function until(fn, ms = 3000) {
  const end = Date.now() + ms;
  while (!(await fn())) {
    if (Date.now() > end) throw Error('等待超时');
    await new Promise(r => setTimeout(r, 20));
  }
}

test('健康检查与 CORS', async () => {
  const s = await boot();
  try {
    const page = await (await fetch(s.base + '/join')).text();
    assert.match(page, /<title>M&amp;C/);
    assert.match(page, /<svg[^]*prefers-color-scheme|prefers-color-scheme[^]*<svg/);
    assert.match(page, /id="note"[^]*id="info"/);
    const h = await (await fetch(s.base + '/health')).json();
    assert.equal(h.ready, true);
    assert.equal(h.requireCode, true);
    const ok = await fetch(s.base + '/rooms', {method: 'OPTIONS', headers: {Origin: 'chrome-extension://kaefmodcghmfdebcmpjefhkbecekhgmc'}});
    assert.equal(ok.status, 204);
    assert.match(ok.headers.get('access-control-allow-headers'), /X-Create-Code/);
    const bad = await fetch(s.base + '/rooms', {method: 'OPTIONS', headers: {Origin: 'https://evil.example'}});
    assert.equal(bad.status, 403);
  } finally { await s.stop(); }
});

test('PUBLIC_ORIGIN 必须是 https', () => {
  assert.throws(() => config({PUBLIC_ORIGIN: 'http://sync.example.com'}));
  assert.throws(() => config({PUBLIC_ORIGIN: 'https://sync.example.com/path'}));
  assert.equal(config({PUBLIC_ORIGIN: 'http://127.0.0.1:8791'}).origin, 'http://127.0.0.1:8791');
});

test('建房码：每人独立、可作废、错误过多限流', async () => {
  const s = await boot();
  try {
    assert.equal((await create(s.base)).status, 403);
    const {code} = s.book.add('小明');
    const {code: other} = s.book.add('小红');
    const r = await create(s.base, code.toLowerCase().replaceAll('-', ' '));
    assert.equal(r.status, 200);
    assert.match(r.body.link, /^https:\/\/sync\.example\.com\/join#[a-f0-9]{32}\.[a-f0-9]{32}$/);
    assert.ok(!readFileSync(s.book.file, 'utf8').includes(code), '文件里不应保存建房码原文');
    s.book.revoke('小明');
    assert.equal((await create(s.base, code)).status, 403);
    assert.equal((await create(s.base, other)).status, 200);
    for (let i = 0; i < 10; i++) await create(s.base, 'CS-AAAAA-AAAAA-AAAAA-AAAAA');
    assert.equal((await create(s.base, other)).status, 429);
  } finally { await s.stop(); }
});

test('关闭建房码时按来源限制建房频率', async () => {
  const s = await boot({REQUIRE_CODE: 'false', CREATE_PER_MINUTE: '3'});
  try {
    for (let i = 0; i < 3; i++) assert.equal((await create(s.base)).status, 200);
    assert.equal((await create(s.base)).status, 429);
  } finally { await s.stop(); }
});

test('入房、主控、满员、替换与关闭码', async () => {
  const s = await boot({REQUIRE_CODE: 'false'});
  try {
    const host = await create(s.base);
    const bad = connect(s.base, host.body.link.replace(/\.[a-f0-9]{32}$/, '.' + hex()));
    const [code] = await once(bad, 'close');
    assert.equal(code, 4003);
    assert.equal(bad.inbox[0].t, 'error');
    const a = connect(s.base, host.body.link, host.token);
    await until(() => a.inbox.some(m => m.t === 'room'));
    const room = a.inbox.find(m => m.t === 'room');
    assert.equal(room.leader, room.host);
    const guests = [];
    for (let i = 0; i < 7; i++) guests.push(connect(s.base, host.body.link, hex(), 'n=网页' + i));
    await until(() => a.inbox.filter(m => m.t === 'room').at(-1).members.length === 8);
    const ninth = connect(s.base, host.body.link);
    const [full] = await once(ninth, 'close');
    assert.equal(full, 4003);
    assert.match(ninth.inbox[0].text, /房间已满/);
    const again = connect(s.base, host.body.link, host.token);
    const [replaced] = await once(a, 'close');
    assert.equal(replaced, 4001);
    await until(() => again.inbox.some(m => m.t === 'welcome'));
    for (const w of [again, ...guests]) w.close();
  } finally { await s.stop(); }
});

test('消息大小、频率、二进制帧与语音转发限制', async () => {
  const s = await boot({REQUIRE_CODE: 'false'});
  try {
    const {body} = await create(s.base);
    const web = connect(s.base, body.link, hex(), 'n=网页');
    await until(() => web.inbox.some(m => m.t === 'welcome'));
    web.send(JSON.stringify({t: 'ping', pad: 'x'.repeat(5000)}));
    assert.equal((await once(web, 'close'))[0], 4003);
    const pc = connect(s.base, body.link);
    const other = connect(s.base, body.link);
    await until(() => pc.inbox.some(m => m.t === 'welcome') && other.inbox.some(m => m.t === 'welcome'));
    pc.send(JSON.stringify({t: 'v', seq: 1, d: 'AAAA'}));
    await new Promise(r => setTimeout(r, 200));
    assert.ok(!other.inbox.some(m => m.t === 'v'), '不应转发语音');
    other.send(Buffer.from([1, 2, 3]), {binary: true});
    assert.equal((await once(other, 'close'))[0], 4003);
    for (let i = 0; i < 40; i++) pc.send(JSON.stringify({t: 'ping', ts: i}));
    assert.equal((await once(pc, 'close'))[0], 4003);
  } finally { await s.stop(); }
});

test('主控分享影片，桌面成员分享资源，网页端不接收本地资源', async () => {
  const s = await boot({REQUIRE_CODE:'false'});
  try {
    const {body:{link},token} = await create(s.base);
    const a = connect(s.base,link,token);
    await until(() => a.inbox.some(m => m.t === 'welcome'));
    const b = connect(s.base,link);
    const browser = connect(s.base,link,hex(),'pc=0');
    await until(() => [b,browser].every(w => w.inbox.some(m => m.t === 'welcome')));
    const probe = (run,size=8) => JSON.stringify({t:'align_probe',run,points:[{d:'z'.repeat(size)},{d:'x'}]});
    b.send(probe('observer'));
    a.send(probe('oversize',14000));
    a.send(probe('ok'));
    b.send(JSON.stringify({t:'media', data:'forged'}));
    a.send(JSON.stringify({t:'media', data:'selected'}));
    b.send(JSON.stringify({t:'resource', data:'z'.repeat(20000)}));
    await until(() => b.inbox.some(m => m.t === 'media' && m.data === 'selected')
      && a.inbox.some(m => m.t === 'resource' && m.data.length === 20000));
    assert.ok(!a.inbox.some(m => m.data === 'forged'||m.t==='align_probe'));
    assert.deepEqual(b.inbox.filter(m => m.t==='align_probe').map(m => m.run),['ok']);
    assert.ok(!browser.inbox.some(m => m.t==='align_probe'));
    assert.ok(!browser.inbox.some(m => ['media','resource'].includes(m.t)));
    a.close(); b.close(); browser.close();
  } finally { await s.stop(); }
});

test('普通网页仅同步播放，地址留在本机，网页成员不接收桌面资源', async () => {
  const s=await boot({REQUIRE_CODE:'false'});
  try{
    const {body:{link},token}=await create(s.base);
    const a=connect(s.base,link,token,'pc=0'),b=connect(s.base,link,hex(),'pc=0'),pc=connect(s.base,link);
    await until(()=>[a,b,pc].every(w=>w.inbox.some(m=>m.t==='welcome')));
    const url='https://example.org/watch/episode/9?token=private';
    a.send(JSON.stringify({t:'page',local:true,url}));
    await until(()=>b.inbox.some(m=>m.page?.id==='local'));
    const room=b.inbox.find(m=>m.page?.id==='local');
    assert.deepEqual(room.page,{id:'local',url:''});
    a.send(JSON.stringify({t:'hb',rev:room.revision,seq:room.seq,pageId:'local',pos:12,rate:1.5,playing:true,dur:400,rtt:.1,check:{kind:'file',ep:'S01E09',path:'private'}}));
    await until(()=>b.inbox.some(m=>m.t==='hb'&&m.state.rate===1.5));
    const beat=b.inbox.find(m=>m.t==='hb'&&m.state.rate===1.5);
    assert.deepEqual(beat.check,{kind:'file',ep:'S01E09'});
    assert.equal(beat.dur,400);
    b.send(JSON.stringify({t:'state',rev:room.revision,pageId:'local',pos:37,rate:1,playing:false}));
    await until(()=>a.inbox.some(m=>m.t==='state'&&m.state.pos===37&&!m.state.playing));
    pc.send(JSON.stringify({t:'resource',data:'desktop only'}));
    await until(()=>pc.inbox.some(m=>m.t==='resource'));
    for(const w of [a,b]){
      assert.ok(!w.inbox.some(m=>m.t==='resource'||JSON.stringify(m).includes('private')));
      w.close();
    }
    pc.close();
  }finally{await s.stop();}
});

test('聊天只转发不保存；状态文件不含昵称和聊天，重启后房间可继续', async () => {
  const dir = mkdtempSync(join(tmpdir(), 'cs-state-'));
  const stateFile = join(dir, 'rooms.json');
  let s = await boot({REQUIRE_CODE: 'false', STATE_FILE: stateFile});
  let link, token;
  try {
    const r = await create(s.base);
    ({link} = r.body); token = r.token;
    const a = connect(s.base, link, token, 'pc=1&n=秘密昵称');
    const b = connect(s.base, link, hex(), 'pc=1&n=乙');
    await until(() => a.inbox.some(m => m.t === 'welcome') && b.inbox.some(m => m.t === 'welcome'));
    const cine = {id:'0123456789abcdef0123456789abcdef',film:'测试片',at:12};
    a.send(JSON.stringify({t: 'chat', text: '只给朋友看的话', img: 'data'.repeat(10), cine}));
    await until(() => b.inbox.some(m => m.t === 'chat' && m.text === '只给朋友看的话'));
    assert.deepEqual(b.inbox.find(m=>m.t==='chat'&&m.text==='只给朋友看的话').cine,cine);
    a.send(JSON.stringify({t: 'page', url: 'https://www.bilibili.com/video/BV1xx411c7mD?p=2&spm=abc'}));
    await until(() => b.inbox.some(m => m.t === 'room' && m.page?.id === 'bili:BV1xx411c7mD:p2'));
    await new Promise(r => setTimeout(r, 2300));
    const saved = readFileSync(stateFile, 'utf8');
    for (const secret of ['只给朋友看的话', '秘密昵称', link.split('.').at(-1), token, 'spm=abc'])
      assert.ok(!saved.includes(secret), '状态文件包含了 ' + secret);
    a.close(); b.close();
  } finally { await s.stop(); }
  s = await boot({REQUIRE_CODE: 'false', STATE_FILE: stateFile});
  try {
    const a = connect(s.base, link, token);
    await until(() => a.inbox.some(m => m.t === 'room'));
    const room = a.inbox.find(m => m.t === 'room');
    assert.equal(room.page.id, 'bili:BV1xx411c7mD:p2');
    assert.equal(room.leader, room.host);
    a.close();
  } finally { await s.stop(); }
});

test('默认不落盘：没有 STATE_FILE 时不写任何房间文件', async () => {
  const s = await boot({REQUIRE_CODE: 'false'});
  try {
    const {body} = await create(s.base);
    const a = connect(s.base, body.link);
    await until(() => a.inbox.some(m => m.t === 'welcome'));
    a.close();
    await new Promise(r => setTimeout(r, 2200));
    assert.ok(!existsSync(join(s.dir, 'rooms.json')));
  } finally { await s.stop(); }
});

test('空房 10 分钟后回收，房间 24 小时后过期', async () => {
  let clock = Date.now();
  const s = await boot({REQUIRE_CODE: 'false'}, {now: () => clock});
  try {
    const {body} = await create(s.base);
    const id = body.link.split('#')[1].split('.')[0];
    const room = s.rooms.get(id);
    clock += 9 * 60000;
    assert.equal(room.sweep(), false);
    clock += 2 * 60000;
    assert.equal(room.sweep(), true);
    const r2 = await create(s.base);
    const a = connect(s.base, r2.body.link);
    await until(() => a.inbox.some(m => m.t === 'welcome'));
    const room2 = s.rooms.get(r2.body.link.split('#')[1].split('.')[0]);
    clock += 86400000;
    a.send(JSON.stringify({t: 'ping', ts: 1}));
    assert.equal((await once(a, 'close'))[0], 4003);
    assert.equal(room2.sweep(), true);
  } finally { await s.stop(); }
});
