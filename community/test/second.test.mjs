// SPDX-License-Identifier: MIT
// What a second look at the repairs has found, on 2026-12-28, one test each: what is stored, copied and brought back, what operators see and can do, and what people are told.
import { mock, test } from 'node:test';
import assert from 'node:assert/strict';
import { copyFileSync, cpSync, mkdtempSync, readdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { DOT, carFile, meter, program, screen, world } from './help.mjs';
import { readKeep } from '../server/keep.mjs';
import { leaks } from '../server/look.mjs';
import { MIGRATIONS, migrate } from '../server/dev.mjs';
import { fill } from '../tools/restore.mjs';
const DAY = 864e5, eq = assert.equal, ok = assert.ok, same = assert.deepEqual;
const open = async (o = {}) => { const w = world(o.file ? { file: o.file } : {}), boss = await w.boss(); await boss.put('/api/admin/settings', { guard: 'off', ...o.set }); return [w, boss]; };
const posted = async (b, o = {}, what = 'screens') => { const r = await b.post('/api/' + what, screen(o)); eq(r.status, 201, r.text); return r.json; };
const act = (boss, id, o) => boss.post('/api/admin/posts/' + id, o), person = (boss, id, o) => boss.post('/api/admin/people/' + id, o), queue = async boss => (await boss.get('/api/admin/queue')).json;
// time that goes on by itself: a clock every ten minutes
const timed = async f => { mock.timers.enable({ apis: ['Date'], now: Date.UTC(2027, 0, 1, 6) }); try { await f({ go: ms => mock.timers.tick(ms), days: async (w, n) => { for (const end = Date.now() + n * DAY; Date.now() < end;) { await w.clock(); mock.timers.tick(6e5); } } }); } finally { mock.timers.reset(); } };
const back = async w => { const v = world(); fill(v.env.DB.raw, await readKeep(w.env.KEEP)); return v; }, inCopies = (w, text) => w.env.KEEP.raw.prepare('SELECT COUNT(*) AS n FROM chunks WHERE instr(data, ?)').get(text).n;

// ---- what is stored, and what it costs ----
test('a picture takes the place of the one before: an assistant at work all day still sees what it did, and is told the truth when there is none', async () => {
  const [w] = await open(), home = new w.Browser('198.51.100.20'), big = 'data:image/png;base64,iVBORw0KGgo' + 'A'.repeat(6e4), b = (await w.call('POST', '/api/benches', { body: { code: program() } })).json, saw = () => home.post(`/api/benches/${b.id}/saw`, { n: 1, picture: big });
  let taken = 0; for (let i = 0; i < 300; i++) taken += (await saw()).json.picture !== false; eq(taken, 300); ok((await w.call('GET', `/api/benches/${b.id}/now?wait=0`)).json.picture);
  w.env.DB.raw.exec('DELETE FROM shots'); const now = (await w.call('GET', `/api/benches/${b.id}/now?wait=0`)).json; eq(now.picture, null); ok(/no picture of it/.test(now.note)); ok(/no picture of it/.test((await w.call('GET', `/b/${b.id}.png`)).text)); ok(/no picture of it/.test((await w.call('GET', `/b/${b.id}.js`)).text));
});
test('a late page of a search, and picks among the words, read as little as the first page', async () => {
  const [w, boss] = await open(); for (let i = 0; i < 160; i++) await posted(boss, { title: 'ねこの画面 ' + i }); for (let i = 0; i < 6; i++) await w.clock(); w.sql('SELECT id FROM posts LIMIT 3').forEach(r => w.env.DB.raw.exec(`UPDATE posts SET picked = 5 WHERE id = '${r.id}'`));
  const k = meter(w), cost = async p => { const was = k.read, r = await w.call('GET', p); eq(r.status, 200, p); return [k.read - was, r.json]; }, q = '/api/screens?q=' + encodeURIComponent('ねこ'); let [first, page] = await cost(q), last = 0, n = page.screens.length; while (page.next !== undefined) { [last, page] = await cost(`${q}&from=${page.next}`); n += page.screens.length; } eq(n, 160); ok(last < first * 1.3 + 40, `${first} rows for the first page, ${last} for the last`);
  for (const p of [q + '&picked=1', '/api/screens?sort=random&picked=1']) { const [n, r] = await cost(p); ok(n < 90, `${p}: ${n} rows`); eq(r.screens.length, 3); }
});
test('whoever opens a page gets a page, also when their address has asked too much', async () => {
  const [w] = await open(); w.env.READS = { limit: async () => ({ success: false }) }; const get = (p, accept) => w.call('GET', p, { headers: { accept, 'accept-language': 'en' } });
  const a = await get('/s/1', 'text/html,*/*'); eq(a.status, 429); ok(/^text\/html/.test(a.headers.get('content-type')) && a.text.includes('Please wait a little')); eq((await get('/api/site', '*/*')).json.code, 'too_fast');
});

// ---- copies ----
test('"copy now" makes a copy of now, also while something erased is being cleaned out of the old ones', () => timed(async ({ days, go }) => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), l = []; for (let d = 0; d < 4; d++) { l.push(await posted(a, { title: 'え' + d })); await days(w, 1); }
  // older copies in many pieces, so that cleaning them takes a while
  const K = w.env.KEEP.raw, s = K.prepare('SELECT MIN(id) AS id FROM snaps').get().id; for (let i = 100; i < 300; i++) K.prepare("INSERT INTO chunks (snap, tbl, part, data) VALUES (?, 'events', ?, '[]')").run(s, i); K.exec("UPDATE chunks SET part = part WHERE 1");
  await act(boss, l[0].id, { do: 'delete' }); await act(boss, l[0].id, { do: 'erase' }); go(12e4); const t = Date.now(); await a.post(`/api/screens/${l[1].id}/comments`, { text: 'きょうのひとこと' });
  let r, n = 0; do r = (await boss.post('/api/admin/snaps')).json; while (!r.done && ++n < 60); ok(r.done && r.at >= t, `a copy of ${new Date(r.at).toISOString()}`); eq((await back(w)).sql("SELECT COUNT(*) AS n FROM comments WHERE text = 'きょうのひとこと'")[0].n, 1);
}));
test('everything of a person means everything, out of the copies, too; and what they write after a mistake was undone is theirs again', () => timed(async ({ days, go }) => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), x = await new w.Browser().named('ひみつの人'), s = await posted(a, { title: 'いい画面' }), kid = await posted(x, { title: 'わるい絵' }), own = await posted(a, { title: '作り替え', parent: kid.id }), words = '田中さんの家は坂の上の青い屋根';
  await x.post(`/api/screens/${s.id}/comments`, { text: words }); await x.post(`/api/screens/${s.id}/like`); await days(w, 3); ok(inCopies(w, words) > 0 && inCopies(w, 'ひみつの人') > 0);
  await person(boss, x.id, { do: 'block' }); go(1000); let r; do r = (await person(boss, x.id, { do: 'erase', more: !!r })).json; while (r.left); await days(w, 2); for (const t of [words, 'ひみつの人', 'わるい絵']) eq(inCopies(w, t), 0, t); eq(w.sql('SELECT name FROM people WHERE id = ?', x.id)[0].name, '名無し' + x.id.slice(0, 3)); eq((await a.get('/api/screens/' + own.id)).json.parent, undefined);
  let v = await back(w); eq(v.sql('SELECT COUNT(*) AS n FROM comments')[0].n, 0); eq(v.sql('SELECT likes FROM posts WHERE id = ?', s.id)[0].likes, 0); eq(v.sql('SELECT blocked FROM people WHERE id = ?', x.id)[0].blocked, 1);
  await person(boss, x.id, { do: 'unblock' }); await x.put('/api/me', { name: 'もどった人' }); await x.post(`/api/screens/${s.id}/comments`, { text: 'ごめんなさい' }); await x.post(`/api/screens/${s.id}/like`); await days(w, 1.2); v = await back(w); eq(v.sql('SELECT text FROM comments')[0]?.text, 'ごめんなさい'); eq(v.sql('SELECT likes FROM posts WHERE id = ?', s.id)[0].likes, 1); eq(v.sql('SELECT name FROM people WHERE id = ?', x.id)[0].name, 'もどった人');
}));
test('a trash that comes back with an older database isn’t emptied at once: its maker has a week to take out again what they had taken out', () => timed(async ({ days }) => {
  const dir = mkdtempSync(join(tmpdir(), 'trash-')); try {
    const [w] = await open({ file: join(dir, 'a.sqlite') }), a = await new w.Browser().named('さくら'), s = await posted(a); await days(w, 1); await a.del('/api/screens/' + s.id); await days(w, 27); w.env.DB.raw.exec('PRAGMA wal_checkpoint(TRUNCATE)'); copyFileSync(join(dir, 'a.sqlite'), join(dir, 'b.sqlite')); await days(w, 1); eq((await a.post(`/api/screens/${s.id}/back`)).status, 200); await days(w, 3);
    const v = world({ file: join(dir, 'b.sqlite') }); v.env.KEEP = w.env.KEEP; await days(v, 6); const x = new v.Browser(); x.cookie = a.cookie; eq((await x.post(`/api/screens/${s.id}/back`)).json.state, 'open', 'thrown away more than thirty days ago, as this database knows it'); w.env.DB.raw.close(); v.env.DB.raw.close();
  } finally { rmSync(dir, { recursive: true, force: true }); }
}));
test('somebody is blocked and somebody else is freed while the daily copy is made: after a way back both are what they are', () => timed(async ({ days, go }) => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), bad = await new w.Browser().named('せんでん'), good = await new w.Browser().named('まちがい'), s = await posted(a, { title: 'さくらの画面' }); await posted(bad, { title: 'せんでん' }); await posted(good, { title: 'いい画面' }); await good.post(`/api/screens/${s.id}/like`); await good.post(`/api/screens/${s.id}/comments`, { text: 'すてき' }); await person(boss, good.id, { do: 'block' }); await days(w, 1);
  const K = w.env.KEEP.raw; for (let i = 0; i < 40; i++) { await w.clock(); go(6e5); const n = K.prepare('SELECT done, tbl FROM snaps ORDER BY id DESC LIMIT 1').get(); if (!n.done && /^(comments|ties|reports|events|diary|news|settings|people)$/.test(n.tbl)) break; } await person(boss, bad.id, { do: 'block' }); await person(boss, good.id, { do: 'unblock' }); for (let i = 0; i < 8; i++) { await w.clock(); go(6e5); }
  const v = await back(w); same((await new v.Browser().get('/api/screens?sort=new')).json.screens.map(x => x.title).sort(), ['いい画面', 'さくらの画面']); same({ ...v.sql('SELECT likes, comments FROM posts WHERE id = ?', s.id)[0] }, { likes: 1, comments: 1 });
}));
test('a question to the first database that fails once doesn’t make the copies forget which updates they have been through', () => timed(async ({ go }) => {
  const dir = mkdtempSync(join(tmpdir(), 'level-')); cpSync(MIGRATIONS, dir, { recursive: true }); rmSync(join(dir, 'released.json'), { force: true }); writeFileSync(join(dir, `${String(readdirSync(MIGRATIONS).filter(f => f.endsWith('.sql')).length + 1).padStart(4, '0')}_size.sql`), 'ALTER TABLE versions ADD COLUMN size INTEGER NOT NULL DEFAULT 0;\nUPDATE versions SET size = LENGTH(code);\n'); const say = console.error; console.error = () => {}; try {
    const [w, boss] = await open(); await w.clock(); const P = w.env.DB.prepare; let fail = false; w.env.DB.prepare = q => { const s = P(q); return { bind: (...a) => { const b = s.bind(...a); return { ...b, all: async () => { if (fail && /d1_migrations/.test(q)) { fail = false; throw new Error('D1_ERROR: Network connection lost.'); } return b.all(); } }; } }; };
    for (let i = 0; i < 4; i++) { await posted(boss, { title: 'え' + i }); go(6e5); fail = i === 1; await w.clock(); } w.env.DB.prepare = P; const v = world(); migrate(v.env.DB.raw, dir); fill(v.env.DB.raw, await readKeep(w.env.KEEP), dir); ok(v.sql('SELECT size, LENGTH(code) AS n FROM versions').every(r => r.size === r.n));
  } finally { console.error = say; rmSync(dir, { recursive: true, force: true }); }
}));

