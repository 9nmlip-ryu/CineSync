// CineSync 私人同步服务。协议与 cloudflare-server 相同，运行在普通 Node.js 22 上。
// 只监听本机或容器网络，由反向代理提供 HTTPS / WSS。日志不记录邀请、昵称、聊天或媒体链接。
import {createServer} from 'node:http';
import {createHash, randomUUID} from 'node:crypto';
import {readFileSync, writeFileSync, renameSync, mkdirSync} from 'node:fs';
import {dirname, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {WebSocketServer} from 'ws';
import {Room} from './room.js';
import {CodeBook} from './codes.js';
import {LOGO, LOGO_STYLE} from './logo.js';

export const VERSION = '1.1.0';
const EXTENSION_ID = 'kaefmodcghmfdebcmpjefhkbecekhgmc';
const valid = s => typeof s === 'string' && /^[a-f0-9]{32}$/.test(s);
const random = () => randomUUID().replaceAll('-', '');
const digest = s => createHash('sha256').update(s).digest('hex');

export function config(env = process.env) {
  const flag = (v, d) => v == null || v === '' ? d : /^(1|true|yes|on)$/i.test(v);
  const origin = (env.PUBLIC_ORIGIN || '').replace(/\/+$/, '');
  let u;
  try { u = new URL(origin); } catch {}
  const local = u && (u.hostname === '127.0.0.1' || u.hostname === 'localhost' || u.hostname === '[::1]');
  if (!u || u.origin !== origin || (u.protocol !== 'https:' && !(u.protocol === 'http:' && local)))
    throw Error('PUBLIC_ORIGIN 必须是对外访问的 https 地址，例如 https://sync.example.com（不带路径）');
  return {
    origin,
    host: env.HOST || '127.0.0.1',
    port: +(env.PORT || 8787),
    requireCode: flag(env.REQUIRE_CODE, true),
    codesFile: env.CODES_FILE || 'data/codes.json',
    stateFile: env.STATE_FILE || '', // 为空则不落盘，重启后影厅消失
    trustProxy: flag(env.TRUST_PROXY, false),
    createPerMinute: Math.max(1, +(env.CREATE_PER_MINUTE || 8)),
    maxRooms: Math.max(1, +(env.MAX_ROOMS || 50)),
    allowedOrigins: (env.ALLOWED_ORIGINS || 'chrome-extension://' + EXTENSION_ID)
      .split(',').map(s => s.trim()).filter(Boolean),
    quiet: flag(env.QUIET, false),
  };
}

class Limiter {
  constructor(perMinute) { this.perMinute = perMinute; this.hits = new Map(); }
  take(key, now = Date.now()) {
    const list = (this.hits.get(key) || []).filter(t => now - t < 60000);
    if (list.length >= this.perMinute) { this.hits.set(key, list); return false; }
    list.push(now);
    this.hits.set(key, list);
    return true;
  }
  sweep(now = Date.now()) {
    for (const [k, v] of this.hits) if (!v.some(t => now - t < 60000)) this.hits.delete(k);
  }
}

export function start(cfg = config(), {now = Date.now} = {}) {
  const log = cfg.quiet ? () => {} : (...a) => console.log(new Date().toISOString(), ...a);
  const rooms = new Map(); // id -> Room
  const codes = new CodeBook(cfg.codesFile);
  const creating = new Limiter(cfg.createPerMinute);
  const failing = new Limiter(10); // 建房码错误次数
  let dirty = false;

  // ---------------------------------------------------------------- 可选的状态文件
  // 只保存影厅密钥和成员令牌的摘要、主控、播放状态与网页地址，不保存聊天、图片、昵称或成员列表。
  const persist = () => { if (cfg.stateFile) dirty = true; };
  function flush() {
    if (!cfg.stateFile || !dirty) return;
    dirty = false;
    const data = {version: 1, rooms: Object.fromEntries([...rooms].map(([id, room]) => [id, room.r]))};
    try {
      mkdirSync(dirname(resolve(cfg.stateFile)), {recursive: true});
      writeFileSync(cfg.stateFile + '.tmp', JSON.stringify(data), {mode: 0o600});
      renameSync(cfg.stateFile + '.tmp', cfg.stateFile);
    } catch (err) {
      log('状态文件写入失败', err.code || err.message);
    }
  }
  if (cfg.stateFile) {
    try {
      const data = JSON.parse(readFileSync(cfg.stateFile, 'utf8'));
      for (const [id, r] of Object.entries(data.rooms || {})) {
        if (!valid(id) || !r || r.expires <= now()) continue;
        r.emptySince = now(); // 给重连留出空房回收期
        r.waiting = false;
        rooms.set(id, new Room(r, {persist, now}));
      }
      log(`已恢复 ${rooms.size} 个影厅`);
    } catch (err) {
      if (err.code !== 'ENOENT') log('状态文件无法读取，已忽略', err.code || err.message);
    }
  }

  // ---------------------------------------------------------------- HTTP
  const security = {
    'Cache-Control': 'no-store',
    'Referrer-Policy': 'no-referrer',
    'X-Content-Type-Options': 'nosniff',
  };
  const cors = req => {
    const o = req.headers.origin;
    return o && cfg.allowedOrigins.includes(o)
      ? {'Access-Control-Allow-Origin': o, 'Vary': 'Origin'}
      : {};
  };
  const json = (req, res, status, body) => {
    res.writeHead(status, {...security, ...cors(req), 'Content-Type': 'application/json; charset=utf-8'});
    res.end(JSON.stringify(body));
  };
  const clientIp = req => {
    if (cfg.trustProxy) {
      const hops = String(req.headers['x-forwarded-for'] || '').split(',').map(s => s.trim()).filter(Boolean);
      if (hops.length) return hops[hops.length - 1];
    }
    return req.socket.remoteAddress || 'local';
  };
  const page = `<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="color-scheme" content="dark light"><title>M&amp;C · 一起看</title><style>body{background:#101216;color:#eef1f5;font:16px/1.8 system-ui;margin:16vh auto;padding:30px;max-width:520px}h1{line-height:0;margin:0 0 28px}p{color:#abb2bf}@media(prefers-color-scheme:light){body{background:#f3f5f8;color:#192232}p{color:#536174}}${LOGO_STYLE}</style>
<h1>${LOGO}</h1><p id="note">请安装或更新 M&amp;C 扩展后刷新本页，也可在桌面版「加入影厅」中粘贴完整邀请链接。</p>
<p id="info"></p></html>`;

  const server = createServer((req, res) => {
    const u = new URL(req.url, 'http://local');
    if (req.method === 'OPTIONS' && (u.pathname === '/rooms' || u.pathname === '/health')) {
      const h = cors(req);
      if (!h['Access-Control-Allow-Origin']) { res.writeHead(403, security); return res.end(); }
      res.writeHead(204, {...security, ...h, 'Access-Control-Allow-Methods': 'GET, POST',
        'Access-Control-Allow-Headers': 'X-Member, X-Create-Code', 'Access-Control-Max-Age': '600'});
      return res.end();
    }
    if (u.pathname === '/health' && req.method === 'GET')
      return json(req, res, 200, {service: 'CineSync', version: VERSION, ready: true, requireCode: cfg.requireCode});
    if ((u.pathname === '/' || u.pathname === '/join') && req.method === 'GET') {
      res.writeHead(200, {...security, 'Content-Type': 'text/html; charset=utf-8',
        'Content-Security-Policy': "default-src 'none'; style-src 'unsafe-inline'; frame-ancestors 'none'"});
      return res.end(page);
    }
    if (u.pathname === '/rooms' && req.method === 'POST') {
      req.resume();
      const token = req.headers['x-member'];
      if (!valid(token)) return json(req, res, 400, {error: '成员参数错误'});
      const ip = clientIp(req);
      if (cfg.requireCode) {
        // 同一来源一分钟内建房码错误达到 10 次后暂时拒绝，防止猜测
        if ((failing.hits.get(ip) || []).filter(t => now() - t < 60000).length >= 10)
          return json(req, res, 429, {error: '尝试过于频繁，请稍后重试'});
        let ok = null;
        try { ok = codes.check(req.headers['x-create-code']); } catch (err) {
          log('建房码文件无法读取', err.code || err.message);
          return json(req, res, 503, {error: '服务器的建房码配置有误，请联系服主'});
        }
        if (!ok) {
          failing.take(ip, now());
          return json(req, res, 403, {error: req.headers['x-create-code'] ? '建房码无效或已作废' : '这台服务器需要建房码'});
        }
      }
      if (!creating.take(ip, now())) return json(req, res, 429, {error: '创建过于频繁，请稍后重试'});
      if (rooms.size >= cfg.maxRooms) return json(req, res, 503, {error: '服务器影厅数已满，请稍后重试'});
      const id = random(), key = random();
      rooms.set(id, new Room(Room.create(digest(key), digest(token), now()), {persist, now}));
      persist();
      log(`创建影厅，当前 ${rooms.size} 个`);
      return json(req, res, 200, {link: cfg.origin + '/join#' + id + '.' + key});
    }
    return json(req, res, 404, {error: '地址无效'});
  });

  // ---------------------------------------------------------------- WebSocket
  const wss = new WebSocketServer({
    noServer: true,
    maxPayload: 4200000,
    perMessageDeflate: false,
    handleProtocols: protocols => protocols.has('cinesync') ? 'cinesync' : false,
  });
  server.on('upgrade', (req, socket, head) => {
    const u = new URL(req.url, 'http://local');
    const id = u.pathname.match(/^\/ws\/([a-f0-9]{32})$/)?.[1];
    const deny = (code, text) => {
      socket.end(`HTTP/1.1 ${code} ${text}\r\nConnection: close\r\nContent-Length: 0\r\n\r\n`);
    };
    if (!id || req.headers.upgrade?.toLowerCase() !== 'websocket') return deny(404, 'Not Found');
    const [v, k, who] = String(req.headers['sec-websocket-protocol'] || '').split(/,\s*/);
    if (v !== 'cinesync' || !valid(k) || !valid(who)) return deny(403, 'Forbidden');
    wss.handleUpgrade(req, socket, head, ws => {
      const room = rooms.get(id);
      ws.on('error', () => {});
      if (!room || room.r.key !== digest(k)) {
        try { ws.send(JSON.stringify({t: 'error', text: '影厅已关闭或邀请无效'})); } catch {}
        return ws.close(4003, 'rejected');
      }
      ws.isAlive = true;
      ws.on('pong', () => { ws.isAlive = true; });
      ws.on('message', (data, isBinary) => {
        try { room.message(ws, isBinary ? null : data.toString('utf8'), isBinary); } catch (err) {
          log('消息处理出错', err.name);
        }
      });
      ws.on('close', () => room.depart(ws));
      room.join(ws, digest(who), u.searchParams);
    });
  });

  // ---------------------------------------------------------------- 定时任务
  const timers = [
    setInterval(() => {
      for (const [id, room] of rooms) if (room.sweep()) { rooms.delete(id); persist(); }
      creating.sweep();
      failing.sweep();
    }, 15000),
    setInterval(() => {
      for (const ws of wss.clients) {
        if (!ws.isAlive) { ws.terminate(); continue; }
        ws.isAlive = false;
        try { ws.ping(); } catch {}
      }
    }, 30000),
    setInterval(flush, 2000),
  ];
  for (const t of timers) t.unref();

  server.headersTimeout = 15000;
  server.requestTimeout = 15000;
  server.listen(cfg.port, cfg.host, () => {
    const a = server.address();
    log(`CineSync 同步服务 ${VERSION} 已启动 · ${typeof a === 'object' ? a.address + ':' + a.port : a} · 建房码 ${cfg.requireCode ? '开启' : '关闭'} · 状态文件 ${cfg.stateFile ? '开启' : '关闭'}`);
  });
  const stop = () => new Promise(done => {
    for (const t of timers) clearInterval(t);
    flush();
    for (const ws of wss.clients) ws.terminate();
    server.close(() => done());
  });
  return {server, rooms, stop, cfg};
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  let svc;
  try {
    svc = start();
  } catch (err) {
    console.error(err.message);
    process.exit(1);
  }
  const quit = () => svc.stop().then(() => process.exit(0));
  process.on('SIGTERM', quit);
  process.on('SIGINT', quit);
}
