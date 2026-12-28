// SPDX-License-Identifier: MIT
// Small things every page uses. Whatever people wrote goes into the page as text, never as HTML.
import { WORDS } from './words.js';
import { showCar, showMake, showTag } from './tags.js';

export const $ = (s, r = document) => r.querySelector(s);
export const el = (tag, at = {}, ...kids) => {
  const e = document.createElement(tag);
  for (const [k, v] of Object.entries(at)) { if (/^aria-/.test(k) && typeof v === 'boolean') { e.setAttribute(k, v); continue; } if (v === undefined || v === null || v === false) continue; if (k === 'on') for (const [t, f] of Object.entries(v)) e.addEventListener(t, f); else if (k === 'class') e.className = v; else if (/^(value|checked|selected|disabled|hidden)$/.test(k)) e[k] = v; else e.setAttribute(k, v === true ? '' : v); }
  e.append(...kids.flat(3).filter(x => x !== null && x !== undefined && x !== false && x !== '')); return e;
};
export const press = (fn, at, ...kids) => el('button', { type: 'button', ...at, on: { click: fn } }, ...kids);
export const link = (href, at, ...kids) => el('a', { href, 'data-nav': true, ...at }, ...kids);
export const tabs = (label, l, now) => el('nav', { class: 'tabs', 'aria-label': label }, l.map(([href, word, k]) => link(href, { 'aria-current': k === now ? 'page' : null }, word)));
export const svg = (inner, box = '0 0 24 24', at = {}) => { const s = document.createElementNS('http://www.w3.org/2000/svg', 'svg'); s.setAttribute('viewBox', box); s.setAttribute('aria-hidden', 'true'); for (const [k, v] of Object.entries(at)) s.setAttribute(k, v); s.innerHTML = inner; return s; };      // only ever called with our own drawings

// what this browser remembers for its owner: for good (keep), or as long as the tab is open (visit). It may forget, and it may refuse; then a thing is known until the page is left. Nothing important is kept here (the account is a cookie of the server)
const memory = where => { const here = new Map(); return { get: (k, or = null) => { try { const v = window[where].getItem(k); return v === null ? or : JSON.parse(v); } catch { return here.get(k) ?? or; } }, set: (k, v) => { try { v === null ? window[where].removeItem(k) : window[where].setItem(k, JSON.stringify(v)); } catch { here.set(k, v); } } }; };
export const keep = memory('localStorage'), visit = memory('sessionStorage');
// the Enter that sends, not the one that ends a word of a Japanese or Chinese keyboard (229: Safari)
export const onEnter = (i, run) => i.addEventListener('keydown', e => { if (e.key === 'Enter' && !e.isComposing && e.keyCode !== 229) run(); });
// words that were typed and not sent yet outlive the page: a phone throws pages away while somebody is with their assistant. i.sent(): they have arrived
export const draft = (i, name) => { const key = 'draft.' + name; i.value = visit.get(key) ?? i.value; i.addEventListener('input', () => visit.set(key, i.value || null)); i.sent = () => visit.set(key, null); return i; };

// asked: until then it isn't known who is looking and what the operators have set (app.js asks while the first page is being fetched). tied: how often somebody was followed here, or no longer. cars: how often somebody has said which car they have,
// or whether they want to see only what works in it
export const state = { lang: keep.get('lang') || (/^ja/i.test(navigator.language || 'ja') ? 'ja' : 'en'), me: null, site: {}, asked: null, wrote: 0, tied: 0, cars: 0 };
export const T = new Proxy({}, { get: (_, k) => WORDS[state.lang][k] });
// what somebody wrote, in the visitor's language if there is a translation (usually by the maker's Muse). was: the original
export const told = s => { const a = s.lang && s.lang !== state.lang && s.alt && s.alt[state.lang]; return a ? { title: a.title || s.title, wish: a.wish || s.wish, about: a.about || s.about, was: s } : { title: s.title, wish: s.wish, about: s.about }; };
export const tag = t => showTag(t, state.lang), make = m => showMake(m, state.lang), model = s => showCar(s.maker, s.facts, state.lang).filter(Boolean).join(' ');
export const number = n => Number(n || 0).toLocaleString(state.lang === 'ja' ? 'ja-JP' : 'en-GB');
export const when = t => T.ago((Date.now() - t) / 1000) || new Date(t).toLocaleDateString(state.lang === 'ja' ? 'ja-JP' : 'en-GB', { year: 'numeric', month: 'short', day: 'numeric' });

