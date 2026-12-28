// SPDX-License-Identifier: MIT
// tools/open.mjs puts the gallery online for somebody who is no engineer. Here it is played through from nothing by a person who does the wrong thing first at every step. The site is the real one and so are its
// databases; only wrangler, and Cloudflare behind it, are played by a small program of this file. So this shows that open.mjs keeps its promises, not that Cloudflare keeps its own.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, symlinkSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { DatabaseSync } from 'node:sqlite';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { clock } from '../server/app.mjs';
import { acorn } from '../server/code.mjs';
import { environment, serve } from '../server/dev.mjs';
import { sign } from '../server/kit.mjs';
const eq = assert.equal, same = assert.deepEqual, ok = assert.ok, HERE = fileURLToPath(new URL('..', import.meta.url)), OPEN = readFileSync(join(HERE, 'tools/open.mjs'), 'utf8'), json = f => JSON.parse(readFileSync(join(HERE, f), 'utf8'));
const G = JSON.parse(readFileSync(join(HERE, 'src/play/data.js'), 'utf8').split('const GADGET = ')[1].trim().replace(/;$/, '')), INDEX = json('seeds/index.json'), ALL = INDEX.screens.length + json('seeds/cars.json').length + INDEX.wishes.length;

// The program breaks its lines to fit the window, so words are looked for without the blanks between them
const bare = t => t.replace(/\s+/g, ''), has = (r, ...words) => { for (const w of words) ok(bare(r.out).includes(bare(w)), `${w} is missing in:\n${r.out}`); };

