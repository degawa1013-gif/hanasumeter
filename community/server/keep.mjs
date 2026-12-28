// SPDX-License-Identifier: MIT
// Copies of everything, made every day by the site itself, in a second database (KEEP) that nothing else writes to.
//   snaps    a complete picture of posts, people, likes, comments and all the rest for each day, its rows in chunks; 14 days, then one a week for half a year
//   archive  programs and pictures, each copied once when it appears, under its post, number and print: none is ever written over another. born: the newest daily copy when it came, gone: the first
//            one that didn't find it on the site any more (0 = it is there). It stays as long as the site or a daily copy needs it, and no longer
//   young    the words of a post whose program came after the last daily copy, so that it comes back whole, too
//   erased   what an operator erased for good: posts, and people of whom they erased everything (@ and the id): their name of then, and what they had written or pressed under the posts of others, or into reports, until then. It leaves all that at once, and the daily copies a few chunks at a time
// level, with every row: how many files of migrations/ it had been through. The later ones make of it, when it comes back, what they made of the gallery itself.
// It works in small steps, because a free Worker may think for only 10 ms; what is cut off anywhere is taken up by the next clock. tools/restore.mjs turns a copy back into a database.
//
// Every step has a number. The newest row of snaps holds it, and so does the setting kept_in of the first database. If the two don't agree, one of them is not where it was: it went back in time, was made
// anew or is another one. Then nothing that was noted is believed: an unfinished daily copy is thrown away and a new one begun at once. Each daily copy compares the site's programs and pictures with the archive.
// Once a site is in use these tables only grow, like those in migrations/: ALTER TABLE ... ADD COLUMN.
import { DAY, HOUR, sha } from './kit.mjs';

// Cloudflare takes at most 2 MB in one row. A sign has at most 3 bytes for each unit of its length, so this many always fit
const PIECE = 600e3;
// Bytes the second database may take before the oldest daily copies make place: the free plan gives it 500 MB. KEEP_ROOM (MB) says otherwise
const room = env => (+env.KEEP_ROOM || 400) * 1e6;

// How many rows one step takes, in this order. Of programs and pictures a daily copy only notes which ones there are. People and keys come last: whoever has a post in the copy is in it, too
export const SNAP = { versions: 400, posters: 400, posts: 60, votes: 1200, comments: 300, ties: 1200, reports: 80, events: 300, diary: 300, news: 100, settings: 100, people: 600, passkeys: 80, keys: 600 };
const TABLES = [
  "CREATE TABLE IF NOT EXISTS snaps (id INTEGER PRIMARY KEY AUTOINCREMENT, at INTEGER NOT NULL, done INTEGER NOT NULL DEFAULT 0, hand INTEGER NOT NULL DEFAULT 0, step INTEGER NOT NULL, tbl TEXT NOT NULL DEFAULT '', last TEXT NOT NULL DEFAULT '', part INTEGER NOT NULL DEFAULT 0, counts TEXT NOT NULL DEFAULT '{}', cut INTEGER NOT NULL DEFAULT 0)",      // hand: when an operator last asked for it. cut: when older days last had to go before their time, because there was no room
  'CREATE TABLE IF NOT EXISTS chunks (snap INTEGER NOT NULL, tbl TEXT NOT NULL, part INTEGER NOT NULL, level INTEGER NOT NULL DEFAULT 0, data TEXT NOT NULL, PRIMARY KEY (snap, tbl, part))',
  'CREATE TABLE IF NOT EXISTS archive (tbl TEXT NOT NULL, post TEXT NOT NULL, n INTEGER NOT NULL, print TEXT NOT NULL, at INTEGER NOT NULL, born INTEGER NOT NULL, gone INTEGER NOT NULL DEFAULT 0, level INTEGER NOT NULL DEFAULT 0, data TEXT NOT NULL, PRIMARY KEY (tbl, post, n, print))',
  'CREATE INDEX IF NOT EXISTS archive_gone ON archive (gone) WHERE gone > 0',
  'CREATE TABLE IF NOT EXISTS young (post TEXT PRIMARY KEY, snap INTEGER NOT NULL, level INTEGER NOT NULL DEFAULT 0, data TEXT NOT NULL)',
  'CREATE TABLE IF NOT EXISTS erased (post TEXT PRIMARY KEY, upto INTEGER NOT NULL, at INTEGER NOT NULL DEFAULT 0)'];      // upto: the chunks up to this one have not been looked through yet; -1: it waits for the next round. at: when
