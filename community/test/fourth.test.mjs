// SPDX-License-Identifier: MIT
// What its owner would have run into, found on 2026-12-28 by doing it step by step: putting a new version online, a SECRET typed twice, a key everybody knows. One test each.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { chmodSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { acorn } from '../server/code.mjs';
import { clock, handle } from '../server/app.mjs';
import { environment } from '../server/dev.mjs';
import { world } from './help.mjs';
const eq = assert.equal, ok = assert.ok, HERE = new URL('..', import.meta.url).pathname;

// tools/release.mjs in a folder of its own, with a site and with commands that only say what they were asked. no: what the owner answers when wrangler asks. sick: the new site doesn't work, or (line) can't be reached
const release = async (f, { no, sick, used = true, type = true } = {}) => {
  const dir = mkdtempSync(join(tmpdir(), 'release-')), log = join(dir, 'log'), said = () => existsSync(log) ? readFileSync(log, 'utf8').trim().split('\n') : [], bin = (name, code) => { writeFileSync(join(dir, 'bin', name), `#!${process.execPath}\nconst fs = require('node:fs'), a = process.argv.slice(2).join(' '); fs.appendFileSync(${JSON.stringify(log)}, '${name} ' + a + '\\n'); const dir = ${JSON.stringify(dir)}; ${code}`); chmodSync(join(dir, 'bin', name), 0o755); };
  for (const d of ['bin', 'tools', 'migrations', 'src/play', 'public/fonts']) mkdirSync(join(dir, d), { recursive: true }); for (const t of ['tools/release.mjs', 'tools/backup.mjs', 'src/play/data.js']) cpSync(join(HERE, t), join(dir, t)); for (const n of ['0001_start.sql', '0002_more.sql']) writeFileSync(join(dir, 'migrations', n), 'SELECT 1;');
  const G = JSON.parse(readFileSync(join(HERE, 'src/play/data.js'), 'utf8').split('const GADGET = ')[1].trim().replace(/;$/, '')); if (type) for (const x of [...Object.values(G.fonts), 'Noto Sans JP', 'Noto Emoji', 'Material Icons']) writeFileSync(join(dir, 'public/fonts', x.toLowerCase().replace(/ /g, '-') + '.json'), '[]');
  bin('node', ''); bin('python3', ''); bin('npx', `const has = ['0001_start.sql', ...(fs.existsSync(dir + '/made') ? ['0002_more.sql'] : [])], say = l => console.log(JSON.stringify([{ results: l, success: true }]));
    if (/migrations apply/.test(a)) { ${no ? '' : "fs.writeFileSync(dir + '/made', '')"} } else if (/ deploy/.test(a)) fs.writeFileSync(dir + '/new', ''); else if (/sqlite_master/.test(a)) say([{ n: ${used ? 1 : 0} }]); else if (/FROM people/.test(a)) say([{ n: 3 }]); else if (/d1_migrations/.test(a)) say(has.map(name => ({ name })));`);
  const server = createServer((q, a) => { if (sick && existsSync(join(dir, 'new'))) { if (sick === 'line') return q.socket.destroy(); a.writeHead(500); return a.end('something broke'); } a.writeHead(200, { 'content-type': 'application/json' }); a.end(JSON.stringify({ tables: [], counts: { posts: 5, versions: 5, posters: 5, votes: 9, comments: 2, people: 3 } })); }); await new Promise(go => server.listen(0, go));
  const run = (o = {}, ...args) => new Promise(done => { const c = spawn(process.execPath, [join(dir, 'tools/release.mjs'), ...args], { env: { PATH: join(dir, 'bin'), HOME: dir, KEY: 'hana_x', LANG: 'en_GB.UTF-8', PAUSE: '20', ...o } }); let out = ''; for (const s of [c.stdout, c.stderr]) s.on('data', d => { out += d; }); c.on('close', code => done({ code, out })); });
  try { await f({ run, said, dir, site: `http://localhost:${server.address().port}` }); } finally { server.close(); server.closeAllConnections(); rmSync(dir, { recursive: true, force: true }); }
};
test('an update goes online after a copy, and says how to go back', () => release(async ({ run, said, site, dir }) => {
  const r = await run({}, site); eq(r.code, 0, r.out); ok(r.out.includes('all there') && r.out.includes('npx wrangler rollback'), r.out); const l = said(); ok(l.findIndex(x => /migrations apply/.test(x)) < l.findIndex(x => / deploy/.test(x))); ok(readdirSync(join(dir, 'gallery-backups')).length); eq(Object.keys(JSON.parse(readFileSync(join(dir, 'migrations/released.json'), 'utf8'))).length, 2);
  const ja = await run({ LANG: 'ja_JP.UTF-8' }, site); ok(ja.out.includes('全部あります'), ja.out);
}));
test('“no” to wrangler’s question about the new tables: the new site, which needs them, stays at home', () => release(async ({ run, said, site, dir }) => {
  const r = await run({}, site); eq(r.code, 1); ok(!said().some(x => / deploy/.test(x)), 'nothing is put online'); ok(r.out.includes('0002_more.sql') && !r.out.includes('all there'), r.out); ok(!existsSync(join(dir, 'migrations/released.json')));
}, { no: true }));
test('a new site that answers nobody is noticed, and the way back named costs nobody anything', () => release(async ({ run, site }) => {
  const r = await run({}, site); eq(r.code, 1); ok(r.out.includes('npx wrangler rollback') && r.out.includes('/: 500'), r.out); ok(!/time-travel restore|SyntaxError|at async/.test(r.out), 'not the way that takes the last hours from everybody, and no riddle: ' + r.out);
}, { sick: true }));
test('when the line is gone after the new site went online, the owner looks at it from elsewhere before going back', () => release(async ({ run, site }) => { const r = await run({}, site); eq(r.code, 1); ok(/can’t be reached from here/.test(r.out) && r.out.includes('on a phone first'), r.out); }, { sick: 'line' }));
test('the line of the first time, typed again when people are there, changes nothing', () => release(async ({ run, said }) => {
  const r = await run(); eq(r.code, 1); ok(r.out.includes('KEY=hana_... node tools/release.mjs https://'), r.out); ok(!said().some(x => / deploy|migrations apply/.test(x)));
}));
test('the very first time needs no address', () => release(async ({ run, said }) => { const r = await run(); eq(r.code, 0, r.out); ok(said().some(x => / deploy/.test(x)) && r.out.includes('/admin')); }, { used: false }));
test('a new folder without typefaces gets them before anything goes online', () => release(async ({ run, said, site }) => { const r = await run({}, site), l = said(); eq(r.code, 0, r.out); eq(l[0], 'python3 tools/get_fonts.py'); }, { type: false }));
test('nobody has to write ids into a file of the project: wrangler looks for both databases by their names, and the READMEs say so', () => {
  // (an id may stand there all the same: after "The way back" it has to)
  eq((readFileSync(join(HERE, 'wrangler.toml'), 'utf8').match(/^database_name = "\S+"$/gm) || []).length, 2); for (const f of ['README.md', 'README.ja.md']) ok(!/put the id/.test(readFileSync(join(HERE, f), 'utf8')), f);
});

