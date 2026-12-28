// SPDX-License-Identifier: MIT
// What a third look has found, on 2026-12-28, one test each: homes in programs, erasing and coming back, names of cars, and what a key, a crowd or a slip can do.
import { mock, test } from 'node:test';
import assert from 'node:assert/strict';
import { copyFileSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { carFile, program, screen, world } from './help.mjs';
import { readKeep } from '../server/keep.mjs';
import { leaks } from '../server/look.mjs';
import { oneMake, showCar } from '../public/tags.js';
import { fill } from '../tools/restore.mjs';
const DAY = 864e5, HOUR = 36e5, eq = assert.equal, ok = assert.ok, same = assert.deepEqual;
const open = async (o = {}) => { const w = world(o.file ? { file: o.file } : {}), boss = await w.boss(); await boss.put('/api/admin/settings', { guard: 'off', ...o.set }); return [w, boss]; };
const posted = async (b, o = {}, what = 'screens') => { const r = await b.post('/api/' + what, what === 'wishes' ? o : screen(o)); eq(r.status, 201, r.text); return r.json; };
const act = (boss, id, o) => boss.post('/api/admin/posts/' + id, o), person = async (boss, id, o) => { const r = await boss.post('/api/admin/people/' + id, o); eq(r.status, 200, r.text); return r.json; }, queue = async boss => (await boss.get('/api/admin/queue')).json, news = async b => (await b.get('/api/me/notices')).json.notices;
const eraseAll = async (boss, id) => { let r; do r = await person(boss, id, { do: 'erase', more: !!r }); while (r.left); };
const timed = async f => { mock.timers.enable({ apis: ['Date'], now: Date.UTC(2027, 0, 1, 6) }); try { await f({ go: ms => mock.timers.tick(ms), days: async (w, n) => { for (const end = Date.now() + n * DAY; Date.now() < end;) { await w.clock(); mock.timers.tick(6e5); } } }); } finally { mock.timers.reset(); } };
const back = async (w, v = world()) => { fill(v.env.DB.raw, await readKeep(w.env.KEEP)); return v; }, inCopies = (w, text) => w.env.KEEP.raw.prepare('SELECT COUNT(DISTINCT snap) AS n FROM chunks WHERE instr(data, ?)').get(text).n;
// a file that can be put back, as Cloudflare's time travel does it with the first database
const files = async f => { const dir = mkdtempSync(join(tmpdir(), 'third-')), l = []; try { await f({ file: join(dir, 'a.sqlite'), note: w => { l.push(w); w.env.DB.raw.exec('PRAGMA wal_checkpoint(TRUNCATE)'); copyFileSync(join(dir, 'a.sqlite'), join(dir, 'b.sqlite')); }, travel: w => { const v = world({ file: join(dir, 'b.sqlite') }); v.env.KEEP = w.env.KEEP; l.push(v); return v; } }); } finally { for (const w of new Set(l)) w.env.DB.raw.close(); rmSync(dir, { recursive: true, force: true }); } };

// ---- what looks private ----
test('the position of a home is asked about whatever a program calls it, and words that only sound like it are not', () => {
  for (const n of 'HOME_LAT HOME_LATITUDE home_lat home_latitude homeLat homeLatitude HomeLat homelat HOMELAT myHomeLat homeGpsLat MY_HOME_GPS_LAT latHome lat_home LATITUDE_HOME HOUSE_LAT houseLat house_latitude HOME_LNG homeLng home_longitude WORK_LAT officeLat dest_latitude lat latitude LAT0 lat_1 p1Lat zielLatitude HOME_X homeY'.split(' ')) ok(leaks({ code: `const ${n} = 52.52001;` }).length, n);
  for (const n of 'flat latency platform relation blatt longSide plateau slat homeWidth lateral'.split(' ')) same(leaks({ code: `const ${n} = 0.125;` }), [], n);
});
test('Japanese addresses are found with 番地, with a gap and without; towns on a journey are none', () => {
  for (const t of ['茨城県水戸市内原1-1-1', '茨城県水戸市内原 1-1-1', '茨城県水戸市大字平須町字原山12番地', '東京都千代田区丸の内一丁目9番1号', '東京都西多摩郡奥多摩町氷川215番地6', '大阪府大阪市北区中之島1丁目3番20号', '北海道札幌市中央区北1条西2丁目', '長野県北佐久郡軽井沢町長倉2381番地の1', '群馬県高崎市新町3017', '千葉県船橋市本町1-2-3 101号室', '水戸市内原10番地', '前橋市旭1-1-5', '310-8686 水戸市内原']) ok(leaks({ about: t }).length, t);
  for (const t of ['長野県松本市を朝5時に出て、石川県金沢市に13時に着きました', '長野県松本市の朝は-5℃でした', '宮城県仙台市を朝6:30に出ました', '福島県郡山市の国道4号を走っているとき用', '北海道旭川市は-20℃で航続が半分です', '神奈川県横浜市の急速充電器2基を使いました', '岩手県盛岡市で残量30％になったら色が変わります', '東京都内の渋滞で2時間、残量40%', '埼玉県さいたま市の県道2号を通る', '石川県金沢市で90kWの充電器', '時速60で2000回転']) same(leaks({ about: t }), [], t);
});
test('whoever said "it is fine" can take the post out of the lists again; a wish and a remark go on with one yes', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), HOME = '水戸市内原1-1-1', s = await posted(a, { about: HOME + ' の家から', sure: true }), at = '/api/screens/' + s.id, state = () => w.sql('SELECT state, waved FROM posts WHERE id = ?', s.id)[0], was = state().waved; ok(was);
  eq((await a.put(at, { state: 'link', updated: (await a.get(at)).json.updated })).status, 200); same({ ...state() }, { state: 'link', waved: was }, 'operators still see what was sent all the same'); eq((await a.put(at, { about: HOME + ' の近く' })).status, 422, 'other words are asked about');
  eq((await a.post('/api/wishes', { title: HOME + ' までの距離' })).status, 422); const k = await posted(a, { title: HOME + ' までの距離', sure: true }, 'wishes'); eq((await a.put('/api/wishes/' + k.id, { state: 'link' })).status, 200);
  const c = (await a.post('/api/cars', { code: carFile(), title: '車', maker: 'ホンダ', model: 'N-BOX JF3' })).json, b = await new w.Browser().named('い'), say = o => b.post(`/api/cars/${c.id}/comments`, { text: HOME + ' で動いた', tone: 'works', ...o }); eq((await say()).status, 422); eq((await say({ sure: true })).status, 201); eq((await queue(boss)).said[0].found.length, 1);
});
test('a private step leaves the workbench with clean=1 also when that comes later, with the same file; until then the answer says where it stands', async () => {
  const [w] = await open(), b = (await w.call('POST', '/api/benches', { body: { code: program('ctx.fillText("090-1234-5678", 9, 9);') } })).json, good = program(), put = async q => (await w.call('PUT', `/b/${b.id}.js?${q}`, { body: good, raw: true })).json, steps = () => w.sql('SELECT n FROM steps ORDER BY n').map(r => r.n);
  ok(/step 1\./.test((await put('base=1')).earlier)); same(steps(), [1, 2]); const r = await put('base=2&clean=1'); eq(r.same, true); eq(r.earlier, undefined); same(steps(), [2]);
});
test('a name that is a telephone number is asked about at every door', async () => {
  const [w] = await open(), a = new w.Browser(); eq((await a.put('/api/me', { name: '090-1234-5678', agree: true })).json.code, 'private'); const k = name => w.call('POST', '/api/key', { body: { name, agree: true }, ip: '10.9.9.9' }); eq((await k('090-1234-5678')).json.code, 'private'); eq((await k('さくら')).status, 201);
});