const q = (DB, s, ...a) => DB.prepare(s).bind(...a), rows = async (DB, s, ...a) => (await q(DB, s, ...a).all()).results, IN = 'IN (SELECT value FROM json_each(?))';
// a question to the second database, which makes its tables when it hears the very first one
const ask = async (K, s, ...a) => {
  try { return await q(K, s, ...a).all(); } catch (e) { if (!/no such table/.test(e?.message)) throw e; }
  if ((await rows(K, "SELECT name FROM sqlite_master WHERE name = 'posts'")).length) throw new Error('KEEP is the first database itself'); await K.batch(TABLES.map(t => q(K, t))); return { ...await q(K, s, ...a).all(), made: true };
};

// What can be big in a row. Nobody reads more of it at once than makes about 300 KB, or one row: a free Worker, which may compute for 10 ms, couldn't read and write more, and would be cut off at the same place each time
const WORDS = 'about || alt || find || needs || facts || sample', BIG = { posts: WORDS, versions: 'code', posters: 'data' }, bites = (t, some, own) => `WITH a AS (SELECT rowid AS r, OCTET_LENGTH(${own}) AS own FROM ${t} WHERE ${some}), b AS (SELECT r, own, SUM(own) OVER (ORDER BY r) AS upto FROM a) SELECT v.rowid AS r, v.* FROM b CROSS JOIN ${t} v ON v.rowid = b.r WHERE upto = own OR upto <= 300000 ORDER BY b.r`;
// the rows of a table after a certain one, for a daily copy or the one at home: at most so many. They are all there only when there comes none any more
export const after = (t, most) => BIG[t] ? bites(t, `rowid > ? ORDER BY rowid LIMIT ${most}`, BIG[t]) : `SELECT rowid AS r, * FROM ${t} WHERE rowid > ? ORDER BY rowid LIMIT ${most}`;
// Programs and pictures. next: some that wait for their copy, a program with the words of its post (ORDER BY, or the small index of those that wait isn't used). done: they have it. have: which ones the site has, from one
// post on
const next = (t, wait, own) => bites(t, `${wait} LIMIT ?`, own);
const have = (t, n, note = 'NULL') => `SELECT post, ${n} AS n, print, ${note} AS note, kept FROM ${t} WHERE post > ?1 AND post <= COALESCE((SELECT post FROM ${t} WHERE post > ?1 ORDER BY post LIMIT 1 OFFSET ?2), '~') ORDER BY post`;
const ARCHIVE = {
  versions: { n: 'n', most: 25, next: next('versions', 'kept = 0 ORDER BY created DESC', `code || COALESCE((SELECT ${WORDS} FROM posts WHERE id = versions.post), '')`), have: have('versions', 'n', 'note'), done: 'UPDATE versions SET kept = 1 FROM json_each(?) AS j WHERE versions.post = j.value->>0 AND versions.n = j.value->>1 AND versions.print = j.value->>2' },
  posters: { n: 'rev', most: 6, next: next('posters', 'kept < rev ORDER BY post', 'data'), have: have('posters', 'kept'), done: 'UPDATE posters SET kept = rev, print = j.value->>2 FROM json_each(?) AS j WHERE posters.post = j.value->>0 AND posters.rev = j.value->>1' } };