// what no other test ever starts: the pages' own files and the door at Cloudflare
test('the parts of the pages fit together: each can be read, and has what the others ask it for', () => {
  const dir = join(HERE, 'public'), parts = new Map(readdirSync(dir).filter(f => f.endsWith('.js')).map(f => [f, acorn.parse(readFileSync(join(dir, f), 'utf8'), { ecmaVersion: 'latest', sourceType: 'module' }).body])), names = d => d ? d.id ? [d.id.name] : d.declarations.map(x => x.id.name) : [];
  const gives = f => new Set(parts.get(f).filter(n => n.type === 'ExportNamedDeclaration').flatMap(n => [...names(n.declaration), ...n.specifiers.map(s => s.exported.name)])); ok(parts.size > 10);
  for (const [f, body] of parts) for (const n of body) if (n.type === 'ImportDeclaration') { const from = n.source.value.replace('./', ''); ok(parts.has(from), `${f} asks for ${from}`); for (const s of n.specifiers) if (s.type === 'ImportSpecifier') ok(gives(from).has(s.imported.name), `${f} asks ${from} for ${s.imported.name}`); }
  for (const f of [...readFileSync(join(dir, 'shell.html'), 'utf8').matchAll(/(?:src|href)="\/([\w-]+\.js)"/g)].map(m => m[1])) ok(parts.has(f), 'the page fetches ' + f);
});
test('the door at Cloudflare opens: pages, files, lists, the clock; and without a good SECRET it says so', async () => {
  const { default: door } = await import('../server/worker.mjs'), e = environment(), wait = [], ctx = { waitUntil: x => wait.push(x) }, ASSETS = { fetch: async r => { const f = join(HERE, 'public', new URL(r.url).pathname); return existsSync(f) ? new Response(readFileSync(f)) : new Response('', { status: 404 }); } }, env = { DB: e.DB, KEEP: e.KEEP, ASSETS, BRAKE: e.BRAKE, READS: e.READS, SECRET: 'long enough to be a secret', ADMIN_KEY: 'x' }, get = (p, o = {}) => door.fetch(new Request('https://screens.test' + p, { headers: { accept: 'text/html' } }), { ...env, ...o }, ctx);
  for (const p of ['/', '/about', '/api/site', '/api/screens', '/api/cars']) eq((await get(p)).status, 200, p); ok((await (await get('/')).text()).includes('<main')); eq((await get('/nothing')).status, 404); await door.scheduled({}, env, ctx); await Promise.all(wait); for (const SECRET of [undefined, 'short']) { const r = await get('/', { SECRET }); eq(r.status, 500); ok((await r.text()).includes('npx wrangler secret put SECRET')); }
});