// wrangler, with an account at Cloudflare in the folder "cloud". What happens to it is told by files there: out (nobody is signed in), full (no more databases), line (no internet), card (it wants a paid plan)
const WRANGLER = `
import { appendFileSync, existsSync, readFileSync, writeFileSync } from 'node:fs'; import { randomUUID } from 'node:crypto'; import { DatabaseSync } from 'node:sqlite';
const C = process.argv[1].replace(/node_modules.*/, 'cloud/'), a = process.argv.slice(2), is = (...w) => w.every((x, i) => a[i] === x), knob = k => existsSync(C + k), S = JSON.parse(readFileSync(C + 'state.json', 'utf8')), save = () => writeFileSync(C + 'state.json', JSON.stringify(S));
const say = x => { console.log(JSON.stringify(x)); process.exit(0); }, no = t => { console.error('✘ [ERROR] ' + t); process.exit(1); }; appendFileSync(C + 'said', a.join(' ').slice(0, 90).replace(/\\n/g, ' ') + '\\n');
const NAMES = Object.fromEntries(readFileSync(C + '../wrangler.toml', 'utf8').split('[[d1_databases]]').slice(1).map(t => [/^binding = "(.+)"/m.exec(t)[1], /^database_name = "(.+)"/m.exec(t)[1]])), base = b => { const id = S.databases[NAMES[b]]; if (!id) no("Couldn't find a D1 DB named '" + NAMES[b] + "'"); const d = new DatabaseSync(C + id + '.sqlite'); d.exec('PRAGMA journal_mode = WAL; PRAGMA busy_timeout = 4000'); return d; };
// on this computer only: the same databases in the folder that is named, and "dev" is the site itself until somebody ends it
if (a.includes('--local') || is('dev')) {
  const P = a[a.indexOf('--persist-to') + 1], F = b => P + '/' + NAMES[b] + '.sqlite', local = b => { const d = new DatabaseSync(F(b)); d.exec('PRAGMA journal_mode = WAL; PRAGMA busy_timeout = 4000'); return d; };
  if (is('d1', 'execute')) { const st = local(a[2]).prepare(a[a.indexOf('--command') + 1]); say([{ results: st.columns().length ? st.all() : (st.run(), []), success: true }]); }
  const { environment, migrate, serve } = await import(DEV); if (is('d1', 'migrations', 'apply')) { migrate(local(a[3])); say('applied'); }
  const { clock } = await import(DEV.replace('dev.mjs', 'app.mjs')), key = n => (new RegExp('^' + n + '="(.*)"', 'm').exec(readFileSync(a[a.indexOf('--env-file') + 1], 'utf8')) || [])[1], env = environment({ file: F('DB'), keep: F('KEEP'), secret: key('SECRET'), admin: key('ADMIN_KEY') || '', limit: 1e6 });
  const server = await serve(env, +a[a.indexOf('--port') + 1], { host: '127.0.0.1' }), [old] = server.listeners('request'); server.removeAllListeners('request'); server.on('request', async (q, r) => { if (q.url === '/cdn-cgi/handler/scheduled') { await clock(env); return r.end('ok'); } if (q.url.startsWith('/fonts/')) return r.end('[]'); old(q, r); }); await new Promise(() => {});
}
if (is('whoami')) { if (knob('line')) no('fetch failed ENOTFOUND api.cloudflare.com'); console.log(JSON.stringify(knob('out') ? { loggedIn: false } : { loggedIn: true, email: 'taro@example.org', accounts: S.accounts })); process.exit(knob('out') ? 1 : 0); }
if (knob('line')) no('fetch failed ENOTFOUND api.cloudflare.com'); if (S.accounts.length > 1 && !process.env.CLOUDFLARE_ACCOUNT_ID) no('More than one account available but unable to select one in non-interactive mode.');
if (is('d1', 'list')) say(Object.entries(S.databases).map(([name, uuid]) => ({ name, uuid })));
if (is('d1', 'create')) { if (knob('full')) no('You have reached the maximum number of D1 databases for your account. [code: 7406]'); if (S.databases[a[2]]) no('A database with that name already exists'); S.databases[a[2]] = randomUUID(); save(); say('made'); }
if (is('d1', 'execute')) { try { const d = base(a[2]), st = d.prepare(a[a.indexOf('--command') + 1]), results = st.columns().length ? st.all() : (st.run(), []); say([{ results, success: true }]); } catch (e) { no(e.message + ': SQLITE_ERROR'); } }
if (is('d1', 'migrations', 'apply')) { const { migrate } = await import(DEV); migrate(base(a[3])); say('applied'); }
if (is('secret', 'list')) { if (!S.keys) no('A request to the Cloudflare API failed. This Worker does not exist on your account. [code: 10007]'); say(Object.keys(S.keys).map(name => ({ name, type: 'secret_text' }))); }
if (is('secret', 'put')) { S.keys = { ...S.keys, [a[2]]: readFileSync(0, 'utf8').trim() }; save(); if (knob('lost')) no('fetch failed ECONNRESET'); say('put'); }
if (is('secret', 'delete')) { delete S.keys[a[2]]; save(); say('deleted'); }
if (is('deploy')) { if (knob('card')) no('Your plan does not include this. Please upgrade to the Workers Paid plan: https://dash.cloudflare.com/?to=/:account/workers/plans [code: 10195]'); 
  // it is tied to databases by their ids, and before it ties anew it asks for the ones it had (as wrangler 4.177 does): with ids in the configuration it has nothing to ask
  const own = is('deploy', '--config') && [...readFileSync(a[2], 'utf8').matchAll(/^database_id = "(.+)"/gm)].map(m => m[1]), there = Object.values(S.databases), lost = !own && (S.bound || []).find(id => !there.includes(id)); if (lost) no('The database ' + lost + ' could not be found [code: 7404]');
  S.bound = own || Object.values(NAMES).map(n => S.databases[n]); S.sent = (S.sent || 0) + 1; save(); writeFileSync(process.env.WRANGLER_OUTPUT_FILE_PATH, JSON.stringify({ type: 'wrangler-session' }) + '\\n' + JSON.stringify({ type: 'deploy', targets: [S.at, 'schedule: */10 * * * *'] }) + '\\n'); say('sent'); }
no('nobody taught me ' + a.join(' '));
`.replaceAll('DEV', JSON.stringify(pathToFileURL(join(HERE, 'server/dev.mjs')).href));

// wrangler.toml as the project has it. In the folder of somebody who has been through "The way back" (README.md) another name and an id stand there, and their update runs these tests, too
const TOML = Object.entries({ DB: 'hana-screens', KEEP: 'hana-screens-copies' }).reduce((t, [b, n]) => t.replace(new RegExp(`(^binding = "${b}"\\ndatabase_name = ").*"`, 'm'), `$1${n}"`), readFileSync(join(HERE, 'wrangler.toml'), 'utf8').replace(/\r/g, '').replace(/^database_id = .*\n/gm, ''));

// so much brings the largest of the examples: with "heavy" Cloudflare ends this one, because it takes too long to compute
const HEAVY = Math.max(...readdirSync(join(HERE, 'seeds')).filter(f => /\.(png|jpg)$/.test(f)).map(f => Math.ceil(statSync(join(HERE, 'seeds', f)).size / 3) * 4));

