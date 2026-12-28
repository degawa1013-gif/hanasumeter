// SPDX-License-Identifier: MIT
// What ordinary people do: they are called back by an answer, press twice, lose the line, type a code from paper, hide somebody and want them back.   node --test test/visitor.test.mjs
import test from 'node:test';
import assert from 'node:assert/strict';
import { program, screen, world } from './help.mjs';
import { lines } from '../server/kit.mjs';
const eq = assert.equal, ok = assert.ok, open = async (set = { guard: 'off' }) => { const w = world(), boss = await w.boss(); await boss.put('/api/admin/settings', set); return [w, boss]; }, posted = async (b, o = {}) => { const r = await b.post('/api/screens', screen(o)); eq(r.status, 201, r.text); return r.json; };

test('whoever asked is called back when the maker answers: once until they have looked, and not when they have hidden the maker', async () => {
  const [w, boss] = await open(), a = await new w.Browser().named('作る人'), b = await new w.Browser().named('たずねる人'), c = await new w.Browser().named('もうひとり'), s = await posted(a, { title: '夜の画面' }), at = `/api/screens/${s.id}/comments`, news = async p => (await p.get('/api/me/notices')).json.notices.filter(n => n.what === 'answer'), unseen = async p => (await p.get('/api/me')).json.me.unseen;
  await b.post(at, { text: '夜は暗くなりますか？' }); await c.post(at, { text: 'きれいです' }); eq(await unseen(b), 0, 'what others say is no answer'); await a.post(at, { text: 'はい、18 時から' }); await a.post(at, { text: '明るさも変えられます' });
  eq(await unseen(b), 1); eq((await news(b)).length, 1, 'once'); const n = (await news(b))[0]; eq(n.text, '夜の画面'); eq(n.url, '/s/' + s.id); eq((await news(a)).length, 0); eq((await news(c)).length, 1);
  await b.post('/api/me/seen'); eq(await unseen(b), 0); await new Promise(r => setTimeout(r, 5)); await b.post(`/api/people/${a.id}/mute`); await a.post(at, { text: 'ほかに質問は？' }); eq(await unseen(b), 0, 'they don’t want to see the maker'); eq(await unseen(c), 1, 'not looked yet: it stays one');
  // a post that is no longer to be seen is not named
  await a.put('/api/screens/' + s.id, { state: 'link' }); eq((await news(c))[0].text, '夜の画面'); await boss.post('/api/admin/posts/' + s.id, { do: 'hold' }); eq((await news(c))[0].text, ''); eq((await news(c))[0].url, undefined);
});
test('sent once more because the answer was lost: a comment and a wish are there once, and the answer is what it was', async () => {
  const [w] = await open({ guard: 'first' }), a = await new w.Browser().named('あ'), b = await new w.Browser().named('い'), s = await posted(a), at = `/api/screens/${s.id}/comments`, one = await b.post(at, { text: 'すてき' }), two = await b.post(at, { text: 'すてき' }); eq(one.status, 201); eq(two.status, 200); assert.deepEqual(two.json, one.json); eq((await b.get(at)).json.comments.length, 1);
  const wish = await a.post('/api/wishes', { title: '花火' }), again = await a.post('/api/wishes', { title: '花火' }); eq(wish.status, 201); eq(again.status, 409); eq(again.json.code, 'twin_wish'); eq(again.json.just, true); eq(again.json.url, wish.json.url); eq(again.json.state, 'wait'); ok(!/プログラム/.test(again.json.error), again.json.error);
  // somebody else has the same wish: it says so, and where
  const [w2] = await open(), c = await new w2.Browser().named('う'), d = await new w2.Browser().named('え'), first = await c.post('/api/wishes', { title: '花火' }), same = await d.post('/api/wishes', { title: 'ハナビ' }); eq(same.status, 201); const third = await d.post('/api/wishes', { title: '花火' }); eq(third.json.code, 'twin_wish'); eq(third.json.just, false); eq(third.json.url, first.json.url);
  const code = program(), p = await a.post('/api/screens', screen({ code })), q = await a.post('/api/screens', screen({ code })); eq(p.status, 201); eq(q.json.code, 'twin'); eq(q.json.just, true); eq(q.json.url, p.json.url);
});
test('of what people write nothing is thrown away for its number of rows', async () => {
  const text = 'はじめまして。\n\n毎朝見ています。\n\n質問が 2 つあります。\n1. 夜の色\n2. 音\n\nリーフは 2018 年式です。\n\nお返事を\nお待ちしています。\nよろしく。'; eq(lines(text, 400, 10).split('\n').length, 9); for (const l of text.split('\n')) ok(lines(text, 400, 10).includes(l), l);
  const long = Array.from({ length: 30 }, (_, i) => 'x' + i).join('\n'), got = lines(long, 400, 10); eq(got.split('\n').length, 10); for (let i = 0; i < 30; i++) ok(new RegExp(`\\bx${i}\\b`).test(got), 'x' + i); eq(lines('a\n\nb', 400, 10), 'a\n\nb'); eq(lines('a\nb\nc', 400, 1), 'a b c'); eq(lines(' \n ', 9, 9), '');
});
test('a code from paper opens the account however a phone writes it, and a wrong one is told from an old link', async () => {
  const [w] = await open(), a = await new w.Browser().named('ひかえの人'), code = (await a.post('/api/me/keys', { kind: 'paper' })).json.key, letters = code.slice(5), wide = [...code].map(c => String.fromCharCode(c.charCodeAt(0) + 0xfee0)).join('');
  for (const x of [code, 'H' + code.slice(1), code.toUpperCase(), ` ${code} `, 'hana_ ' + letters.match(/.{4}/g).join(' '), 'hana-' + letters.match(/.{4}/g).join('-'), letters, wide]) { eq((await new w.Browser().post('/api/login/look', { code: x })).json.name, 'ひかえの人', x); eq((await new w.Browser().post('/api/login', { code: x })).json.name, 'ひかえの人', x); }
  for (const [x, why] of [[code.slice(0, -1) + (code.endsWith('a') ? 'b' : 'a'), 'bad_code'], [code.slice(0, -1), 'code_typo'], [code.slice(0, -1) + '0', 'code_typo']]) eq((await new w.Browser().post('/api/login', { code: x })).json.code, why, x); const link = (await a.post('/api/me/link')).json.url.split('#')[1]; eq((await new w.Browser().post('/api/login', { code: link })).json.name, 'ひかえの人'); eq((await new w.Browser().post('/api/login', { code: link })).json.code, 'code_old');
});
test('whom somebody has hidden can be found again, a tag is found as the site writes it, and a comment that only waits isn’t called taken down', async () => {
  const [w, boss] = await open({ guard: 'off', comments: 'check' }), a = await new w.Browser().named('さくら'), b = new w.Browser(), s = await posted(a, { tags: ['夜'] }); await b.post(`/api/people/${a.id}/mute`); const { hidden } = (await b.get('/api/me/keys')).json; assert.deepEqual(hidden, [{ id: a.id, name: 'さくら' }]); await b.post(`/api/people/${a.id}/mute`, { on: false }); eq((await b.get('/api/me/keys')).json.hidden.length, 0);
  for (const q of ['夜', '#夜', '＃夜']) eq((await b.get('/api/screens?q=' + encodeURIComponent(q))).json.screens.length, 1, q);
  const c = await new w.Browser().named('こめ'), at = `/api/screens/${s.id}/comments`, x = (await c.post(at, { text: 'やさしい色' })).json; eq(x.state, 'wait'); eq((await a.get(at)).json.comments.length, 0); await boss.post('/api/admin/comments/' + x.id, { do: 'show' }); eq((await c.get(at)).json.comments[0].state, 'open'); await boss.post('/api/admin/comments/' + x.id, { do: 'hold' }); eq((await c.get(at)).json.comments[0].state, 'held');
});
