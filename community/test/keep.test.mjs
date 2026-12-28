// SPDX-License-Identifier: MIT
// What people gave us must never get lost: not by an update of the site, not by a slip, not with one database. These tests are the promise.
import { test, mock } from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { cpSync, existsSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { DatabaseSync } from 'node:sqlite';
import { MIGRATIONS, database, environment, migrate } from '../server/dev.mjs';
import { keepOn, readKeep } from '../server/keep.mjs';
import { asSql, fill } from '../tools/restore.mjs';
import { DOT, program, screen, world } from './help.mjs';
const eq = assert.equal, ok = assert.ok, DAY = 864e5, MINE = ['people', 'keys', 'passkeys', 'posts', 'versions', 'posters', 'votes', 'comments', 'ties', 'reports', 'events', 'news', 'settings'];
const all = db => Object.fromEntries(MINE.map(t => [t, db.prepare(`SELECT * FROM ${t}`).all().filter(r => !/^(kept_in|trash\.from)$/.test(r.name)).map(({ kept, ...r }) => JSON.stringify(r)).sort()]));      // kept, kept_in: which copies there are, no word of anybody's

// a small gallery with everything in it
const village = async () => {
  const w = world(), boss = await w.boss(); await boss.put('/api/admin/settings', { guard: 'off', words: 'x' }); const a = await new w.Browser().named('あき'), b = await new w.Browser().named('はる'), s = (await a.post('/api/screens', screen({ poster: DOT }))).json;
  for (let i = 0; i < 7; i++) await new w.Browser().post(`/api/screens/${s.id}/like`); await b.post(`/api/screens/${s.id}/like`); await b.post(`/api/screens/${s.id}/comments`, { text: 'すてき' }); await b.post('/api/screens', screen({ parent: s.id, title: '作り替え' })); await a.put('/api/screens/' + s.id, { code: program('// 2') }); await b.post(`/api/people/${a.id}/follow`); await b.post(`/api/screens/${s.id}/install`); await b.post('/api/me/keys', { kind: 'paper' }); return { w, boss, a, b, s };
};
const copyAll = async (env, now) => { let r; for (let i = 0; i < 200 && !(r = await keepOn(env, now, { now: true })).done; i++); ok(r.done); return r; };

test('the files that make the tables only ever add, and those that are out in the world are never touched again', () => {
  const files = readdirSync(MIGRATIONS).filter(f => f.endsWith('.sql')).sort(); files.forEach((f, i) => eq(+f.slice(0, 4), i + 1, 'numbered without gaps'));
  for (const f of files) { const sql = readFileSync(join(MIGRATIONS, f), 'utf8').replace(/--[^\n]*/g, ''), bare = sql.replace(/CREATE TRIGGER[\s\S]*?\bEND;/gi, ''); for (const bad of [/\bDROP\s+(TABLE|COLUMN)/i, /\bDELETE\s+FROM/i, /\bRENAME\b/i, /\bTRUNCATE\b/i, /\bREPLACE\s+INTO/i, /PRAGMA\s+writable_schema/i]) ok(!bad.test(bare), `${f}: ${bad}`); }
  const seal = join(MIGRATIONS, 'released.json'); if (existsSync(seal)) for (const [f, sum] of Object.entries(JSON.parse(readFileSync(seal, 'utf8')))) eq(createHash('sha256').update(readFileSync(join(MIGRATIONS, f))).digest('hex'), sum, `${f} is in use on the site and may not change. Add a new file instead`);
});
test('an update of the tables keeps every row: from each earlier state to the newest', async () => {
  const { w } = await village(), dir = mkdtempSync(join(tmpdir(), 'mig-')), last = readdirSync(MIGRATIONS).filter(f => f.endsWith('.sql')).length;
  try {
    for (let from = 1; from <= last; from++) {
      const file = join(dir, `v${from}.sqlite`), old = new DatabaseSync(file); migrate(old, MIGRATIONS, from); const cols = t => new Set(old.prepare(`PRAGMA table_info(${t})`).all().map(c => c.name));
      for (const t of MINE) { const have = cols(t); old.exec(`DELETE FROM ${t}`); for (const r of w.env.DB.raw.prepare(`SELECT * FROM ${t}`).all()) { const k = Object.keys(r).filter(c => have.has(c)); old.prepare(`INSERT INTO ${t} (${k.join(',')}) VALUES (${k.map(() => '?').join(',')})`).run(...k.map(c => r[c])); } }
      const before = MINE.map(t => old.prepare(`SELECT COUNT(*) AS n FROM ${t}`).get().n); const did = migrate(old); eq(did.length, last - from); eq(migrate(old).length, 0, 'a second time does nothing'); assert.deepEqual(MINE.map(t => old.prepare(`SELECT COUNT(*) AS n FROM ${t}`).get().n), before); eq(old.prepare('PRAGMA integrity_check').get().integrity_check, 'ok'); old.close();
    }
    // tomorrow's update: a new column and a new table, applied to a gallery in use
    const next = join(dir, 'migrations'); cpSync(MIGRATIONS, next, { recursive: true }); writeFileSync(join(next, `${String(last + 1).padStart(4, '0')}_more.sql`), "ALTER TABLE posts ADD COLUMN colour TEXT NOT NULL DEFAULT ''; CREATE TABLE badges (person TEXT PRIMARY KEY);"); const n = w.sql('SELECT id, likes, comments, installs FROM posts ORDER BY id'); eq(migrate(w.env.DB.raw, next).length, 1); assert.deepEqual(w.sql('SELECT id, likes, comments, installs FROM posts ORDER BY id'), n);
    writeFileSync(join(next, `${String(last + 2).padStart(4, '0')}_broken.sql`), 'ALTER TABLE posts ADD COLUMN x TEXT; THIS IS NOT SQL;'); assert.throws(() => migrate(w.env.DB.raw, next)); ok(!w.sql('PRAGMA table_info(posts)').some(c => c.name === 'x'), 'a broken update changes nothing at all');
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
test('the site is replaced by a new version of itself: same address, same people, same likes', async () => {
  const dir = mkdtempSync(join(tmpdir(), 'upd-')); try {
    const file = join(dir, 'g.sqlite'), keep = join(dir, 'k.sqlite'), one = world({ file, keep }), boss = await one.boss(), s = (await boss.post('/api/screens', screen())).json, a = new one.Browser(); await a.post(`/api/screens/${s.id}/like`); one.env.DB.raw.close();
    const two = world({ file, keep }), again = new two.Browser(a.ip); again.cookie = a.cookie; const r = (await again.get('/api/screens/' + s.id)).json; eq(r.likes, 1); eq(r.liked, true, 'the same browser is still the same person'); eq((await again.post(`/api/screens/${s.id}/like`)).json.likes, 1); two.env.DB.raw.close();
    // and with a new secret, too, as long as the old one is given as SECRET_OLD
    const three = world({ file, keep, secret: 'a new secret', old: 'only for this pc' }), third = new three.Browser(a.ip); third.cookie = a.cookie; eq((await third.get('/api/screens/' + s.id)).json.liked, true); three.env.DB.raw.close(); const four = world({ file, keep, secret: 'a new secret' }), fourth = new four.Browser(a.ip); fourth.cookie = a.cookie; eq((await fourth.get('/api/screens/' + s.id)).json.liked, true, 'the key has moved over'); four.env.DB.raw.close();
  } finally { rmSync(dir, { recursive: true, force: true }); }
});
test('everything is copied into a second database, and a copy becomes a whole gallery again', async () => {
  const { w, s } = await village(), r = await copyAll(w.env, Date.now()); eq(r.counts.votes, w.sql('SELECT COUNT(*) AS n FROM votes')[0].n); const copy = await readKeep(w.env.KEEP), fresh = database(':memory:'); fill(fresh.raw, copy); assert.deepEqual(all(fresh.raw), all(w.env.DB.raw), 'row by row the same');
  const env = environment(); fill(env.DB.raw, copy); eq(env.DB.raw.prepare('SELECT likes FROM posts WHERE id = ?').get(s.id).likes, 8, 'counts are not doubled by the counting triggers'); env.DB.raw.exec("DELETE FROM votes WHERE rowid = (SELECT MIN(rowid) FROM votes WHERE kind = 'like')"); eq(env.DB.raw.prepare('SELECT likes FROM posts WHERE id = ?').get(s.id).likes, 7, 'and they count again afterwards');
  // the way over wrangler: statements D1 takes (100 KB at most), also with big pictures and long programs
  const big = structuredClone(copy); big.posters[0].data = 'iVBORw0KGgo' + 'A'.repeat(230000); big.versions[0].code += '\n// ' + '長'.repeat(31000) + " it's"; const sql = asSql(big), third = database(':memory:'); ok(sql.every(s => Buffer.byteLength(s) < 100000)); for (const s of sql) third.raw.exec(s); eq(third.raw.prepare('SELECT data FROM posters').get().data, big.posters[0].data); ok(third.raw.prepare('SELECT code FROM versions').all().some(r => r.code === big.versions[0].code)); eq(third.raw.prepare('SELECT likes FROM posts WHERE id = ?').get(s.id).likes, 8); third.raw.exec("DELETE FROM votes WHERE rowid = (SELECT MIN(rowid) FROM votes WHERE kind = 'like')"); eq(third.raw.prepare('SELECT likes FROM posts WHERE id = ?').get(s.id).likes, 7);
  w.env.DB.raw.exec('DELETE FROM votes; DELETE FROM posts; DELETE FROM versions; DELETE FROM posters'); eq((await readKeep(w.env.KEEP)).posts.length, 2, 'an accident in the first database does not reach the copy');
});
test('copies are thinned out: two weeks daily, half a year weekly, the newest always', async () => {
  const { w } = await village(), start = Date.UTC(2027, 0, 1); for (let d = 0; d < 230; d++) await copyAll(w.env, start + d * DAY); const l = w.env.KEEP.raw.prepare('SELECT at FROM snaps WHERE done = 1 ORDER BY at DESC').all().map(r => (start + 229 * DAY - r.at) / DAY); ok(l.length >= 36 && l.length <= 44, String(l.length)); assert.deepEqual(l.slice(0, 14), [...Array(14).keys()]); ok(l.at(-1) > 170 && l.at(-1) <= 180, 'half a year at most, as the privacy page says: ' + l.at(-1)); ok(await readKeep(w.env.KEEP)); eq(w.env.KEEP.raw.prepare('SELECT COUNT(*) AS n FROM chunks WHERE snap NOT IN (SELECT id FROM snaps)').get().n, 0);
});
test('the clock copies once a day by itself, also when a day is missed or a copy was interrupted', async () => {
  const { w } = await village(); mock.timers.enable({ apis: ['Date'], now: Date.now() }); try { const done = () => w.env.KEEP.raw.prepare('SELECT COUNT(*) AS n FROM snaps WHERE done = 1').get().n; for (let i = 0; i < 20; i++) await w.clock(); eq(done(), 1); for (let i = 0; i < 5; i++) { mock.timers.tick(36e5); await w.clock(); } eq(done(), 1); mock.timers.tick(DAY); await w.clock(); for (let i = 0; i < 20; i++) await w.clock(); eq(done(), 2); } finally { mock.timers.reset(); }
});
test('thrown away is not lost: thirty days in the trash, with likes and comments', async () => {
  const { w, boss, a, b, s } = await village(); mock.timers.enable({ apis: ['Date'], now: Date.now() }); try {
    eq((await a.del('/api/screens/' + s.id)).json.days, 30); eq((await b.get('/api/screens/' + s.id)).status, 404); eq((await b.get('/api/screens')).json.screens.length, 1); eq((await a.get('/api/screens?mine=1')).json.screens.length, 0); eq((await a.get('/api/screens?mine=1&gone=1')).json.screens.length, 1); eq((await b.post(`/api/screens/${s.id}/back`)).status, 403); mock.timers.tick(29 * DAY); await w.clock();
    eq((await a.post(`/api/screens/${s.id}/back`)).status, 200); const r = (await b.get('/api/screens/' + s.id)).json; eq(r.likes, 8); eq(r.comments, 1); eq(r.version, 2); eq(r.no, 1);
    await boss.post('/api/admin/posts/' + s.id, { do: 'delete', note: '重複' }); eq((await boss.post('/api/admin/posts/' + s.id, { do: 'back' })).status, 200); eq((await b.get('/api/screens/' + s.id)).json.likes, 8); eq((await boss.post('/api/admin/posts/' + s.id, { do: 'erase' })).status, 400, 'only from the trash'); await a.del('/api/screens/' + s.id); mock.timers.tick(31 * DAY); await w.clock(); mock.timers.tick(8 * DAY); await w.clock(); eq((await a.get('/api/screens?mine=1&gone=1')).json.screens.length, 0); eq(w.sql('SELECT COUNT(*) AS n FROM versions WHERE post = ?', s.id)[0].n, 0);
  } finally { mock.timers.reset(); }
});
test('somebody leaves: what they gave to others stays, and their screens can stay without a name', async () => {
  const { w, a, b, s } = await village(); await b.del('/api/me', { sure: true, keep: true }); const l = (await a.get('/api/screens?sort=new')).json.screens; eq(l.length, 2); eq(l.find(x => x.title === '作り替え').by.name, ''); eq((await a.get('/api/screens/' + s.id)).json.likes, 8); eq((await b.get('/api/me')).json.me, null); eq(w.sql('SELECT COUNT(*) AS n FROM keys WHERE person = ?', b.id)[0].n, 0); await a.del('/api/me', { sure: true }); eq((await b.get('/api/screens')).json.screens.length, 1);
});
test('nothing is half done: when one step of a change fails, none of it happens', async () => {
  const { w, a } = await village(), before = JSON.stringify(all(w.env.DB.raw)); w.env.DB.raw.exec("CREATE TRIGGER fails BEFORE INSERT ON versions BEGIN SELECT RAISE(ABORT, 'no'); END"); const quiet = console.error; console.error = () => {}; eq((await a.post('/api/screens', screen())).status, 500); console.error = quiet; w.env.DB.raw.exec('DROP TRIGGER fails'); eq(JSON.stringify(all(w.env.DB.raw)), before);
});
