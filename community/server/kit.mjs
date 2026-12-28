// SPDX-License-Identifier: MIT
// Small things every part of the server uses.
export const HOUR = 3600e3, DAY = 24 * HOUR, WEEK = 7 * DAY;
// name: of a screen's file. The gadget takes 16 letters, and "-2" has to fit behind it, when somebody has one of that name already
export const LIMIT = { code: 96 * 1024, poster: 240 * 1024, title: 40, wish: 300, about: 1000, author: 20, bio: 160, comment: 400, sample: 4000, note: 120, versions: 200, steps: 40, name: 14, tag: 16, tags: 5 };

// What operators can change on /admin. guard: 'all' = every post waits for an operator, 'first' = the first post of a person (both
// only for `release` hours; 0 = until somebody has looked), 'auto' = only when many new people post at once, 'off' = never. comments: 'on', 'check' = they wait, too, 'off'.
// room: MB the database may take before posting stops (looking, liking and commenting go on). Cloudflare's free plan gives a database 500, the paid one 10000.
export const SETTINGS = { posting: 'on', guard: 'first', release: '24', comments: 'on', cars: 'on', banner: '', contact: '', words: '', room: '400' };
// the words operators want to look at before anybody else does
export const watched = (set, text) => { const l = set.words.split(/[\n,、]+/).map(w => fold(w.trim())).filter(Boolean), t = l.length ? fold(text) : ''; return l.some(w => t.includes(w)); };

// A refusal with a name; say.mjs has the words for it.
export class Stop extends Error { constructor(code, status = 400, more = {}) { super(code); this.code = code; this.status = status; this.more = more; } }

// Somebody who isn't blocked. Whoever is, reads the operator's reason in the refusal itself: they get in nowhere else
export const free = m => { if (m.blocked) throw new Stop('blocked', 403, m.why ? { why: m.why } : {}); return m; };
// An operator's account has more doors than a browser: the key they gave to their Muse. It may fall into the wrong hands, and an assistant may take a stranger's words for an order. So whatever can't be undone, shows or
// changes accounts, opens another door or speaks for the site is left to a browser
export const byHand = m => { if (m.role === 'admin' && m.door !== 'web') throw new Stop('by_hand', 403); return m; };
// Nobody's account goes for good, and nobody's other doors are shut, by a key: an assistant may take a stranger's words for an order, and whoever finds the key must not be able to keep its owner out
export const inPerson = m => { if (m.door !== 'web') throw new Stop(m.role === 'admin' ? 'by_hand' : 'in_person', 403); return m; };
// Between looking at a post and writing the answer somebody else may have changed it. So the condition stands in the writing itself, in an UPDATE at the head of a batch: when it isn't true any more, a column that
// must have a value would lose it, and nothing of the batch happens. moved() makes a refusal with a name of that
export const still = (id, cond, ...a) => [`UPDATE posts SET updated = CASE WHEN ${cond} THEN updated END WHERE id = ?`, ...a, id];
export const moved = async (code, run, more) => { try { return await run(); } catch (e) { if (/posts\.updated|benches\.rev/.test(e?.message)) throw new Stop(code, 409, more); throw e; } };

// true once a day, or every so often: for what the clock or a stream of reports would otherwise do or say again and again. One statement, so that of many at the same moment only one gets a yes
export const due = async (c, name, every = DAY) => await c.run('INSERT INTO settings (name, value) VALUES (?1, ?2) ON CONFLICT (name) DO UPDATE SET value = excluded.value WHERE CAST(value AS INTEGER) <= ?3', name, String(c.now), c.now - every) > 0;

