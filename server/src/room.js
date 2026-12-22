// CineSync 房间：按 cloudflare-server/src/index.js 的协议、字段和时序一比一移植到普通 Node 进程。
// 不转发语音（v），不保存聊天文字和图片；房间只在内存里，可选把最少的房间状态写入状态文件。
import './video-id.js';

export const MAX_MEMBERS = 8;
export const ROOM_LIFETIME = 86400000; // 24 小时
export const EMPTY_GRACE = 600000; // 空房 10 分钟后回收
export const MEMBER_TIMEOUT = 60000; // 60 秒没有消息视为掉线
const SEATS = ['C3', 'C4', 'B3', 'B4', 'C2', 'C5', 'B2', 'B5', 'A3', 'D3'];

// Ephemeral source comparison hints only. Never persist or forward raw filenames.
function diagnostics(m) {
  const out = {};
  if (Number.isFinite(m.dur) && m.dur > 0 && m.dur < 1e7) out.dur = m.dur;
  if (Number.isFinite(m.rtt) && m.rtt >= 0 && m.rtt < 30) out.rtt = m.rtt;
  const c = m.check;
  if (c?.kind === 'web' || c?.kind === 'file') {
    out.check = {kind: c.kind};
    for (const [k, pattern] of [['tag', /^[a-f0-9]{24}$/], ['ep', /^S\d{1,2}E\d{1,4}$/], ['year', /^\d{4}$/]])
      if (typeof c[k] === 'string' && pattern.test(c[k])) out.check[k] = c[k];
  }
  return out;
}
const OPEN = 1;
const sendText = (ws, data) => {
  try {
    if (ws.readyState === OPEN) ws.send(data);
  } catch {}
};
const send = (ws, m) => {
  try { sendText(ws, JSON.stringify(m)); } catch {}
};
// 群发时只序列化一次，所有接收者共用同一段文本。
const sendAll = (list, m) => {
  if (!list.length) return;
  let data;
  try { data = JSON.stringify(m); } catch { return; }
  for (const w of list) sendText(w, data);
};
const projected = (s, now) => s.pos + (s.playing ? Math.max(0, now - s.at) * s.rate / 1000 : 0);
const validPlay = b => b && typeof b.playing === 'boolean' && Number.isFinite(b.pos) &&
  b.pos >= 0 && b.pos <= 604800 && Number.isFinite(b.rate) && b.rate >= 0.1 && b.rate <= 16;
const validPos = x => Number.isFinite(x) && Math.abs(x) <= 604800;
const text = (v, n) => typeof v === 'string' ? v.slice(0, n) : '';

export class Room {
  constructor(record, hooks = {}) {
    this.r = record; // 与 Worker 的 this.r 相同的字段
    this.members = new Map(); // ws -> 成员附加信息（Worker 的 attachment）
    this.persist = hooks.persist || (() => {});
    this.now = hooks.now || Date.now;
  }

  static create(keyHash, hostHash, now = Date.now()) {
    return {key: keyHash, host: hostHash, leader: hostHash, all: true, seq: 0, page: null, state: null,
      revision: 0, waiting: false, expires: now + ROOM_LIFETIME, created: now};
  }

  peers() {
    return [...this.members].filter(([w, a]) => w.readyState === OPEN && !a.left).map(([w]) => w);
  }

  member(w) { return this.members.get(w); }

  broadcast(msg, skip) {
    sendAll(this.peers().filter(w => w !== skip), msg);
  }

  desktop(m, skip, only) {
    sendAll(this.peers().filter(p => {
      const b = this.member(p);
      return p !== skip && b.pc && (!only || b.id === only);
    }), m);
  }

  snapshot() {
    const {host, leader, all, seq, page, state, revision, waiting, expires} = this.r;
    return {t: 'room', schedule: this.r.schedule, calib: this.r.calib, host, leader, all, seq, page, state,
      revision, waiting, expires, at: this.now(),
      members: this.peers().map(w => {
        const {id, name, hold, request, pc, seat, src, tz, offset, offset_on} = this.member(w);
        return {id, name, hold, request, pc, seat, src, tz, offset, offset_on, voice: false, chatV1: !!this.member(w).chatV1};
      })};
  }

  save() {
    this.persist();
    this.broadcast(this.snapshot());
  }

  updateWaiting() {
    const wait = this.peers().some(w => !!this.member(w).hold), r = this.r;
    if (wait === r.waiting) return;
    const now = this.now();
    if (r.state) {
      if (wait) {
        r.resume = r.state.playing;
        r.state = {...r.state, pos: projected(r.state, now), at: now, playing: false};
      } else r.state = {...r.state, playing: !!r.resume, at: now};
    }
    r.waiting = wait;
    r.seq++;
  }