const NEWEST = 'SELECT *, (SELECT COUNT(*) FROM erased WHERE upto <> 0) AS sweep FROM snaps ORDER BY id DESC LIMIT 1', STILL = "(SELECT id || ' ' || step FROM snaps ORDER BY id DESC LIMIT 1) IS ?";
// Takes what was erased out of thirty chunks, from the newest to the oldest: the post and all that hangs on it, and its title where that stands elsewhere, with a remix and in the operators' diary. It goes round:
// what is erased meanwhile waits until the oldest chunk was reached. Beginning anew each time, somebody who erases something every day would never get beyond the newest ones
const GONE = 'IN (SELECT post FROM erased)', SOME = "SELECT rowid FROM chunks WHERE rowid <= (SELECT MAX(upto) FROM erased) AND tbl IN ('posts', 'votes', 'comments', 'ties', 'reports', 'events', 'people', 'diary') ORDER BY rowid DESC LIMIT 30", OF = who => `EXISTS (SELECT 1 FROM erased e JOIN snaps o ON o.id = chunks.snap AND o.at <= e.at WHERE e.post = '@' || (value->>'${who}') AND COALESCE(value->>'created', value->>'at', 0) <= e.at)`, SWEEP = [        // OF: what somebody did before everything of theirs was erased
  ['UPDATE erased SET upto = COALESCE((SELECT MAX(rowid) FROM chunks), 0) WHERE upto < 0 AND NOT EXISTS (SELECT 1 FROM erased WHERE upto > 0) AND STILL'],
  [`UPDATE chunks SET data = (SELECT json_group_array(json(CASE WHEN tbl = 'posts' AND value->>'parent' ${GONE} THEN json_set(value, '$.parent_title', '', '$.parent_name', '') WHEN tbl = 'people' AND EXISTS (SELECT 1 FROM erased e JOIN snaps o ON o.id = chunks.snap AND o.at <= e.at WHERE e.post = '@' || (value->>'id')) THEN json_set(value, '$.name', '', '$.find', '', '$.bio', '') WHEN tbl = 'reports' AND ${OF('person')} OR tbl = 'events' AND ${OF('sender')} THEN json_set(value, '$.text', '') WHEN tbl = 'diary' AND value->>'target' ${GONE} THEN json_set(value, '$.note', '') ELSE value END)) FROM json_each(chunks.data)
      WHERE NOT (COALESCE(value->>(CASE tbl WHEN 'posts' THEN 'id' ELSE 'post' END), '') ${GONE}) AND NOT (tbl IN ('votes', 'comments', 'ties', 'events') AND ${OF('person')})) WHERE rowid IN (${SOME}) AND EXISTS (SELECT 1 FROM erased WHERE upto <> 0 AND instr(chunks.data, ltrim(post, '@'))) AND STILL`],
  [`UPDATE erased SET upto = MIN(upto, COALESCE((SELECT MIN(rowid) - 1 FROM (${SOME})), 0)) WHERE upto > 0 AND STILL`]];
const OTHER = Symbol('another clock is at work');
// Rows as they go into a copy: without r, their place in the table, and without the signs made from network addresses. Those are promised to live for days, and copies live for half a year. A vote of nobody we know stays one of a kind by its place
export const bare = (t, l) => { for (const v of l) { if (t === 'votes' && v.person.startsWith('addr:')) v.person = `once:${v.r}:${v.at}`; else if (t === 'reports') v.addr = ''; v.r = undefined; } return l; };

