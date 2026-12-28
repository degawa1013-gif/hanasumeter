// SPDX-License-Identifier: MIT
// The index behind the search and the tags. D1's free plan counts every row a question looks at, and looking through the posts themselves for a word means all of them. "words" is SQLite's own full-text search: it reads
// nothing but what fits. It knows words by the gaps between them, and Japanese has none. So it is fed with every pair of neighbouring letters (ねこ, こが, が走 ...), as numbers, and is asked for a row of such pairs.
// The index only proposes: each post it names is looked at before it is shown (posts.mjs). So a name that was taken away finds nothing from that moment on, however old the entry is.
import { list, obj } from './kit.mjs';
import { ELECTRIC, listsOf } from '../public/carfile.js';

const known = new Map(), letter = c => { let x = known.get(c); if (!x) known.set(c, x = c.toString(16).padStart(4, '0')); return x; }, letters = w => { const l = []; for (let i = 0; i < w.length; i++) l.push(letter(w.charCodeAt(i))); return l; };
const pairs = text => { const l = []; for (const w of text.split(/\s+/)) { const x = letters(w); for (let i = 0; i < x.length; i++) l.push(x[i] + (x[i + 1] ?? '')); } return l; };
// what an entry holds besides the letters: a tag, a maker, a person ... each as one word
export const mark = (what, x) => what + letters(x).join('');
// What a screen needs of a car, so that those can be left out which a certain car can't show (suits, below): the names it can't do without, and those of which one is enough. raw: it asks the computers of the car it was made in.
// A value it comes to only in a car without another (when): one of the two is enough. Of several such pairs, and of several lists, an entry holds the first, and of one it comes to only in a car that has another it says nothing: there the row itself has the last word
const wants = r => { const needs = list(r.needs), { asks = [], one = [], when = {} } = obj(r.facts), only = n => Object.hasOwn(when, n), must = needs.filter(n => !asks.includes(n) && !only(n)), other = needs.find(n => only(n) && when[n].every(([yes, no]) => !yes.length && !no.includes(ELECTRIC))), some = one.length ? listsOf(one)[0] : other ? [other, ...when[other].flatMap(([, no]) => no)] : must.length || !asks.length ? [] : asks; return [...must.map(n => mark('need', n)), ...(some.length ? ['some', ...some.map(n => mark('may', n))] : []), ...(list(r.acts).includes('raw') ? ['raw', mark('raw', r.car)] : [])]; };
const KINDS = ['screen', 'car', 'wish'], entry = r => [mark('is', r.kind), ...(r.kind === 'screen' ? ['needs', ...wants(r)] : []), mark('by', r.person), ...(r.parent ? [mark('of', r.parent)] : []), ...(r.car ? [mark('car', r.car)] : []), ...(r.maker ? [mark('maker', r.maker)] : []), ...list(r.tags).map(t => mark('tag', t)), ...pairs(`${r.find} ${r.who}`)].join(' ');
// Entries of screens that say nothing about needs were made by a program older than this one. A list for one car is right with them, too, because each post is looked at; only a count would be too high. So before one is made they are asked for
// anew. That needs no migration, and it doesn't matter how long the older program has gone on beside this one, or whether somebody went back to it for a while
export const renew = c => c.run("UPDATE posts SET stale = stale + 1 WHERE kind = 'screen' AND no IN (SELECT rowid / 3 FROM words WHERE words MATCH ?)", `${mark('is', 'screen')} NOT needs`);
// the same letters somewhere inside a word. One letter by itself: a pair that begins with it
export const phrase = word => word.split(/\s+/).filter(Boolean).map(w => w.length > 1 ? `"${pairs(w).slice(0, -1).join(' ')}"` : `"${letters(w)}" *`).join(' AND ');

// An entry has the number of its post, which is given once, and its kind (the trigger posts_gone in the migrations counts the same way). That stays the same whatever happens to the tables; the place of a row in them doesn't
const place = r => r.no * 3 + KINDS.indexOf(r.kind);
export const entries = rows => rows.map(r => [place(r), entry(r)]);
// the same as lacks() in public/carfile.js, for the index: what a car with these names hasn't got. used: the names that screens ask for, the others needn't be named. With ALL of them or more there may be some it doesn't hold: then
// everything the car gives is named, so that no screen is left out that works
export const ALL = 400, suits = (has, id, used) => { const one = l => `(${l.join(' OR ')})`, l = used.filter(n => !has.has(n)).map(n => mark('need', n)), may = (used.length < ALL ? used.filter(n => has.has(n)) : [...has]).map(n => mark('may', n)); return `${l.length ? ` NOT ${one(l)}` : ''} NOT ${may.length ? `(some NOT ${one(may)})` : 'some'} NOT ${id ? `(raw NOT ${mark('raw', id)})` : 'raw'}`; };
const WAITING = 'SELECT s.id, s.kind, s.no, s.person, s.state, s.parent, s.car, s.maker, s.tags, s.find, s.needs, s.acts, s.facts, s.stale, p.find AS who FROM posts s INDEXED BY posts_stale JOIN people p ON p.id = s.person WHERE s.stale > 0 AND s.no > 0 ORDER BY s.no DESC LIMIT 40';
// Whoever changes a post, or a name, only counts it up in "stale". The entries are made anew here, before the next question to the index and by the clock: forty at a time, the newest first, and no more than some 8000 letters,
// because the free plan gives a request 10 ms for computing. What isn't in the lists has none. The answer: whether there can be more that wait
export async function learn(c) {
  const all = await c.all(WAITING); let n = 0; const l = all.filter((r, i) => (n += r.state === 'open' ? r.find.length + r.needs.length : 0) < 8000 || !i), open = l.filter(r => r.state === 'open'); if (!l.length) return false;
  await c.batch([['INSERT OR REPLACE INTO words (rowid, has) SELECT value->>0, value->>1 FROM json_each(?)', JSON.stringify(entries(open))], ['DELETE FROM words WHERE rowid IN (SELECT value FROM json_each(?))', JSON.stringify(l.filter(r => !open.includes(r)).map(place))],
    // changed once more in this moment: then it stays stale
    ['UPDATE posts SET stale = 0 FROM json_each(?) AS j WHERE posts.id = j.value->>0 AND posts.stale = j.value->>1', JSON.stringify(l.map(r => [r.id, r.stale]))]]); return all.length === 40 || l.length < all.length;
}