// ---- erased for good, and a way back ----
test('hearts from before a mistaken erasure that join the account afterwards are there after a way back', () => timed(async ({ days, go }) => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), x = await new w.Browser().named('まちがえられた人'), l = []; for (let i = 0; i < 5; i++) l.push((await posted(a, { title: 'え' + i })).id); const phone = new w.Browser(); for (const id of l) await phone.post(`/api/screens/${id}/like`); await days(w, 1);
  await person(boss, x.id, { do: 'block' }); go(6e4); await eraseAll(boss, x.id); go(6e4); await person(boss, x.id, { do: 'unblock' }); await days(w, 2); eq((await phone.post('/api/login', { code: (await x.post('/api/me/link')).json.url.split('#')[1] })).status, 200); await days(w, 1.2);
  const likes = v => v.sql('SELECT SUM(likes) AS n FROM posts')[0].n; eq(likes(w), 5); eq(likes(await back(w)), 5);
}));
test('the old copies go on being cleaned when the site comes back from one of them in the middle of it', () => timed(async ({ days, go }) => {
  const [w, boss] = await open(), K = w.env.KEEP.raw, text = '田中さんの家は坂の上の青い屋根', a = await new w.Browser().named('さくら'), x = await new w.Browser().named('ばらす人'), s = await posted(a); await x.post(`/api/screens/${s.id}/comments`, { text });
  for (let d = 0; d < 6; d++) { await days(w, 1); const id = K.prepare('SELECT MAX(id) AS id FROM snaps').get().id; for (let i = 100; i < 160; i++) K.prepare("INSERT OR IGNORE INTO chunks (snap, tbl, part, data) VALUES (?, 'events', ?, '[]')").run(id, i); } await days(w, .2);
  await person(boss, x.id, { do: 'block' }); go(6e4); await eraseAll(boss, x.id); for (let i = 0; i < 3; i++) { await w.clock(); go(6e5); } const left = inCopies(w, text); ok(left > 1, `it is in the middle of it: ${left}`); const v = await back(w); v.env.KEEP = w.env.KEEP; eq(v.sql('SELECT COUNT(*) AS n FROM comments')[0].n, 0); await days(v, 2); eq(inCopies(v, text), 0);
}));
test('time travel to before everything of somebody was erased: posts lie in the trash, comments are held, and operators see both', () => timed(({ days, go }) => files(async ({ file, note, travel }) => {
  const [w, boss] = await open({ file }), a = await new w.Browser().named('さくら'), x = await new w.Browser().named('ばらす人'), s = await posted(a), own = await posted(x, { title: 'ばらす画面' }), text = '田中さんは駅で待っています'; await x.post(`/api/screens/${s.id}/comments`, { text }); await boss.post('/api/admin/seen', { comments: w.sql('SELECT id FROM comments').map(c => c.id) }); await days(w, 1); note(w); go(HOUR);
  await person(boss, x.id, { do: 'block' }); await eraseAll(boss, x.id); await days(w, .1); const v = travel(w); await days(v, .1); const b = new v.Browser(); b.cookie = boss.cookie; same((await new v.Browser().get(`/api/screens/${s.id}/comments`)).json.comments, []); const q = await queue(b); ok(q.trash.some(p => p.id === own.id)); ok(q.comments.some(c => c.text === text)); ok(q.names.some(p => p.name === 'ばらす人'));
})));
test('the trash is kept for a week after time travel, also in a quiet gallery whose copies can’t see it, and when an operator tidies up first', () => timed(({ days, go }) => files(async ({ file, note, travel }) => {
  const [w] = await open({ file }), a = await new w.Browser().named('さくら'), s = await posted(a), n = await posted(a); await days(w, 1); await a.del('/api/screens/' + s.id); go(1000); await days(w, 29.1); note(w); go(3e5); eq((await a.post(`/api/screens/${s.id}/back`)).status, 200); await days(w, .4); await a.del('/api/screens/' + n.id);
  const v = travel(w), state = id => v.sql('SELECT state FROM posts WHERE id = ?', id)[0]?.state; eq(state(s.id), 'gone'); await days(v, 6.9); eq(state(s.id), 'gone', 'a week in which its maker can take it out once more'); await days(v, .3); eq(state(s.id), undefined, 'then it goes');
  eq(state(n.id), 'open', 'this one was thrown away later'); const y = new v.Browser(); y.cookie = a.cookie; await y.del('/api/screens/' + n.id); for (let d = 0; d < 80 && state(n.id); d++) { await v.clock(); go(DAY / 2); await v.clock(); go(DAY / 2); } eq(state(n.id), undefined, 'a computer that is off every night empties its trash, too');
})));
test('an operator who tidies up right after time travel doesn’t empty the trash', () => timed(({ days, go }) => files(async ({ file, note, travel }) => {
  const [w, boss] = await open({ file }), a = await new w.Browser().named('さくら'), s = await posted(a); await days(w, 1); await a.del('/api/screens/' + s.id); await days(w, 27); note(w); await days(w, 1); await a.post(`/api/screens/${s.id}/back`); await days(w, 3); const v = travel(w), b = new v.Browser(); b.cookie = boss.cookie; eq((await b.post('/api/admin/tidy', {})).status, 200); eq(v.sql('SELECT state FROM posts')[0].state, 'gone');
})));
test('everything of a person: also what they wrote with "it doesn’t work", for the maker, for operators and in the copies; what others wrote stays', () => timed(async ({ days }) => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), x = await new w.Browser().named('いやがらせ'), y = await new w.Browser().named('しんせつ'), L = ['ごみ画面。田中、駅で待つ', 'ごみ画面。\n\n田中、駅で待つ', 'ごみ画面。　田中'], l = []; for (const text of L) { const s = await posted(a); l.push(s); eq((await x.post(`/api/screens/${s.id}/report`, { why: 'broken', text })).status, 200); }
  const good = await posted(a); await y.post(`/api/screens/${good.id}/report`, { why: 'broken', text: '真っ黒です' }); await days(w, 2); ok(inCopies(w, 'ごみ画面') > 1); ok(!JSON.stringify(await news(a)).includes(x.id), 'the maker doesn’t learn who it was');
  await person(boss, x.id, { do: 'block' }); await eraseAll(boss, x.id); same((await news(a)).filter(n => n.what === 'broken').map(n => n.text).sort(), ['', '', '', '真っ黒です']); eq((await back(w)).sql("SELECT COUNT(*) AS n FROM events WHERE text LIKE 'ごみ画面%'")[0].n, 0, 'at once after a way back'); await days(w, 1); eq(inCopies(w, 'ごみ画面'), 0); ok(inCopies(w, '真っ黒です') > 1);
  const v = await back(w); same(v.sql("SELECT text FROM events WHERE kind = 'broken' AND text <> ''").map(r => r.text), ['真っ黒です']); same(v.sql("SELECT text FROM reports WHERE text <> ''").map(r => r.text), ['真っ黒です']);
}));
test('what was erased for good waits for a look when it comes back: a car file, too, and a program whose blocked maker has deleted the account', async () => {
  const [w, boss] = await open(), b = await new w.Browser().named('Bob'), car = { code: carFile({ id: 'honda-two' }), title: '車', maker: 'ホンダ', model: 'フィット' }, c = (await b.post('/api/cars', car)).json; await act(boss, c.id, { do: 'delete' }); eq((await act(boss, c.id, { do: 'erase' })).status, 200); eq((await b.post('/api/cars', car)).json.state, 'wait');
  const y = await new w.Browser().named('せんでん'), code = program('// ad'); await posted(y, { title: 'かって', code }); await person(boss, y.id, { do: 'block' }); eq((await y.del('/api/me', { sure: true })).status, 200); eq((await posted(await new w.Browser().named('べつの人'), { title: 'かって', code })).state, 'wait');
});