// An account is a cookie. A browser that refuses cookies forgets it at once: the likes of one visitor would count again and again, and a comment would be nobody's. Many say so beforehand (Chrome only by not letting anybody at its storage); with others it shows after the first step
let refused = !navigator.cookieEnabled; try { void localStorage.length; } catch (e) { refused ||= e.name === 'SecurityError'; }
// what changes the lists, or whom one sees in them: a post, its state, whom one hides, who one is
const LISTED = /^\/(screens|cars|wishes)(\/\w+(\/(restore|back|versions\/.*))?)?$|^\/people\/\w+\/mute$|^\/admin\/|^\/(me|login|logout|passkeys\/login)$/;
const noCookies = () => Object.assign(new Error(T.cookies), { code: 'cookies' });
// in a tunnel nothing comes back, and no browser says so for minutes. What is large gets more time (4 KB a second), and so do the long jobs of operators
export const within = (ms, size = 0) => AbortSignal.timeout?.(ms + size / 4);
export const api = async (path, o = {}) => {
  let r; const method = o.method || (o.body ? 'POST' : 'GET'), body = o.body ? JSON.stringify(o.body) : undefined;
  try { r = await fetch('/api' + path, { method, headers: { 'x-lang': state.lang, ...(o.body ? { 'content-type': 'application/json' } : {}) }, body, signal: within(path.startsWith('/admin') ? 12e4 : 25e3, body?.length) }); } catch { throw Object.assign(new Error(T.net), { code: 'net' }); }
  const j = await r.json().catch(() => null); if (j?.code === 'login' && state.me) { state.me = null; document.dispatchEvent(new Event('me')); j.error = T.signedOut; }      // in another tab, or from another device
  if (!r.ok) throw Object.assign(new Error(refused && j?.code === 'login' ? T.cookies : j?.error || T.net), { status: r.status, code: j?.code, more: j || {} }); if (!j) throw Object.assign(new Error(T.net), { code: 'net' }); if (method !== 'GET' && LISTED.test(path)) state.wrote++; if (method !== 'GET' && /^\/(me|login|logout|passkeys\/login)$/.test(path)) keep.set('who', Date.now()); return j;      // who: the other tabs hear that somebody came, went or has another name (app.js)
};
// whatever makes somebody known here goes through this, one after the other: of two at the same moment the server would make two people, and what the first one liked nobody could take back
let first = null; export const meet = async send => {
  while (first) await first.catch(() => {}); if (state.me) return send(); if (refused) throw noCookies();
  first = (async () => { const r = await send(); state.me = (await api('/me')).me; if (!state.me) { refused = true; throw noCookies(); } document.dispatchEvent(new Event('me')); return r; })(); try { return await first; } finally { first = null; }
};
// An open dialog and the grey behind it lie above everything else on the page: what stands outside of it can't be marked, and no screen reader goes there. So what the site says, and what is to be copied, goes into it
const front = () => [...document.querySelectorAll('dialog[open]')].at(-1) || document.body;
// And it is said in the part of the page that is in sight: the keyboard of a phone lies over the lower half, and two fingers make a page larger than its window
const eyes = window.visualViewport, sight = () => { const s = $('#say').style, under = eyes ? document.documentElement.clientHeight - eyes.offsetTop - eyes.height : 0, part = eyes && (under > 100 || eyes.scale > 1.05); s.left = part ? eyes.offsetLeft + eyes.width / 2 + 'px' : ''; s.bottom = part ? Math.max(0, under) + 16 + 'px' : ''; s.maxWidth = part ? eyes.width - 32 + 'px' : ''; };
for (const e of ['resize', 'scroll']) eyes?.addEventListener(e, () => { if ($('#say')?.classList.contains('on')) sight(); });
let timer, words = ''; export const say = (t, ms = 3600) => { const s = $('#say'), d = front(), put = () => { s.textContent = words; }; words = t; if (s.parentNode === d) put(); else { s.textContent = ''; d.append(s); setTimeout(put, 50); } sight(); s.classList.add('on'); clearTimeout(timer); timer = setTimeout(() => s.classList.remove('on'), ms); };      // 50 ms: a screen reader hears what changes, not what comes along
// why: what an operator wrote to somebody whose account is stopped. They read it wherever they are refused
export const fail = e => { const { line: l, why, detail, text } = e?.more || {}; say((e && e.message || T.net) + (l ? ` ${T.form.line(l)}: ${[detail, text && `「${text}」`].filter(Boolean).join(' ')}` : '') + (why ? `${state.lang === 'ja' ? '（' : ' ('}${T.blocked.why} ${why}${state.lang === 'ja' ? '）' : ')'}` : ''), l || why || /^(cookies|closed|secret)$/.test(e?.code) ? 12e3 : e?.code === 'net' ? 9e3 : 3600); };      // net: it may come long after they pressed, when they look somewhere else
// pages inside another app, and those without https, may not write to the clipboard: then the old way. (Some browsers say yes to that also when nothing was marked)
export const copy = async (t, words) => { let done = false; try { await navigator.clipboard.writeText(t); done = true; } catch { const a = el('textarea', { readonly: true, style: 'position:fixed;opacity:0' }), had = document.activeElement; a.value = t; front().append(a); a.focus({ preventScroll: true }); a.select(); try { done = a.selectionEnd > a.selectionStart && document.activeElement === a && document.execCommand('copy'); } catch { /* it can still be selected by hand */ } a.remove(); had?.focus?.({ preventScroll: true }); } say(done ? words || T.copied : T.copyNot, done ? 3600 : 8000); return done; };