// A folder with the gallery in it, an account at Cloudflare, and the site at its address: there is nothing before it has been deployed
const fresh = async f => {
  const dir = mkdtempSync(join(tmpdir(), 'open-')), cloud = x => join(dir, 'cloud', x), state = () => JSON.parse(readFileSync(cloud('state.json'), 'utf8')), knob = (k, on = true) => on ? writeFileSync(cloud(k), '') : rmSync(cloud(k), { force: true }), change = more => writeFileSync(cloud('state.json'), JSON.stringify({ ...state(), ...more }));
  for (const d of ['cloud', 'tools', 'public/fonts', 'node_modules/wrangler']) mkdirSync(join(dir, d), { recursive: true }); for (const d of ['server', 'src', 'seeds']) symlinkSync(join(HERE, d), join(dir, d)); writeFileSync(join(dir, 'wrangler.toml'), TOML); for (const x of ['migrations', 'tools/open.mjs', 'tools/backup.mjs']) cpSync(join(HERE, x), join(dir, x), { recursive: true }); rmSync(join(dir, 'migrations/released.json'), { force: true });
  for (const x of [...Object.values(G.fonts), 'Noto Sans JP', 'Noto Emoji', 'Material Icons']) writeFileSync(join(dir, 'public/fonts', x.toLowerCase().replace(/ /g, '-') + '.json'), '[]');
  writeFileSync(join(dir, 'node_modules/wrangler/package.json'), JSON.stringify({ name: 'wrangler', version: '4.200.0', bin: { wrangler: 'w.mjs' }, engines: { node: '>=22' } })); writeFileSync(join(dir, 'node_modules/wrangler/w.mjs'), WRANGLER);
  let site, env; const shut = async () => { if (!site) return; const s = await site; site = undefined; s.close(); s.closeAllConnections(); for (const d of [env.DB, env.KEEP]) d.raw.close(); }, base = (n = 'hana-screens') => { const d = new DatabaseSync(cloud(state().databases[n] + '.sqlite')); d.exec('PRAGMA busy_timeout = 4000'); return d; };
  const live = async () => { const file = n => cloud(state().databases[n] + '.sqlite'); env = environment({ file: file('hana-screens'), keep: file('hana-screens-copies'), limit: 1e6 }); for (const k of ['SECRET', 'ADMIN_KEY']) Object.defineProperty(env, k, { get: () => state().keys[k] }); return serve(env, 0, { host: '127.0.0.1' }); };
  const door = createServer(async (q, a) => { if (!state().sent || existsSync(cloud('away'))) { a.writeHead(existsSync(cloud('away')) ? 503 : 404); return a.end('There is nothing here yet'); } if (existsSync(cloud('heavy')) && +q.headers['content-length'] > HEAVY) { q.resume(); a.writeHead(503); return a.end('error code: 1102'); } if (q.url.startsWith('/fonts/')) return a.end('[]'); (await (site ||= live())).emit('request', q, a); }); await new Promise(go => door.listen(0, '127.0.0.1', go));
  const at = `http://localhost:${door.address().port}`; writeFileSync(cloud('state.json'), JSON.stringify({ accounts: [{ id: 'a'.repeat(32), name: 'Taro' }], databases: {}, at }));
  // Somebody at the keyboard: waits for some words, then types. ^C is Ctrl+C. When nothing is left to type, the program has to have come to an end
  const type = (args, ...script) => new Promise((done, broken) => {
    const c = spawn(process.execPath, [join(dir, 'tools/open.mjs'), ...args], { cwd: dir, env: { PATH: process.env.PATH, HOME: dir, LANG: 'ja_JP.UTF-8', PAUSE: '10', PLAIN: '1' } }); let out = '', from = 0, busy = false; const timer = setTimeout(() => c.kill('SIGKILL'), 180e3);
    const look = async () => { if (busy) return; busy = true; while (script.length) { const [what, say] = script[0], i = bare(out).indexOf(bare(what), from); if (i < 0) break; script.shift(); from = i + bare(what).length; const l = typeof say === 'function' ? await say(out) : say; if (l === '^C') c.kill('SIGINT'); else if (typeof l === 'string') c.stdin.write(l + '\n'); } busy = false; };
    for (const s of [c.stdout, c.stderr]) { s.setEncoding('utf8'); s.on('data', d => { out += d; look().catch(e => { c.kill('SIGKILL'); broken(e); }); }); } c.stdin.on('error', () => { /* it has gone */ });
    c.on('close', code => { clearTimeout(timer); if (script.length) broken(new Error(`waited for ${script[0][0]}, and this is all that came:\n${out}`)); else done({ code, out }); });
  });
  try { await f({ dir, at, state, knob, change, type, base, said: () => readFileSync(cloud('said'), 'utf8').trim().split('\n'), rows: (q, n) => { const d = base(n), r = d.prepare(q).all(); d.close(); return r; }, tick: () => clock(env), shut, notes: () => JSON.parse(readFileSync(join(dir, '.data/open.json'), 'utf8')), everything: () => readdirSync(join(dir, '.data')).map(x => readFileSync(join(dir, '.data', x), 'utf8')).join('\n') }); }
  finally { door.close(); door.closeAllConnections(); await shut(); rmSync(dir, { recursive: true, force: true }); }
};
const shown = out => { const l = out.match(/^ {8}((?:[2-9a-hjkmnp-z]{4}-){5}[2-9a-hjkmnp-z]{4})$/gm); return l && l.pop().trim(); };       // SECRET, as it stands there to be written down
const PAPER = [['用意ができたら', ''], ['書けたら', ''], ['はじめの 4 文字', o => shown(o).slice(0, 4)], ['終わりの 4 文字', o => shown(o).slice(-4)]], WHO = [['名前: ', '山田 太郎'], ['住所', ''], ['連絡先（', 'taro@example.org'], ['よいですか', '']];
// what the person does in the browser, asked of the site as its pages ask it
const browser = at => { let cookie = ''; return async (method, path, body) => { const r = await fetch(at + path, { method, headers: { origin: at, 'content-type': 'application/json', 'x-lang': 'ja', ...cookie ? { cookie } : {} }, body: body && JSON.stringify(body) }), c = r.headers.getSetCookie()[0]; if (c) cookie = c.split(';')[0]; const j = await r.json(); ok(r.ok, path + JSON.stringify(j)); return j; }; };

