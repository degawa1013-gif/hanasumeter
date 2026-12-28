// SPDX-License-Identifier: MIT
// The whole server of the gallery: handle(request, env) -> Response, or null when it is a plain file of the site. It runs unchanged on
// Cloudflare Workers (worker.mjs, D1) and on a PC (dev.mjs, SQLite).
// env: DB, SECRET, ADMIN_KEY, KEEP (the second database, for copies), SECRET_OLD (while a new SECRET is being introduced), page(request, {meta, main, status}), and if there are any: ORIGIN, BRAKE and READS (rate limiters for
// changes and for questions), notify(text)
import { DAY, HOUR, SETTINGS, Stop, bytes, due, fold, free, json, newId, sign } from './kit.mjs';
import { isPerson, langOf, note, say } from './say.mjs';
import { posts } from './posts.mjs';
import { people } from './people.mjs';
import { talk } from './talk.mjs';
import { bench } from './bench.mjs';
import { admin, tidy } from './admin.mjs';
import { files } from './files.mjs';
import { keepOn } from './keep.mjs';
import { learn } from './search.mjs';
import { esc } from './page.mjs';

const ROUTES = [...posts, ...people, ...talk, ...bench, ...admin, ...files];
const OPEN = { 'access-control-allow-origin': '*', 'access-control-allow-methods': 'GET,POST,PUT,DELETE', 'access-control-allow-headers': 'content-type,authorization,x-lang', 'access-control-max-age': '86400' };
const YEAR = 400 * DAY / 1000;                          // the longest a browser keeps a cookie
const DOZENS = /^\/(p|api\/play)\//;                     // what a page fetches by the dozen. It costs next to nothing, and browsers keep it

export async function handle(request, env) {
  const url = new URL(request.url), method = request.method === 'HEAD' ? 'GET' : request.method, path = url.pathname.replace(/(.)\/+$/, '$1');
  if (method === 'OPTIONS' && path.startsWith('/api/')) return new Response(null, { status: 204, headers: OPEN });
  const c = context(request, env, url, method, path);
  try {
    for (const [m, re, f] of ROUTES) {
      const hit = re.exec(path); if (!hit || m !== method) continue;
      if (method !== 'GET' && c.elsewhere) throw new Stop('other_site', 403);
      const brake = method !== 'GET' ? env.BRAKE : DOZENS.test(path) ? null : env.READS; if (brake && !(await brake.limit({ key: c.ip })).success) throw new Stop('too_fast', 429);
      const r = await f(c, ...hit.slice(1)); if (!r) return null;
      // a question that reads more counts for more: one for each hundred rows, up to twenty. (Not for operators: their lists and the copy at home go through whole tables)
      if (brake && brake === env.READS && !path.startsWith('/api/admin/')) for (let n = Math.min(c.read, 2000); n > 100; n -= 100) await brake.limit({ key: c.ip });
      for (const s of c.cookies) r.headers.append('set-cookie', s); return r;
    }
    if (path.startsWith('/api/')) throw new Stop(ROUTES.some(([, re]) => re.test(path)) ? 'no_such_way' : 'not_here', ROUTES.some(([, re]) => re.test(path)) ? 405 : 404);
    return null;
  } catch (e) {
    const known = e instanceof Stop; if (!known) console.error(e && e.stack || e);
    // somebody who opens a page gets a page, also when their address has asked too much
    if (method === 'GET' && !path.startsWith('/api/') && /text\/html/.test(request.headers.get('accept') || '')) { const words = say(known ? e.code : 'broke', c.lang, true, known ? e.more : {}); return env.page(request, { title: words, lang: c.lang, index: false, main: `<h1>${esc(words)}</h1>` }, known ? e.status : 500); }
    const r = json({ error: say(known ? e.code : 'broke', c.lang, isPerson(request), known ? e.more : {}), code: known ? e.code : 'broke', ...(known ? e.more : {}) }, known ? e.status : 500); for (const s of c.cookies) r.headers.append('set-cookie', s); return r;
  }
}

// For a clock: make the daily copy, list what has waited long enough, throw away what is old. Workers call it every few minutes, dev.mjs too.
export const clock = async env => { const kept = await keepOn(env).catch(e => { console.error('copy:', e); return null; }); return { kept, ...await tidied(env, kept !== null) }; };
const tidied = async (env, safe) => { const c = context(new Request('http://clock/'), env, new URL('http://clock/'), 'GET', '/'); await c.sealed().catch(e => console.error('SECRET:', e.message)); await learn(c).catch(e => console.error('words:', e)); return tidy(c, safe); };

const net = ip => { if (!ip.includes(':')) return ip; const [a, b = ''] = ip.split('::'), l = a.split(':'), r = b ? b.split(':') : []; return [...l, ...Array(Math.max(0, 8 - l.length - r.length)).fill('0'), ...r].slice(0, 4).join(':'); };      // one home has a whole /64

