// SPDX-License-Identifier: MIT
// The frame of the site: which address shows which page, the bar at the top, the knobs for all displays. No framework and no build step.
import { $, T, api, closeAll, el, empty, face, fail, keep, link, nav, press, refreshMe, say, state, svg, visit, within } from './kit.js';
import { calm, clear, settle, turn, view } from './live.js';
import * as home from './home.js';
import { screen } from './post.js';

const ICON = { '/': '<rect x="3" y="4" width="18" height="16" rx="3"/><path d="M6 7.5h12v7H6z"/>', '/cars': '<path d="M4 15v-3l2-5h12l2 5v3zM4 15v3h2.5v-3M20 15v3h-2.5v-3M4.5 12h15"/>', '/new': '<path d="M12 5v14M5 12h14"/>', '/wishes': '<path d="M4 5h16v11H11l-4 4v-4H4z"/>', '/ranking': '<path d="M5 20v-7h4v7M10 20V5h4v15M15 20v-10h4v10"/>' };
const doc = name => async () => { const r = await fetch('/' + name, { headers: { 'accept-language': state.lang }, signal: within(25e3) }), h = new DOMParser().parseFromString(await r.text(), 'text/html'), main = h.querySelector('main'), t = el('div', { class: 'text' }); if (name === 'contact') await state.asked; if (name === 'contact' && state.site.contact) t.append(el('p', { class: 'pre card' }, state.site.contact)); t.append(...(main ? main.childNodes : [])); return { title: T.links['/' + name], nodes: [t] }; };
// a part of the site that is fetched only now. In a tunnel it never comes, and import() can't be told how long to wait
const piece = file => Promise.race([import(file), new Promise((ok, no) => setTimeout(() => no(new Error('too late')), 25e3))]), lazy = (file, name) => async (...a) => (await piece(file))[name](...a);
const PAGES = [
  [/^\/$/, q => home.screens(q)], [/^\/cars$/, q => home.cars(q)], [/^\/wishes$/, q => home.wishes(q)], [/^\/ranking$/, q => home.ranking(q)], [/^\/u\/([a-z0-9]{8})$/, (q, id) => home.user(id)],
  [/^\/s\/([a-z0-9]{1,12})$/, (q, id) => screen(id, q)], [/^\/c\/([a-z0-9]{1,12})$/, async (q, id) => (await import('./post.js')).car(id)], [/^\/w\/([a-z0-9]{1,12})$/, async (q, id) => (await import('./post.js')).wish(id, q)],
  [/^\/new$/, lazy('./make.js', 'begin')], [/^\/b\/([a-z0-9]{10})$/, async (q, id) => (await piece('./make.js')).bench(id)], [/^\/me$/, lazy('./me.js', 'me')], [/^\/login$/, lazy('./me.js', 'login')], [/^\/admin$/, lazy('./admin.js', 'admin')],
  ...['about', 'rules', 'terms', 'privacy', 'contact', 'muse'].map(n => [new RegExp(`^/${n}$`), doc(n)]),
];