test('from nothing to an open gallery, with a wrong turn at every step: nothing is made twice, nothing is lost, and each time the same line goes on from there', () => fresh(async ({ dir, at, state, knob, type, said, rows, base, tick, notes, everything }) => {
  const toml = readFileSync(join(dir, 'wrangler.toml'), 'utf8'), ends = (r, code, ...words) => { eq(r.code, code, r.out); has(r, ...words); ok(!/undefined|\[object|SyntaxError|TypeError|at async/.test(r.out), r.out); return r; };
  ends(await type([], ['始めますか', 'いや'], ['Enter か y', 'ｎ']), 0, '何もしていません'); ok(!existsSync(join(dir, '.data')), 'who says no leaves no trace');
  // 1 the way in   2 the databases
  knob('out'); ends(await type([], ['始めますか', '']), 1, 'npx wrangler login', 'カードの番号は聞かれません'); same(state().databases, {}); knob('out', false);
  knob('line'); ends(await type([]), 1, 'つながりません'); knob('line', false);
  knob('full'); ends(await type([]), 1, '無料で持てる数がもう埋まっています', '有料プランにする必要はありません'); knob('full', false);
  // 3 SECRET. Ctrl+C while it stands there: it is not in use, and that is said. The line goes when it is sent: nobody can know whether it has arrived, so the paper has to stay
  let r = ends(await type([], ['用意ができたら', ''], ['書けたら', '^C']), 130, '続きから始めます'); const first = shown(r.out); eq(state().keys, undefined); const ids = state().databases; eq(Object.keys(ids).length, 2);
  knob('lost'); r = ends(await type([], ...PAPER, ['もう一度試しますか', 'n']), 1, '使われていません', 'まだ捨てないで'); const secret = shown(r.out); ok(secret !== first); eq(state().keys.SECRET, secret, 'it has arrived, although the answer has not'); knob('lost', false);
  // 4 ADMIN_KEY   5 the tables   6 who runs it: nothing, then a slip, then no
  r = ends(await type([], ['名前: ', ''], ['空のままなら', null], ['名前: ', '山田'], ['住所', ''], ['連絡先（', 'taro＠example'], ['見えません', null], ['連絡先（', 'taro＠example.org'], ['よいですか', 'n'], ['名前: ', "山田 太郎; O'Neill"], ['住所', ''], ['連絡先（', 'taro＠example.org'], ['よいですか', '^C']), 130, 'その紙を、なくさない所に'); eq(shown(r.out), null, 'SECRET is shown once'); eq(state().keys.SECRET, secret);
  // 7 the typefaces are there   8 the site: Cloudflare speaks of money. Then it is sent, and doesn't answer well
  knob('card'); ends(await type([], ...WHO), 1, 'ここで止めます', '請求されることもありません'); eq(rows("SELECT value FROM settings WHERE name = 'contact'")[0].value, '運営 / Run by: 山田 太郎\n住所 / Address: 求めがあれば、遅れずにお知らせします / given without delay to whoever asks\n連絡先 / Contact: taro@example.org'); knob('card', false);
  knob('away'); ends(await type([]), 1, 'きちんと答えていません（/: 503）'); knob('away', false);
  // 9 the examples: Ctrl+C in the middle, then the site falls silent for a while
  ends(await type([], ['見本を入れますか', () => { const t = setInterval(() => { if (rows('SELECT COUNT(*) AS n FROM posts')[0].n > 9) { clearInterval(t); knob('away'); } }, 5); return ''; }], ['そろわなくても', null], ['先へ進みますか', 'n']), 1, 'もう一度入れてみます'); const some = rows('SELECT COUNT(*) AS n FROM posts')[0].n; ok(some > 9 && some < ALL, String(some)); knob('away', false);
  // 10 in the browser: the wrong address, too early, then as it should be. And something that is no key
  let go, key; r = ends(await type([], ['Enter = このまま', 'みんなの画面'], ['アドレスの形では', null], ['Enter = このまま', 'みんなの画面。example'], ['https://xn--', null], ['つないだばかり', null], ['Enter = このまま', ''], ['ADMIN_KEY  ', null], ['終わったら Enter', ''], ['まだのようです', async o => { key = /ADMIN_KEY {2}(\S+)/.exec(o)[1]; go = browser(at); await go('POST', '/api/admin/login', { key }); await go('PUT', '/api/me', { name: 'たろう', agree: true }); }], ['運営は「たろう」です', null], ['終わったら Enter', 's'], ['貼って Enter', 'KEY=hana_ おっと'], ['鍵が見あたりません', '^C']), 130);
  await go('POST', '/api/me/keys', { kind: 'paper' }); eq(rows('SELECT COUNT(*) AS n FROM posts')[0].n, ALL, 'every example once'); eq(rows(`SELECT COUNT(*) AS n FROM people WHERE name = '${INDEX.author}'`)[0].n, 1, 'and one account for them');
  // 11 the clock hasn't struck yet. 12 "no" leaves ADMIN_KEY where it is
  const mine = await go('POST', '/api/me/keys', { kind: 'backup' }); r = ends(await type([], ['貼って Enter', `KEY=${mine.key} node tools/backup.mjs ${at}`], ['写しました', null], ['待っています', 's'], ['消しますか', 'n']), 0, '控えのコードがあります', '時計は、まだ動いていません', 'みんなの画面が開いています', 'まだ残っていること', '- サイトの時計が動いたかを見る- ADMIN_KEY を消す'); ok(readdirSync(join(dir, 'gallery-backups')).length === 1); eq(state().keys.ADMIN_KEY, key);
  await tick(); r = ends(await type([], ['消しますか', '']), 0, '時計が動いています', '紙に書いた SECRET で動いています', 'この鍵ではもう開きません'); eq(state().keys.ADMIN_KEY, undefined); eq(state().keys.SECRET, secret);
  // and once more, when all is done: it only looks
  const before = [state(), rows('SELECT id FROM posts ORDER BY id'), rows('SELECT id FROM people ORDER BY id')], n = said().length; r = ends(await type([]), 0, 'もうありません', at); ok(!r.out.includes('まだ残っていること'), r.out); same([state(), rows('SELECT id FROM posts ORDER BY id'), rows('SELECT id FROM people ORDER BY id')], before); ok(!said().slice(n).some(l => /create|put|delete|deploy|apply/.test(l)), said().slice(n).join('\n'));
  same(state().databases, ids, 'the databases of the first time'); eq(state().sent, 1, 'put online once'); eq(readFileSync(join(dir, 'wrangler.toml'), 'utf8'), toml, 'the file that belongs to the project is as it was: git pull has nothing to argue about'); same(notes().databases, ids);
  // a new computer: nothing is remembered there. It finds everything, has the copy made again that this computer lacks, and touches nothing
  const old = notes(); rmSync(join(dir, '.data'), { recursive: true }); const d = base(); d.prepare("INSERT INTO settings (name, value) VALUES ('reader', ?)").run('ja ' + at); d.close(); const m = said().length;
  r = ends(await type([], ['始めますか', ''], ['終わったら Enter', 's'], ['貼って Enter', mine.key]), 0, 'もう出ています', '写しました', '時計が動いています'); same([state(), rows('SELECT id FROM posts ORDER BY id'), rows('SELECT id FROM people ORDER BY id')], before); ok(!said().slice(m).some(l => /create|put|delete|deploy|apply/.test(l)), said().slice(m).join('\n')); same(notes().databases, old.databases);
  // and a clock that has stopped is noticed
  const z = base(); z.prepare("UPDATE settings SET value = ? WHERE name = 'cleaned'").run(String(Date.now() - 5 * 36e5)); z.close(); ends(await type([]), 0, '時計が止まっています', 'npx wrangler deploy', 'まだ残っていること');
  for (const [what, x] of [['SECRET', secret], ['the first SECRET', first], ['ADMIN_KEY', key], ['the key for copies', mine.key]]) ok(!everything().includes(x), `${what} doesn’t stay on this computer`); eq(notes().cookie, undefined); eq(Object.keys(JSON.parse(readFileSync(join(dir, 'migrations/released.json'), 'utf8'))).length, readdirSync(join(HERE, 'migrations')).filter(f => f.endsWith('.sql')).length);
}));

test('what belongs to somebody else, or to a gallery that has lost its database, is left alone', () => fresh(async ({ state, change, type, rows, base }) => {
  // a site of the same name that isn't this one, with keys of its own
  change({ keys: { STRIPE: 'x' }, sent: 1 }); let r = await type([], ['始めますか', ''], ['続けますか', '']); eq(r.code, 1, r.out); same(state().keys, { STRIPE: 'x' }); has(r, '上書きしてしまいます', '触らずにおきます');
  // a database of the same name with something else in it
  const d = base(); d.exec('CREATE TABLE shop (x)'); r = await type([]); eq(r.code, 1); has(r, 'みんなの画面のものではないデータ'); d.exec('DROP TABLE shop'); d.close();
  // an empty first database, and a copy of a gallery in the second one: this is no beginning
  const k = base('hana-screens-copies'); k.exec(`CREATE TABLE snaps (id INTEGER PRIMARY KEY, at INTEGER, done INTEGER, counts TEXT); INSERT INTO snaps VALUES (1, 1798400000000, 1, '{"posts": 90, "people": 40}')`); k.close(); r = await type([]); eq(r.code, 1); has(r, 'ここは始まりではありません', '投稿 90、人 40'); eq(rows('SELECT COUNT(*) AS n FROM sqlite_master')[0].n, 0);
  // and a database that was made anew since the last time
  change({ databases: { ...state().databases, 'hana-screens': '11111111-2222-3333-4444-555555555555' } }); r = await type([]); eq(r.code, 1); has(r, '前のものと違います', '.data/open.json');
}));

test('--local is a rehearsal of all of it on this computer: Cloudflare is not asked, and nothing of it is taken for the real thing', () => fresh(async ({ dir, state, type, said }) => {
  const free = await new Promise(go => { const s = createServer().listen(0, '127.0.0.1', () => { const { port } = s.address(); s.close(() => go(port)); }); }), run = ['--local', '--port=' + free];
  let key, r = await type(run, ['始めますか', ''], ...PAPER, ...WHO, ['見本を入れますか', 'n'], ['終わったら Enter', async o => { const go = browser(/(http:\/\/localhost:\d+)\/admin/.exec(o)[1]); await go('POST', '/api/admin/login', { key: /ADMIN_KEY {2}(\S+)/.exec(o)[1] }); await go('PUT', '/api/me', { name: 'たろう', agree: true }); await go('POST', '/api/me/keys', { kind: 'paper' }); key = (await go('POST', '/api/me/keys', { kind: 'backup' })).key; }], ['終わったら Enter', 's'], ['貼って Enter', () => key], ['消しますか', ''], ['本番は、この行です', '^C']);
  eq(r.code, 130, r.out); has(r, 'アカウントは要りません', '写しました', '時計が動いています', '紙に書いた SECRET で動いています', '控えが取れています', 'この鍵ではもう開きません'); ok(/^ {6}node tools\/open\.mjs$/m.test(r.out), 'the line for the real thing: ' + r.out);
  ok(!said().some(l => /whoami|--remote|deploy|secret|create/.test(l)), said().join('\n')); eq(state().keys, undefined); same(readdirSync(join(dir, '.data')), ['local']); same(readdirSync(dir).filter(f => f === 'gallery-backups'), [], 'its copies stay with the rehearsal');
  r = await type(run, ['もうありません', null], ['本番は、この行です', '^C']); eq(r.code, 130, r.out); ok(!r.out.includes('まだ残っていること')); r = await type(['--dry-run']); has(r, 'インターネットに出します');
}));

test('begun anew after somebody has deleted the first database: the site forgets the one that is gone, and SECRET stays', () => fresh(async ({ state, change, type, dir, shut }) => {
  const toml = readFileSync(join(dir, 'wrangler.toml'), 'utf8'), ONLINE = [...WHO, ['見本を入れますか', 'n'], ['Enter = このまま', '^C']]; await type([], ['始めますか', ''], ...PAPER, ...ONLINE); const secret = state().keys.SECRET, old = state().databases['hana-screens']; await shut();
  change({ databases: { 'hana-screens-copies': state().databases['hana-screens-copies'] } }); let r = await type([]); eq(r.code, 1); has(r, '前のものと違います'); rmSync(join(dir, '.data'), { recursive: true });
  r = await type([], ['始めますか', ''], ['替えますか', ''], ...ONLINE); eq(r.code, 130, r.out); has(r, '出ました'); const now = state().databases['hana-screens']; ok(now && now !== old); ok(state().bound.includes(now) && !state().bound.includes(old)); eq(state().keys.SECRET, secret); eq(readFileSync(join(dir, 'wrangler.toml'), 'utf8'), toml);
}));

test('an example that is too much for Cloudflare is left out, and the way goes on without it', () => fresh(async ({ type, knob, rows, notes }) => {
  knob('heavy'); const some = `${ALL} 件のうち、${ALL - 1} 件が入っています`; let r = await type([], ['始めますか', ''], ...PAPER, ...WHO, ['見本を入れますか', ''], ['そろわなくても', null], ['先へ進みますか', ''], ['Enter = このまま', '^C']); eq(r.code, 130, r.out); has(r, some); eq(rows('SELECT COUNT(*) AS n FROM posts')[0].n, ALL - 1); eq(notes().cookie, undefined);
  r = await type([], ['Enter = このまま', '^C']); has(r, some); ok(!r.out.includes('先へ進みますか'), 'asked once');
}));

test('people are there and SECRET is gone: only the same one is taken back, from the paper', () => fresh(async ({ state, change, type, rows, tick, dir, at }) => {
  const r = await type(['--en'], ['Shall we begin', 'yes'], ['Enter when you are ready', ''], ['Enter when it is on paper', ''], ['the first 4 letters', o => shown(o).toUpperCase()], ['the last 4', o => shown(o)], ['Name: ', 'Taro'], ['Address', ''], ['How to reach you', 'https://example.org/taro'], ['Is that right', ''], ['Put them in', 'n'], ['Enter = as it is', ''], ['Enter when it is done', 's']), secret = state().keys.SECRET; eq(r.code, 0, r.out); has(r, 'no operator yet'); ok(!/[぀-ヿ]{3}/.test(r.out.replace(/日本語で.*|.*作例.*|.*遅れずに.*/g, '')), 'English throughout: ' + r.out); eq(rows('SELECT COUNT(*) AS n FROM posts')[0].n, 0);
  const go = browser(at); await go('PUT', '/api/me', { name: 'はな', agree: true }); await tick(); eq(rows("SELECT value FROM settings WHERE name = 'mark'")[0].value, await sign(secret, 'mark', '')); change({ keys: { ADMIN_KEY: 'x' } });
  rmSync(join(dir, '.data'), { recursive: true });       // on another computer: only the paper is there
  const back = await type(['--en'], ['Shall we begin', ''], ['SECRET: ', 'something of twenty letters'], ['not the one from before', null], ['SECRET: ', secret], ['everybody is back', '^C']); eq(back.code, 130, back.out); eq(state().keys.SECRET, secret); ok((await go('GET', '/api/me')).me.name === 'はな');
}));

test('the site works with another SECRET than the one on the paper: the person is asked which one, and no other word will do', () => fresh(async ({ state, change, type, tick }) => {
  await type([], ['始めますか', ''], ...PAPER, ...WHO, ['見本を入れますか', 'n'], ['Enter = このまま', '^C']); change({ keys: { ...state().keys, SECRET: 'typed in by hand since then' } });
  await fetch(state().at + '/api/site'); await tick(); let r = await type([], ['Enter = このまま', ''], ['ADMIN_KEY  ', null], ['終わったら Enter', async o => { const go = browser(state().at); await go('POST', '/api/admin/login', { key: /ADMIN_KEY {2}(\S+)/.exec(o)[1] }); await go('PUT', '/api/me', { name: 'たろう', agree: true }); }], ['終わったら Enter', 's'], ['貼って Enter', 's'], ['SECRET（', '']); eq(r.code, 1, r.out); has(r, 'ここで見せたものと違います', '分からないままです');
  r = await type([], ['終わったら Enter', 's'], ['まだそのブラウザ 1 つだけ', null], ['貼って Enter', 's'], ['SECRET（', 'typed in by hand since then'], ['消しますか', '']); eq(r.code, 0, r.out); has(r, '紙に書いた SECRET で動いています');
}));

test('SECRET is shown to a person only, and one window works at a time', () => fresh(async ({ dir, state, type }) => {
  const c = spawn(process.execPath, [join(dir, 'tools/open.mjs')], { cwd: dir, env: { PATH: process.env.PATH, HOME: dir, LANG: 'en_GB.UTF-8', PAUSE: '10' } }); let out = ''; c.stdout.on('data', d => { out += d; }); c.stdin.end('\n\n\n\n\n'); eq(await new Promise(ok => c.on('close', ok)), 1); has({ out }, 'no window where somebody types'); ok(!shown(out), out); eq(state().keys, undefined);
  writeFileSync(join(dir, '.data/open.lock'), String(process.pid)); const r = await type([]); eq(r.code, 1); has(r, 'running in another window', 'open.lock');
}));

test('--dry-run shows every step and does nothing', () => fresh(async ({ dir, type }) => {
  const names = ['hana-screens', 'hana-screens-copies'];
  for (const l of ['--ja', '--en']) { const r = await type(['--dry-run', l]); eq(r.code, 0, r.out); has(r, ...names.map(n => 'npx wrangler d1 create ' + n), 'secret put SECRET', 'secret put ADMIN_KEY', 'migrations apply DB --remote', 'get_fonts.py', 'npx wrangler deploy', 'tools/seed.mjs', '/admin', 'tools/backup.mjs', 'secret delete ADMIN_KEY', l === '--ja' ? 'カードの番号はどこでも要りません' : 'nothing here needs a credit card'); ok(r.out.split('\n').length < 100); }
  ok(!existsSync(join(dir, '.data'))); ok(!existsSync(join(dir, 'cloud/said'))); const r = await type(['--locl']); eq(r.code, 2); has(r, '--locl', '--local');
}));

test('the words of the command belong to what it speaks of: buttons, tabs, parts of the README; and an old Node can read as far as the line that says it is too old', () => {
  const words = readFileSync(join(HERE, 'public/words.js'), 'utf8'), ja = readFileSync(join(HERE, 'README.ja.md'), 'utf8'), en = readFileSync(join(HERE, 'README.md'), 'utf8');
  for (const b of ['パスキーを作る', '控えのコードを作る', '控え用の鍵を作る', 'Make a passkey', 'Make a paper code', 'Make a key for backups']) { ok(words.includes(`'${b}'`), b); ok(OPEN.includes(b), b); }
  for (const [h, t] of [['元に戻す手順', ja], ['無料枠と、見る人 1 人にかかる分', ja], ['The way back', en], ['What the free plan gives', en]]) { ok(OPEN.includes(h), h); ok(new RegExp('^#+ .*' + h, 'm').test(t), h); }
  for (const t of [ja, en]) ok(t.includes('node tools/open.mjs'));
  // Node 12 knows modules, but neither ?. nor ??. With one of them it would only say that something is unexpected here
  const young = []; (function walk(n, inside) {
    if (typeof n.type !== 'string') return; if (n.type === 'ChainExpression' || /^(\?\?=?|\|\|=|&&=)$/.test(n.operator || '') || n.type === 'AwaitExpression' && !inside || /^(PropertyDefinition|PrivateIdentifier|StaticBlock)$/.test(n.type)) young.push(OPEN.slice(n.start, n.end));
    for (const v of Object.values(n)) for (const x of Array.isArray(v) ? v : [v]) if (x && typeof x === 'object') walk(x, inside || /Function/.test(n.type));
  })(acorn.parse(OPEN, { ecmaVersion: 'latest', sourceType: 'module' }), false); same(young, []);
});