function context(request, env, url, method, path) {
  const DB = env.DB, now = Date.now(), secure = url.protocol === 'https:', origin = env.ORIGIN || url.origin, jar = secure ? '__Host-me' : 'me', memo = {};
  const once = (k, f) => memo[k] ??= f(), stmt = ([q, ...a]) => DB.prepare(q).bind(...a), head = k => request.headers.get(k) || '';
  const bearer = /^Bearer\s+(\S{10,80})$/i.exec(head('authorization'))?.[1], cookie = head('cookie').split(/;\s*/).find(s => s.startsWith(jar + '='))?.slice(jar.length + 1);
  const c = {
    request, env, url, method, path, now, origin, q: url.searchParams, lang: langOf(request), cookies: [], ip: net(head('cf-connecting-ip') || head('x-real-ip') || 'local'),
    ownSite: head('origin') === origin,                 // browsers always say where a POST comes from; other sites can't act with a visitor's cookie
    elsewhere: !bearer && !!head('origin') && head('origin') !== origin,      // a page of another site, in the browser of somebody who knows nothing of it
    size: 0, read: 0,                                   // bytes of the database and rows that were read, as far as it tells
    all: async (q, ...a) => { const r = await stmt([q, ...a]).all(); c.size = r.meta?.size_after || c.size; c.read += r.meta?.rows_read || 0; return r.results; }, one: async (q, ...a) => (await c.all(q, ...a))[0] ?? null, run: async (q, ...a) => (await stmt([q, ...a]).run()).meta.changes,
    batch: async l => { l = l.filter(Boolean); return l.length ? (await DB.batch(l.map(stmt))).map(r => r.meta.changes) : []; },
    // What takes many rows to find out is found out now and then, and remembered for two seconds for each row it took: so it costs the same each day however large the gallery is, and a small one is always up to date. Whoever
    // finds it too old works it out anew, and the others go on with the old one meanwhile. It holds no names: those are looked up when it is shown. later: it isn't the whole answer yet, so nobody goes on with it. slow: so many times as long, where each of many cars has an answer of its own
    async kept(name, ask, slow = 1) {
      const had = await c.one('SELECT until, data FROM answers WHERE name = ?', name); if (had && (now < had.until || !await c.run('UPDATE answers SET until = ? WHERE name = ? AND until = ?', now + 60e3, name, had.until))) return JSON.parse(had.data);
      const before = c.read, v = await ask(), rows = c.read - before; if (rows && !v?.later) await c.run('INSERT INTO answers (name, until, data) VALUES (?, ?, ?) ON CONFLICT (name) DO UPDATE SET until = excluded.until, data = excluded.data', name, now + 2000 * slow * rows, JSON.stringify(v)); return v;
    },
    sign: (kind, text) => sign(env.SECRET, kind, text), addr: () => once('addr', () => sign(env.SECRET, 'addr' + Math.floor(now / DAY), c.ip)),
    settings: () => once('settings', async () => ({ ...SETTINGS, ...Object.fromEntries((await c.all('SELECT name, value FROM settings')).map(r => [r.name, r.value])) })),
    setCookie: token => { c.cookies.push(`${jar}=${token}; Path=/; HttpOnly; SameSite=Lax; Max-Age=${token ? YEAR : 0}${secure ? '; Secure' : ''}`); },

    // how often one address may do something in an hour (or how much, n; or in more hours). Somebody the operators know counts by themselves: many people can stand behind one address, a phone network or
    // the computers of an assistant. It looks and writes in one statement: of a hundred requests at the same moment only as many get through as are allowed, and a refused one costs no write
    async pace(what, limit, n = 1, hours = 1) {
      const m = await c.isMe(), who = m && m.trusted && !m.blocked ? 'person ' + m.id : await c.addr(), slot = Math.floor(now / HOUR / hours) * hours;
      if (!await c.run('INSERT INTO pace (who, what, slot, n) SELECT ?1, ?2, ?3, ?4 WHERE ?4 <= ?5 ON CONFLICT (who, what, slot) DO UPDATE SET n = n + excluded.n WHERE n + excluded.n <= ?5', who, what, slot, n, limit)) throw new Stop(hours > 1 ? 'too_much' : 'too_fast', 429);
    },
    // Something big is going to be stored: is there room for it, and has this address brought enough for today? What counts is what will lie in the database, not what was sent. Workbenches need no account, so they have a
    // purse and a quarter of the room of their own (tidy adds up what they take): whatever is done to them, posting goes on. Programs have a few KB, pictures some ten. The answer: how many KB it was
    async room(bench) { const set = await c.settings(), most = (+set.room || 400) * 1e6; if (c.size > most || (bench && set.benches * 1024 > most / 4)) throw new Stop('full', 507); },
    async load(bench, ...l) { const kb = Math.max(0, Math.ceil(l.reduce((a, x) => a + (typeof x === 'number' ? x : bytes(x || '').length), 0) / 1024)), m = await c.isMe(); if (m && m.role === 'admin') return kb; await c.room(bench); await c.pace('kb', 8000, kb); await c.pace(bench ? 'bench.day' : 'kb.day', bench ? 12000 : 16000, kb, 24); return kb; },
    body: (max = 500e3) => once('body', async () => { let t; try { t = await request.text(); } catch { throw new Stop('not_json'); } if (t.length > max) throw new Stop('not_json', 413); try { const b = JSON.parse(t || '{}'); if (b && typeof b === 'object' && !Array.isArray(b)) return b; } catch { /* below */ } throw new Stop('not_json'); }),
    text: async (max = 200e3) => { const t = await request.text(); if (t.length > max) throw new Stop('code_big', 413); return t; },

    // ---- who is this? ----
    keyOf: async token => {                             // the person a key belongs to. When the secret was changed, the key moves over to the new one
      const by = h => c.one('SELECT p.*, k.id AS key, k.kind AS door, k.used FROM keys k JOIN people p ON p.id = k.person WHERE k.hash = ?', h), m = await by(await c.sign('key', token)); if (m || !env.SECRET_OLD) return m;
      const old = await sign(env.SECRET_OLD, 'key', token), was = await by(old); if (was) await c.run('UPDATE keys SET hash = ? WHERE hash = ?', await c.sign('key', token), old); return was;
    },
    me: () => once('me', async () => {
      const token = bearer || cookie; if (!token || !/^[\w-]{10,80}$/.test(token)) { if (bearer) throw new Stop('bad_key', 401); return null; }
      const m = await c.keyOf(token); if (!m) { if (bearer) throw new Stop('bad_key', 401); return null; }
      if (!bearer && method !== 'GET' && !c.ownSite) throw new Stop('other_site', 403); if (m.door === 'backup' && path !== '/api/admin/export') throw new Stop('backup_key', 403);
      if (now - m.used > DAY) { await c.batch([['UPDATE keys SET used = ? WHERE id = ?', now, m.key], ['UPDATE people SET last = ? WHERE id = ?', now, m.id]]); if (!bearer) c.setCookie(token); }
      return m;
    }),
    need: async () => { const m = await c.me(); if (!m) throw new Stop('login', 401); return free(m); },
    some: async () => { const m = await c.me(); if (m) return free(m); if (!c.ownSite) throw new Stop('login', 401); await c.pace('new', 60); const { person, token } = await c.born('web'); c.setCookie(token); memo.me = Promise.resolve(person); return person; },
    named: async () => { const m = await c.need(); if (!m.name) throw new Stop('name'); if (!m.agreed) throw new Stop('terms'); return m; },
    admin: async () => { const m = await c.me(); if (!m || m.role !== 'admin' || m.blocked) throw new Stop('admin', 403); return m; },
    // Cookies, keys and codes on paper are known by what SECRET makes of them. Under another SECRET nobody is known here any more, and whoever pressed a heart then would get a new account in the place of their own, for
    // good. So the database remembers what SECRET made of nothing at all, and while that is something else there are no new accounts (README.md, "The way back"). SECRET_OLD says that the change is meant, and where nobody has an account yet nobody can lose one
    sealed: async () => { const is = await c.sign('mark', ''), was = (await c.one("SELECT value FROM settings WHERE name = 'mark'"))?.value; if (was === is) return; if (was && !(env.SECRET_OLD && was === await sign(env.SECRET_OLD, 'mark', '')) && await c.one('SELECT 1 AS x FROM people LIMIT 1')) { await c.tell('secret'); throw new Stop('secret', 503); } await c.run("INSERT INTO settings (name, value) VALUES ('mark', ?) ON CONFLICT (name) DO UPDATE SET value = excluded.value", is); },
    born: async (kind, name = '', agreed = 0) => { await c.sealed(); const id = newId(8), key = newId(8), token = 'hana_' + newId(24), person = { id, name, bio: '', role: '', trusted: 0, blocked: 0, why: '', agreed, seen: now, created: now, last: now, key, door: kind }; await c.batch([['INSERT INTO people (id, name, find, agreed, seen, created, last) VALUES (?, ?, ?, ?, ?, ?, ?)', id, name, fold(name), agreed, now, now, now], ['INSERT INTO keys (hash, id, person, kind, created, used) VALUES (?, ?, ?, ?, ?, ?)', await c.sign('key', token), key, id, kind, now, now]]); return { person, token }; },
    isMe: async () => { try { return await c.me(); } catch { return null; } },      // for pages that anybody may read
    // A line to the operators (say.mjs). What can wait is said once, and not again until one of them has looked or an hour has passed. The clock doesn't know the address of the site: it was noted when an operator looked
    tell: async (what, o = {}) => { if (env.notify) try { if (!o.now && !await due(c, 'told.' + what, HOUR)) return; const [lang, at] = ((await c.settings()).reader || 'ja').split(' '); await env.notify(note(what, lang, o, url.host === 'clock' && !env.ORIGIN && at || origin)); } catch (e) { console.error('notify:', e && e.message); } },
  };
  return c;
}