// a phone hands text over with its own sheet (Muse is one of the apps there); elsewhere it is copied
export const phone = matchMedia('(max-width: 45em)');
export const canShare = () => !!navigator.share && phone.matches;
export const give = async text => { if (canShare()) try { await navigator.share({ text }); return true; } catch (e) { if (e && e.name === 'AbortError') return false; } return copy(text, T.copiedMuse); };
// a sentence for the assistant, with its button. text is a function: it is asked again when something changes
// ready says whether it is complete; if not, the button leads to what is missing
export const sentence = (text, { after, main = true, ready } = {}) => { const box = el('p', { class: 'speak' + (ready && !ready() ? ' blank' : '') }, text()), b = press(async () => { if (ready && !ready(true)) return; if (await give(text()) && after) after(); }, { class: 'btn' + (main ? ' main' : '') }, canShare() ? T.send : T.copy); return { node: el('div', { class: 'ask' }, box, el('div', { class: 'row' }, b)), go: () => b.click(), again: () => { box.textContent = text(); box.classList.toggle('blank', !!ready && !ready()); } }; };

export const dialog = (title, ...kids) => {
  const d = el('dialog', { 'aria-label': title }, el('div', { class: 'sheet' }, el('header', { role: 'none' }, el('h2', {}, title), press(() => d.close(), { class: 'x', 'aria-label': T.close }, svg('<path d="M6 6l12 12M18 6L6 18" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"/>'))), ...kids));
  // a touch beside it closes it, too: but not the end of marking some text, and not when something was typed in it. And not the second half of a double click: that was meant for the button that opened this (an iPhone doesn't
  // count its touches, so it is told by the time), and nothing that has come to lie under it is pressed by it either
  let from; const since = performance.now(); d.addEventListener('click', e => { if (e.detail > 1 && performance.now() - since < 1000) { e.preventDefault(); e.stopImmediatePropagation(); } }, true); d.addEventListener('pointerdown', e => { from = e.target; });
  d.addEventListener('close', () => { if (d.contains($('#say'))) document.body.append($('#say')); d.remove(); }); d.addEventListener('click', e => { if (e.target === d && from === d && performance.now() - since > 400 && ![...d.querySelectorAll('textarea, input:not([type=checkbox], [type=radio])')].some(i => i.value !== i.defaultValue)) d.close(); }); document.body.append(d); d.showModal(); return d;
};
// whoever goes on or back leaves an open question behind
export const closeAll = () => { for (const d of document.querySelectorAll('dialog[open]')) d.close(); };
export const sure = (title, text, yes, run) => { const d = dialog(title, el('p', {}, text), el('div', { class: 'row' }, press(async () => { d.close(); try { await run(); } catch (e) { fail(e); } }, { class: 'btn main' }, yes), press(() => d.close(), { class: 'btn' }, T.cancel))); return d; };
// one of these has to be chosen first. Only to put the focus there shows nothing after a click, and nothing at all on a phone. (A single box that has to be ticked is "required": the browser itself says so)
export const tick = (box, words) => { box.focus(); say(words, 6000); };
let ids = 0; export const field = (label, input, how) => { input.id ||= 'f' + ++ids; const h = how ? el('small', { id: input.id + 'h' }, how) : null; if (h) input.setAttribute('aria-describedby', h.id); return el('div', { class: 'field' }, el('label', { for: input.id }, label), h, input); };
export const input = (value, at = {}) => el('input', { value: value ?? '', ...at });
export const area = (value, at = {}) => { const a = el('textarea', at); a.value = value ?? ''; return a; };
export const busy = async (b, run) => { b.disabled = true; b.setAttribute('aria-busy', 'true'); try { return await run(); } catch (e) { fail(e); } finally { b.disabled = false; b.removeAttribute('aria-busy'); } };
export const empty = (t, ...more) => el('div', { class: 'empty' }, el('p', {}, t), ...more);