// now: an operator wants a copy of this moment. steps: at most so many; with 0 only what was erased is looked at
export async function keepOn(env, now = Date.now(), { now: click = false, steps = 4 } = {}) {
  const D = env.DB, K = env.KEEP; if (!K) return { done: false, none: true };
  // The first database went back: then what its makers had taken out of the trash since lies in it again, and its thirty days may be over. So for a week nothing is emptied (admin.mjs, tidy; tools/restore.mjs does the same)
  const spare = () => q(D, "INSERT INTO settings (name, value) VALUES ('trash.from', ?) ON CONFLICT (name) DO UPDATE SET value = excluded.value", String(now + 7 * DAY)).run();
  const first = await ask(K, NEWEST); if (first.made) return { done: false };       // that was enough for one time
  if (steps && first.meta?.size_after > room(env)) await thin(env, now);        // also in the middle of a daily copy: in a full place it would never come to its end, and nothing would ever go
  let s = first.results[0]; const names = Object.keys(SNAP), state = () => s ? `${s.id} ${s.step}` : null, d = (await rows(D, "SELECT (SELECT value FROM settings WHERE name = 'kept_in') AS kept, (SELECT MAX(id) FROM diary) AS diary"))[0];
  // kept_in: the number of the last step, "+" and how many more there can be while a clock is at work (so that one which was cut off is told apart from a database that went back), and how far the operators' diary was read
  let said = d.kept || ''; const [at, read = 0] = said.split(' '), [from, more = 0] = at.split('+').map(Number), same = s && (s.done || s.tbl in SNAP) && s.step >= from && s.step <= from + more; let seen = same ? +read : 0, told = false;
  const level = await rows(D, 'SELECT MAX(name) AS n FROM d1_migrations').then(l => parseInt(l[0].n) || 0, e => { if (/no such table/.test(e?.message)) return 0; throw e; });
  const tell = async value => { const r = await q(D, "INSERT INTO settings (name, value) VALUES ('kept_in', ?1) ON CONFLICT (name) DO UPDATE SET value = excluded.value WHERE value = ?2", value, said).run(); if (!r.meta.changes) throw OTHER; said = value; }, begins = async () => { if (!told) await tell(`${s.step}+${steps + 9} ${seen}`); told = true; };
  // one step: all of l and the new state of the daily copy, or nothing at all if another clock was faster
  const step = async (l, to = {}) => {
    await begins(); const was = state(), all = { ...to, ...(click && now - s.hand < 60e3 ? { hand: now } : {}), step: s.step + 1 };       // not when only something erased is cleaned away: then a finished copy would pass for one of now
    const r = await K.batch([...l.map(([x, ...a]) => q(K, x.replace('STILL', STILL), ...a, was)), q(K, `UPDATE snaps SET ${Object.keys(all).map(k => k + ' = ?').join(', ')} WHERE id = ? AND ${STILL}`, ...Object.values(all), s.id, was)]); if (!r.at(-1).meta.changes) throw OTHER; s = { ...s, ...all };
  };
  // a new daily copy. An unfinished one makes place. back: posts that were erased and are there again
  const begin = async (n, back) => {
    const r = await K.batch([q(K, `INSERT INTO snaps (at, hand, step, tbl) SELECT ?, ?, ?, ? WHERE ${STILL}`, now, click ? now : 0, n, names[0], state()), ...(s && !s.done ? ['chunks WHERE snap', 'snaps WHERE id'].map(x => q(K, `DELETE FROM ${x} = ? AND (SELECT MAX(id) FROM snaps) > ?`, s.id, s.id)) : []), ...(back ? [q(K, `DELETE FROM erased WHERE post ${IN}`, back)] : [])]);
    if (!r[0].meta.changes) throw OTHER; s = (await ask(K, NEWEST)).results[0];
  };
  const store = async left => {                          // programs and pictures, soon after they appear, and with a program the words of its post
    for (const [t, A] of Object.entries(ARCHIVE)) for (; left > 0; left--) {
      const l = await rows(D, A.next, A.most), data = [], keys = [], words = new Map(); if (!l.length) break; let size = 0;
      const posts = t === 'versions' ? new Map((await rows(D, `SELECT * FROM posts WHERE id ${IN}`, JSON.stringify(l.map(v => v.post)))).map(p => [p.id, JSON.stringify(p)])) : words;
      for (const { r, kept, ...v } of l) { size += posts.get(v.post)?.length || 0; if (data.length && size > PIECE) break; if (posts.has(v.post)) words.set(v.post, posts.get(v.post)); if (t === 'posters') v.print = await sha(v.data); data.push(JSON.stringify(v)); keys.push([v.post, v[A.n], v.print]); }
      await step([[`INSERT INTO archive (tbl, post, n, print, at, born, level, data) SELECT ?, value->>'post', value->>'${A.n}', value->>'print', ?, ?, ?, value FROM json_each(?) WHERE STILL ON CONFLICT (tbl, post, n, print) DO UPDATE SET gone = 0, level = excluded.level, data = excluded.data`, t, now, s.id, level, `[${data}]`],
        // of the pictures a post had since the newest daily copy began only the last is ever asked for
        ...(t === 'posters' ? [[`DELETE FROM archive WHERE tbl = 'posters' AND born = ? AND at > ? AND post ${IN} AND (post, n, print) NOT IN (SELECT value->>0, value->>1, value->>2 FROM json_each(?)) AND STILL`, s.id, s.at, JSON.stringify(keys.map(k => k[0])), JSON.stringify(keys)]] : []),
        ...(words.size ? [["INSERT INTO young (post, snap, level, data) SELECT value->>'id', ?, ?, value FROM json_each(?) WHERE STILL ON CONFLICT (post) DO UPDATE SET snap = excluded.snap, level = excluded.level, data = excluded.data", s.id, level, `[${[...words.values()]}]`]] : [])]); await q(D, A.done, JSON.stringify(keys)).run();
    } return left;
  };
  const daily = async left => {                          // the daily copy, table by table
    for (; left > 0 && !s.done; left--) {
      const t = s.tbl, A = ARCHIVE[t], counts = JSON.parse(s.counts), l = []; let more, last, size = 0, n;
      if (A) {                                           // what the archive should have and hasn't is copied again (also when only the words beside a version are other ones), and what the site no longer has is noted there
        const all = await rows(D, A.have, s.last, SNAP[t]); n = all.length; more = n > SNAP[t]; last = more ? all.at(-1).post : '~'; const keys = JSON.stringify(all.filter(v => v.n > 0).map(v => [v.post, v.n, v.print, v.note]));
        const lost = await rows(K, 'SELECT DISTINCT value->>0 AS post FROM json_each(?) WHERE NOT EXISTS (SELECT 1 FROM archive WHERE tbl = ? AND post = value->>0 AND n = value->>1 AND print = value->>2 AND (tbl <> \'versions\' OR data->>\'$.note\' IS value->>3))', keys, t); const sure = new Set(all.filter(v => v.kept).map(v => v.post)), again = lost.map(v => v.post).filter(x => sure.has(x)); if (again.length) await q(D, `UPDATE ${t} SET kept = 0 WHERE kept > 0 AND post ${IN}`, JSON.stringify(again)).run();
        l.push(['UPDATE archive SET gone = CASE WHEN gone > 0 THEN 0 ELSE ? END WHERE tbl = ? AND post > ? AND post <= ? AND (gone = 0) <> ((post, n, print) IN (SELECT value->>0, value->>1, value->>2 FROM json_each(?))) AND STILL', s.id, t, s.last, last, keys]);
      } else {
        const all = await rows(D, after(t, SNAP[t]), +s.last), at = all.map(v => v.r); n = all.length; let text = JSON.stringify(bare(t, all)); while (text.length > PIECE && n > 1) text = JSON.stringify(all.slice(0, n >>= 1));
        size = text.length; last = at[n - 1]; more = n < all.length || (BIG[t] ? n > 0 : n === SNAP[t]); if (n) l.push(['INSERT INTO chunks (snap, tbl, part, level, data) SELECT ?, ?, ?, ?, ? WHERE STILL', s.id, t, s.part, level, text]);
      }
      const then = more ? t : names[names.indexOf(t) + 1] || ''; if (!then) l.push(['DELETE FROM young WHERE snap < ? AND STILL', s.id]); await step(l, { tbl: then, last: more ? String(last) : '', part: more ? s.part + 1 : 0, counts: JSON.stringify({ ...counts, [t]: (counts[t] || 0) + n, size: (counts.size || 0) + size }), done: then ? 0 : 1 }); if (!then) await thin(env, now);
    } return left;
  };

  // which of these posts are on the site. risen: those that were erased for good and are there again
  const alive = async ids => ids.length ? (await rows(D, `SELECT id FROM posts WHERE id ${IN}`, JSON.stringify(ids))).map(r => r.id) : [], risen = async () => {        // what is no longer erased: a post that is on the site again, and people when the first database went back to before their erasure (its diary doesn't know of it then)
    const all = await rows(K, 'SELECT post, at FROM erased'), folk = all.filter(r => r.post[0] === '@'), known = new Map(folk.length ? (await rows(D, `SELECT target, MAX(at) AS at FROM diary WHERE what = 'erase' AND target ${IN} GROUP BY target`, JSON.stringify(folk.map(r => r.post)))).map(r => [r.target, r.at]) : []);
    const l = [...await alive(all.filter(r => r.post[0] !== '@').map(r => r.post)), ...folk.filter(r => !(known.get(r.post) >= r.at)).map(r => r.post)]; return l.length ? JSON.stringify(l) : null; };

  let idle = false; try {
    if (!same) { if (s) await spare();                   // another past. What an operator had erased may be on the site again: into the trash with it, there an operator decides once more
      const back = await risen(); if (back) { const HIS = "IN (SELECT substr(value, 2) FROM json_each(?) WHERE value LIKE '@%')"; await D.batch([q(D, `UPDATE posts SET tossed = ?, state = 'gone' WHERE tossed = 0 AND id ${IN}`, now, back),
        // of people: what they had written under the posts of others is held until an operator has looked, and their name stands among the new ones
        q(D, `UPDATE comments SET state = 'held' WHERE state = 'open' AND person ${HIS}`, back), q(D, `UPDATE people SET fresh = ? WHERE name <> '' AND id ${HIS}`, now, back)]); }
      await begin((1 + Math.floor(Math.random() * 8e9)) * 1e6, back); await begins(); steps = 0;      // the rest has time until the next clock
    }
    // What was taken away for good since the last time stands in the diary. So it is heard of also when this database couldn't be reached in that moment, or went back to before it
    const news = d.diary > seen ? await rows(D, "SELECT what, target, note, at FROM diary WHERE id > ? AND what IN ('erase', 'version.delete', 'version.note')", seen) : [];
    if (news.length) {
      const of = what => news.filter(r => r.what === what), versions = what => JSON.stringify(of(what).map(r => [r.target, +r.note])), asked = [...new Set(of('erase').map(r => r.target))], there = await alive(asked), gone = asked.filter(id => id[0] !== '@' && !there.includes(id)), l = JSON.stringify(gone), all = of('erase').filter(r => !there.includes(r.target)).map(r => [r.target, r.at]);        // all: also the people of whom everything was erased
      // first the traces of its title in the first database, then everything in the second one. A post that is still there (its maker may have it in the trash) was not erased, whatever somebody wrote into the diary by hand
      if (asked.length) await D.batch([q(D, `UPDATE posts SET parent_title = '', parent_name = '' WHERE parent ${IN}`, l), q(D, `UPDATE diary SET note = '' WHERE target ${IN}`, l), q(D, `DELETE FROM events WHERE post ${IN}`, l), q(D, "INSERT INTO diary (who, what, target, note, at) SELECT 'copies', 'not erased', value, 'it is still on the site, or in a trash there: use the button of the operators', ? FROM json_each(?)", now, JSON.stringify(there))]);
      await step([['INSERT INTO erased (post, upto, at) SELECT value->>0, -1, value->>1 FROM json_each(?) WHERE STILL ON CONFLICT (post) DO UPDATE SET upto = -1, at = MAX(at, excluded.at)', JSON.stringify(all)], [`DELETE FROM archive WHERE tbl IN ('versions', 'posters') AND post ${IN} AND STILL`, l], [`DELETE FROM young WHERE post ${IN} AND STILL`, l], [`UPDATE young SET data = json_set(data, '$.parent_title', '', '$.parent_name', '') WHERE data->>'parent' ${IN} AND STILL`, l],
        ["DELETE FROM archive WHERE tbl = 'versions' AND (post, n) IN (SELECT value->>0, value->>1 FROM json_each(?)) AND STILL", versions('version.delete')], ["UPDATE archive SET data = json_set(data, '$.note', '') WHERE tbl = 'versions' AND (post, n) IN (SELECT value->>0, value->>1 FROM json_each(?)) AND STILL", versions('version.note')]]); if (all.length) s.sweep = 1;
    }
    if (s.sweep > 0) await step(SWEEP);
    if (steps && (click ? !(now - s.hand < 60e3) : s.done && !(Math.abs(now - s.at) < DAY))) { await begins(); await thin(env, now); await begin(s.step + 1, await risen()); }      // a minute: the page of the operator asks again and again until the copy is done
    // half of the steps for each of the two, so that new programs have their copy with the next clock and the daily copy never waits for them; what one doesn't need is the other's. They take turns in going first: if
    // every clock were cut off early, neither would wait for ever
    const [one, two] = click || Math.floor(now / (HOUR / 6)) % 2 ? [store, daily] : [daily, store], half = click ? steps : steps / 2, rest = await one(half), over = await two(rest + steps - half); idle = rest > 0 || await one(over) > 0;
    if (click && s.done && idle) await q(K, 'UPDATE snaps SET hand = 0 WHERE id = ?', s.id).run();
    if (told) await tell(`${s.step} ${d.diary || 0}`);
  } catch (e) { if (e !== OTHER) throw e; return { done: false, at: s?.at }; }
  return { done: !!s.done && (!click || idle), at: s.at, counts: JSON.parse(s.counts), tbl: s.tbl };
}
// Keep the first and the last copy of every day of the last two weeks (an operator who presses "copy now" after an accident must not push out the one from before it) and one a week for half a year, as far as there is
// room. The three newest complete ones stay, unless so little room is left that the next one wouldn't fit: then only the newest is sure. Then what only the others needed leaves the archive
async function thin(env, now) {
  const K = env.KEEP, r = await q(K, 'SELECT id, at, counts FROM snaps WHERE done = 1 ORDER BY at DESC, id DESC').all(), l = r.results.map(s => ({ ...s, size: JSON.parse(s.counts).size || 0, day: Math.floor(s.at / DAY) })), seen = new Set(), drop = [], size = r.meta?.size_after || 0, sure = size > 1.15 * room(env) ? 1 : 3; let over = size - room(env);
  l.forEach((s, i) => { const age = (now - s.at) / DAY, of = age < 14.5 ? 'day ' + s.day : age < 180 ? 'week ' + Math.floor(s.day / 7) : '', last = of && !seen.has(of), first = age < 14.5 && l[i + 1]?.day !== s.day; seen.add(of); if (i < sure || last || first) return; drop.push(s.id); over -= s.size; });
  const old = drop.length; for (let i = l.length - 1; i >= sure && over > 0; i--) if (!drop.includes(l[i].id)) { drop.push(l[i].id); over -= l[i].size; }        // the oldest first
  const some = JSON.stringify(drop.slice(0, 5)); await K.batch([...(drop.length ? [q(K, `DELETE FROM chunks WHERE snap ${IN}`, some), q(K, `DELETE FROM snaps WHERE id ${IN}`, some)] : []), ...(drop.length > old ? [q(K, 'UPDATE snaps SET cut = ? WHERE id = (SELECT MAX(id) FROM snaps)', now)] : []), q(K, 'DELETE FROM archive WHERE gone > 0 AND NOT EXISTS (SELECT 1 FROM snaps WHERE id >= archive.born AND id < archive.gone)')]);
}