// ---- people ----
test('what somebody writes into "it doesn’t work" reaches the maker only when nothing private stands in it', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), l = []; for (let i = 0; i < 4; i++) l.push(await posted(a, { title: 'え' + i })); const say = ['真っ黒になります', '真っ黒。連絡は hanako@example.com へ', 'https://evil.example/login', 'call me: +81 90 1234 5678']; for (const [i, text] of say.entries()) eq((await new w.Browser('10.0.0.' + i).post(`/api/screens/${l[i].id}/report`, { why: 'broken', text })).status, 200);
  same((await a.get('/api/me/notices')).json.notices.filter(n => n.what === 'broken').map(n => n.text).sort(), ['', '', '', say[0]]); ok(JSON.stringify((await queue(boss)).reports).includes('hanako@example.com'), 'operators read all of it');
});
test('ordinary words about cars raise no question, addresses do; and the steps of a workbench go only when that was asked for', async () => {
  for (const t of ['N-BOX JF3 4WD', '05-03-2025', 'const longSide = 0.866;', '石川県金沢市まで 553 km', 'Bremsweg 40 m', 'M 22.0000 20.5000', '2017-2023', 'Eco Drive 1 Sport Drive 2', 'Reichweite 270 km, 12,5 kWh']) same(leaks({ about: t, code: '// ' + t }), [], t);
  for (const t of ['水戸市内原1-1-1', '世田谷区太子堂4-1-1', 'Hauptstr. 12a', '14 Rosewood Avenue', 'ZE1-012345', '06-12345678', '(11) 91234-5678', '090-1234-5678']) ok(leaks({ about: t }).length, t);
  const [w] = await open(), b = (await w.call('POST', '/api/benches', { body: { code: program('// 家は 水戸市内原1-1-1') } })).json, put = (n, q = '', code = program('// ' + n)) => w.call('PUT', `/b/${b.id}.js?base=${n}${q}`, { body: code }), steps = () => w.sql('SELECT COUNT(*) AS n FROM steps WHERE bench = ?', b.id)[0].n; ok(b.private?.length); await put(1); await put(2); eq(steps(), 3, 'nothing goes by itself'); await put(3, '&clean=1'); eq(steps(), 3); ok(!w.sql('SELECT code FROM steps').some(r => r.code.includes('内原')));
});
test('a name, a line about oneself, tags and the model of a car are looked through, too, and operators see what was sent all the same', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'); eq((await a.put('/api/me', { bio: '水戸市内原1-1-1 に住んでいます' })).json.code, 'private'); eq((await a.put('/api/me', { bio: '水戸市内原1-1-1 に住んでいます', sure: true })).status, 200); eq((await a.put('/api/me', { name: '090-1234-5678' })).json.code, 'private');
  eq((await a.post('/api/cars', { code: carFile(), title: '車', maker: 'ホンダ', model: 'N-BOX JF3-1234567' })).json.code, 'private'); const s = await posted(a, { code: program('\n// 14 Rosewood Avenue'), sure: true }), row = async () => (await queue(boss)).fresh.find(x => x.id === s.id).waved; same((await row()).map(x => [x[0], x[1] > 0]), [['address', true]], 'which kind and in which line');
  await a.put('/api/screens/' + s.id, { about: 'tel. 090-1234-5678', sure: true }); same((await row()).map(x => x[0]), ['address', 'phone'], 'what stands in the program is still known when only a word changes'); await a.put('/api/screens/' + s.id, { about: '', code: program('// clean') }); eq(await row(), undefined); eq((await new w.Browser().get('/api/screens/' + s.id)).json.waved, undefined, 'for operators only');
});
test('a corrected word keeps the translations, whatever the language is', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('João'), alt = { en: { title: 'How far to the charger', wish: 'Show the kilometres', about: 'For long drives' } }; for (const [lang, title, wish, about, now] of [['pt', 'Quanto falta para o carregador', 'Mostra os quilómetros', 'Para viagens longas', 'Para viagens'], ['ar', 'كم بقي', 'أظهر المسافة', 'للسفر', 'للسفر الطويل'], ['ru', 'Сколько осталось', 'Покажи километры', 'Для поездок', 'Для дальних']]) {
    const s = await posted(a, { title, wish, about, lang, alt }); await boss.put('/api/screens/' + s.id, { about: now }); const r = (await a.get('/api/screens/' + s.id)).json; eq(r.lang, lang); same(r.alt.en, { ...alt.en, about: '' }, 'only the translation of what has changed goes'); }
  const j = await posted(a, { title: '寝ている猫', wish: 'ねてて', about: '', alt }); await a.put('/api/screens/' + j.id, { title: 'A cat asleep', wish: 'Let it sleep', about: '' }); eq((await a.get('/api/screens/' + j.id)).json.lang, 'en', 'written anew in another script');
});
test('a remix names the maker of its original as they are called now, or nobody', () => timed(async ({ days }) => {
  const [w] = await open(), a = await new w.Browser().named('山田花子'), b = await new w.Browser().named('Bob'), s = await posted(a, { title: 'うちの猫' }), kid = await posted(b, { parent: s.id }), name = async () => (await b.get('/api/screens/' + kid.id)).json.parent?.name; eq(await name(), '山田花子'); await a.del('/api/screens/' + s.id); await days(w, 31); eq(w.sql('SELECT COUNT(*) AS n FROM posts')[0].n, 1); eq(await name(), '山田花子');
  await a.put('/api/me', { name: 'はな' }); eq(await name(), 'はな'); await days(w, 1.2); eq(inCopies(w, '"parent_name":"山田花子"'), 0); await a.del('/api/me', { sure: true }); eq(await name(), ''); eq((await b.get('/api/screens/' + kid.id)).json.parent.title, 'うちの猫');
}));
test('a key made for Muse can neither end an account nor shut its owner out, and an operator’s key changes no program', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('Anna'), key = (await a.post('/api/me/keys', { kind: 'muse' })).json.key, M = w.muse(key), s = await posted(a), ids = (await a.get('/api/me/keys')).json.keys; eq((await M.go('DELETE', '/api/me', { sure: true })).json.code, 'in_person'); eq((await M.go('DELETE', '/api/me/keys/' + ids.find(k => k.kind === 'web').id)).json.code, 'in_person'); eq((await M.go('PUT', '/api/screens/' + s.id, { wish: 'もっと大きく' })).status, 200, 'what it is for goes on'); eq((await a.get('/api/me')).json.me.name, 'Anna');
  const O = w.muse((await boss.post('/api/me/keys', { kind: 'muse' })).json.key); await act(boss, s.id, { do: 'seen' }); for (const o of [{ code: program('// other') }, { poster: DOT }]) eq((await O.go('PUT', '/api/screens/' + s.id, o)).json.code, 'by_hand'); eq((await O.go('PUT', '/api/screens/' + s.id, { wish: 'なおした言葉' })).status, 200); ok((await queue(boss)).fresh.some(x => x.id === s.id), 'words that Muse has changed are for the operator to see'); eq((await boss.put('/api/screens/' + s.id, { code: program('// by hand') })).status, 200);
});
test('operators see new comments, find everybody by name, and hear of a program they had erased when it comes back', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), s = await posted(a); for (const n of ['Élodie', 'Ольга', 'Łukasz', 'JÜRGEN', 'タヌキ']) await new w.Browser().named(n); for (const q of ['Élodie', 'élodie', 'ольга', 'łukasz', 'jürgen', 'たぬき']) eq((await boss.get('/api/admin/people?q=' + encodeURIComponent(q))).json.people.length, 1, q);
  await a.post(`/api/screens/${s.id}/comments`, { text: 'Hanako lives at 14 Rosewood Avenue', sure: true }); const [c] = (await queue(boss)).said; same([c.name, c.found], ['さくら', ['address']]); eq((await boss.post('/api/admin/seen', { comments: [c.id] })).json.comments, 1); eq((await queue(boss)).said.length, 0);
  await boss.post('/api/admin/comments/' + c.id, { do: 'delete' }); await person(boss, a.id, { do: 'rename' }); same((await a.get('/api/me/notices')).json.notices.map(n => n.what).sort(), ['named', 'said']); ok(!JSON.stringify((await a.get('/api/me/notices')).json).includes('Rosewood'));
  const b = await new w.Browser().named('べつの人'), code = program('// いたずら'), bad = await posted(b, { code }); await act(boss, bad.id, { do: 'delete' }); await act(boss, bad.id, { do: 'erase' }); await person(boss, b.id, { do: 'trust' }); eq((await posted(b, { code })).state, 'wait'); eq((await posted(b, { code: program('// べつ') })).state, 'open'); ok(!(await boss.get('/api/admin/diary')).json.diary.some(d => d.what === 'print'));
});
test('a flood of false reports about private data doesn’t hide the true one', async () => {
  const [w, boss] = await open(), l = []; for (let m = 0; m < 10; m++) { const a = await new w.Browser('10.1.0.' + m).named('ひと' + m); for (let i = 0; i < 8; i++) l.push(await posted(a, { title: `${m}-${i}` })); } let sent = 0; for (let i = 0; i < 70; i++) for (const ip of ['1', '2', '3']) sent += (await new w.Browser('10.9.9.' + ip).post(`/api/screens/${l[(i * 3 + +ip) % 79].id}/report`, { why: 'private', text: 'x' })).status === 200;
  ok(sent <= 30, `${sent} from three addresses without a name`); await (await new w.Browser('10.8.8.8').named('こまっている人')).post(`/api/screens/${l[79].id}/report`, { why: 'private', text: 'わたしの家です' }); ok((await queue(boss)).reports.some(g => g.target === l[79].id));
});
test('words from everywhere are kept as they were written, and a sign that nobody sees breaks no feed', async () => {
  const [w] = await open(), a = await new w.Browser().named('می‌خواهم'), t = 'می‌خواهم 👨‍👩‍👧 क्‍ष', s = await posted(a, { title: t, wish: t + '￿' }); eq((await a.get('/api/screens/' + s.id)).json.title, t); eq((await a.get('/api/me')).json.me.name, 'می‌خواهم'); ok(!/[￾￿]/.test((await w.call('GET', '/feed.xml')).text)); eq((await a.get('/api/screens?q=' + encodeURIComponent('میخواهم'))).json.screens.length, 1, 'found with and without the sign between the letters');
  for (const n of ['Badminton fan', 'Moderato', 'Radmina']) eq((await new w.Browser().put('/api/me', { name: n, agree: true })).status, 200, n); for (const n of ['a.d.m.i.n', 'Site Admin', 'the_operator', 'Moderator 2']) eq((await new w.Browser().put('/api/me', { name: n, agree: true })).json.code, 'name_taken', n);
});