// the same dots for the same person everywhere: two people with one name can be told apart
export const face = (id, big) => { let h = 2166136261; for (const c of String(id)) h = Math.imul(h ^ c.charCodeAt(0), 16777619) >>> 0; const hue = h % 360; let dots = ''; for (let y = 0; y < 5; y++) for (let x = 0; x < 3; x++) { h = Math.imul(h ^ (h >>> 13), 1540483477) >>> 0; if (h & 4) for (const q of x === 2 ? [2] : [x, 4 - x]) dots += `<circle cx="${4 + q * 4}" cy="${4 + y * 4}" r="1.7"/>`; } return svg(`<rect width="24" height="24" rx="6" fill="hsl(${hue} 45% 24%)"/><g fill="hsl(${hue} 85% 72%)">${dots}</g>`, '0 0 24 24', { class: big ? 'face big' : 'face' }); };

// ---- moving between pages: app.js knows the pages, everybody may ask to go ----
export const nav = { go: to => { location.href = to; }, again: () => location.reload() };
export const refreshMe = async () => { try { state.me = (await api('/me')).me; } catch { /* then as before */ } document.dispatchEvent(new Event('me')); return state.me; };
// to the page for signing in, and from there back to what one was doing (me.js, come)
export const signIn = (at = { class: 'btn' }) => link('/login', { ...at, on: { click: () => visit.set('after', location.pathname + location.search) } }, T.mine.have);
// an account with a name and a yes to the rules, asked for only when it is needed. required: the browser itself says what is missing. On a slow line it isn't known yet who is here: whoever has a name isn't asked for one
export const named = async then => {
  if (!state.me && state.asked) { const t = setTimeout(() => say(T.loading), 300); await state.asked; clearTimeout(t); }
  await state.asked; if (state.me && state.me.name && state.me.agreed) return then(); if (refused) return fail(noCookies());
  const name = input(state.me?.name || keep.get('name', ''), { maxlength: 20, autocomplete: 'nickname', required: true }), ok = el('input', { type: 'checkbox', id: 'agree1', required: true }), go = el('button', { class: 'btn main', type: 'submit' }, T.mine.start); let sure;        // sure: a name that looks like an address, and was sent once more as it is
  const d = dialog(T.mine.login, el('p', {}, T.mine.loginP), el('form', { class: 'make', on: { submit: e => { e.preventDefault(); busy(go, async () => { try { state.me = await meet(() => api('/me', { method: 'PUT', body: { name: name.value, agree: true, ...(sure === name.value ? { sure: true } : {}) } })); } catch (e) { if (e.code === 'cookies') d.close(); if (e.code !== 'private') throw e; sure = name.value; return say(T.form.namePrivate, 9000); } keep.set('name', state.me.name); document.dispatchEvent(new Event('me')); d.close(); then(); }); } } }, field(T.form.name, name, T.form.nameP), el('label', { class: 'agree', for: 'agree1' }, ok, el('span', {}, state.lang === 'ja' ? '' : 'I accept the ', el('a', { href: '/terms', target: '_blank' }, T.links['/terms']), state.lang === 'ja' ? 'と' : ' and the ', el('a', { href: '/rules', target: '_blank' }, T.links['/rules']), state.lang === 'ja' ? 'に同意します' : '')), el('div', { class: 'row' }, go, signIn()))); name.focus();
};