  // 已通过房间密钥校验的连接。params 为 /ws/{id} 的查询参数。
  join(w, id, params) {
    const r = this.r, now = this.now();
    const rejectWS = message => {
      this.members.set(w, {left: true});
      send(w, {t: 'error', text: message});
      w.close(4003, 'rejected');
    };
    if (now >= r.expires) return rejectWS('房间已关闭或邀请无效');
    const peers = this.peers().filter(p => p !== w);
    const old = peers.find(p => this.member(p).id === id);
    if (!old && peers.length >= MAX_MEMBERS) return rejectWS('房间已满（最多 8 人）');
    if (old) {
      this.member(old).left = true;
      try { old.close(4001, 'replaced'); } catch {}
    }
    const name = (params.get('n') || '朋友').trim().slice(0, 20);
    const pc = params.get('pc') === '1';
    const occupied = new Set(peers.map(p => this.member(p).seat));
    const seat = SEATS.find(s => !occupied.has(s));
    const tz = Math.max(-720, Math.min(840, parseInt(params.get('tz')) || 0));
    this.members.set(w, {id, name, pc, seat, tz, chatV1: params.get('chatV1') === '1', src: pc ? '桌面' : '网页', hold: null, request: false,
      seen: now, window: now, count: 0, offset: 0, offset_on: false});
    if (!this.peers().some(p => this.member(p).id === r.leader))
      r.leader = this.peers().some(p => this.member(p).id === r.host) ? r.host : id;
    delete r.emptySince;
    this.updateWaiting();
    send(w, {t: 'welcome', id, chatV1: true});
    this.save();
  }

