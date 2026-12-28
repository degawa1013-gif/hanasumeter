// SPDX-License-Identifier: MIT
// What somebody finds who makes screens with an assistant for a day, on 2026-12-28, one test each: a workbench and its post, what was said on the way, codes from paper, and what a chat puts around a program.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { DOT, carFile, program, screen, world } from './help.mjs';
import { legible, strip } from '../server/code.mjs';
const eq = assert.equal, ok = assert.ok, same = assert.deepEqual;
const open = async (o = {}) => { const w = world(o), boss = await w.boss(); await boss.put('/api/admin/settings', { guard: 'off' }); return [w, boss]; };
const bench = async (b, id) => (await b.get('/api/benches/' + id)).json, begun = async (b, o = {}) => (await b.post('/api/benches', { code: program(), title: 'もと', wish: 'はじめ', ...o })).json, sent = (w, b, o = {}, q = '') => w.call('PUT', `/b/${b.id}.${o.tsv ? 'tsv' : 'js'}?${q}`, { body: o.code || program(), raw: true });
// posts what lies on a workbench, as its page does it
const post = async (b, id, o = {}, what = 'screens') => { const x = await bench(b, id), r = await b[x.of ? 'put' : 'post'](`/api/${what}${x.of ? '/' + x.of : ''}`, { code: x.code, title: x.title, wish: x.wish, bench: id, rev: x.rev, ...o }); ok(r.status < 300, r.text); return r.json; };