// ---- SECRET and ADMIN_KEY ----
test('SECRET typed a second time with something else: nobody gets a new account in the place of their own, operators hear of it, and with the old one all are back', async () => {
  const w = world(), old = w.env.SECRET, boss = await w.boss(), a = await new w.Browser().named('あき'), s = (await boss.post('/api/screens', { code: 'function draw() { ctx.fillRect(0, 0, 320, 240); } // a', title: 'え' })).json, was = a.cookie; w.env.SECRET = 'typed again, because it stood in the README'; w.told.length = 0;
  let r = await a.post(`/api/screens/${s.id}/like`); eq(r.status, 503); eq(r.json.code, 'secret'); eq(a.cookie, was, 'the browser keeps its key'); eq((await new w.Browser().put('/api/me', { name: 'だれか', agree: true })).status, 503); eq((await a.get('/api/screens')).status, 200, 'looking goes on'); ok(w.told.some(t => t.includes('SECRET')), String(w.told)); const n = w.told.length; await w.clock(); eq(w.told.length, n, 'said once an hour');
  w.env.SECRET = old; r = await a.post(`/api/screens/${s.id}/like`); eq(r.status, 200); eq((await a.get('/api/me')).json.me.name, 'あき');
  const fresh = world(); await fresh.clock(); fresh.env.SECRET = 'changed on the first day, before anybody came'; await new fresh.Browser().named('いちばん乗り');
  // a change that is meant: the old one stands beside it for a while, until the clock has seen it
  w.env.SECRET = 'a new one, on purpose'; w.env.SECRET_OLD = old; await clock(w.env); eq((await a.get('/api/me')).json.me.name, 'あき'); delete w.env.SECRET_OLD; await new w.Browser().named('はる'); eq((await a.get('/api/me')).json.me.name, 'あき');
  // and when the old one can't be found any more: the line in the README lets everybody begin anew
  w.env.SECRET = 'nobody knows the old one'; eq((await new w.Browser().put('/api/me', { name: 'なつ', agree: true })).status, 503); w.env.DB.raw.exec(/DELETE FROM settings WHERE name = 'mark'/.exec(readFileSync(join(HERE, 'README.ja.md'), 'utf8'))[0]); await new w.Browser().named('なつ');
});
test('the operators’ key from the README opens nothing on a site that is out in the world', async () => {
  const w = world({ admin: 'admin' }), login = (at, key) => handle(new Request(at + '/api/admin/login', { method: 'POST', headers: { 'content-type': 'application/json', origin: at, 'x-lang': 'ja', 'x-real-ip': '10.3.0.1' }, body: JSON.stringify({ key }) }), w.env); eq((await login('https://screens.test', 'admin')).status, 403); eq((await (await login('https://screens.test', 'admin')).json()).code, 'weak_key'); eq((await login('http://localhost:8787', 'admin')).status, 200, 'at home it does'); w.env.ADMIN_KEY = 'x7Kq-90ab-ZZ'; eq((await login('https://screens.test', 'x7Kq-90ab-ZZ')).status, 200);
});
