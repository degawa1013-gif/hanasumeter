// SPDX-License-Identifier: MIT
// A copy becomes a gallery again. "The way back" in README.md has every step, from the moment somebody notices that something is gone.
//   node tools/restore.mjs COPY restore.sql [day]       statements for a new, empty database at Cloudflare:  npx wrangler d1 execute DB --remote --file restore.sql   (after the migrations)
//   node tools/restore.mjs COPY new.sqlite [day]        a database for server/dev.mjs
// COPY is the second database as "wrangler d1 export" writes it (.sql) or as server/dev.mjs keeps it (.sqlite), or a file of tools/backup.mjs (.json). day, like 2027-01-31: the last daily copy up to that day, not the newest.
// It writes only into an empty place and never touches the gallery or the copy it came from.
import { closeSync, createReadStream, existsSync, openSync, readFileSync, readdirSync, writeSync } from 'node:fs';
import { DatabaseSync } from 'node:sqlite';
import { pathToFileURL } from 'node:url';
import { MIGRATIONS, database, migrate } from '../server/dev.mjs';
import { CERTAIN, LEVEL, readKeep } from '../server/keep.mjs';
import { heat } from '../server/kit.mjs';
import { entries } from '../server/search.mjs';

const ORDER = ['people', 'keys', 'passkeys', 'posts', 'versions', 'posters', 'votes', 'comments', 'ties', 'reports', 'events', 'diary', 'news', 'settings'];
// A copy is not one moment: a program can be newer than the list of posts, hearts can have come while it was made, and somebody can have left. What doesn't fit together is put right here; where everything fits
// nothing changes. The number of the copies stays behind, so that the site compares all it has with its second database when it wakes up
export function mend(copy) {
  const c = Object.fromEntries(ORDER.map(t => [t, copy[t] || []])), alive = new Set(c.posts.map(p => p.id)), known = new Set(c.people.map(p => p.id)), votes = new Map(), newest = new Map(), pictures = new Map(), said = new Map(), nameless = [];
  for (const t of ['versions', 'posters', 'votes']) c[t] = c[t].filter(r => alive.has(r.post)); c.settings = [...c.settings.filter(r => !/^(kept_in|trash\.from)$/.test(r.name)), { name: 'trash.from', value: String(Date.now() + 7 * 864e5) }];       // what somebody took out of the trash after the copy was made lies in it again: they get a week
  for (const r of [...c.posts, ...c.comments]) if (!known.has(r.person)) { known.add(r.person); nameless.push({ id: r.person, created: r.created, last: r.created }); } c.people = [...c.people, ...nameless];
  // somebody was blocked, or freed, between two parts of the copy: what follows from it is worked out once more, as posts.mjs and admin.mjs do
  const shut = new Map(c.people.map(p => [p.id, p.blocked ? 1 : 0])), turned = r => shut.has(r.person) && (r.kind.startsWith('x-') ? 1 : 0) !== shut.get(r.person); c.votes = c.votes.map(v => !turned(v) ? v : { ...v, kind: shut.get(v.person) ? 'x-' + v.kind : v.kind.slice(2) });
  c.comments = c.comments.map(x => x.state === 'held' || !shut.has(x.person) || (x.state === 'shut' ? 1 : 0) === shut.get(x.person) ? x : { ...x, state: shut.get(x.person) ? 'shut' : 'open' });
  c.posts = c.posts.map(p => { const state = p.gone || p.tossed ? 'gone' : p.held || shut.get(p.person) ? 'held' : p.wait ? 'wait' : p.want; return state === p.state ? p : { ...p, state }; });
  // of a certain day the program of that day is on view. Later ones stand behind it: nothing is lost
  const on = new Map(c.posts.map(p => [p.id, p.version]));
  for (const v of c.versions) if (!(newest.get(v.post)?.n > v.n)) newest.set(v.post, v); if (copy[CERTAIN]) for (const v of c.versions) if (v.n === on.get(v.post)) newest.set(v.post, v); for (const x of c.posters) pictures.set(x.post, x.data.startsWith('/9j/') ? 'jpg' : 'png'); for (const v of c.votes) if (votes.has(v.post)) votes.get(v.post).push(v); else votes.set(v.post, [v]); for (const x of c.comments) said.set(x.post, (said.get(x.post) || 0) + (x.state === 'open'));
  // the short numbers: none twice, and the next post gets one that is free
  const top = {}, taken = new Set(); for (const p of c.posts) if (p.no) top[p.kind] = Math.max(top[p.kind] || 0, p.no); c.posts = c.posts.map(p => p.no && taken.size === taken.add(p.kind + p.no).size ? { ...p, no: ++top[p.kind] } : p); for (const [kind, no] of Object.entries(top)) { const name = 'no.' + kind, had = c.settings.find(r => r.name === name); if (!(had?.value >= no)) c.settings = [...c.settings.filter(r => r !== had), { name, value: String(no) }]; }
  c.posts = c.posts.map(p => {
    const l = votes.get(p.id) || [], n = kind => l.filter(v => v.kind === kind).length, v = newest.get(p.id), votesNow = { likes: n('like'), installs: n('install'), remixes: n('remix'), works: n('works'), fails: n('fails') }, moved = Object.entries(votesNow).some(([k, x]) => p[k] !== x) || !!p.picked !== n('pick') > 0;
    return { ...p, ...votesNow, comments: said.get(p.id) || 0, heat: moved ? l.reduce((a, v) => a + (v.kind.startsWith('x-') ? 0 : v.w), p.listed ? heat('post', p.listed) : 0) : p.heat, poster: pictures.get(p.id) || '', ...(v && v.n !== p.version ? { version: v.n, fresh: p.fresh || v.created } : {}) };      // fresh: no operator has seen this program under these words
  }); return c;
}
const columns = (db, t) => db.prepare(`PRAGMA table_info(${t})`).all(), triggersOf = db => db.prepare("SELECT name, sql FROM sqlite_master WHERE type = 'trigger'").all();
// the counts stand in the posts already: the triggers that count must sleep while the rows go in
const put = (db, c, which = () => true) => {
  const triggers = triggersOf(db), n = {}; for (const t of triggers) db.exec(`DROP TRIGGER ${t.name}`);
  for (const t of ORDER) { const cols = new Set(columns(db, t).map(x => x.name)); n[t] = 0; for (const r of c[t]) if (which(r)) { const k = Object.keys(r).filter(x => cols.has(x)); n[t] += Number(db.prepare(`INSERT OR IGNORE INTO ${t} (${k.join(', ')}) VALUES (${k.map(() => '?').join(', ')})`).run(...k.map(x => r[x])).changes); } } for (const t of triggers) db.exec(t.sql); return n;
};
// Rows from before an update go into the tables of their own time. The later files of migrations/ make of them there what they made of the gallery itself, and the rows from after it come in behind them, as they are
function raise(c, dir) {
  const last = Math.max(...readdirSync(dir).map(f => parseInt(f)).filter(Boolean)), of = r => r[LEVEL] || last, levels = [...new Set(ORDER.flatMap(t => c[t].map(of)))].sort((a, b) => a - b); if (levels.at(-1) > last) throw new Error(`this copy is newer than the files in migrations/ (${levels.at(-1)}, and here ${last}): take the ones the site was made with`); if (levels.every(l => l === last)) return c;
  const db = new DatabaseSync(':memory:'); for (const l of levels) { migrate(db, dir, l); put(db, c, r => of(r) === l); } migrate(db, dir); return Object.fromEntries(ORDER.map(t => [t, db.prepare(`SELECT * FROM ${t}`).all()]));
}
// the index of the search stands in no copy: it is made from the posts
const index = c => { const who = new Map(c.people.map(p => [p.id, p.find])); return entries(c.posts.filter(p => p.state === 'open' && p.no).map(p => ({ ...p, who: who.get(p.person) || '' }))); };
export function fill(db, copy, dir = MIGRATIONS) {
  const have = db.prepare('SELECT COUNT(*) AS n FROM posts').get().n + db.prepare('SELECT COUNT(*) AS n FROM people').get().n; if (have) throw new Error('the place is not empty: nothing was changed');
  const c = mend(copy), l = raise(c, dir); let n; db.exec('BEGIN'); try { n = put(db, l); for (const e of index(l)) db.prepare('INSERT INTO words (rowid, has) VALUES (?, ?)').run(...e); db.exec('COMMIT'); } catch (e) { db.exec('ROLLBACK'); throw e; }
  const made = new Set(c.versions.map(v => v.post)); return { put: n, rows: Object.fromEntries(ORDER.map(t => [t, c[t].length])), bare: c.posts.filter(p => p.kind !== 'wish' && !made.has(p.id)).length };
}
// The same as statements for wrangler. D1 takes 100 KB in one at most, so a long text goes in as pieces, measured as they are written: a quote takes two signs. A sign 0 can't stand in a statement: such a text is written in hex
const MOST = 90e3, bytes = Buffer.byteLength, quote = x => x === null || x === undefined ? 'NULL' : typeof x === 'number' ? String(x) : x.includes('\0') ? `CAST(X'${Buffer.from(x).toString('hex')}' AS TEXT)` : `'${x.replace(/'/g, "''")}'`;
const pieces = s => { const l = [], hex = s.includes('\0'), plain = !hex && !/[^ -&(-~]/.test(s); if (plain) { for (let i = 0; i < s.length; i += MOST) l.push(s.slice(i, i + MOST)); return l; } let p = '', n = 0; for (const x of s) { const b = hex ? 2 * bytes(x) : x === "'" ? 2 : bytes(x); if (n + b > MOST) { l.push(p); p = ''; n = 0; } p += x; n += b; } return [...l, p]; };
// a second time, or into a gallery in use, the pieces would be hung onto what is there
const EMPTY = "SELECT CASE WHEN EXISTS (SELECT 1 FROM posts) OR EXISTS (SELECT 1 FROM people) THEN abs(-9223372036854775807 - 1) END; -- 'integer overflow' here means: this database is not empty. restore.sql goes into a new one, nothing was changed";
export const asSql = (copy, dir) => [...statements(copy, dir)];
function* statements(copy, dir = MIGRATIONS) {
  const db = new DatabaseSync(':memory:'); migrate(db, dir); const triggers = triggersOf(db), c = raise(mend(copy), dir); yield EMPTY; for (const t of triggers) yield `DROP TRIGGER ${t.name};`;
  for (const t of ORDER) { const info = columns(db, t), cols = new Set(info.map(x => x.name)), key = info.filter(x => x.pk).map(x => x.name);
    for (const r of c[t]) {
      const k = Object.keys(r).filter(x => cols.has(x)), v = k.map(x => quote(r[x])), late = []; let size = v.reduce((a, x) => a + bytes(x) + 2, 2000); while (size > MOST) { const i = v.reduce((a, x, i) => x.length > v[a].length ? i : a, 0); size -= bytes(v[i]) - 2; v[i] = "''"; late.push(k[i]); }      // the longest first
      yield `INSERT OR IGNORE INTO ${t} (${k.join(', ')}) VALUES (${v.join(', ')});`; for (const x of late) for (const p of pieces(r[x])) yield `UPDATE ${t} SET ${x} = ${x} || ${quote(p)} WHERE ${key.map(y => `${y} = ${quote(r[y])}`).join(' AND ')};`;
    } }
  for (const [r, has] of index(c)) yield `INSERT INTO words (rowid, has) VALUES (${r}, ${quote(has)});`; for (const t of triggers) yield t.sql + ';';
}
// A line ends at a line feed and nowhere else: node:readline of newer versions also ends one at U+2028 and U+2029, and those may stand in the middle of a program
async function* linesOf(file) { let rest = ''; for await (const x of createReadStream(file, { encoding: 'utf8', highWaterMark: 1 << 20 })) { const l = (rest + x).split('\n'); rest = l.pop(); yield* l; } if (rest) yield rest; }
// The second database from a file: only read, or, when it is an export of wrangler, run into a new one. There every row stands on one line
export async function second(file) {
  let db; if (file.endsWith('.sql')) { db = new DatabaseSync(':memory:'); let part = ''; for await (const line of linesOf(file)) { part += (part ? '\n' : '') + line; if (!line.endsWith(';') || part.split("'").length % 2 === 0) continue; db.exec(part); part = ''; } if (part.trim()) throw new Error(`${file} ends in the middle of a statement: export it again`); } else db = new DatabaseSync(file, { readOnly: true });
  if (!db.prepare("SELECT 1 FROM sqlite_master WHERE name = 'snaps'").get()) throw new Error(`${file} holds no daily copies. Is it the second database (hana-screens-copies)?`);
  return { prepare: s => ({ bind: (...a) => ({ all: async () => ({ results: db.prepare(s).all(...a) }) }) }) };
}
export async function read(file, day) {
  if (file.endsWith('.json')) { const all = JSON.parse(readFileSync(file, 'utf8')); if (!all.posts || !all.people) throw new Error(`${file} is no copy of a gallery`); const level = Math.max(0, ...(all.d1_migrations || []).map(r => parseInt(r.name) || 0)); for (const t of ORDER) for (const r of all[t] || []) r[LEVEL] = level; return { done: true, ...all }; }
  const K = await second(file), date = at => new Date(at).toLocaleDateString('sv'), days = (await K.prepare('SELECT id, at, counts FROM snaps WHERE done = 1 ORDER BY at').bind().all()).results.map(s => ({ ...s, posts: JSON.parse(s.counts).posts })), one = day ? days.filter(s => date(s.at) <= day).at(-1) : days.at(-1), most = days.reduce((a, s) => s.posts >= (a?.posts ?? 0) ? s : a, null);
  if (day && !one) throw new Error(`no daily copy up to ${day}. There are: ${days.map(s => date(s.at)).join(' ')}`); const copy = await readKeep(K, day ? one.id : undefined); if (!copy) throw new Error(`${file} holds no copy at all`);
  // an accident that nobody noticed is in the newest copies, too
  return { ...copy, note: most && most.posts > one.posts * 1.1 + 2 ? `The copy of ${date(most.at)} has ${most.posts} posts, this one ${one.posts}. For that one write the day behind the names: ${date(most.at)}` : '' };
}
if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const [from, to, day] = process.argv.slice(2); if (!from || !to || existsSync(to)) { console.error(to && existsSync(to) ? `${to} is there already. Choose a new name.` : 'node tools/restore.mjs copies.sql|copies.sqlite|backup.json restore.sql|new.sqlite [day]'); process.exit(2); }
  const copy = await read(from, day).catch(e => { console.error(e.message); process.exit(1); }), sql = to.endsWith('.sql'), r = fill(sql ? database(':memory:').raw : database(to).raw, copy);
  if (sql) { const f = openSync(to, 'wx', 0o600); for (const x of statements(copy)) writeSync(f, x + '\n'); closeSync(f); }       // one after the other: a big gallery is more than one text can hold
  console.log(`${to}: ${Object.entries(r.put).map(([t, n]) => `${t} ${n}`).join(', ')}`); console.log(`the copy was made on ${new Date(copy.at).toLocaleString('sv')}`); if (copy.note) console.log('!! ' + copy.note); if (!copy.done) console.log('!! No copy in it was ever finished. This is what there is of the first one.'); if (r.bare) console.log(`!! ${r.bare} posts have no program in this copy.`); for (const t of ORDER) if (r.put[t] < r.rows[t]) console.log(`!! ${r.rows[t] - r.put[t]} rows of ${t} were there twice and went in once.`);
}