// ---- operators, and what people are told ----
test('operators see everything that was made from a post before it goes for good, whoever made it, and links that lead there', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), b = await new w.Browser().named('Bob'), s = await posted(a); await posted(a, { parent: s.id }); for (let i = 0; i < 3; i++) await posted(b, { parent: s.id }); await act(boss, s.id, { do: 'delete' }); eq((await queue(boss)).trash.find(p => p.id === s.id).kids, 4); eq((await boss.get('/api/admin/people/' + a.id)).json.kids, 3, 'of a whole person: what others made stays');
  const c = (await a.post('/api/cars', { code: carFile(), title: '車', maker: 'ホンダ', model: 'N-BOX JF3' })).json, k = await posted(a, { title: '花火' }, 'wishes'), t = await posted(a, { title: '山田花子の家まで' }); for (const [p, x] of [['cars', c], ['wishes', k], ['screens', t]]) await b.post(`/api/${p}/${x.id}/comments`, { text: 'こんにちは ' + p });
  const said = (await queue(boss)).said; same(said.map(x => x.url), ['/c/' + c.id, '/w/' + k.id, '/s/' + t.id]); for (const x of said) await boss.post('/api/admin/comments/' + x.id, { do: 'delete' }); const heard = async () => (await news(b)).filter(n => n.what === 'said').map(n => [n.url, n.text]); same(new Set((await heard()).map(String)), new Set([['/c/' + c.id, '車'], ['/w/' + k.id, '花火'], ['/s/' + t.id, '山田花子の家まで']].map(String)));
  await act(boss, t.id, { do: 'hold' }); ok(!JSON.stringify(await news(b)).includes('山田花子'), 'the title of something that was taken down stands nowhere');
});
test('a comment an operator deletes beside the comment is told and noted, as on the operators’ page', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), b = await new w.Browser().named('Bob'), s = await posted(a), say = async t => (await b.post(`/api/screens/${s.id}/comments`, { text: t })).json.id, noted = async () => (await boss.get('/api/admin/diary')).json.diary.filter(d => d.what === 'comment.delete').length; const one = await say('ひとつめ'), two = await say('ふたつめ'), own = await say('みっつめ');
  eq((await boss.del('/api/comments/' + one)).status, 200); eq((await news(b)).filter(n => n.what === 'said').length, 1); eq(await noted(), 1); eq((await a.del('/api/comments/' + two)).status, 200); eq((await b.del('/api/comments/' + own)).status, 200); eq((await news(b)).filter(n => n.what === 'said').length, 1, 'its writer and the maker of the post do it without that'); eq(await noted(), 1);
});
test('a key made for an assistant doesn’t end the paper code in its owner’s drawer', async () => {
  const [w] = await open(), a = await new w.Browser().named('Anna'), paper = (await a.post('/api/me/keys', { kind: 'paper' })).json.key, M = w.muse((await a.post('/api/me/keys', { kind: 'muse' })).json.key); eq((await M.go('POST', '/api/me/keys', { kind: 'paper' })).json.code, 'in_person'); eq((await new w.Browser().post('/api/login', { code: paper })).status, 200);
});
test('the hundred visitors of an exhibition behind one address all get their name; one person can’t change theirs all day', () => timed(async ({ go }) => {
  const [w] = await open(); let n = 0; for (let i = 0; i < 100; i++) { const r = await new w.Browser('198.51.100.9').put('/api/me', { name: 'ひと' + i, agree: true }); n += r.status === 200; go(HOUR / 25); } eq(n, 100); const v = await new w.Browser('198.51.100.10').named('ひと'); n = 0; for (let i = 0; i < 60; i++) { n += (await v.put('/api/me', { name: 'な' + i })).status === 200; go(6e5); } ok(n <= 20, `${n} names`);
}));
test('text of invisible joiners is no text; at the end of a Malayalam word they stay', async () => {
  const [w] = await open(), Z = '‍‌', M = 'അവന്‍', a = await new w.Browser().named('അവൻ'), s = await posted(a, { title: M }); eq((await a.get('/api/screens/' + s.id)).json.title, M); for (const [p, o] of [['screens', screen({ title: Z })], ['wishes', { title: ` ${Z} ` }], [`screens/${s.id}/comments`, { text: `${Z}\n${Z}` }]]) eq((await a.post('/api/' + p, o)).status, 400, p); eq((await a.post('/api/screens', screen({ title: '👨‍👩‍👧' }))).status, 201);
});