test('what is changed on a workbench after it was posted is the next version of that post, and its words are those of the post', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), k = await begun(a, { about: 'まえの説明' }), s = await post(a, k.id, { title: 'わたしの画面', about: '書き直した説明', tags: ['ねこ'], poster: DOT }); let x = await bench(a, k.id);
  same([x.of, x.mine, x.title, x.extra.about, x.extra.tags], [s.id, true, 'わたしの画面', '書き直した説明', ['ねこ']]); await boss.put('/api/screens/' + s.id, { title: 'おだやかな名前', updated: (await boss.get('/api/screens/' + s.id)).json.updated }); eq((await bench(a, k.id)).title, 'おだやかな名前', 'what an operator has put right stays right');
  const list = async () => (await a.get('/api/benches')).json.benches.map(b => [b.id === k.id, b.title, b.done]); same(await list(), [[true, 'おだやかな名前', true]]); eq((await sent(w, k, {}, 'base=1&wish=' + encodeURIComponent('大きく'))).status, 201); same(await list(), [[true, 'おだやかな名前', false]]); const t = await post(a, k.id); same([t.id, t.version], [s.id, 2]); same(await list(), [[true, 'おだやかな名前', true]]); await w.call('PUT', '/api/benches/' + k.id, { body: { title: 'Muse の題' } }); same(await list(), [[true, 'Muse の題', false]]); await post(a, k.id, { title: '本人の題' }); same(await list(), [[true, '本人の題', true]], 'what the form said counts, also the next time'); eq(w.sql('SELECT COUNT(*) AS n FROM posts')[0].n, 1);
  // it says so to its maker only, and once the post lies in the trash it is a new one again
  const b = await new w.Browser().named('べつの人'); x = await bench(b, k.id); same([x.of, x.mine], [s.id, undefined]); await a.del('/api/screens/' + s.id); eq((await bench(a, k.id)).of, undefined); ok((await post(a, k.id)).id !== s.id);
});
test('a corrected car file is the next version of its post, too, with everything that was said about the car', async () => {
  const [w] = await open(), a = await new w.Browser().named('えぬ'), k = (await w.call('POST', '/api/benches', { body: { kind: 'car', code: carFile(), title: 'N-BOX で水温', maker: 'ホンダ', model: 'N-BOX JF3', years: '2017', power: 'petrol', status: 'works', source: 'OBDb' } })).json, x = await bench(a, k.id), s = await post(a, k.id, x.extra, 'cars'); eq((await sent(w, k, { tsv: true, code: carFile({ more: '# corrected\n' }) }, 'base=1')).status, 201);
  const y = await bench(a, k.id); same([y.of, y.extra.maker, y.extra.model, y.extra.years, y.extra.power, y.extra.status, y.extra.source], [s.id, 'ホンダ', 'N-BOX JF3', '2017', 'petrol', 'works', 'OBDb']); eq((await post(a, k.id, {}, 'cars')).version, 2); eq(w.sql("SELECT COUNT(*) AS n FROM posts WHERE kind = 'car'")[0].n, 1);
});
test('somebody who knows the address of a workbench can’t tie it to a post of their own', async () => {
  const [w] = await open(), a = await new w.Browser().named('さくら'), b = await new w.Browser().named('べつの人'), k = await begun(a); await post(b, k.id); const x = await bench(a, k.id); eq(x.of, undefined); eq(x.title, 'もと');
});
test('“edit” leads back to the workbench with the changes that were not posted yet, and to a fresh one when the post has gone on without it', async () => {
  const [w] = await open(), a = await new w.Browser().named('さくら'), s = (await a.post('/api/screens', screen())).json, edit = async (o = {}) => (await a.post('/api/benches', { from: s.id, edit: true, ...o })).json.id, one = await edit(); eq(await edit(), one, 'nothing has changed: one is enough'); await sent(w, { id: one }, {}, 'base=1&says=x'); eq(await edit(), one, 'the change is still there'); eq((await bench(a, one)).steps.length, 2);
  await new Promise(r => setTimeout(r, 5)); await a.put('/api/screens/' + s.id, { code: program('// from elsewhere') }); const two = await edit(); ok(two !== one, 'the post is newer than that workbench'); ok((await bench(a, two)).code.includes('from elsewhere')); const b = await new w.Browser().named('べつの人'); ok(![one, two].includes((await b.post('/api/benches', { from: s.id, edit: true })).json.id));
});
test('a remix of one’s own screen can become its next version; that of somebody else can’t', async () => {
  const [w] = await open(), a = await new w.Browser().named('さくら'), b = await new w.Browser().named('べつの人'), s = (await a.post('/api/screens', screen({ about: '説明です', wishes: ['いち', 'に'] }))).json, k = (await w.call('POST', '/api/benches', { body: { from: s.id } })).json; await sent(w, k, {}, 'base=1&wish=' + encodeURIComponent('さん'));
  eq((await bench(a, k.id)).parent.mine, true); eq((await bench(b, k.id)).parent.mine, undefined); eq((await b.put('/api/benches/' + k.id, { of: s.id })).status, 403); eq((await w.call('PUT', '/api/benches/' + k.id, { body: { of: s.id } })).status, 401); eq((await a.put('/api/benches/' + k.id, { of: s.id })).status, 200);
  const x = await bench(a, k.id); same([x.of, x.extra.about, x.wish, x.asked], [s.id, '説明です', '車速だけ大きく', ['いち', 'に', 'さん']]); same([(await post(a, k.id, { wishes: x.asked, about: x.extra.about })).version, (await a.get('/api/screens/' + s.id)).json.wishes], [2, ['いち', 'に', 'さん']]);
});
test('the words that will stand under a post: in order, without what was undone, and what its maker took out doesn’t come back', async () => {
  const [w] = await open(), a = await new w.Browser().named('さくら'), k = await begun(a), ask = async (n, t) => eq((await sent(w, k, {}, `base=${n}&wish=${encodeURIComponent(t)}`)).status, 201), asked = async () => (await bench(a, k.id)).asked; await ask(1, '美咲の誕生日に'); await ask(2, 'もっと大きく'); await ask(3, 'やっぱりちがう'); same(await asked(), ['はじめ', '美咲の誕生日に', 'もっと大きく', 'やっぱりちがう']);
  await a.post(`/api/benches/${k.id}/at`, { n: 3 }); same(await asked(), ['はじめ', '美咲の誕生日に', 'もっと大きく']); await post(a, k.id, { wishes: ['はじめ', 'もっと大きく'] }); same(await asked(), ['はじめ', 'もっと大きく']); await new Promise(r => setTimeout(r, 5)); await ask(3, '青く'); same(await asked(), ['はじめ', 'もっと大きく', '青く']);
});
test('a workbench that an assistant has opened is found again by whoever looked at it first', async () => {
  const [w] = await open(), a = await new w.Browser().named('さくら'), b = await new w.Browser().named('べつの人'), k = (await w.call('POST', '/api/benches', { body: { code: program(), title: 'Muse から' } })).json, l = async x => (await x.get('/api/benches')).json.benches.length; eq(await l(a), 0); for (const x of [new w.Browser(), a, b]) eq((await x.post(`/api/benches/${k.id}/saw`, { n: 1, rev: 1 })).status, 200); same([await l(a), await l(b)], [1, 0]);
});
test('a code from paper opens the account as people type it, and one with a slip is told so', async () => {
  const [w] = await open(), a = await new w.Browser().named('さくら'), code = (await a.post('/api/me/keys', { kind: 'paper' })).json.key, way = async c => { const r = await new w.Browser().post('/api/login', { code: c }); return r.json.code || r.json.name; };
  for (const c of [code, code[0].toUpperCase() + code.slice(1), code.toUpperCase(), ` ${code.slice(0, 11)} ${code.slice(11, 20)}　${code.slice(20)}\n`, [...code].map(x => x === '_' ? '＿' : String.fromCharCode(x.charCodeAt(0) + 0xfee0)).join('')]) eq(await way(c), 'さくら', c); for (const c of [code.slice(0, -1), code + 'a', 'hana_', code.replace(/.$/, '0')]) eq(await way(c), 'code_typo', c); eq(await way(code.replace(/.$/, code.endsWith('a') ? 'b' : 'a')), 'bad_code'); eq(await way('a'.repeat(20)), 'code_old');
});
test('a program copied from a chat: words around its fence, the button of its box, quotes that are none; the line of a mistake is that of what was pasted', async () => {
  const [w] = await open(), good = program(), F = '```', at = code => w.call('POST', '/api/benches', { body: { code } }), lies = async r => (await w.call('GET', '/api/benches/' + r.json.id)).json.code.trim();
  for (const t of [`できました！\n\n${F}js\n${good}\n${F}\n\nctx.fillText を直しました。`, `はい\n${F}\n${good}`, `~~~js\r\n${good.replace(/\n/g, '\r\n')}\r\n~~~\r\n`, `まず\n${F}sh\nls\n${F}\n次に\n${F}javascript\n${good}\n${F}`, `javascript\nコードをコピー\n${good}`, good.replace(/'([^']*)'/g, '‘$1’'), good.replace('ctx', '​ctx')]) { const r = await at(t); eq(r.status, 201, r.text); eq(await lies(r), good.trim()); }
  same([(await at(`できました\n${F}js\nconst a = 1;\nctx.fillRect(0, 0, 9, 9;\n// ${'x'.repeat(40)}\n${F}`)).json].map(r => [r.code, r.line]), [['syntax', 4]]); eq((await at(good.replace(/'([^']*)'/g, '‘$1’') + '\n)')).json.code, 'syntax'); eq(legible("ctx.fillText('it’s')", 0), "ctx.fillText('it’s')", 'what is right stays as it is');
  const t = Date.now(); for (const x of [' \n'.repeat(1e5), 'js\n'.repeat(6e4), `${F}\n`.repeat(4e4), `${F}js`.repeat(4e4), 'copy '.repeat(4e4)]) strip(x); ok(Date.now() - t < 500, `${Date.now() - t} ms`);
});
test('thanks can be said twice, a slip of the finger counts once, and what was put right after it was taken down is announced', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('さくら'), s = (await a.post('/api/screens', screen())).json, say = async () => (await a.post(`/api/screens/${s.id}/comments`, { text: 'ありがとうございます！' })).json.id, one = await say(); ok(one); eq(await say(), one, 'it is there already'); w.env.DB.raw.exec('UPDATE comments SET created = created - 700000'); ok(await say() > one, 'a second thank you');
  await boss.post('/api/admin/posts/' + s.id, { do: 'hold', note: '題を変えてください' }); const mine = async () => (await a.get('/api/screens/' + s.id)).json; same([(await mine()).why, (await mine()).mended], ['題を変えてください', undefined]); const n = w.told.length; await a.put('/api/screens/' + s.id, { title: 'よい題' }); same([(await mine()).state, (await mine()).mended, w.told.length], ['held', true, n + 1]);
});