export const json = (o, status = 200, extra = {}) => new Response(JSON.stringify(o), { status, headers: { 'content-type': 'application/json; charset=utf-8', 'cache-control': 'no-store', 'access-control-allow-origin': '*', 'x-content-type-options': 'nosniff', ...extra } });
const hex = b => [...new Uint8Array(b)].map(x => x.toString(16).padStart(2, '0')).join('');
export const bytes = s => new TextEncoder().encode(s);
let hmac = {};                                                          // the imported secret, kept while the process lives
export const sign = async (secret, kind, text) => {
  hmac[secret] ??= crypto.subtle.importKey('raw', bytes(secret), { name: 'HMAC', hash: 'SHA-256' }, false, ['sign']);
  return hex(await crypto.subtle.sign('HMAC', await hmac[secret], bytes(kind + '\n' + text))).slice(0, 32);
};
export const sha = async text => hex(await crypto.subtle.digest('SHA-256', bytes(text))).slice(0, 32);
const ABC = '23456789abcdefghjkmnpqrstuvwxyz';                          // nothing that is misread or misheard: no 0 o 1 l i
const some = n => { let s = ''; while (s.length < n) for (const x of crypto.getRandomValues(new Uint8Array(n * 2))) if (x < 248 && s.length < n) s += ABC[x % 31]; return s; };
export const newId = n => { let s; do s = some(n); while (!/[a-z]/.test(s)); return s; };                  // never digits only: those are the spoken numbers

// Plain text only: no control characters, nothing that hides or turns the writing direction. Built from numbers, so that none of them stands in this file.
const span = l => l.map(([a, b]) => String.fromCharCode(a) + '-' + String.fromCharCode(b)).join(''), HIDDEN = [[0x7f, 0x9f], [0x200b, 0x200b], [0x200e, 0x200f], [0x2028, 0x202e], [0x2060, 0x206f], [0xfeff, 0xfeff], [0xfff9, 0xffff]];
const HID1 = new RegExp('[' + span([[0, 0x1f], ...HIDDEN]) + ']', 'g'), HIDN = new RegExp('[' + span([[0, 9], [0x0b, 0x1f], ...HIDDEN]) + ']', 'g');
const cut = (s, max) => { const x = [...s].slice(0, max).join('').trim(); return /[^\s\u200c\u200d]/.test(x) ? x : ''; };       // the two joiners alone are nothing anybody could see. At the end of a word they belong to it (Malayalam)
export const clean = (s, max) => cut(String(s ?? '').normalize('NFC').replace(HID1, ' ').replace(/\s+/g, ' ').trim(), max);
// More rows than there is room for: first the empty ones go, and what is still beyond the last goes on in it. None of the words is thrown away
const rowed = (l, rows) => { if (l.length > rows) l = l.filter(Boolean); return [...l.slice(0, rows - 1), l.slice(rows - 1).join(' ')].join('\n').trim(); };
export const lines = (s, max, rows) => rowed(cut(String(s ?? '').normalize('NFC').replace(/\r\n?/g, '\n').replace(HIDN, ' ').replace(/[ \t]+/g, ' ').replace(/ ?\n ?/g, '\n').replace(/\n{3,}/g, '\n\n').trim(), max).split('\n'), rows);
// For searching: ネコ, ﾈｺ and ねこ are the same word
export const fold = s => String(s ?? '').normalize('NFKC').replace(/[\u200c\u200d]/g, '').toLowerCase().replace(/[ァ-ヶ]/g, c => String.fromCharCode(c.charCodeAt(0) - 0x60));
export const obj = s => { try { const o = JSON.parse(s || '{}'); return o && typeof o === 'object' && !Array.isArray(o) ? o : {}; } catch { return {}; } };
export const list = s => { try { const l = JSON.parse(s || '[]'); return Array.isArray(l) ? l : []; } catch { return []; } };
// Which language is this? Good enough for the two that matter most here; an assistant tells it exactly
export const tongue = s => /[\u3040-\u30ff]/.test(s) ? 'ja' : /[\uac00-\ud7af]/.test(s) ? 'ko' : /[\u4e00-\u9fff]/.test(s) ? 'zh' : /[a-z]/i.test(s) ? 'en' : '';
export const same = (a, b) => { a = String(a); b = String(b); if (a.length !== b.length) return false; let d = 0; for (let i = 0; i < a.length; i++) d |= a.charCodeAt(i) ^ b.charCodeAt(i); return d === 0; };

// "Popular now": every like, install and remix weighs twice as much for each week it is younger. A screen's heat is the plain sum of those weights,
// so the order is right for ever without recomputing anything. 2^weeks fits a double until 2045.
export const WEIGHT = { post: 1, like: 1, install: 2, remix: 3, pick: 8 }, START = Date.UTC(2026, 0, 1);
export const heat = (kind, at) => WEIGHT[kind] * 2 ** ((at - START) / WEEK);