// ---- going on, and coming back to where one was. Pages that say "keep" (lists, posts) are put away with all that was loaded, opened and typed in them. Whoever comes back within half an hour finds them like that;
// unless something in the lists was changed here since they were asked for (kit.js, wrote): what has just been thrown away doesn't stand there as before. Every other page is asked for again ----
let trip = 0, now = { id: '', url: '', page: null, wrote: 0 }; const away = new Map(), places = new Map(), address = () => location.pathname + location.search, slow = matchMedia('(prefers-reduced-motion: reduce)');
history.scrollRestoration = 'manual'; const name = () => ({ id: Math.random().toString(36).slice(2) }), sign = () => { if (!history.state?.id) history.replaceState(name(), ''); return history.state.id; };
const leave = () => { places.set(now.id, scrollY); if (!now.page?.keep) return; away.delete(now.id); away.set(now.id, { page: now.page, nodes: [...$('#main').childNodes], focus: document.activeElement, until: Date.now() + 18e5, wrote: now.wrote }); if (away.size > 8) away.delete(away.keys().next().value); };
// to the part of the page that the address names behind its #. A page whose sense hangs on that (a sign-in link) says "hash", and is asked for again
const part = smooth => { const t = location.hash.length > 1 && document.getElementById(location.hash.slice(1)); if (!t) return; if (!t.hasAttribute('tabindex')) t.tabIndex = -1; t.focus({ preventScroll: true }); t.scrollIntoView({ behavior: smooth && !slow.matches ? 'smooth' : 'auto' }); };
// A tab that was open while the site was brought up to date: a part that is fetched only now may no longer fit to the others. Loaded anew they all do. Not twice within a minute: a mistake of our own would come back each time.
// And not when the line is gone (a browser says "online" as long as there is some wifi, also in a train without internet): then nothing would be left but the browser's own page
const grown = () => !(performance.now() < 6e4 && performance.getEntriesByType('navigation')[0]?.type === 'reload'), reached = () => fetch('/app.js', { method: 'HEAD', cache: 'no-store', signal: within(8e3) }).then(r => r.ok, () => false);
// how: new, back (or forward again), again (what stands there has changed)
export async function show(how = 'new') {
  const mine = ++trip, id = sign(); if (how === 'back' && !places.has(id)) how = 'new'; const path = location.pathname.replace(/(.)\/+$/, '$1'), q = new URLSearchParams(location.search), main = $('#main'), hit = PAGES.map(([re, f]) => [re.exec(path), f]).find(([m]) => m), was = how === 'back' && away.get(id), kept = was && was.wrote === state.wrote && Date.now() < was.until, y = how === 'new' ? 0 : how === 'back' ? places.get(id) : scrollY, wrote = kept ? was.wrote : state.wrote; chrome(path); news();
  let page = kept ? was.page : null; if (!kept) { main.setAttribute('aria-busy', 'true'); try { page = hit ? await hit[1](q, ...hit[0].slice(1)) : null; } catch (e) { if (mine !== trip) return; const ours = !e.status && !e.code, there = ours && await reached(); if (mine !== trip) return; if (there && grown()) return location.reload(); page = e.status === 404 ? null : { title: T.site, nodes: [empty(ours ? T.net : e.message, press(async () => ours && await reached() ? location.reload() : show(), { class: 'btn' }, T.retry))] }; if (there) console.error(e); } }
  if (mine !== trip) return; coming = ''; page ||= { title: T.gone, nodes: [el('div', { class: 'empty' }, el('h1', {}, T.gone), el('p', {}, T.goneP), link('/', { class: 'btn' }, T.backHome))] };
  const nodes = kept ? was.nodes : page.nodes.flat().filter(Boolean); if (!nodes.length) return; clear(nodes); main.removeAttribute('data-plain'); main.replaceChildren(...nodes); main.removeAttribute('aria-busy');
  // url: what others can open, too. A post that is no longer in the lists has lost its number for them, and somebody copies the address from the browser
  if (page.url && page.url !== location.pathname) history.replaceState(history.state, '', page.url + location.search + location.hash); now = { id, url: address(), page, wrote }; knobs(); document.title = page.title === T.site ? T.site : `${page.title}｜${T.site}`; $('#where').textContent = page.title;
  for (const t of main.querySelectorAll('.tabs')) { const now = t.querySelector('[aria-current]'), over = now ? now.getBoundingClientRect().right - t.getBoundingClientRect().right : 0; if (over > 0) t.scrollLeft += over; }
  if (kept) { for (const u of main.querySelectorAll('.unit')) u.player?.again(); for (const b of main.querySelectorAll('button')) b.again?.(); page.back?.(); if (was.focus?.matches('a, button')) was.focus.focus({ preventScroll: true }); }
  if (how !== 'new' || !location.hash) scrollTo(0, y); const own = hands; settle(); if (kept) { requestAnimationFrame(() => { if (mine === trip) scrollTo(0, y); }); return; } try { if (page.after) await page.after(); } catch (e) { fail(e); } if (mine !== trip) return;
  // what came just now may have made the page long enough. (And above, once more in the next frame: a page that was still gliding to one of its parts would go on doing so)
  if (how === 'new') part(); else if (own === hands) scrollTo(0, y);
}
// hands: whether somebody has scrolled themselves meanwhile. The place alone doesn't tell: when a page gets shorter and longer again at once, Chrome moves it, too
let hands = 0; for (const e of ['wheel', 'touchstart', 'pointerdown', 'keydown']) addEventListener(e, () => { hands++; }, { capture: true, passive: true });
// coming: the entry of the history that is on its way and that nobody has seen yet. Pressed twice, or something else pressed meanwhile: it gives way. So does the page one is on when it is asked for again. Browsers do the same: a Back
// never leads to where somebody is already
let coming = ''; nav.go = to => { const u = new URL(to, location.origin); if (u.origin !== location.origin) { location.href = to; return; } closeAll(); leave(); const at = u.pathname + u.search, over = coming ? coming === history.state?.id : at === now.url && at === address(); history[over ? 'replaceState' : 'pushState'](name(), '', at + u.hash); coming = history.state.id; show(); }; nav.again = () => { away.delete(now.id); show('again'); };
document.addEventListener('click', e => { const a = e.target.closest?.('a[data-nav], a[href^="#"]'); if (!a || e.metaKey || e.ctrlKey || e.shiftKey || e.altKey || e.button || a.target) return; e.preventDefault(); const u = new URL(a.href); if (u.pathname === location.pathname && u.search === location.search && u.hash) { history.replaceState(history.state, '', u.hash); part(true); return; } nav.go(a.getAttribute('href')); });
addEventListener('popstate', () => {
  closeAll(); coming = '';
  if (address() !== now.url || now.page?.hash) { leave(); show('back'); return; }
  // it still stands there: another part of it was asked for, or the next page had not come yet
  trip++; places.set(now.id, scrollY); now.id = sign(); $('#main').removeAttribute('aria-busy'); chrome(location.pathname); if (places.has(now.id)) scrollTo(0, places.get(now.id)); else part();
});