// Is there a fresh copy? late: the newest complete one is more than two days old, something people made has waited for its copy that long, old days have to go before their time, or the second database can't be
// reached; why says it in words
export async function health(env, now = Date.now()) {
  try {
    if (!env.KEEP) return { late: true, days: 0, size: 0, why: '控えが取れていません。2 つめのデータベース（KEEP）がつながっていません' };
    const r = await ask(env.KEEP, 'SELECT (SELECT MAX(at) FROM snaps WHERE done = 1) AS done, (SELECT MIN(at) FROM snaps) AS first, (SELECT MAX(cut) FROM snaps) AS cut'), { done, first, cut } = r.results[0], size = r.meta?.size_after || 0;
    const w = (await rows(env.DB, `SELECT COUNT(*) AS n, MIN(at) AS at FROM (SELECT created AS at FROM versions WHERE kept = 0 UNION ALL SELECT p.updated FROM posters x JOIN posts p ON p.id = x.post WHERE x.kept < x.rev)`))[0];
    // nothing can have waited for a copy longer than there is a place for copies
    const days = at => Math.max(0, Math.floor((now - at) / DAY)), copy = days(done ?? first ?? w.at ?? now), wait = w.n ? days(Math.max(w.at, first ?? 0)) : 0, mb = `（控えの置き場 ${Math.round(size / 1e6)} MB）`;
    const full = cut > 0 && days(cut) < 2; return { at: done, days: Math.max(copy, wait), late: copy >= 2 || wait >= 2 || full, size, waiting: w.n, why: copy >= 2 ? `控えが ${copy} 日前から新しくなっていません${mb}` : wait >= 2 ? `プログラムと絵のうち ${w.n} 個の控えが、まだ取れていません。いちばん長いものは ${wait} 日待っています${mb}` : full ? `控えの置き場がいっぱいなので、古い日の控えから早めに消しています。残っているのは ${days(first)} 日前からです${mb}` : '' };
  } catch (e) { return { late: true, days: 0, size: 0, why: `控えが取れていません。控えの置き場（KEEP）に届きません: ${String(e?.message || e).slice(0, 200)}` }; }
}
export const snaps = async env => (await ask(env.KEEP, 'SELECT id, at, done, counts FROM snaps ORDER BY id DESC LIMIT 60')).results.map(s => ({ ...s, counts: JSON.parse(s.counts) }));
// what a row has beside its columns when it comes out of a copy: its level
export const LEVEL = Symbol('level');
// a copy of a certain day, not the newest one
export const CERTAIN = Symbol('a certain day');
// One daily copy as { table: [rows] }: the newest complete one by default, together with all programs and pictures that came after it, and their posts. If none was ever finished, what there is of the first
export async function readKeep(K, id) {
  const s = (await rows(K, `SELECT * FROM snaps ${id ? 'WHERE id = ?' : 'ORDER BY done DESC, id DESC LIMIT 1'}`, ...(id ? [id] : [])))[0]; if (!s) return null; const out = { ...(id ? { [CERTAIN]: true } : {}), at: s.at, done: !!s.done, counts: JSON.parse(s.counts) }, erased = new Map((await rows(K, 'SELECT post, at FROM erased')).map(r => [r.post, r.at])), then = id => erased.get('@' + id) ?? -1, theirs = (id, at) => s.at <= then(id) && at <= then(id);      // then: until when everything of somebody was erased
  for (const t of Object.keys(SNAP)) if (!ARCHIVE[t]) { out[t] = []; for (const c of await rows(K, 'SELECT level, data FROM chunks WHERE snap = ? AND tbl = ? ORDER BY part', s.id, t)) for (const r of JSON.parse(c.data)) if (!erased.has(t === 'posts' ? r.id : r.post) && !(/^(votes|comments|ties|events)$/.test(t) && theirs(r.person, r.created ?? r.at))) { if (t === 'people' && s.at <= then(r.id)) r.name = r.find = r.bio = ''; if (t === 'reports' && theirs(r.person, r.at) || t === 'events' && theirs(r.sender, r.at)) r.text = ''; r[LEVEL] = c.level; out[t].push(r); } }
  if (!id) for (const r of await rows(K, 'SELECT level, data FROM young')) { const p = { ...JSON.parse(r.data), [LEVEL]: r.level }, i = out.posts.findIndex(x => x.id === p.id); if (i < 0) out.posts.push({ ...p, fresh: p.fresh || p.updated }); else if (p.updated > out.posts[i].updated) out.posts[i] = p; }
  for (const p of out.posts) if (erased.has(p.parent)) p.parent_title = p.parent_name = ''; for (const r of out.diary) if (erased.has(r.target)) r.note = '';        // what SWEEP does, for the chunks it hasn't come to yet
  // people who were erased after this copy was begun: its diary doesn't know of it, and without these lines the cleaning of the older copies would end when the site wakes up with this one
  for (const [id, at] of erased) if (id[0] === '@' && s.at <= at) out.diary.push({ who: '', what: 'erase', target: id, note: '', at });
  const alive = new Set(out.posts.map(p => p.id));
  // the last one counts: for a certain day the last picture it had, not what was put in its place later
  for (const t of Object.keys(ARCHIVE)) { const l = new Map(); for (const r of await rows(K, `SELECT post, n, level, data FROM archive WHERE tbl = ? AND (gone = 0 OR gone > ? AND born <= ?) ORDER BY ${id && t === 'posters' ? `at <= ${s.at}, ` : ''}at, rowid`, t, s.id, s.id)) if (alive.has(r.post)) l.set(t === 'versions' ? r.post + ' ' + r.n : r.post, { ...JSON.parse(r.data), kept: t === 'versions' ? 1 : r.n, [LEVEL]: r.level }); out[t] = [...l.values()]; }
  return out;
}
