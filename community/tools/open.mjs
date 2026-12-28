// SPDX-License-Identifier: MIT
// Puts the gallery online for the first time:  node tools/open.mjs      (--dry-run: only say what would be done. --local: all of it on this computer, without an account. --ja, --en: the language)
// It may be stopped at any moment (Ctrl+C) and started again: every step asks Cloudflare or the site whether it has been done already, does what is missing, and asks again whether that has worked. Nothing is
// made twice and nothing is written over. The one thing it takes away is ADMIN_KEY, at the end. wrangler does all the talking with Cloudflare, so nobody's login ever comes by here.
// What has to be remembered lies in .data/open.json, which is not in git: the ids of this site's two databases, its address, ADMIN_KEY as long as it is needed. Never SECRET. In the repository stand nobody's ids:
// wrangler finds the databases by the names in wrangler.toml, and the ids here only tell whether they are still the same ones.
// An old Node has to be able to read this file as far as the line that says it is too old: so there is no ?. and no ?? in it, and no await outside of a function (test/open.test.mjs).
import { spawn } from 'node:child_process';
import { createHash, randomInt } from 'node:crypto';
import dns from 'node:dns';
import { appendFileSync, existsSync, mkdirSync, readFileSync, readdirSync, renameSync, unlinkSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:net';
import { homedir } from 'node:os';
import { delimiter, dirname, join, relative } from 'node:path';
import { createInterface } from 'node:readline';
import { fileURLToPath } from 'node:url';

const FILE = fileURLToPath(import.meta.url), HERE = join(dirname(FILE), '..'), E = process.env, FLAGS = process.argv.slice(2), LOCAL = FLAGS.includes('--local'), DRY = FLAGS.includes('--dry-run');
const WIN = process.platform === 'win32', TTY = !!(process.stdin.isTTY && process.stdout.isTTY), BEAT = +E.PAUSE || 5000;        // PAUSE and PLAIN are for the tests: no waiting, and no terminal
const NODE = '22.16.0', WRANGLER = '4.102.0';           // from this wrangler on all its d1 commands find a database by its name. Before it they wanted the id in wrangler.toml
const sleep = ms => new Promise(ok => setTimeout(ok, ms));
const older = (a, b) => { const [x, y] = [a, b].map(v => String(v).split('.').map(n => parseInt(n) || 0)), i = [0, 1, 2].find(i => (x[i] || 0) !== (y[i] || 0)); return i !== undefined && (x[i] || 0) < (y[i] || 0); };

// ---- what it remembers. A lost or broken file does no harm: whatever is in it can be asked again ----
const ROOM = join(HERE, '.data', LOCAL ? 'local' : ''), NOTES = join(ROOM, 'open.json'), LOG = join(ROOM, 'open.log'), LOCK = join(ROOM, 'open.lock'), room = () => mkdirSync(ROOM, { recursive: true, mode: 0o700 });
let S = {}; try { S = JSON.parse(readFileSync(NOTES, 'utf8')) || {}; } catch (e) { /* the first time */ }
const save = more => { S = JSON.parse(JSON.stringify(Object.assign({}, S, more))); room(); writeFileSync(NOTES + '.part', JSON.stringify(S, null, 1) + '\n', { mode: 0o600 }); renameSync(NOTES + '.part', NOTES); };
const log = t => { try { room(); appendFileSync(LOG, t.trimEnd() + '\n', { mode: 0o600 }); } catch (e) { /* a full disk stops something else */ } };

// ---- words, in Japanese or English. A computer in Japan often has English menus, and dates, paper and money in Japanese: whoever uses it reads Japanese ----
const isJa = x => /^ja/i.test(x || ''), menus = E.LC_ALL || E.LC_MESSAGES || E.LANG || Intl.DateTimeFormat().resolvedOptions().locale;
const LANG = FLAGS.includes('--ja') ? 'ja' : FLAGS.includes('--en') ? 'en' : S.lang || (isJa(menus) || !E.LC_ALL && Object.keys(E).some(k => /^LC_/.test(k) && isJa(E[k])) ? 'ja' : 'en');
const say = (ja, en) => LANG === 'ja' ? ja : en, out = s => process.stdout.write(s + '\n'), gap = () => out(''), COLS = Math.max(40, Math.min(process.stdout.columns || 80, 96)) - 1;
const wide = c => /[\u1100-\u115f\u2e80-\ua4cf\uac00-\ud7a3\uf900-\ufaff\ufe30-\ufe6f\uff00-\uff60\uffe0-\uffe6]/.test(c) ? 2 : 1, width = s => Array.from(s).reduce((a, c) => a + wide(c), 0);
// A paragraph in the width of the window. English breaks at a blank, Japanese between any two signs, but not inside of a word in katakana and not before the end of a bracket or a sentence
const WORD = /\s+|[（「『]*(?:[ァ-ヶー]+|[\u2e80-\uffef]|[^\s\u2e80-\uffef]+)[、。，．）」』！？]*/g;
const tell = (text, pad = '   ', first = pad) => {
  let l = first, some = false;
  for (const w of text.match(WORD) || []) { if (some && width(l) + width(w.trimEnd()) > COLS) { out(l.trimEnd()); l = pad; some = false; } if (some || w.trim()) { l += w; some = true; } }
  out(l.trimEnd());
};
const good = (ja, en) => tell(say(ja, en), '     ', '   ✓ '), warn = (ja, en) => tell(say(ja, en), '     ', '   ! ');
const LEFT = [], later = (ja, en) => { LEFT.push(say(ja, en)); };        // what the person puts off stands at the end once more
const line = (cmd, pad = '      ') => out(pad + cmd);    // something to type or to open. It is never broken
const quoted = s => /^[\w@%+=:,./~-]+$/.test(s) ? s : WIN ? `"${s}"` : `'${s.replace(/'/g, "'\\''")}'`, from = f => relative(process.cwd(), f) || '.';
const cd = 'cd ' + quoted(from(HERE)), ME = ['node', quoted(from(FILE)), ...FLAGS].join(' '), here = cmd => from(HERE) === '.' ? [cmd] : WIN ? [cd, cmd] : [`${cd} && ${cmd}`];        // what is to be typed in this folder. The old window of Windows doesn't know &&

// ---- the ends. A step that can't go on says why and what to do; an array among the words is a line to type ----
const kids = new Set(); let aside = false, began = false;
const restore = () => { if (aside) process.stdout.write('\x1b[?1049l'); aside = false; };
process.on('exit', () => { restore(); for (const k of kids) k.kill(); try { if (+readFileSync(LOCK, 'utf8') === process.pid) unlinkSync(LOCK); } catch (e) { /* there is none */ } });
process.stdout.on('error', () => process.exit(1));      // nobody reads any more (… | head)
const again = first => { tell(began ? say('ここまでに済んだことは、そのまま残っています。同じ行をもう一度打つと、続きから始めます:', 'What is done stays done. The same line again goes on from here:') : first); line(ME); };
const stop = (...l) => { restore(); gap(); l.filter(Boolean).forEach((x, i) => Array.isArray(x) ? x.forEach(c => line(c)) : tell(x, i ? '   ' : '     ', i ? '   ' : '   ✗ ')); gap(); again(say('それから、同じ行をもう一度:', 'Then the same line again:')); process.exit(1); };
const rest = (code, ja, en) => { restore(); gap(); tell(say(ja, en)); again(say('始めるときは:', 'To begin:')); process.exit(code); };
const bye = () => began ? rest(130, '止めました。', 'Stopped.') : rest(130, '止めました。まだ、何もしていません。', 'Stopped. Nothing has been done yet.');
for (const s of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(s, bye);

// ---- what the person types ----
// At a terminal the keyboard is ours only while a question stands there, and what was typed before it is no answer to it. From a pipe (the tests) the lines wait for their questions
let rl = null, pipe = null, ended = false, want = null; const typed = [];
const hear = l => { if (want) { const w = want; want = null; w(l); } else if (l !== null) typed.push(l); };
async function listen() {
  if (!TTY) { if (!pipe) { pipe = createInterface({ input: process.stdin }); pipe.on('line', hear); pipe.on('close', () => { ended = true; hear(null); }); } return; }
  process.stdin.resume(); await sleep(40); typed.length = 0; const mine = rl = createInterface({ input: process.stdin, output: process.stdout }); rl.on('SIGINT', bye); rl.on('line', hear); rl.on('close', () => { if (rl === mine) bye(); });
}
const hush = () => { const r = rl; rl = null; want = null; if (r) r.close(); };
const answer = q => new Promise(ok => { want = ok; if (TTY) { rl.setPrompt('   ' + q); rl.prompt(); return; } out('   ' + q); if (typed.length) hear(typed.shift()); else if (ended) hear(null); });
const nobody = () => stop(say('答えが届かないので、ここで止めます。この行は、文字を打てる窓（ターミナル）を開いて、自分で打ってください。', 'No answer comes, so this is the end for now. Type this line yourself, in a window where you can answer (a terminal).'));
async function ask(q) { await listen(); const a = await answer(q); hush(); return a === null ? nobody() : a.trim(); }
const flat = s => s.normalize('NFKC').toLowerCase().replace(/[\s-]/g, '');        // a Japanese keyboard writes wide letters
// Enter alone means normal: yes, or no where a yes could do harm
async function yes(q, normal = true) {
  for (;;) { const a = flat(await ask(q + (normal ? say(' [Enter = はい / n = いいえ] ', ' [Enter = yes / n = no] ') : say(' [y = はい / Enter = いいえ] ', ' [y = yes / Enter = no] ')))); if (!a) return normal; if (/^(y|yes|ok|はい)$/.test(a)) return true; if (/^(n|no|いいえ)$/.test(a)) return false; tell(say('Enter か y か n で答えてください。', 'Please answer with Enter, y or n.')); }
}
const LATER = /^(s|later|あと|あとで)$/;
// Looks again and again until check() finds something. The person may press Enter to have it looked at now, or s to leave it for later: then it is false
async function until(check, q, every = BEAT) {
  await listen(); let next = answer(q), told = false;
  for (;;) {
    const r = await check(); if (r) { hush(); if (TTY) gap(); return r; } const a = await Promise.race([next, sleep(every)]); if (a === undefined) continue; if (a === null) return nobody(); if (LATER.test(flat(a))) { hush(); return false; }
    if (!told) tell(say('まだのようです。できたら、こちらで気づきます。', 'Not yet, it seems. It will be noticed here when it is done.')); told = true; next = answer(q);
  }
}

// ---- other programs. What they say goes into open.log: it is English and long. When something goes wrong, the part that matters is shown ----
// Without the marks of an assistant: where one is at work, wrangler chooses the name in the address by itself
const ENV = Object.assign({}, E); for (const k of Object.keys(ENV)) if (/^(CLAUDECODE|AI_AGENT|AGENT|CODEX_|GEMINI_CLI|OPENCODE|CRUSH|AMP_|AUGMENT_AGENT|QWEN_CODE|PI_CODING_AGENT|ANTIGRAVITY_|CODEIUM_|REPL_ID)/.test(k)) delete ENV[k];
const plain = r => (r.out + '\n' + r.err).replace(/\x1b\[[0-9;?]*[A-Za-z]/g, '').replace(/\r/g, '');
// show: it has the window and the keyboard for itself. input: what it reads instead of them
const run = (cmd, args, { name = cmd, show = false, input = '', shell = false, env = {} } = {}) => new Promise(done => {
  log(`\n» ${new Date().toISOString()} ${name} ${args.slice(name === cmd ? 0 : 1).join(' ')}`);
  const c = spawn(cmd, args, { cwd: HERE, shell, env: Object.assign({}, ENV, show ? {} : { NO_COLOR: '1', FORCE_COLOR: '0' }, env), stdio: show ? 'inherit' : 'pipe' }), r = { code: -1, out: '', err: '' }; kids.add(c);
  const end = more => { kids.delete(c); Object.assign(r, more); log(plain(r) + (r.code ? `(${r.code})` : '')); done(r); };
  c.on('error', e => end({ err: e.message, missing: e.code === 'ENOENT' })); c.on('close', code => end({ code: code === null ? 1 : code })); if (show) return;
  for (const [s, k] of [[c.stdout, 'out'], [c.stderr, 'err']]) { s.setEncoding('utf8'); s.on('data', d => { r[k] += d; }); } c.stdin.on('error', () => { /* it didn't want to hear it */ }); c.stdin.end(input);
});
// Something that takes a while. At a terminal the seconds count, so that nobody thinks it has died; far says how far it is
async function busy(text, work, far = () => '') {
  const head = '   … ' + text, t = Date.now(); if (!TTY) { out(head); return work; }
  const show = () => { const s = Math.round((Date.now() - t) / 1000), l = `${head}  ${far() || (s ? say(`${s} 秒`, `${s} s`) : '')}`; process.stdout.write('\r\x1b[K' + (width(l) > COLS ? Array.from(l).slice(0, COLS / 2).join('') : l)); }, timer = setInterval(show, 1000);
  show(); try { return await work; } finally { clearInterval(timer); process.stdout.write('\r\x1b[K'); }
}
const looking = work => busy(say('いまあるものを見ています', 'looking what is there'), work);

// ---- wrangler, and why it refuses ----
let W = null;                                           // { version, run: its file, node: which Node it wants, fix: how it is brought up to date }
const wr = (args, o = {}) => run(process.execPath, [W.run, ...args], Object.assign({ name: 'wrangler' }, o, { env: Object.assign({ WRANGLER_SEND_METRICS: 'false' }, o.show ? { WRANGLER_LOG: 'error' } : {}, S.account ? { CLOUDFLARE_ACCOUNT_ID: S.account.id } : {}, o.env) }));
const pack = dir => { try { const j = JSON.parse(readFileSync(join(dir, 'package.json'), 'utf8')); return j.name === 'wrangler' ? { version: j.version, node: (/\d[\d.]*/.exec((j.engines || {}).node) || ['0'])[0], run: join(dir, typeof j.bin === 'string' ? j.bin : j.bin.wrangler) } : null; } catch (e) { return null; } };
// the one that "npx wrangler" would take: from a node_modules folder here or further up, or the one that was installed for the whole computer
function near() {
  for (let d = HERE; ; d = dirname(d)) { const w = pack(join(d, 'node_modules/wrangler')); if (w) return Object.assign(w, { fix: `(cd ${quoted(d)} && npm install wrangler@latest)` }); if (d === dirname(d)) break; }
  for (const d of (E.PATH || E.Path || '').split(delimiter)) { const w = existsSync(join(d, WIN ? 'wrangler.cmd' : 'wrangler')) && pack(join(d, WIN ? 'node_modules/wrangler' : '../lib/node_modules/wrangler')); if (w) return Object.assign(w, { fix: 'npm install -g wrangler@latest' }); }
  return null;
}
// npx keeps what it has fetched in a folder of its own, and tells where: it stands in the PATH of whatever it starts
async function npx(...how) {
  const r = await run(WIN ? 'npx.cmd' : 'npx', [...how, '--package=wrangler', '--', 'node', '-p', 'process.env.PATH'], { shell: WIN, env: { npm_config_fetch_retries: '1' } });
  return !r.code && r.out.trim().split(delimiter).map(d => pack(join(d, '../wrangler'))).find(Boolean) || Object.assign(r, { version: '0' });
}
// its own words: in JSON, or behind [ERROR]
function words(r) {
  const t = plain(r); let m = ''; try { m = JSON.parse(t.slice(t.indexOf('{'), t.lastIndexOf('}') + 1)).error.text; } catch (e) { /* no JSON */ }
  m = m || (/\[ERROR\]\s*([\s\S]*?)(?=\n\s*(?:If you think this is a bug|🪵)|$)/.exec(t) || [])[1] || t.trim().split('\n').slice(-4).join(' '); return m.split('\n').map(x => x.trim()).filter(Boolean).join(' ').slice(0, 700);
}
const NET = /ENOTFOUND|EAI_AGAIN|ECONNREFUSED|ECONNRESET|ETIMEDOUT|ENETUNREACH|EHOSTUNREACH|UND_ERR|socket hang up|fetch failed|connectivity issue|could not be reached|network request/i;
const MONEY = /workers\/plans|paid (workers )?plan|workers paid|upgrade (to|your)|payment method|billing|credit card/i, MAIL = /verify your (account.s )?e-?mail|email_verification_required|code: 10034\b/i, OUT = /not authenticated|CLOUDFLARE_API_TOKEN environment variable|Authentication error|code: 10000\]|token has expired|Did not login/i;
const more = () => say(`くわしくは ${from(LOG)} の終わりに。`, `More stands at the end of ${from(LOG)}.`);
const offline = () => [say('インターネットか Cloudflare に、つながりません。', 'There is no way to the internet, or to Cloudflare.'), say('このパソコンのブラウザで、ほかのページが開くかどうかを見てください。', 'See whether other pages open in the browser of this computer.')];
const unproven = () => [say('Cloudflare が、あなたのメールアドレスをまだ確かめていません。', 'Cloudflare has not confirmed your mail address yet.'), say('登録したときに届いたメールのリンクを押してください。見つからなければ、ここにログインすると、もう一度送ってもらえます:', 'Press the link in the mail that came when you signed up. If you can’t find it, sign in here and have it sent again:'), ['https://dash.cloudflare.com/']];
const login = () => [say('アカウントがまだなければ、先にここで作ってください。要るのはメールアドレスとパスワードだけで、カードの番号は聞かれません:', 'If you have no account yet, make one here first. It takes a mail address and a password, and no credit card:'), ['https://dash.cloudflare.com/sign-up'], say('それから、次の行を打ってください。ブラウザが開くので、ログインして「許可」（Allow）を押します:', 'Then type this line. Your browser opens: sign in there and press “Allow”:'), ['npx wrangler login'], say('（その前に「Ok to proceed?」と聞かれたら、y と Enter）', '(If it asks “Ok to proceed?” before that: y and Enter)')];
function trouble(r, what) {
  const t = plain(r), tail = [say('wrangler のことば:', 'In the words of wrangler:'), words(r), more()];
  if (/\b7406\b|maximum number of D1 databases/.test(t)) stop(say('このアカウントのデータベースは、無料で持てる数がもう埋まっています。', 'This account has as many databases as the free plan allows.'), say('要らないものを 1 つ消すか（中身も消えます）、別のアカウントで始めてください。有料プランにする必要はありません。いまあるもの:', 'Delete one that nobody needs any more (what is in it goes, too), or use another account. No paid plan is needed. This shows them:'), here('npx wrangler d1 list'));
  if (MONEY.test(t)) stop(say('Cloudflare が、有料プランかカードの話を始めました。ここで止めます。何も買っていないし、請求されることもありません。', 'Cloudflare has begun to speak of a paid plan or a card. This stops here: nothing has been bought, and nothing is charged.'), ...tail, say('みんなの画面だけなら、無料プランで足りるはずです。同じアカウントでほかのものも動かしているなら、そちらが枠を使っているのかもしれません。', 'The gallery alone should fit into the free plan. If other things run in the same account, perhaps they have used it up.'));
  if (MAIL.test(t)) stop(...unproven()); if (OUT.test(t)) stop(say('Cloudflare にログインしていません（前のログインが、切れたのかもしれません）。', 'Cloudflare doesn’t know who you are (perhaps the login has run out).'), ...login()); if (NET.test(t)) stop(...offline());
  return stop(what, ...tail, say('つながりが悪かっただけなら、もう一度でうまくいきます。何度やっても同じなら、上のことばを Muse などに見せて聞いてください。', 'If it was only a bad line, a second time will do. If it is always the same, show these words to Muse, for example, and ask.'));
}
const json = r => { const t = r.out, i = t.search(/^\s*[[{]/m); return JSON.parse(t.slice(i, Math.max(t.lastIndexOf(']'), t.lastIndexOf('}')) + 1)); };
async function python() { for (const c of ['python3', 'python', 'py']) { const r = await run(c, ['--version']); if (!r.code && /Python 3\./.test(plain(r))) return c; } return ''; }

// ---- Cloudflare. With --local wrangler plays its part on this computer: the same questions, and what would be kept there lies in .data/local ----
const TOML = readFileSync(join(HERE, 'wrangler.toml'), 'utf8').replace(/\r/g, ''), NAME = /^name = "(.+)"/m.exec(TOML)[1], BASE = {}; for (const t of TOML.split('[[d1_databases]]').slice(1)) BASE[/^binding = "(.+)"/m.exec(t)[1]] = /^database_name = "(.+)"/m.exec(t)[1];
const PLACE = LOCAL ? ['--local', '--persist-to', ROOM] : ['--remote'], KEYS = join(ROOM, 'secrets.env');
// soft: null instead of the end when there is no answer. A database that was made a moment ago may need a second time
async function sql(q, db = 'DB', soft = false) {
  for (let i = 0; ; i++) { const r = await wr(['d1', 'execute', db, ...PLACE, '--json', '--command', q]); if (!r.code) return json(r)[0].results; if (soft) return null; if (i || NET.test(plain(r)) || OUT.test(plain(r))) return trouble(r, say('データベースに聞けませんでした。', 'The database couldn’t be asked.')); await sleep(BEAT); }
}
const str = s => `'${String(s).replace(/'/g, "''")}'`;
const keysHere = () => existsSync(KEYS) ? readFileSync(KEYS, 'utf8').split('\n').filter(Boolean) : null;
// the names of the secrets that are there. null: Cloudflare knows no site of this name yet
async function secrets() {
  if (LOCAL) return keysHere() && keysHere().map(l => l.split('=')[0]); const r = await wr(['secret', 'list']); if (!r.code) return json(r).map(x => x.name);
  return /not found|does not exist/i.test(plain(r)) ? null : trouble(r, say('どの鍵が入っているかを、聞けませんでした。', 'It couldn’t be asked which keys are there.'));
}
// puts one in; without a value it is taken away
async function secret(name, value) {
  if (!LOCAL) return value ? wr(['secret', 'put', name], { input: value + '\n' }) : wr(['secret', 'delete', name]);
  room(); writeFileSync(KEYS, [...(keysHere() || []).filter(l => !l.startsWith(name + '=')), ...value ? [`${name}="${value}"`] : [], ''].join('\n'), { mode: 0o600 });
  if (site) { const c = site; site = null; await new Promise(ok => { c.on('close', ok); c.kill(); }); await serve(); } return { code: 0, out: '', err: '' };
}
const random = n => Array.from({ length: n }, () => Array.from({ length: 4 }, () => '23456789abcdefghjkmnpqrstuvwxyz'[randomInt(31)]).join('')).join('-');        // signs that nobody mixes up on paper, in fours

// --local: the site itself, for as long as this window is open
let site = null; const free = port => new Promise(ok => { const s = createServer(); s.once('error', () => ok(false)); s.listen(port, '127.0.0.1', () => s.close(() => ok(true))); });
async function serve() {
  const flag = FLAGS.map(f => /^--port=(\d+)$/.exec(f)).find(Boolean); let port = flag ? +flag[1] : S.port || 8788; while (!await free(port) || !await free(port + 1)) port += 2; save({ port, address: 'http://localhost:' + port });
  const args = ['dev', '--ip', '127.0.0.1', '--port', String(port), '--inspector-port', String(port + 1), '--persist-to', ROOM, '--env-file', KEYS, '--show-interactive-dev-session=false', '--log-level', 'warn']; log('\n» wrangler ' + args.join(' '));
  const c = site = spawn(process.execPath, [W.run, ...args], { cwd: HERE, env: Object.assign({}, ENV, { WRANGLER_SEND_METRICS: 'false', NO_COLOR: '1', FORCE_COLOR: '0' }), stdio: ['ignore', 'pipe', 'pipe'] }); kids.add(c);
  for (const s of [c.stdout, c.stderr]) { s.setEncoding('utf8'); s.on('data', log); } c.on('close', () => { kids.delete(c); if (site === c) site = null; });
  for (let i = 0; i < 240 && site; i++) { if (await web('GET', '/health').then(r => r.status === 200, () => false)) return; await sleep(250); } stop(say('手元のサイトが動きませんでした。', 'The site on this computer didn’t start.'), more());
}

// ---- the site, asked like a visitor would ask it ----
async function web(method, path, body, cookie) {
  const headers = Object.assign({ 'user-agent': 'gallery-open/1', 'x-lang': LANG, accept: path.startsWith('/api/') ? 'application/json' : 'text/html' }, body ? { 'content-type': 'application/json', origin: new URL(S.address).origin } : {}, cookie ? { cookie } : {});
  const r = await fetch(S.address + path, { method, headers, body: body && JSON.stringify(body), redirect: 'manual', signal: AbortSignal.timeout(30e3) }), t = await r.text(), c = r.headers.getSetCookie()[0];
  let j = {}; try { j = JSON.parse(t); } catch (e) { /* a page */ } return { status: r.status, text: t, json: j, cookie: c && c.split(';')[0] };
}
const wrong = e => (e.cause && e.cause.code) || e.name;
// what doesn't answer as it should: a page, the lists (they need the tables), a file and the typefaces
const sick = async () => { for (const u of ['/', '/api/site', '/api/screens?n=1', '/api/cars?n=1', '/api/wishes?n=1', '/app.js', '/fonts/noto-sans-jp.json']) { const s = await web('GET', u).then(r => r.status === 200 ? '' : r.status, wrong); if (s) return `${u}: ${s}`; } return ''; };
// A name that was made just now must not be asked for too early: this computer and its router would remember for half an hour that there is no such name, and the browser wouldn't find the site either. So the name
// servers of workers.dev are asked themselves; they remember nothing. (Where they can't be reached, two minutes have to do)
async function known(t0) {
  const host = new URL(S.address).hostname; if (!host.endsWith('.workers.dev')) return true; const { Resolver, resolve4, resolveNs } = dns.promises;
  try { const r = new Resolver({ timeout: 3000, tries: 1 }); r.setServers([(await resolve4((await resolveNs('workers.dev'))[0]))[0]]); await r.resolve4(host); return true; } catch (e) { return e.code !== 'ENOTFOUND' && e.code !== 'ENODATA' && Date.now() - t0 > 24 * BEAT; }
}

// ---- what the gallery's own database says ----
const SEEDS = join(HERE, 'seeds'), read = f => readFileSync(join(SEEDS, f), 'utf8'), INDEX = JSON.parse(read('index.json')), CARS = JSON.parse(read('cars.json')), WISHES = INDEX.wishes, ALL = INDEX.screens.length + CARS.length + WISHES.length;
const EXAMPLES = say(`画面 ${INDEX.screens.length}、車 ${CARS.length}、願い ${WISHES.length}`, `${INDEX.screens.length} screens, ${CARS.length} ${CARS.length === 1 ? 'car' : 'cars'}, ${WISHES.length} wishes`);
const tables = async (db = 'DB') => (await sql("SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite_%' AND name NOT LIKE '_cf_%'", db)).map(r => r.name);
const BOSS = `role = 'admin' AND name <> ${str(INDEX.author)}`, OF = `person IN (SELECT id FROM people WHERE ${BOSS})`, setting = k => `value FROM settings WHERE name = '${k}'`;
const LOOK = 'SELECT ' + Object.entries({
  people: 'COUNT(*) FROM people', posts: 'COUNT(*) FROM posts', guests: "COUNT(*) FROM people WHERE name <> '' AND role <> 'admin'", boss: `name FROM people WHERE ${BOSS} AND name <> '' ORDER BY last DESC LIMIT 1`, passkeys: `COUNT(*) FROM passkeys WHERE ${OF}`, papers: `COUNT(*) FROM keys WHERE kind = 'paper' AND ${OF}`,
  examples: `COUNT(*) FROM posts WHERE person IN (SELECT id FROM people WHERE name = ${str(INDEX.author)})`, contact: setting('contact'), mark: setting('mark'), cleaned: setting('cleaned'), reader: setting('reader') }).map(([k, q]) => `(SELECT ${q}) AS ${k}`).join(', ');
let L = null; const look = async soft => { L = (await sql(LOOK, 'DB', soft) || [L])[0]; return L; };        // L: the last answer. null: there are no tables yet
const seeded = () => !!S.examples || !!L && L.examples >= ALL;        // S.examples: 'in', 'no' (nobody wanted them) or 'some' (Cloudflare didn't take the rest)
const typefaces = () => { const G = JSON.parse(readFileSync(join(HERE, 'src/play/data.js'), 'utf8').split('const GADGET = ')[1].trim().replace(/;$/, '')); return [...Object.values(G.fonts).filter(f => !(f in G.embedded)), 'Noto Sans JP', 'Noto Emoji', 'Material Icons'].every(f => existsSync(join(HERE, 'public/fonts', f.toLowerCase().replace(/ /g, '-') + '.json'))); };        // as release.mjs asks it
const time = t => new Date(+t).toLocaleString(say('ja-JP', 'en-GB'), { dateStyle: 'medium', timeStyle: 'short' });

// ---- the steps, one function each. In which order, and what --dry-run says about them, stands below them in STEPS ----
async function computer() {
  good(`Node ${process.versions.node}`, `Node ${process.versions.node}`); const shop = WIN || process.platform === 'darwin';
  if (!typefaces() && !await python()) stop(say('Python 3 がありません。画面で使う書体を取り寄せるのに要ります。', 'There is no Python 3. It is needed to fetch the typefaces of the screens.'), shop ? say('ここから入れてください:', 'Get it here:') : say('この行で入れられます（Ubuntu と Debian。ほかは https://www.python.org/downloads/ ）:', 'This line installs it (Ubuntu and Debian; for others see https://www.python.org/downloads/ ):'), [shop ? 'https://www.python.org/downloads/' : 'sudo apt install python3']);
  W = near(); if (W && older(W.version, WRANGLER)) stop(say(`Cloudflare の道具 wrangler が古すぎます（いまは ${W.version}、要るのは ${WRANGLER} 以上）。`, `wrangler, the tool of Cloudflare, is too old (this is ${W.version}, and ${WRANGLER} or newer is needed).`), say('次の行で新しくなります:', 'This line brings it up to date:'), [W.fix]);
  if (!W) {
    W = await npx('--no', '--offline'); if (W.missing) stop(say('npx が見つかりません。Node といっしょに入るものなので、Node を入れ直してください:', 'There is no npx. It comes with Node, so install Node again:'), ['https://nodejs.org/']);
    if (older(W.version, WRANGLER)) {
      tell(say('Cloudflare の道具 wrangler を、npm から取り寄せます。250 MB ほどで、このフォルダーではなく npm の置き場に入ります。', 'wrangler, the tool of Cloudflare, has to be fetched from npm: some 250 MB, into npm’s own folder and not into this one.')); if (!await yes(say('取り寄せますか？', 'Fetch it?'))) rest(0, 'これがないと、先へ進めません。', 'Without it there is no way on.');
      W = await busy(say('取り寄せています', 'fetching it'), npx('--yes')); if (older(W.version, WRANGLER)) stop(...NET.test(plain(W)) ? offline() : [say('取り寄せられませんでした。', 'It couldn’t be fetched.'), more()]);
    }
  }
  if (older(process.versions.node, W.node)) stop(say(`wrangler ${W.version} には、Node ${W.node} 以上が要ります。いまは ${process.versions.node} です。`, `wrangler ${W.version} needs Node ${W.node} or newer, and this is ${process.versions.node}.`), say('新しいもの（LTS）を、ここから入れてください:', 'Get the newest one (LTS) here:'), ['https://nodejs.org/']);
  good(`wrangler ${W.version}`, `wrangler ${W.version}`); if (LOCAL) return;
  const r = await busy(say('Cloudflare に聞いています', 'asking Cloudflare'), wr(['whoami', '--json'])); let me = {}; try { me = json(r); } catch (e) { /* it says something else */ } if (me.loggedIn === undefined) trouble(r, say('Cloudflare に聞けませんでした。', 'Cloudflare couldn’t be asked.'));
  if (!me.loggedIn) stop(say('Cloudflare に、まだログインしていません。', 'You are not signed in at Cloudflare yet.'), ...login()); const l = me.accounts || []; if (!l.length) stop(say('このログインには、使えるアカウントがありません。', 'There is no account this login could use.'), ...login());
  if (S.account && !l.some(a => a.id === S.account.id)) stop(say(`前と違う人としてログインしています${me.email ? `（${me.email}）` : ''}。このサイトは、アカウント「${S.account.name}」にあります。`, `You are signed in as somebody else than before${me.email ? ` (${me.email})` : ''}. This site is in the account “${S.account.name}”.`), say('ログインし直してください:', 'Sign in again:'), ['npx wrangler logout', 'npx wrangler login']);
  if (!S.account) {
    let a = l.length === 1 ? l[0] : l.find(x => x.id === E.CLOUDFLARE_ACCOUNT_ID); if (!a) { tell(say('アカウントが 2 つ以上あります。みんなの画面を、どれに置きますか？', 'There is more than one account. Which one shall the gallery live in?')); l.forEach((x, i) => line(`${i + 1}  ${x.name}`)); while (!a) a = l[+flat(await ask(say('番号: ', 'Number: '))) - 1]; }
    save({ account: { id: a.id, name: a.name }, many: l.length > 1 || undefined });
  }
  good(`Cloudflare にログインしています: ${me.email || S.account.name}`, `Signed in at Cloudflare: ${me.email || S.account.name}`);
}

async function databases() {
  if (LOCAL) { for (const db of Object.keys(BASE)) await looking(sql('SELECT 1 AS x', db)); good('手元のデータベースが 2 つとも答えます', 'Both databases on this computer answer'); }
  else {
    const list = async () => { const r = await wr(['d1', 'list', '--json']); return r.code ? trouble(r, say('データベースの一覧を聞けませんでした。', 'The list of databases couldn’t be asked for.')) : json(r); }, names = Object.values(BASE); let l = await looking(list()), made = false;
    for (const n of names) {
      const had = l.find(d => d.name === n), id = (S.databases || {})[n];
      if (id && (!had || had.uuid !== id)) stop(say(`データベース ${n} が、前のものと違います（消えたか、作り直されています）。`, `The database ${n} is not the one from last time: it is gone, or somebody has made it anew.`), say('何かがなくなったのなら、README.ja.md の「元に戻す手順」へ。わざと作り直したのなら、この覚え書きを消してください。いまあるものを使います:', 'If something got lost, read “The way back” in the README. If it was made anew on purpose, delete this note, and the one that is there now is used:'), [quoted(from(NOTES))]);
      if (had) continue; const r = await busy(say(`作っています: ${n}`, `making ${n}`), wr(['d1', 'create', n])); if (r.code && !/already exists/i.test(plain(r))) trouble(r, say(`データベース ${n} を作れませんでした。`, `The database ${n} couldn’t be made.`)); made = true;
    }
    if (made) l = await looking(list()); const ids = Object.fromEntries(names.map(n => [n, (l.find(d => d.name === n) || {}).uuid])); if (Object.values(ids).some(x => !x)) stop(say('作ったばかりのデータベースが、まだ一覧に出ません。少し待ってから、もう一度。', 'A database that was made just now isn’t in the list yet. Wait a little, then once more.')); save({ databases: ids });
    good(`${made ? 'できました' : 'もうあります'}: ${names.join('、')}`, `${made ? 'They are there' : 'There already'}: ${names.join(', ')}`);
  }
  // Is this really a beginning? Neither data of somebody else nor a gallery that has lost its first database may be filled with examples
  const t = await looking(tables()); if (t.length && !t.includes('d1_migrations')) stop(say(`データベース ${BASE.DB} に、みんなの画面のものではないデータが入っています。`, `The database ${BASE.DB} holds data that are not the gallery’s.`), say('別のことに使っているものなら、別の Cloudflare アカウントで始めてください。', 'If it is used for something else, begin with another account at Cloudflare.'));
  L = null; if (t.includes('people')) await looking(look()); if (L && L.people || !(await looking(tables('KEEP'))).includes('snaps')) return;
  const [s] = await looking(sql('SELECT at, counts FROM snaps WHERE done = 1 ORDER BY id DESC LIMIT 1', 'KEEP')), had = s ? JSON.parse(s.counts) : {};
  if (had.people) stop(say(`ここは始まりではありません。1 つめのデータベースは空ですが、2 つめに ${time(s.at)} の控えがあります（投稿 ${had.posts}、人 ${had.people}）。`, `This is no beginning. The first database is empty, but the second one holds a copy of ${time(s.at)}: ${had.posts} posts, ${had.people} people.`), say('README.ja.md の「元に戻す手順」で、その控えから元に戻せます。ここには何も入れずに、そちらへ進んでください。', '“The way back” in the README brings the gallery back from it. Go there, and put nothing in here.'));
}

async function theSecret() {
  const have = await looking(secrets()), { sign } = await import('../server/kit.mjs');
  if (have && have.includes('SECRET')) {
    if (!S.shown) return good('もう入っています。変えません（変えると、だれも自分のアカウントに入れなくなります）', 'It is there already and stays as it is: with another one nobody could come into their account');
    save({ shown: undefined }); return good('もう入っています。この前ここで見せて、紙に書いたものです。その紙を、なくさない所にしまってください', 'It is in already: the one you saw here last time and wrote down. Keep that paper where it can’t get lost');      // it had arrived, and only the answer was lost
  }
  // a site without one of its keys was made by somebody else: this program puts SECRET in before anything goes online
  if (have && !have.some(k => /^(SECRET_OLD|ADMIN_KEY|NOTIFY_URL)$/.test(k)) && !LOCAL && !(L && L.mark)) { tell(say(`このアカウントには「${NAME}」というサイトがもうあります。みんなの画面ではないなら、続けると、それを上書きしてしまいます。`, `This account has a site called “${NAME}” already. If that is something else than the gallery, to go on is to write over it.`)); if (!await yes(say('続けますか？', 'Go on?'), false)) stop(say('では、触らずにおきます。別の Cloudflare アカウントで始めてください。', 'Then it is left alone. Begin with another account at Cloudflare.')); }
  if (!TTY && !E.PLAIN) stop(say('SECRET は、あなたにだけ 1 回見せるものです。ここは、人が文字を打つ窓ではないので、見せずに止めます。', 'SECRET is shown once, and to you alone. This is no window where somebody types, so it is not shown here.'), say('ターミナルを開いて、自分でこの行を打ってください。', 'Open a terminal and type the line yourself.'));
  // mark is what the site's own database notes of its SECRET (server/kit.mjs): from it nobody finds SECRET, but it tells whether two of them are the same (clock, below)
  const store = async value => {
    save({ mark: await sign(value, 'mark', '') });
    for (;;) {
      const r = await busy(say('入れています', 'putting it in'), secret('SECRET', value)); if (!r.code && (await looking(secrets()) || []).includes('SECRET')) return save({ shown: undefined }); if (r.code && MONEY.test(plain(r))) trouble(r);
      const w = NET.test(plain(r)) ? offline()[0] : MAIL.test(plain(r)) ? unproven().slice(0, 2).join(say('', ' ')) + ' ' + unproven()[2] : words(r); warn('入れられませんでした: ' + w, 'It couldn’t be put in: ' + w); if (!await yes(say('紙はそのままで、もう一度試しますか？', 'Try once more, with the same paper?'))) stop(say('紙は、まだ捨てないでください。届いていて、返事だけが消えたのかもしれません。使われているかどうかは、次に始めたときに分かります。', 'Don’t throw the paper away yet: perhaps it has arrived, and only the answer got lost. Next time you see here whether it is in use.'));
    }
  };
  // People have been here, so there was a SECRET, and it stands on somebody's paper. A new one would lock all of them out
  if (L && L.mark && L.people) {
    tell(say('このサイトには、もう人がいます。だから、前と同じ SECRET が要ります。紙に書いたものを、そのまま打ってください（線 - も）。', 'There are people on this site already, so it needs the same SECRET as before. Type it as it stands on your paper, with the lines (-).'));
    for (;;) { const a = (await ask('SECRET: ')).normalize('NFKC'); if (a.length >= 20 && await sign(a, 'mark', '') === L.mark) { await store(a); return good('前と同じものです。みんな、元のアカウントに入れます', 'It is the one from before: everybody is back in their account'); } tell(say('前のものと違います。何も変えていません。どうしても見つからないときのことは、README.ja.md の「元に戻す手順」にあります。', 'That is not the one from before. Nothing has been changed. What to do if it can’t be found at all stands in the README, “The way back”.')); }
  }
  if (S.shown) warn('前に見せたものは、使われていません。紙に書いてあったら、線を引いて消してください', 'The one you have seen before is not in use. If it is on your paper, cross it out');
  const value = random(6); tell(say('みんなのログインは、この文字から作られます。いつかサイトを作り直すとき、これがないと、だれも自分のアカウントに戻れません。', 'Everybody’s login is made from these letters. If the site ever has to be made anew, nobody comes back into their account without them.'));
  tell(say('見せるのは 1 回だけです。このパソコンには残さず、Cloudflare からも、あとで読み出せません。紙とペンを用意してください。', 'You see them once. This computer doesn’t keep them, and nobody can read them out of Cloudflare. Have paper and a pen ready.')); if (LOCAL) tell(say('（いまは練習なので、この紙はあとで捨ててかまいません。）', '(This is a rehearsal, so you may throw the paper away afterwards.)'));
  await ask(say('用意ができたら Enter: ', 'Enter when you are ready: ')); save({ shown: true });
  for (;;) {
    // on a page of its own, which goes with Enter: then it doesn't stand further up in the window either
    if (TTY && E.TERM !== 'dumb') { aside = true; process.stdout.write('\x1b[?1049h\x1b[H'); } gap(); tell(say('SECRET です。線（-）も含めて、このとおりに書き留めてください。', 'This is SECRET. Write it down exactly like this, with the lines (-).')); gap(); line(value, '        '); gap();
    tell(say('0 と 1、小文字の i と l と o は、出てきません。', 'There is no 0 and no 1 in it, and no i, l or o.')); gap(); await ask(aside ? say('書けたら Enter（この文字は消えます）: ', 'Enter when it is on paper (then it disappears): ') : say('書けたら Enter: ', 'Enter when it is on paper: ')); restore();
    // who types more than four, or all of it, is right as well
    const all = flat(value), a = flat(await ask(say('紙を見て、はじめの 4 文字を打ってください: ', 'Look at your paper and type the first 4 letters: '))), b = a && flat(await ask(say('終わりの 4 文字も: ', 'And the last 4: '))); if (a.length > 3 && b.length > 3 && all.startsWith(a) && all.endsWith(b)) break;
    tell(a ? say('さっきの文字と合いません。もう一度見せます。', 'That is not what was shown. Here it is once more.') : say('書き留めるまでは、先へ進めません。もう一度見せます。', 'There is no way on until it is written down. Here it is once more.')); await ask('Enter: ');
  }
  await store(value); good('入りました。紙は、なくさない所にしまってください', 'It is in. Keep the paper where it can’t get lost');
}

async function adminKey() {
  const have = (await looking(secrets()) || []).includes('ADMIN_KEY'); if (L && L.boss && (seeded() || L.guests)) return have ? good('まだ残っています。最後に消します', 'Still there. It goes at the end') : good('もう要りません（運営がいます）', 'Not needed any more: there is an operator'); if (have && S.admin) return good('入っています', 'It is there');
  if (have) { tell(say('もう入っていますが、どんな文字かは、だれにも読めません。最初にしか使わないので、新しいものに替えても、困る人はいません。', 'There is one already, but nobody can read what it says. It is only for the beginning, so nobody will miss it when a new one takes its place.')); if (!await yes(say('替えますか？', 'Put in a new one?'))) stop(say('それがないと、見本を入れることも、運営になることもできません。', 'Without it the examples can’t go in, and nobody can become the operator.')); }
  const value = random(4); save({ admin: value }); const r = await busy(say('入れています', 'putting it in'), secret('ADMIN_KEY', value)); if (r.code || !(await looking(secrets()) || []).includes('ADMIN_KEY')) { save({ admin: undefined }); trouble(r, say('鍵を入れられませんでした。', 'The key couldn’t be put in.')); }
  good('作って、入れました。使うときに、ここに出します', 'Made and put in. You see it here when you need it');
}

async function theTables() {
  const files = readdirSync(join(HERE, 'migrations')).filter(f => f.endsWith('.sql')).sort(), left = async () => { const have = (await tables()).includes('d1_migrations') ? (await sql('SELECT name FROM d1_migrations')).map(r => r.name) : []; return files.filter(f => !have.includes(f)); };
  let l = await looking(left()); if (!l.length) return good('もうあります', 'They are there already');
  if (L && L.guests) stop(say('このサイトは、もう使われています。新しくするときは、先に控えを取る、こちらの行を使ってください:', 'This site is in use already. To bring it up to date use this line, which makes a copy first:'), here(`KEY=hana_... node tools/release.mjs ${S.address || 'https://...'}`));
  const r = await busy(say('作っています', 'making them'), wr(['d1', 'migrations', 'apply', 'DB', ...PLACE])); if (r.code) trouble(r, say('入れ物を作れませんでした。半分だけできることはありません。', 'The tables couldn’t be made. Nothing is half made.'));
  l = await looking(left()); if (l.length) stop(say(`まだ、そろっていません: ${l.join('、')}`, `Some are missing: ${l.join(', ')}`)); await looking(look()); good('できました', 'They are there');
}

async function whoRuns() {
  if (L.contact) { good('もう書いてあります。直すのは /admin の「設定」で:', 'It is written down already. You change it on /admin, Settings:'); L.contact.split('\n').forEach(x => line(x)); return; }
  tell(say('名前、住所、連絡先を聞きます。サイトの「連絡先」のページ（/contact）のいちばん上に出て、だれでも読めます。利用規約とプライバシーのページは、そこを案内しています。', 'Your name, your address and how to reach you. They stand on top of the page “Contact” (/contact), where everybody can read them. The terms and the privacy page send people there.'));
  tell(say('日本の個人情報保護法は、人のデータを預かる人に、名前と住所を知れるようにしておくことを求めています（聞かれたら遅れずに答える、でもかまいません）。ほかの国にも似た決まりがあります。これは法律の助言ではありません。', 'In many countries people have a right to know who keeps their data. In Japan that means name and address, at least when they ask; in the EU and the UK name and contact. This is no legal advice.'));
  const twice = async (q, why, odd = () => '') => { const a = await ask(q), no = a ? odd(a.normalize('NFKC')) : why; if (!no) return a; tell(no); return ask(q); }, { lines } = await import('../server/kit.mjs');
  for (;;) {
    const name = await twice(say('名前: ', 'Name: '), say('だれが運営しているかは、使う人が知りたいことです。空のままなら、もう一度 Enter。「個人」とだけ出ます。', 'People will want to know who runs this. To leave it empty press Enter once more: then it says “a private person”.')), home = await ask(say('住所（Enter = 載せない。「求めがあればお知らせします」と出ます）: ', 'Address (Enter = not shown; it then says “given to whoever asks”): '));
    const mail = await twice(say('連絡先（メールアドレスか、問い合わせページのアドレス）: ', 'How to reach you (a mail address, or the address of a form): '), say('権利や個人の情報で困った人が、ここに書いてきます。空のままなら、もう一度 Enter。投稿の「通報する」だけが、連絡の道になります。', 'People write there about their rights and their data. To leave it empty press Enter once more: then “Report” on a post is the only way to reach you.'),
      a => /^\S+@\S+\.\S+$|^(https?:\/\/)?[^\s@]+\.[^\s@]+$/.test(a) ? '' : say('メールアドレスにも、ページのアドレスにも見えません。このままでよければ、もう一度同じに打ってください。', 'That looks neither like a mail address nor like the address of a page. If it is right, type it once more.'));
    const text = lines([`運営 / Run by: ${name || '個人 / a private person'}`, `住所 / Address: ${home || '求めがあれば、遅れずにお知らせします / given without delay to whoever asks'}`, `連絡先 / Contact: ${mail.normalize('NFKC') || '投稿の「通報する」から / “Report” on any post'}`].join('\n'), 600, 200);
    gap(); text.split('\n').forEach(x => line(x)); gap(); if (!await yes(say('このとおりに出します。よいですか？', 'It will read like this. Is that right?'))) continue;
    await busy(say('書き込んでいます', 'writing it down'), sql(`INSERT INTO settings (name, value) VALUES ('contact', ${str(text)}) ON CONFLICT (name) DO UPDATE SET value = excluded.value WHERE value = ''`)); await looking(look());
    if (L.contact !== text) stop(say('書き込んだはずの文が、読み出すと違っています。', 'What was written down reads differently now.')); return good('書きました。あとから、/admin の「設定」で直せます', 'Written down. You can change it later on /admin, Settings');
  }
}

async function theTypefaces() {
  if (typefaces()) return good('そろっています', 'They are there'); const dir = join(HERE, 'public/fonts'), n = () => existsSync(dir) ? readdirSync(dir).filter(f => f.endsWith('.woff2')).length : 0;
  const r = await busy(say('Google Fonts から取り寄せています（1000 個ほど、23 MB）', 'fetching them from Google Fonts (about a thousand files, 23 MB)'), run(await python(), ['tools/get_fonts.py']), () => say(`${n()} 個`, `${n()} files`));
  if (r.code || !typefaces()) stop(say('書体が、まだそろっていません。次は、足りない分だけを取り寄せます。', 'The typefaces are not all there yet. Next time only the missing ones are fetched.'), plain(r).trim().split('\n').pop().slice(0, 300)); good('そろいました', 'They are all there');
}

async function online() {
  if (LOCAL) { await busy(say('始めています', 'starting it'), serve()); good(`動いています（この窓を閉じるまで）: ${S.address}`, `It runs, for as long as this window is open: ${S.address}`); }
  if (!S.address && /^\S+ https?:\/\//.test(L.reader)) save({ address: L.reader.split(' ')[1] });        // an operator has opened /admin there (server/admin.mjs notes it)
  if (!S.address && L.guests) { tell(say('このサイトは、もう使われています。', 'This site is in use already.')); let a; do a = (await ask(say('そのアドレス: https://', 'Its address: https://'))).replace(/^https?:\/\/|\/+$/g, ''); while (!/^[\w.-]+\.\w+$/.test(a)); save({ address: 'https://' + a }); }
  let bad = S.address && (LOCAL || await known(0)) ? await busy(say('サイトに聞いています', 'asking the site'), sick()) : 'new'; if (!bad && !LOCAL) good(`もう出ています: ${S.address}`, `It is online already: ${S.address}`); if (bad && !LOCAL && !S.sent && !L.guests) { await send(); bad = 'new'; }
  if (bad) {
    const t0 = Date.now(), wait = async () => { let b = 'DNS', ill = 0; for (let i = 0; i < 120 && ill < 6; i++) { if (await known(t0)) { b = await sick(); if (!b) return ''; ill = /: 5\d\d$/.test(b) ? ill + 1 : 0; } await sleep(BEAT); } return b; };
    bad = await busy(say('アドレスが行きわたるのを待っています（数分かかることがあります）', 'waiting until the address is known everywhere (this can take a few minutes)'), wait());
    if (/: \d+$/.test(bad)) { if (!L.guests) save({ sent: undefined }); stop(say(`サイトが、きちんと答えていません（${bad}）。`, `The site doesn’t answer as it should (${bad}).`), L.guests ? say('README.ja.md の「元に戻す手順」の、いちばん上の 1 行を試してください。', 'Try the very first line of “The way back” in the README.') : say('次に始めると、もう一度出し直します。', 'Next time it is put online once more.')); }
    if (bad) stop(say(`サイトに、ここからはまだつながりません（${bad}）。`, `The site can’t be reached from here yet (${bad}).`), say('スマートフォンの回線で開いてみてください。開くなら、サイトは大丈夫です。このパソコンにも、しばらくすると届きます:', 'Open it on a phone. If it opens there, all is well with the site, and this computer will find it in a while:'), [S.address]);
  }
  const { json: now } = await web('GET', '/api/site'); if (now.contact !== (L.contact || '')) stop(say('サイトは答えていますが、別のデータベースにつながっているようです（連絡先が違います）。', 'The site answers, but it seems to have another database: its contact is a different one.')); good('ページも、一覧も、書体も、連絡先も出ています', 'Pages, lists, typefaces and the contact are there');
}
async function send() {
  // wrangler writes down what it has done, also when it has the window for itself. There the address stands
  const note = join(ROOM, 'deploy.json'), how = [], deploy = o => { if (existsSync(note)) unlinkSync(note); return wr(['deploy', ...how], Object.assign({ env: { WRANGLER_OUTPUT_FILE_PATH: note } }, o)); }, sending = () => busy(say('Cloudflare に送っています', 'sending it to Cloudflare'), deploy()); let r = await sending();
  // The site is still tied to a database that somebody has deleted, and wrangler asks for that one by its id. In a configuration with the ids of the two that are there now it has nothing to ask
  if (r.code && /\b7404\b/.test(plain(r))) {
    const own = join(ROOM, 'wrangler.toml'); writeFileSync(own, '# made by tools/open.mjs out of ../wrangler.toml, with the ids of the two databases that are there now\n' + TOML.replace(/^(#|database_id = ).*\n/gm, '').replace(/^database_name = "(.+)"/gm, (l, n) => `${l}\ndatabase_id = "${S.databases[n]}"`).replace(/^(main|directory|migrations_dir) = "/gm, '$&../'));
    how.push('--config', own); r = await sending();
  }
  if (r.code && /register a workers\.dev subdomain/i.test(plain(r))) {        // a new account has no name for addresses yet. wrangler asks for one, and only at a keyboard
    tell(say('あなたのアカウントには、アドレスに使う名前がまだありません。いま決めます。サイトのアドレスは、こうなります:', 'Your account has no name for its addresses yet. You choose it now. The address of the site will be:')); line(`https://${NAME}.${say('その名前', 'THAT-NAME')}.workers.dev`);
    tell(say('使えるのは、英語の小文字と数字と - だけです。だれにでも見えます。パスキーはこのアドレスに結び付くので、あとで変えなくてすむ名前にしてください。', 'Lower-case letters (a to z), digits and - are allowed. Everybody sees it. Passkeys belong to the address, so choose a name you won’t want to change.')); tell(say('このあと、wrangler が英語で 3 つ聞きます:', 'wrangler is going to ask three things:'));
    for (const [q, a] of [['Would you like to register a workers.dev subdomain now?', 'y'], ['What would you like your workers.dev subdomain to be?', say('決めた名前だけ（例: taro-screens）', 'only the name (for example taro-screens)')], ['Creating a workers.dev subdomain ... Ok to proceed?', 'y']]) { line(q); line('→ ' + a, '         '); }
    await ask(say('名前が決まったら Enter: ', 'Enter when you have chosen a name: ')); r = await deploy({ show: true }); if (r.code) stop(say('アドレスは、まだ決まっていません。', 'There is no address yet.'), say('ブラウザで決めることもできます。Cloudflare にログインして、左の Workers & Pages を開いてください。', 'You can choose the name in the browser, too: sign in at Cloudflare and open Workers & Pages on the left.'));
  }
  if (r.code) trouble(r, say('サイトを出せませんでした。', 'The site couldn’t be put online.')); let at = ''; try { at = readFileSync(note, 'utf8').trim().split('\n').map(l => JSON.parse(l)).filter(l => l.type === 'deploy').pop().targets.find(t => /^https?:\/\//.test(t)); } catch (e) { log(String(e)); }
  if (!at) stop(say('サイトは出ましたが、アドレスが分かりませんでした。', 'The site is online, but its address couldn’t be found out.'), more()); save({ address: at, sent: Date.now() }); good(`出ました: ${S.address}`, `It is online: ${S.address}`);
  // From now on the files that made the tables may not change (release.mjs, test/keep.test.mjs). If the seal came along with the project, it stays as it is
  const dir = join(HERE, 'migrations'), seal = join(dir, 'released.json'); if (!existsSync(seal)) writeFileSync(seal, JSON.stringify(Object.fromEntries(readdirSync(dir).filter(f => f.endsWith('.sql')).map(f => [f, createHash('sha256').update(readFileSync(join(dir, f))).digest('hex')])), null, 1) + '\n');
}

async function examples() {
  const some = () => say(`${ALL} 件のうち、${L.examples} 件が入っています`, `${L.examples} of ${ALL} are in`), leave = () => web('POST', '/api/logout', {}, S.cookie).catch(() => 0);
  if (S.examples === 'no') return good('入れないことになっています', 'You wanted none'); if (S.examples === 'some') return good(some(), some()); if (seeded()) return good('入っています', 'They are in');
  if (!S.cookie && (L.guests || !S.admin)) return good('このサイトは、もう使われています。見本は足しません', 'This site is in use already, so none are added');
  if (!S.cookie && !await yes(say(`見本を入れますか？（「${INDEX.author}」の名前で出ます）`, `Put them in? (They appear under the name “${INDEX.author}”)`))) { save({ examples: 'no' }); return good('入れません', 'None, then'); }
  // One account for all of them, also when this is stopped in the middle and started again. (With seed.mjs each start makes a new one)
  const go = async (method, path, body) => { for (let i = 0; ; i++) { const r = await web(method, path, body, S.cookie).catch(e => ({ status: 0, text: wrong(e), json: {} })); if (r.cookie) save({ cookie: r.cookie }); if (i >= (r.status >= 500 ? 2 : 4) || r.status && r.status !== 429 && r.status < 500) return r; await sleep(r.status === 429 ? 13 * BEAT : BEAT); } };
  const must = (r, what) => {
    if (r.status >= 200 && r.status < 300 || /^twin/.test(r.json.code)) return; if (!r.status) stop(...offline());
    stop(say(`${what} を入れられませんでした（${r.status}）: `, `${what} couldn’t be put in (${r.status}): `) + (r.json.error || r.text.slice(0, 200)));
  };
  const me = await go('GET', '/api/me');
  if (!me.json.me || me.json.me.role !== 'admin') {
    const key = { key: S.admin }; let r = await go('POST', '/api/admin/login', key); if (r.status === 403 && !LOCAL) { await sleep(2 * BEAT); r = await go('POST', '/api/admin/login', key); }        // a key that was put in a moment ago may not have reached every place yet
    if (r.status === 403) { save({ admin: undefined }); stop(say('サイトの ADMIN_KEY は、ここで作ったものと違います。あとから、だれかが入れ直したようです。', 'The ADMIN_KEY of the site is not the one that was made here. Somebody seems to have put in another one since.'), say('次に始めると、新しいものを作って、入れ直します。', 'Next time a new one is made and takes its place.')); } must(r, 'ADMIN_KEY');
  }
  must(await go('PUT', '/api/me', { name: INDEX.author, bio: INDEX.bio, agree: true }), INDEX.author);
  const picture = n => { const e = ['png', 'jpg'].find(x => existsSync(join(SEEDS, `${n}.${x}`))); return e && `data:image/${e === 'png' ? 'png' : 'jpeg'};base64,${readFileSync(join(SEEDS, `${n}.${e}`)).toString('base64')}`; }; let done = 0, cut = 0, lost = false;
  const all = [...INDEX.screens.slice().reverse().map(s => ['screens', { ...s, poster: picture(s.name), code: read(s.name + '.js') }]), ...CARS.map(f => ['cars', { ...f, code: read(f.file), sure: true }]), ...WISHES.map(w => ['wishes', w])];
  // Nobody knows yet how strictly Cloudflare ends what computes for longer than the free plan gives. A picture that is too much for it is left out, and three in a row are the end of it: the site is good without examples, too
  await busy(say('入れています', 'putting them in'), (async () => { for (const [what, b] of all) { const r = await go('POST', '/api/' + what, b); if (r.status >= 500) { lost = true; if (++cut > 2) break; continue; } must(r, b.title); cut = 0; done++; if (!LOCAL) await sleep(BEAT / 8); } })(), () => `${done} / ${all.length}`);
  await looking(look()); if (L.examples >= ALL) { await leave(); save({ cookie: undefined, examples: 'in' }); return good('入りました', 'They are in'); }
  warn(some(), some()); if (lost) tell(say('残りは、Cloudflare が途中で止めました。計算に時間がかかりすぎたのかもしれません（README.ja.md の「無料枠と、見る人 1 人にかかる分」）。見本がそろわなくても、サイトは使えます。', 'Cloudflare ended the rest before it was done: perhaps it took too long to compute (README, “What the free plan gives”). The site works without them.'), '     ');
  if (!await yes(say('残りは入れずに、先へ進みますか？', 'Go on without the rest?'))) stop(say('次に始めると、残りをもう一度入れてみます。', 'Next time the rest is tried again.')); await leave(); save({ cookie: undefined, examples: 'some' });
}

async function browser() {
  const wait = say('終わったら Enter（あとにするなら s）: ', 'Enter when it is done (s = later): '), see = f => async () => f(await look(true)), one = (n, ja, en) => tell(say(ja, en), '      ', `   ${n}. `); await looking(look());
  if (!L.boss && !LOCAL && !S.asked) {
    tell(say('みんなが開くアドレスは、これです:', 'This is the address people will open:')); line(S.address); tell(say(`パスキーは、アドレスに結び付きます。自分のドメインを使うなら、いまのうちに Cloudflare の画面でつないで（Workers & Pages → ${NAME} → Settings → Domains & Routes）、そのアドレスをここに打ってください。`, `Passkeys belong to an address. If you want a domain of your own, connect it now, at Cloudflare (Workers & Pages, ${NAME}, Settings, Domains & Routes), and type its address here.`));
    for (;;) {
      const typedIn = (await ask(say('Enter = このまま: ', 'Enter = as it is: '))).normalize('NFKC'), was = S.address; if (!typedIn) break; let a = ''; try { a = new URL('https://' + typedIn.replace(/^https?:\/\//i, '')).hostname; } catch (e) { /* no address at all */ } if (!/^[a-z0-9-]+(\.[a-z0-9-]+)+$/.test(a)) { tell(say('アドレスの形ではありません。例: screens.example.org', 'That is no address. An example: screens.example.org')); continue; }
      S.address = 'https://' + a; const bad = await busy(say('聞いています', 'asking it'), web('GET', '/api/site').then(r => r.json.contact === L.contact ? '' : r.status, wrong)); if (!bad) { save({ address: S.address }); good(`つながっています: ${S.address}`, `It is connected: ${S.address}`); break; }
      S.address = was; tell(say(`https://${a} は、まだこのサイトにつながっていません（${bad}）。つないだばかりなら、数分待ってください。`, `https://${a} doesn’t lead to this site yet (${bad}). If you have just connected it, wait a few minutes.`));
    } save({ asked: true });
  }
  if (!L.boss) {
    one(1, '運営になります。このページを開いて、下の鍵を入れ、呼び名を決めてください:', 'Become the operator. Open this page, type the key below, and choose a name:'); line(S.address + '/admin'); if (S.admin) line('ADMIN_KEY  ' + S.admin); else warn('ADMIN_KEY がありません。先に npx wrangler secret put ADMIN_KEY', 'There is no ADMIN_KEY. First: npx wrangler secret put ADMIN_KEY');
    // who wants to copy the key and presses Ctrl+C would stop this command
    if (process.platform === 'linux') tell(say('（この窓から写すのは Ctrl+Shift+C、貼るのは Ctrl+Shift+V です。Ctrl+C だけだと、この命令が止まります）', '(In this window Ctrl+Shift+C copies and Ctrl+Shift+V pastes. Ctrl+C alone stops this command)'));
    if (!await until(see(l => l.boss), wait)) rest(0, 'では、ここまで。運営は、まだいません。', 'That is all for now. There is no operator yet.');
  }
  good(`運営は「${L.boss}」です`, `The operator is “${L.boss}”`);
  if ((!L.passkeys || !L.papers) && !(S.doors && (L.passkeys || L.papers))) {        // S.doors: there is one of the two, and the person wants no more
    one(2, 'そのブラウザが壊れても入れるようにします。このページで「パスキーを作る」と「控えのコードを作る」を押してください。コードは、SECRET と同じ紙に:', 'So that you can come in without this browser, press “Make a passkey” and “Make a paper code” on this page. Write the code on the same paper as SECRET:'); line(S.address + '/me?tab=account');
    tell(say('（このパソコンでパスキーを使えないなら、控えのコードだけ作って s）', '(If this computer knows no passkeys, make the paper code only, then s)')); if (!await until(see(l => l.passkeys && l.papers), wait)) save({ doors: true }); await looking(look());
  }
  if (L.passkeys || L.papers) good(`${[L.passkeys && 'パスキー', L.papers && '控えのコード'].filter(Boolean).join('と')}があります`, `There is ${[L.passkeys && 'a passkey', L.papers && 'a paper code'].filter(Boolean).join(' and ')}`); else { warn('入り口は、まだそのブラウザ 1 つだけです', 'That browser is still the only way in'); later('パスキーか控えのコードを作る', 'make a passkey or a paper code'); }
  if (S.copied) return good('控えは、このパソコンにも取ってあります', 'There is a copy on this computer, too');
  one(3, '控えを、このパソコンにも取ります。このページの「控え用の鍵を作る」を押して、出てきた行をここに貼ってください:', 'A copy on this computer, too. Press “Make a key for backups” on this page, and paste the line it shows:'); line(S.address + '/admin?tab=settings'); const { backup } = await import('./backup.mjs');
  for (;;) {
    const a = await ask(say('貼って Enter（あとにするなら s）: ', 'Paste it, then Enter (s = later): ')), key = (/hana_[a-z0-9]{24}/.exec(a) || [])[0]; if (LATER.test(flat(a))) return later('控えを、このパソコンにも取る', 'have a copy on this computer, too'); if (!key) { tell(say('鍵が見あたりません。hana_ で始まる、長い文字です。', 'There is no key in it. It is long and begins with hana_.')); continue; }
    const r = await busy(say('写しています', 'copying'), backup(S.address, key, ...LOCAL ? [join(ROOM, 'gallery-backups')] : []).catch(e => ({ no: e.message }))); if (r.no) { tell(/key does not open/.test(r.no) ? say('この鍵では開きません。もう一度「控え用の鍵を作る」を押して、出てきた行を、終わりまで写してください。', 'This key opens nothing. Press “Make a key for backups” once more, and copy the line to its end.') : say('写せませんでした: ', 'It couldn’t be copied: ') + r.no); continue; } save({ copied: Date.now() }); good(`写しました（投稿 ${r.counts.posts}）:`, `Copied (${r.counts.posts} posts):`); line(r.file); if (LOCAL) return;
    if (!WIN) { tell(say('毎朝 4 時 15 分に自動で取るには、次の行を 1 回打ちます（パソコンが動いていれば取ります）:', 'To have one made every morning at 4:15, type this line once (it works when the computer is on):')); line(`(crontab -l 2>/dev/null; echo "15 4 * * * cd ${quoted(HERE)} && KEY=${key} ${quoted(process.execPath)} tools/backup.mjs ${S.address} >> ${quoted(join(homedir(), 'gallery-backups/log.txt'))} 2>&1") | crontab -`); }
    return tell(say('この鍵は、サイトを新しくするときにも使います。人に見せず、紙かパスワードのアプリに取っておいてください。', 'You need this key to bring the site up to date, too. Show it to nobody, and keep it on paper or with your passwords.'));
  }
}

async function clock() {
  const snap = async () => (await tables('KEEP')).includes('snaps') ? (await sql('SELECT at, done, counts FROM snaps ORDER BY done DESC, id DESC LIMIT 1', 'KEEP'))[0] : undefined; let s; await looking(look());
  if (LOCAL) await busy(say('時計を進めています', 'moving the clock on'), (async () => { for (let i = 0; i < 20 && !(s && s.done); i++) { for (const u of ['/cdn-cgi/handler/scheduled', '/cdn-cgi/local/scheduled']) if (await web('GET', u).then(r => r.status === 200, () => false)) break; s = await snap(); } await look(); })());
  else if (!L.cleaned) {
    tell(say('時計は 10 分ごとに動いて、控えを取り、待っている投稿を載せます。新しいサイトでは、最初の 1 回まで 30 分近くかかることがあります。ここで待っても、止めて（Ctrl+C）あとで同じ行を打っても、かまいません。', 'The clock strikes every ten minutes: it makes the copies, and lists posts that have waited. On a new site the first time can take nearly half an hour. You may wait here, or stop (Ctrl+C) and type the same line later.'));
    if (!await until(async () => (await look(true)).cleaned, say('待っています（先へ進むなら s）: ', 'waiting (s = go on): '), 4 * BEAT)) { later('サイトの時計が動いたかを見る', 'see whether the clock of the site has struck'); return warn('時計は、まだ動いていません', 'The clock has not struck yet'); }
  }
  if (!L.cleaned) stop(say('時計が動きませんでした。', 'The clock doesn’t strike.'), more());
  // once an hour it leaves this mark
  if (LOCAL || Date.now() - L.cleaned < 3 * 36e5) good(`時計が動いています（${time(L.cleaned)}）`, `The clock strikes (${time(L.cleaned)})`);
  else { warn(`時計が止まっています。最後に動いたのは ${time(L.cleaned)} です。次の行で、もう一度動きだすはずです:`, `The clock has stopped. It struck last on ${time(L.cleaned)}. This line should set it going again:`); here('npx wrangler deploy').forEach(l => line(l)); later('サイトの時計が動いたかを見る', 'see whether the clock of the site has struck'); }
  if (S.mark && L.mark && S.mark !== L.mark) {
    warn('サイトが使っている SECRET は、ここで見せたものと違います', 'The site works with another SECRET than the one you saw here'); tell(say('自分で入れ直しましたか？　それなら、入れたものを紙に書いて、ここに打ってください。合っているかを見ます。', 'Have you put in another one yourself? Then write that one down, and type it here to see whether it is right.'));
    const { sign } = await import('../server/kit.mjs'), a = (await ask(say('SECRET（分からなければ Enter）: ', 'SECRET (Enter if you don’t know): '))).normalize('NFKC');
    if (!a || await sign(a, 'mark', '') !== L.mark) stop(a ? say('それも違います。', 'That is not the one either.') : say('いま使われている SECRET が、分からないままです。', 'So nobody knows which SECRET is in use.'), say('それが分からないと、サイトを作り直したときに、だれも自分のアカウントに戻れません。人が来る前に、README.ja.md の「元に戻す手順」の SECRET の所を読んでください。', 'Without it nobody comes back into their account if the site ever has to be made anew. Before people come, read what “The way back” in the README says about SECRET.')); save({ mark: L.mark });
  }
  if (S.mark && L.mark) good('サイトは、紙に書いた SECRET で動いています', 'The site works with the SECRET on your paper');
  s = s || await looking(snap()); const n = s && s.done ? JSON.parse(s.counts) : null; if (!s) return warn('控えは、次に時計が動いたときに始まります', 'The copies begin when the clock strikes again');
  good(n ? `控えが取れています（${time(s.at)}、投稿 ${n.posts}）` : '控えが始まっています（1 つめがそろうまで、1〜2 時間）', n ? `There is a copy (${time(s.at)}, ${n.posts} posts)` : 'The copies have begun (the first one is complete in an hour or two)');
  if (n && n.posts < L.posts) tell(say(`そのあとに入った投稿（いまは ${L.posts}）は、次の控えに入ります。`, `What was posted since then (there are ${L.posts} now) goes into the next one.`), '     ');
}

async function keyGoes() {
  if (!(await looking(secrets()) || []).includes('ADMIN_KEY')) { save({ admin: undefined }); return good('もうありません', 'It is gone already'); } if (!L.boss) return warn('まだ運営がいないので、残しておきます', 'There is no operator yet, so it stays');
  tell(say('もう要りません。残しておくと、これを知った人は、だれでも運営になれます。いつかまた要るときは、新しいものを作れます（README.ja.md）。', 'It is not needed any more. As long as it is there, whoever learns it can become an operator. If you ever need one again, you make a new one (README).')); if (!await yes(say('消しますか？', 'Take it away?'))) { later('ADMIN_KEY を消す', 'take ADMIN_KEY away'); return warn('残してあります', 'It stays'); }
  const key = S.admin, r = await busy(say('消しています', 'taking it away'), secret('ADMIN_KEY')); if (r.code || (await looking(secrets()) || []).includes('ADMIN_KEY')) trouble(r, say('消せませんでした。', 'It couldn’t be taken away.')); save({ admin: undefined });
  let shut = false; for (let i = 0; i < 2 && key && !shut; i++) { if (!LOCAL) await sleep(BEAT); shut = await web('POST', '/api/admin/login', { key }).then(x => x.json.code === 'no_admin_key', () => false); } good(shut ? '消えました。サイトも、この鍵ではもう開きません' : '消えました', shut ? 'It is gone, and the site doesn’t open with it any more' : 'It is gone');
}

// hand: here the person has something to do. how: the same by hand. proof: what is asked afterwards
const AT = S.address || (LOCAL ? 'http://localhost:8788' : say('https://アドレス', 'https://ADDRESS')), REMOTE = LOCAL ? '--local' : '--remote', real = (...l) => LOCAL ? [] : l;
const STEPS = [
  { go: computer, hand: !LOCAL, ja: 'このパソコンと、Cloudflare への入り口', en: 'This computer, and the way into Cloudflare', how: ['node --version', ...real('npx wrangler login', 'npx wrangler whoami')], proof: ['Node と wrangler の版。だれとしてログインしているか', 'the versions of Node and wrangler, and who is signed in'] },
  { go: databases, ja: 'データベースを 2 つ（本体と、控え）', en: 'Two databases: the gallery, and its copies', how: real(...Object.values(BASE).map(n => 'npx wrangler d1 create ' + n)), proof: ['2 つとも一覧にあり、前と同じもので、ほかのデータが入っていない', 'both are in the list, are the same as last time, and hold nothing of anybody else'] },
  { go: theSecret, hand: true, ja: 'SECRET（サイトの合い鍵のもと。紙に書き留めます）', en: 'SECRET, from which all keys are made. You write it down', how: real('npx wrangler secret put SECRET'), proof: ['紙を見て打った文字が合い、鍵の一覧に SECRET がある', 'what you type from your paper is right, and SECRET is in the list of keys'] },
  { go: adminKey, ja: 'ADMIN_KEY（運営になるための鍵。最後に消します）', en: 'ADMIN_KEY, which makes you the operator. It goes at the end', how: real('npx wrangler secret put ADMIN_KEY'), proof: ['鍵の一覧に ADMIN_KEY がある', 'ADMIN_KEY is in the list of keys'] },
  { go: theTables, ja: 'データの入れ物', en: 'The tables', how: ['npx wrangler d1 migrations apply DB ' + REMOTE], proof: ['migrations/ のファイルが、全部データベースに記録されている', 'the database has noted every file of migrations/'] },
  { go: whoRuns, hand: true, ja: 'だれが運営しているか（名前、住所、連絡先）', en: 'Who runs it: name, address, contact', how: [say('（あとからなら）/admin の「設定」→「連絡先」', '(or later) /admin, Settings, Contact')], proof: ['書いた文が、データベースから同じに読み出せる', 'the database gives back what was written'] },
  { go: theTypefaces, ja: '画面で使う書体', en: 'The typefaces of the screens', how: ['python3 tools/get_fonts.py'], proof: ['public/fonts に全部ある', 'all of them are in public/fonts'] },
  { go: online, hand: !LOCAL, ja: 'サイトを出す（アドレスが決まります）', en: 'The site goes online and gets its address', how: [LOCAL ? 'npx wrangler dev' : 'npx wrangler deploy'], proof: ['ページ、一覧、書体が答え、連絡先に上の文が出る', 'pages, lists and typefaces answer, and the contact is the one from above'] },
  { go: examples, ja: `見本（${EXAMPLES}）`, en: `The examples: ${EXAMPLES}`, how: [`node tools/seed.mjs ${AT} ADMIN_KEY`], proof: ['データベースに全部ある', 'the database has all of them'] },
  { go: browser, hand: true, ja: 'ブラウザで: 運営になる、パスキー、控えのコード、控え用の鍵', en: 'In your browser: operator, passkey, paper code, key for the copies', how: [AT + '/admin', AT + '/me?tab=account', AT + '/admin?tab=settings', `KEY=hana_... node tools/backup.mjs ${AT}`], proof: ['データベースに運営がいて、入り口が 2 つ以上ある。控えがこのパソコンにも取れる', 'the database knows an operator with more than one way in, and a copy arrives on this computer'] },
  { go: clock, ja: 'サイトの時計と控え', en: 'The clock of the site, and its copies', how: [`npx wrangler d1 execute KEEP ${REMOTE} --command "SELECT datetime(at / 1000, 'unixepoch') AS at, done FROM snaps"`], proof: ['時計が動いた跡と、2 つめのデータベースの控え。サイトの SECRET が紙と同じ', 'the clock has left its mark, the second database has copies, and the SECRET of the site is the one on paper'] },
  { go: keyGoes, hand: true, ja: 'ADMIN_KEY を消す', en: 'ADMIN_KEY goes', how: real('npx wrangler secret delete ADMIN_KEY'), proof: ['鍵の一覧になく、サイトもその鍵では開かない', 'it is not in the list, and the site doesn’t open with it'] },
];

function intro(back) {
  gap(); tell(LOCAL ? say('みんなの画面を、このパソコンの中だけで開く練習です。', 'A rehearsal: the gallery opens on this computer only.') : say('みんなの画面を、インターネットに出します。', 'This puts the gallery online.'), ''); tell(LANG === 'ja' ? 'In English: node tools/open.mjs --en' : '日本語で: node tools/open.mjs --ja', ''); gap();
  if (back) return tell(say('前の続きです。済んでいるかどうかを、1 つずつ確かめながら進みます。', 'This goes on from last time, and looks at each step whether it is done.'), '');
  tell(LOCAL ? say('アカウントは要りません。外には何も出ません。中身は .data/local に入り、そのフォルダーを消せば、始めからやり直せます。', 'It needs no account, and nothing leaves this computer. All of it lies in .data/local: delete that folder to begin anew.') : say('出す先は Cloudflare です。無料プランで足り、カードの番号はどこでも要りません。有料の話が出てきたら、そこで止まります。', 'It goes to Cloudflare. The free plan is enough, and nothing here needs a credit card. If anything asks for a paid plan, this stops there.'), ''); gap();
  STEPS.forEach((s, i) => { tell(say(s.ja, s.en), '       ', `${String(i + 1).padStart(3)} ${s.hand ? '●' : ' '} `); if (DRY) { s.how.forEach(c => line(c, '          ')); tell(say('確かめること: ', 'Asked afterwards: ') + say(...s.proof), '            ', '          '); } }); gap();
  tell(say('● の所では、あなたの手が要ります。いつ止めてもかまいません（Ctrl+C）。同じ行をもう一度打てば、続きから始めます。あるものを作り直したり、上書きしたりはしません。消すのは、最後の ADMIN_KEY だけです。', '● needs your hands. You may stop at any time (Ctrl+C): the same line again goes on from there. Nothing is made twice or written over, and the only thing taken away is ADMIN_KEY, at the end.'), ''); return gap();
}
async function finish() {
  gap(); tell(say('みんなの画面が開いています:', 'The gallery is open:'), ''); line(S.address); gap(); const list = l => l.forEach(t => tell(t, '     ', '   - '));
  if (LEFT.length) { tell(say('まだ残っていること（同じ行をもう一度打つと、そこへ戻ります）:', 'Still to do (the same line again comes back to it):'), ''); list(LEFT); line(ME); gap(); }
  if (LOCAL) { tell(say('ブラウザで見てください。この窓を閉じるか Ctrl+C を押すまで、動いています。練習の中身は、本番には移りません。本番は、この行です:', 'Look at it in your browser. It runs until you close this window or press Ctrl+C. Nothing of the rehearsal goes along when you do it for real, with this line:'), ''); line(ME.replace(/ --(local|port=\d+)/g, '')); return new Promise(ok => { site.on('close', ok); }); }
  tell(say('人を呼ぶ前に:', 'Before you invite anybody:'), ''); list([
    say('利用規約（/terms）とプライバシー（/privacy）を読む。運営するあなたの約束として出ていて、法律の専門家は見ていません。', 'read the terms (/terms) and the privacy page (/privacy): they are what you promise as the operator, and no lawyer has seen them.'), say('/admin の「設定」で、載せる前の確認のしかたを決める。', 'on /admin, Settings, choose which posts are looked at before they are listed.'),
    say('計算の時間を見る。見る所と目安は、README.ja.md の「無料枠と、見る人 1 人にかかる分」にあります。', 'look at the computing time. Where, and what is good, stands in the README, “What the free plan gives”.'), say('スマートフォンで、見る、いいね、作業台、投稿を 1 回ずつ。', 'on a phone look, like, use a workbench and post, once each.')]);
  gap(); tell(say('新しい版にするとき（控えを取り、試験をし、件数を比べます）:', 'To bring it up to date later (it makes a copy, tests, and counts):'), ''); return [...here('git pull'), `${S.many ? `CLOUDFLARE_ACCOUNT_ID=${S.account.id} ` : ''}KEY=hana_... node tools/release.mjs ${S.address}`].forEach(l => line(l));
}
async function main() {
  const odd = FLAGS.find(f => !/^--(dry-run|local|ja|en|port=\d+)$/.test(f)); if (odd) { out(say(`${odd} という指定はありません。`, `There is no ${odd}.`) + '\nnode tools/open.mjs [--dry-run] [--local [--port=8788]] [--ja | --en]'); return process.exit(2); }
  if (older(process.versions.node, NODE)) return stop(say(`Node 22.16 以上が要ります。いまは ${process.versions.node} です。`, `Node 22.16 or newer is needed, and this is ${process.versions.node}.`), say('新しいもの（LTS）を、ここから入れてください:', 'Get the newest one (LTS) here:'), ['https://nodejs.org/']);
  const back = Object.keys(S).length > 0 && !DRY; began = !!(S.databases || S.shown || S.mark); intro(back); if (DRY) { tell(say('見せただけです。何もしていません。始めるときは:', 'This was only a look: nothing has been done. To begin:'), ''); return line(ME.replace(' --dry-run', '')); }
  if (!back && !await yes(say('始めますか？', 'Shall we begin?'))) rest(0, 'では、また。何もしていません。', 'Another time, then. Nothing has been done.');
  const other = existsSync(LOCK) ? +readFileSync(LOCK, 'utf8') : 0; let alive = false; try { alive = other > 0 && process.kill(other, 0); } catch (e) { alive = e.code === 'EPERM'; }
  if (alive) { gap(); tell(say('もう 1 つの窓で動いています。そちらで続けるか、そちらを止めて（Ctrl+C）から、もう一度打ってください。', 'It is running in another window already. Go on there, or stop it there (Ctrl+C) and type the line again.'), '     ', '   ✗ '); tell(say('そんな窓がなければ、このファイルを消して、もう一度:', 'If there is no such window, delete this file and type the line again:')); line(from(LOCK)); return process.exit(1); }
  room(); writeFileSync(LOCK, String(process.pid)); save({ lang: LANG }); let i = 0; for (const s of STEPS) { gap(); tell(`${++i}  ${say(s.ja, s.en)}`, '   ', ''); await s.go(); began = true; } return finish();
}
main().then(() => process.exit(0), e => { log(String((e && e.stack) || e)); const t = `${(e && e.message) || e} ${(e && e.cause && e.cause.code) || ''}`; if (NET.test(t) || e && e.name === 'TimeoutError') stop(...offline()); stop(say('思いがけないことが起きました: ', 'Something unexpected happened: ') + t.trim(), more()); });