// ---- cars ----
test('a car is found by the make it was posted with, and is called by one name', async () => {
  const [w] = await open(), a = await new w.Browser().named('Jan'), v = new w.Browser(); for (const [maker, model, id, words, now] of [['VW', 'ID.3', 'volkswagen-id3', 'Volkswagen ID.3 (2020)', 'フォルクスワーゲン'], ['Chevy', 'Bolt', 'chevrolet-bolt', 'Chevrolet Bolt (2019)', 'シボレー'], ['ヒュンダイ', 'アイオニック5', 'hyundai-ioniq5', 'Hyundai Ioniq 5 (2022)', 'ヒョンデ'], ['三菱自動車', 'アウトランダー', 'mitsubishi-outlander', 'Mitsubishi Outlander (2021)', '三菱'], ['ニッサン', 'サクラ', 'nissan-sakura', 'Nissan Sakura (2022)', '日産']]) {
    const c = (await a.post('/api/cars', { code: carFile({ id, words }), title: 'It works', maker, model })).json; eq(w.sql('SELECT maker FROM posts WHERE id = ?', c.id)[0].maker, now); for (const q of [maker, `${maker} ${model}`, now]) ok((await v.get('/api/cars?q=' + encodeURIComponent(q))).json.cars.some(x => x.id === c.id), q); }
  for (const [maker, model, name, is] of [['VW', 'ゴルフ', 'VW Golf 7', 'Volkswagen Golf 7'], ['Range Rover', 'イヴォーク', 'Range Rover Evoque', 'Range Rover Evoque'], ['ランドローバー', 'ディフェンダー', 'Land Rover Defender', 'Land Rover Defender'], ['日産', 'リーフ', 'Nissan Leaf ZE1', 'Nissan Leaf ZE1'], ['日産', 'リーフ', 'Leaf ZE1', 'Nissan Leaf ZE1'], ['メルセデス・ベンツ', 'Aクラス', 'Mercedes-Benz A 180', 'Mercedes-Benz A 180']]) eq(showCar(oneMake(maker), { model, name }, 'en').join(' '), is);
});