  message(w, data, isBinary) {
    const r = this.r, a = this.member(w), now = this.now();
    if (!a || a.left) return;
    if (now >= r.expires) return this.close(w, 4003, 'expired');
    if (isBinary) return this.close(w, 4003, 'size');
    if (typeof data !== 'string' || data.length > (a.pc ? 4010000 : 4096)) return this.close(w, 4003, 'size');
    let m; try { m = JSON.parse(data); } catch { return; }
    if (!m || typeof m.t !== 'string') return;
    if (now - a.window > 1000) { a.window = now; a.count = 0; }
    if (data.length > 16384 && (!['chat','resource'].includes(m.t) || now - (a.pic || 0) < 1500)) return;
    if (data.length > 16384) a.pic = now;
    if (m.t === 'v') return; // 语音由 Mumble 负责，不经过同步服务
    if (++a.count > 32) return this.close(w, 4003, 'rate');
    a.seen = now;
    const lead = r.leader === a.id;
    if (a.pc) {
      switch (m.t) {
        case 'profile': {
          const seat = /^[A-D][1-6]$/.test(m.seat) && !this.peers().some(p => p !== w && this.member(p).seat === m.seat) ? m.seat : a.seat;
          Object.assign(a, {seat, src: text(m.src, 24), offset: validPos(m.offset) ? m.offset : 0, offset_on: !!m.offset_on});
          return this.save();
        }
        case 'name': a.name = text(m.name, 20) || a.name; return this.save();
        case 'src': a.src = text(m.src, 24); return this.save();
        case 'seat':
          if (/^[A-D][1-6]$/.test(m.seat) && !this.peers().some(p => this.member(p).seat === m.seat)) {
            a.seat = m.seat; this.save();
          }
          return;
        case 'offset':
          if (validPos(m.value)) { a.offset = m.value; a.offset_on = !!m.on; this.save(); }
          return;
        case 'schedule':
          if (!lead && !r.all) return;
          if (m.utc == null) r.schedule = null;
          else if (Number.isFinite(m.utc) && m.utc > 0 && m.utc < 2 ** 34 && validPos(m.start))
            r.schedule = {utc: m.utc, start: m.start, by: a.id};
          return this.save();
        case 'resource':
          if (typeof m.data === 'string' && m.data.length <= 1400000)
            this.desktop({t:'resource',from:a.id,data:m.data});
          return;
        case 'media':
          if (lead && typeof m.data === 'string' && m.data.length <= 2048)
            this.desktop({t:'media',from:a.id,data:m.data});
          return;
        case 'chat': {
          // 只转发，不保存
          const img = typeof m.img === 'string' && m.img.length <= 4000000 ? m.img : undefined;
          const cine = m.cine && typeof m.cine === 'object' && !Array.isArray(m.cine) &&
            Buffer.byteLength(JSON.stringify(m.cine)) <= 1600 ? m.cine : undefined;
          this.desktop({t: 'chat', kind: 'chat', cine, from: a.id, name: a.name, seat: a.seat, ts: now / 1000,
            text: text(m.text, 500), at: validPos(m.at) ? m.at : null, img, mime: 'image/jpeg'});
          return;
        }
        case 'calib_start': if (lead) { r.calib = {ready: {}}; this.save(); } return;
        case 'calib_cancel': if (lead) { r.calib = null; this.save(); } return;
        case 'calib_ready': {
          if (!r.calib || !validPos(m.pos)) return;
          const ready = r.calib.ready; ready[a.id] = m.pos;
          const pcs = this.peers().filter(p => this.member(p).pc);
          const leader = pcs.find(p => this.member(p).id === r.leader);
          if (leader && validPos(ready[r.leader])) {
            const l = this.member(leader);
            for (const p of pcs) {
              const b = this.member(p);
              if (p !== leader && validPos(ready[b.id]))
                Object.assign(b, {offset: ready[b.id] - ready[l.id] + (l.offset_on ? l.offset : 0), offset_on: true});
            }
            if (pcs.every(p => validPos(ready[this.member(p).id]))) r.calib = null;
          }
          return this.save();
        }
        case 'align_probe':
          if (!lead || Buffer.byteLength(data)>14000 || !Array.isArray(m.points) || m.points.length!==2) return;
          this.desktop({t:'align_probe',run:m.run,points:m.points,from:a.id},w);
          return;
        case 'align_feat': case 'align_back': case 'align_result': case 'align_report':
          if (data.length > 14000 || (m.t === 'align_feat' || m.t === 'align_result') && !lead) return;
          if (m.t === 'align_result' && (!validPos(m.value) || !Number.isFinite(m.conf))) return;
          this.desktop({...m, from: a.id, text: text(m.text, 180)}, w, lead ? m.to : r.leader);
          return;
      }
    }
    switch (m.t) {
      case 'presence':
        if (!lead && validPlay(m)) this.desktop({t: 'presence', from: a.id, pos: m.pos, playing: m.playing, ...diagnostics(m)}, w);
        return;
      case 'snapshot': return send(w, this.snapshot());
      case 'ping': return send(w, {t: 'pong', ts: m.ts, at: now});
      case 'request': if (lead) return; a.request = !!m.on; break;
      case 'give': case 'deny': {
        if (!lead) return;
        const to = this.peers().find(p => this.member(p).id === m.to);
        if (!to) return;
        this.member(to).request = false;
        if (m.t === 'give') { r.leader = m.to; r.calib = null; }
        break;
      }
      case 'control': if (!lead) return; r.all = !!m.all; break;
      case 'page': {
        if (!lead) return;
        // Browser hosts may also synchronize independently opened videos. This
        // grants no desktop privileges and never relays an arbitrary watch URL.
        const page = m.local === true ? {id: 'local', url: ''} : globalThis.movie(m.url);
        if (!page || page.id === r.page?.id) return;
        r.page = page; r.state = null; r.revision++; r.seq++; r.resume = false;
        for (const p of this.peers()) this.member(p).hold = null;
        this.updateWaiting(); break;
      }
      case 'hold':
        if (m.rev !== r.revision) return;
        a.hold = ['ad', 'buffering'].includes(m.reason) ? m.reason : null;
        this.updateWaiting(); break;
      case 'hb': case 'state': {
        if (!validPlay(m) || !r.page || m.rev !== r.revision || m.pageId !== r.page.id || r.waiting ||
          (!lead && (!r.all || m.t === 'hb' || !r.state)) || (m.t === 'hb' && r.state && m.seq !== r.seq))
          return send(w, this.snapshot());
        const initial = !r.state;
        r.state = {pos: m.pos, playing: m.playing, rate: m.rate, at: now};
        if (m.t === 'state' || initial) {
          r.seq++;
          this.persist();
        }
        this.broadcast({t: m.t, rev: r.revision, seq: r.seq, from: a.id, state: r.state, at: now,
          ...(m.t === 'hb' ? diagnostics(m) : {}),
          op: Number.isSafeInteger(m.op) ? m.op : undefined, action: typeof m.action === 'string' ? m.action.slice(0, 16) : ''},
          m.t === 'hb' && !initial ? w : null);
        return;
      }
      case 'leave': return this.close(w, 1000, 'bye');
      default: return;
    }
    this.save();
  }

  close(w, code, reason) {
    try { w.close(code, reason); } catch {}
    this.depart(w);
  }

  depart(w) {
    const a = this.member(w), r = this.r;
    if (!a || a.left) return;
    a.left = true;
    const members = this.peers().map(p => this.member(p).id);
    if (a.id === r.leader) r.calib = null;
    if (a.id === r.leader) r.leader = members.includes(r.host) ? r.host : (members[0] || r.host);
    if (!members.length) r.emptySince = this.now();
    this.updateWaiting();
    this.save();
    this.members.delete(w);
  }

  // 定时检查。返回 true 表示房间应当回收。
  sweep() {
    const now = this.now(), r = this.r;
    for (const w of this.peers()) if (now - this.member(w).seen > MEMBER_TIMEOUT) this.close(w, 4000, 'timeout');
    for (const [w, a] of this.members) if (a.left || w.readyState > OPEN) this.members.delete(w);
    if (now >= r.expires || (!this.peers().length && now - (r.emptySince || r.created || r.expires - ROOM_LIFETIME) >= EMPTY_GRACE)) {
      for (const w of this.peers()) this.close(w, 4003, 'expired');
      return true;
    }
    return false;
  }
}