// A field takes so many letters, and a browser cuts off what is typed or pasted beyond that without a word; what was written with a Japanese keyboard, when a word is finished. (Safari hands over what still fits: nothing, once it is full)
const full = e => { const i = e.target, n = i.maxLength; if (!(n > 0) || typeof e.data !== 'string') return; const room = n - i.value.length + i.selectionEnd - i.selectionStart; if (e.type === 'compositionend' ? room <= 0 : !e.isComposing && (e.data.length > room || !e.data && room <= 0)) say(T.most(n), 5000); }; for (const t of ['beforeinput', 'compositionend']) document.addEventListener(t, full);

// ---- the bar at the top, the knob for all displays, the foot ----
const paintMe = () => { const m = state.me, a = $('#me'); a.replaceChildren(m && m.name ? face(m.id) : svg('<circle cx="12" cy="9" r="4"/><path d="M4.5 20c1-4 4-5.5 7.5-5.5s6.500 1.500 7.500 5.500"/>', '0 0 24 24', { class: 'line' }), el('span', {}, m && m.name ? m.name : T.me), m && m.unseen ? el('b', { class: 'unseen' }, T.unread(m.unseen)) : ''); a.toggleAttribute('data-new', !!(m && m.unseen)); };
const paintNight = () => { const n = $('#night'); n.setAttribute('aria-label', view.night ? T.night : T.day); n.setAttribute('aria-pressed', view.night); document.documentElement.toggleAttribute('data-night', view.night); $('meta[name=theme-color]').content = view.night ? '#0d1114' : '#dfe3e5'; };
const paintStill = () => { const b = $('#still'); if (b) { b.setAttribute('aria-pressed', view.still); b.setAttribute('aria-label', T.stillHint); b.replaceChildren(svg(view.still ? '<path d="M8 5.500l11 6.500-11 6.500z" fill="currentColor"/>' : '<path d="M8 6v12M16 6v12" stroke="currentColor" stroke-width="3.500" stroke-linecap="round"/>'), el('span', {}, view.still ? T.move : T.still)); } };
const paintSite = () => { const b = $('#banner'); b.textContent = state.site.banner || ''; b.hidden = !state.site.banner; };
function chrome(path) {
  document.documentElement.lang = state.lang; $('.skip').textContent = T.skip; $('#mark').textContent = T.site; const now = { s: '/', c: '/cars', w: '/wishes', b: '/new' }[path.split('/')[1]] && path.split('/').length > 2 ? { s: '/', c: '/cars', w: '/wishes', b: '/new' }[path.split('/')[1]] : path;
  $('#nav').replaceChildren(...Object.entries(T.nav).map(([h, w]) => link(h, { 'aria-current': h === now ? 'page' : null, class: h === '/new' ? 'plus' : null }, svg(ICON[h], '0 0 24 24', { class: 'line' }), el('span', {}, w)))); paintMe(); paintNight();
  const bar = $('#scenes'); bar.hidden = !(/^\/(|cars|ranking|me)$/.test(path) || /^\/[scbu]\//.test(path)); bar.setAttribute('aria-label', T.scene); bar.replaceChildren(el('b', {}, T.scene), el('div', { class: 'keys' }, [['', T.each], ...Object.entries(T.scenes).filter(([k]) => k !== 'none')].map(([k, w]) => press(() => { view.scene = k; knobs(); turn('scene'); }, { 'data-scene': k }, w))), press(() => { view.still = !view.still; keep.set('still', view.still); paintStill(); calm(); }, { id: 'still' })); paintStill(); knobs();
  paintSite();
  $('#foot').replaceChildren(el('p', {}, T.foot), el('nav', {}, Object.entries(T.links).map(([h, w]) => h.endsWith('.xml') ? el('a', { href: h }, w) : link(h, {}, w)), press(() => { state.lang = state.lang === 'en' ? 'ja' : 'en'; keep.set('lang', state.lang); away.clear(); nav.again(); }, { class: 'quiet', lang: state.lang === 'en' ? 'ja' : 'en' }, T.lang)));
}
$('#night').addEventListener('click', () => { view.night = !view.night; keep.set('night', view.night); paintNight(); turn(); });
document.addEventListener('me', paintMe); addEventListener('storage', e => { if (e.key === 'who') refreshMe(); if (/^(car|only)$/.test(e.key)) { state.cars++; now.page?.back?.(); } });       // in another tab somebody signed in or out: this one doesn't go on under the old name. Or they said which car they have: what stands here is about that one from now on, too
// the assistant says in which situation its change shows best: the knobs turn by themselves (the workbench asks for it)
document.addEventListener('knobs', e => { const { scene, night } = e.detail; if (scene) view.scene = scene; knobs(); if (scene) $('#scenes .keys [aria-pressed=true]')?.scrollIntoView({ block: 'nearest', inline: 'center' }); if (night !== undefined) { view.night = night; paintNight(); } });
// The situations are those of the car on view: one with an engine is never charged. Where others are, it is parked (runner.js), and so the knob says
const knobs = () => { const engine = !!now.page?.engine?.(), charged = /^(charging|quick)$/; for (const b of $('#scenes .keys')?.children || []) { const s = b.dataset.scene; b.hidden = engine && charged.test(s); b.setAttribute('aria-pressed', s === (engine && charged.test(view.scene) ? 'parked' : view.scene)); } };

// What the operators say to everybody and what they have closed, and what has happened to whoever is here. A tab on a phone stays open for days: so both are asked for once more when somebody comes back to it or turns the page,
// every ten and every five minutes at most
let heard = 0, met = 0; const hear = () => { heard = Date.now(); return api('/site').then(s => { state.site = s; }, () => {}); }, who = () => { met = Date.now(); return refreshMe(); };
const news = () => { if (document.hidden) return; if (Date.now() - heard > 6e5) hear().then(paintSite); if (state.me && Date.now() - met > 3e5) who(); };
state.asked = Promise.all([who(), hear()]); state.asked.then(() => chrome(location.pathname));
// loaded once more, by its reader or because the phone had thrown it away: it begins where it was left, and so do the pages before it
const place = () => { places.set(now.id, scrollY); visit.set('places', [...places].slice(-30)); }; addEventListener('pagehide', place); document.addEventListener('visibilitychange', () => { if (document.hidden) place(); else news(); });
for (const [id, y] of visit.get('places') || []) places.set(id, y); show(places.has(history.state?.id) ? 'back' : 'new');
