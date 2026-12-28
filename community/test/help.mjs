// SPDX-License-Identifier: MIT
// Visitors for the tests: a browser with its cookie, and an assistant with a key. No network; the server's own function is called.
import { environment } from '../server/dev.mjs';
import { clock, handle } from '../server/app.mjs';
export const SITE = 'http://screens.test';
export const world = (o = {}) => {
  const told = [], env = environment({ limit: 1e9, notify: async t => { told.push(t); }, ...o });
  const call = async (method, path, { body, headers = {}, ip = '10.0.0.1', raw } = {}) => { const r = await handle(new Request(SITE + path, { method, headers: { 'x-real-ip': ip, ...(body !== undefined && !raw ? { 'content-type': 'application/json' } : {}), ...headers }, body: body === undefined ? undefined : raw ? body : JSON.stringify(body) }), env); if (!r) return { status: 0 }; const text = r.headers.get('content-type')?.startsWith('image/') ? new Uint8Array(await r.arrayBuffer()) : await r.text(); let json = null; try { json = JSON.parse(text); } catch { /* a page or a file */ } return { status: r.status, text, json, headers: r.headers, cookies: r.headers.getSetCookie() }; };
  let next = 1;
  class Browser {                                        // a person with a phone: own address, own cookie jar
    constructor(ip) { this.ip = ip || `10.1.${next >> 8}.${next++ & 255}`; this.cookie = ''; }
    async go(method, path, body, headers = {}) { const r = await call(method, path, { body, ip: this.ip, headers: { origin: SITE, 'x-lang': 'ja', ...(this.cookie ? { cookie: this.cookie } : {}), ...headers } }); for (const c of r.cookies || []) { const [pair] = c.split(';'); this.cookie = /Max-Age=0/.test(c) ? '' : pair; } return r; }
    get = p => this.go('GET', p); post = (p, b = {}) => this.go('POST', p, b); put = (p, b = {}) => this.go('PUT', p, b); del = (p, b = {}) => this.go('DELETE', p, b);
    async named(name = 'ひろ') { const r = await this.put('/api/me', { name, agree: true }); if (r.status !== 200) throw new Error(r.text); this.id = r.json.id; return this; }
  }
  const muse = (key, ip = '10.9.0.1') => ({ go: (m, p, body, headers = {}) => call(m, p, { body, ip, headers: { ...(key ? { authorization: 'Bearer ' + key } : {}), ...headers } }) });
  const boss = async () => { const b = await new Browser().named('番人'); const r = await b.post('/api/admin/login', { key: o.admin || 'admin' }); if (r.status !== 200) throw new Error(r.text); return b; };
  return { env, call, Browser, muse, boss, told, clock: () => clock(env), sql: (q, ...a) => env.DB.raw.prepare(q).all(...a) };
};
let k = 0; const run = process.env.RUN || '';
export const program = (more = '') => `// ${run}${++k}\nfunction draw() {\n  ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240);\n  ctx.fillStyle = '#fff'; ctx.font = 'bold 90px sans-serif'; ctx.fillText(car.speed.toFixed(0), 40, 140);\n  ${more}\n}`;
export const screen = (o = {}) => ({ code: program(), title: 'はやさ', wish: '車速だけ大きく', tags: ['シンプル'], ...o });
export const carFile = (o = {}) => `# car file 1\ncar\t${o.id || 'honda-nbox-jf3'}\t${o.words || 'Honda N-BOX (2017)'}\necu\tENGINE\t7E0\t7E8\tfree\t0\t0100-01E0\tengine\nnum\t7E0\t0100 010D/1 010C/1 0105/5\nsig\tspeed\t7E0\t010D\t0\tu8\t1\t0\tkm/h\t1\t0\t\t50\t2\tvehicle speed\t車速\nsig\trpm\t7E0\t010C\t0\tu16\t0.25\t0\trpm\t1\t0\t\t1800\t2\tengine speed\tエンジン回転\nrole\tspeed\tspeed\nrole\trpm\trpm\n${o.more || ''}`;
export const DOT = 'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==';
// a real browser for browser.mjs, operators.mjs and player.mjs: chrome (the one that is installed), webkit or firefox (as Playwright brings them)
export const launch = async (kind, o = {}) => { const p = await import(process.env.PLAYWRIGHT || 'playwright'); return kind === 'chrome' ? p.chromium.launch({ channel: process.env.CHANNEL || 'chrome', ...o }) : p[kind].launch(o); };
// How many rows the questions look at, about as Cloudflare counts them: node:sqlite doesn't tell. So every table is read through a small question that counts what passes by, and SQLite makes one plan of both. (D1 also
// counts what is sorted and what json_each gives, and the site learns the number from it: meta.rows_read)
export const meter = w => {
  const db = w.env.DB.raw, P = w.env.DB.prepare, k = { read: 0 }, key = new Map(db.prepare("SELECT name, sql FROM sqlite_master WHERE type = 'table' AND sql NOT LIKE '%VIRTUAL%' AND name NOT LIKE 'sqlite_%' AND name NOT LIKE 'words_%'").all().map(t => [t.name, /WITHOUT ROWID/.test(t.sql) ? '' : 'rowid AS rowid, '])); db.function('passes', { deterministic: false }, () => { k.read++; return 1; });
  const through = q => /^\s*SELECT/.test(q) ? q.replace(/\b(FROM|JOIN) (\w+)(?: (?!(?:INDEXED|WHERE|ON|JOIN|CROSS|LEFT|ORDER|GROUP|LIMIT|UNION|WINDOW)\b)(\w+))?( INDEXED BY \w+)?/g, (all, how, t, as, by = '') => key.has(t) ? `${how} (SELECT ${key.get(t)}* FROM main.${t}${by} WHERE passes()) ${as || t}` : all) : q;
  w.env.DB.prepare = q => { const s = P(through(q)); return { bind: (...a) => { const b = s.bind(...a); return { ...b, all: async () => { const was = k.read, r = await b.all(); return { ...r, meta: { ...r.meta, rows_read: k.read - was } }; } }; } }; }; return k;
};
