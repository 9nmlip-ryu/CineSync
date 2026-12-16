// 建房码：每人一个，可单独作废。文件里只保存 SHA-256 摘要，原文只在创建时显示一次。
// 用法：node src/codes.js add <名字> | list | revoke <编号或名字>
import {createHash, randomBytes, randomUUID} from 'node:crypto';
import {readFileSync, writeFileSync, renameSync, mkdirSync} from 'node:fs';
import {dirname, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';

const ALPHABET = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ'; // 去掉易混淆的 0 O 1 I
export const CODE_RE = /^CS(-[2-9A-HJ-NP-Z]{5}){4}$/;

export const digest = s => createHash('sha256').update(s).digest('hex');

export function normalize(code) {
  return String(code || '').trim().toUpperCase().replace(/[\s_]+/g, '-');
}

export function newCode() {
  const bytes = randomBytes(20);
  const chars = [...bytes].map(b => ALPHABET[b % 32]).join('');
  return 'CS-' + chars.match(/.{5}/g).join('-');
}

export class CodeBook {
  constructor(file) {
    this.file = resolve(file);
  }

  load() {
    try {
      const data = JSON.parse(readFileSync(this.file, 'utf8'));
      return Array.isArray(data.codes) ? data.codes : [];
    } catch (err) {
      if (err.code === 'ENOENT') return [];
      throw err;
    }
  }

  save(codes) {
    mkdirSync(dirname(this.file), {recursive: true});
    const tmp = this.file + '.tmp';
    writeFileSync(tmp, JSON.stringify({codes}, null, 2) + '\n', {mode: 0o600});
    renameSync(tmp, this.file);
  }

  add(name) {
    name = String(name || '').trim().slice(0, 40);
    if (!name) throw Error('请提供使用者名字，例如：node src/codes.js add 小明');
    const codes = this.load();
    const code = newCode();
    const entry = {id: randomUUID().slice(0, 8), name, hash: digest(code), created: new Date().toISOString(), revoked: false};
    codes.push(entry);
    this.save(codes);
    return {code, entry};
  }

  revoke(who) {
    const codes = this.load();
    const hits = codes.filter(c => !c.revoked && (c.id === who || c.name === who));
    if (hits.length !== 1) throw Error(hits.length ? '有多个同名建房码，请用编号作废' : '找不到有效的建房码');
    hits[0].revoked = true;
    hits[0].revokedAt = new Date().toISOString();
    this.save(codes);
    return hits[0];
  }

  // 每次建房都重新读取文件，作废立即生效。返回匹配的条目或 null。
  check(code) {
    code = normalize(code);
    if (!CODE_RE.test(code)) return null;
    const hash = digest(code);
    const codes = this.load();
    const hit = codes.find(c => !c.revoked && c.hash === hash);
    if (!hit) return null;
    hit.lastUsed = new Date().toISOString().slice(0, 10); // 只记日期
    try { this.save(codes); } catch {}
    return hit;
  }
}

function main(argv) {
  const file = process.env.CODES_FILE || 'data/codes.json';
  const book = new CodeBook(file);
  const [cmd, ...rest] = argv;
  if (cmd === 'add') {
    const {code, entry} = book.add(rest.join(' '));
    console.log(`已为「${entry.name}」创建建房码（编号 ${entry.id}）。只显示这一次，请私下发给本人：\n\n  ${code}\n`);
  } else if (cmd === 'list') {
    const codes = book.load();
    if (!codes.length) console.log('还没有建房码。');
    for (const c of codes)
      console.log(`${c.id}  ${c.revoked ? '已作废' : '有效  '}  ${c.name}  创建 ${c.created.slice(0, 10)}  最近使用 ${c.lastUsed || '—'}`);
  } else if (cmd === 'revoke') {
    const c = book.revoke(rest.join(' '));
    console.log(`已作废「${c.name}」的建房码（编号 ${c.id}）。`);
  } else {
    console.log('用法：node src/codes.js add <名字> | list | revoke <编号或名字>\n建房码文件：' + book.file);
    process.exitCode = cmd ? 1 : 0;
  }
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  try {
    main(process.argv.slice(2));
  } catch (err) {
    console.error(err.message);
    process.exitCode = 1;
  }
}
