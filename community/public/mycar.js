// SPDX-License-Identifier: MIT
// Which car somebody has. It is asked in one dialog, from every page where it matters, and kept in this browser (kit.js, keep). The server hears of it only as long as somebody wants to see what works in it ("for", posts.mjs).
import { T, api, busy, dialog, el, input, keep, link, model, nav, number, onEnter, press, say, sentence, state, svg, within } from './kit.js';
import { lacks, readCarFile } from './carfile.js';

export const LEAF = 'nissan-leaf-ze1', OBD = 'standard-obd';
// The words for every value, and what the cars give that need no file from here (tools/make_data.py). Asked for once, and only where they are needed: before a page is shown, so that nothing on it moves when they come. have: they are here
let data = null, have = null; export const values = () => data ??= fetch('/values.json', { signal: within(12e3) }).then(async r => have = await r.json()).catch(e => { data = null; throw e; });
export const word = (V, n) => { const x = V.words[n]; return x ? (state.lang === 'ja' ? x[0].split('（') : x[1].split(/ ?[(:;,]/))[0] : n; };

// { key }: petrol, hybrid, electric (no file yet) or the one whose file is built in. Or a car file from here: key is its post, id what the gadget calls it, has the names it gives. What a browser remembers from before there were others looks a little different
export const mine = () => { const m = keep.get('car'); return m?.key ? m.has || T.mycar.names[m.key] ? m : null : m?.id && m.has ? { ...m, key: m.id, id: '' } : null; };
export const nameOf = m => T.mycar.names[m.key] || (m.maker ? model(m) : m.name);
// what the gadget in it says it is (car.info.id)
export const gadgetId = m => !m || m.key === 'electric' ? '' : /^(petrol|hybrid)$/.test(m.key) ? OBD : m.key === LEAF ? LEAF : m.id || '';
// one value more that a screen could show in such a car, as a wish: none that it shows already
const MORE = { engine: /^coolant/, battery: /^(temps?|battTemp.*)$/, any: /^outside/ };
export const also = (kind, shows = []) => { const k = [kind, 'any'].find(k => !shows.some(n => MORE[k].test(n))); return k ? T.mix.also[k] : ''; };
export const engine = m => !!m && (/^(petrol|hybrid)$/.test(m.key) || !!m.engine);
const can = (m, V) => ({ has: new Set(m.has || V.has[m.key]), id: gadgetId(m), electric: /^(electric|nissan-leaf-ze1)$/.test(m.key) || (m.power ?? (m.has && !m.engine ? 'electric' : '')) === 'electric' }); export const gives = async m => can(m, m.has ? null : await values());
export const isMine = s => { const m = mine(); return !!m && (s.car === OBD ? /^(petrol|hybrid)$/.test(m.key) : m.key === (s.built ? LEAF : s.id)); };
// Whoever says which car they have wants to see what works in it, and the bar says how many that are of how many: so the lists show only those from then on, until one touch shows everything again. In an electric car
// without a file nothing works that shows a value of the car: its driver keeps seeing everything
export const only = () => !!mine() && keep.get('only', false);
const set = m => { keep.set('car', m); keep.set('only', m ? m.key !== 'electric' : null); state.cars++; }, change = then => { state.cars++; then(); };
export const forMine = () => only() ? '&for=' + mine().key : '';

// a car file from here becomes somebody's car: f is what stands in it
export const take = (s, f, quietly) => { const m = !s ? { key: LEAF } : { key: s.id, id: f.id, no: s.no, maker: s.maker, facts: { model: s.facts.model, name: s.facts.name }, engine: !/^(electric|plugin)$/.test(f.kind === 'other' ? s.facts.power : f.kind), power: s.facts.power, has: f.provides }; if (quietly) keep.set('car', m); else set(m); };
export const drop = then => { set(null); say(T.mycar.unset); then(); };

const CAR = '<path d="M4 15v-3l2-5h12l2 5v3zM4 15v3h2.500v-3M20 15v3h-2.500v-3M4.500 12h15"/>';
export const pickCar = (then = nav.again) => {
  const M = T.mycar, now = mine(), done = m => { d.close(); set(m); if (m || now) say(m ? M.set(nameOf(m)) : M.unset); then(); if (m?.key === 'electric') waiting(); }, row = (on, act, b, ...small) => { const x = press(() => act(x), { class: 'pickcar', 'aria-pressed': !!on }, el('b', {}, b), ...small.filter(Boolean).map(t => el('small', {}, t))); return x; }, own = (key, small) => row(now?.key === key, () => done({ key }), key === 'electric' ? M.electric : M.names[key], small);
  // the files people have made are asked for by make and model, and the one that is built in stands with them
  const list = el('div', { class: 'picklist', 'aria-live': 'polite' }), find = input('', { type: 'search', maxlength: 40, placeholder: M.find, enterkeyhint: 'search', autocomplete: 'off' }), plain = t => t.normalize('NFKC').toLowerCase(), LEAFS = plain(Object.values(['日産', 'リーフ', 'Nissan Leaf ZE1', 'ニッサン']).join(' ')); let turn = 0, timer;
  const others = async () => {
    const mineTurn = ++turn, w = find.value.trim(), first = plain(w).split(/\s+/).every(x => LEAFS.includes(x)) ? [own(LEAF, M.built)] : []; list.replaceChildren(...first);
    try {
      const { cars } = await api(`/cars?built=0&sort=works&n=6${w ? '&q=' + encodeURIComponent(w) : ''}`); if (mineTurn !== turn) return;
      list.replaceChildren(...first, ...cars.map(s => row(isMine(s), b => busy(b, async () => { const f = readCarFile((await api('/cars/' + s.id)).code); if (!f.ok) throw new Error(T.net); take(s, f); d.close(); say(M.set(nameOf(mine()))); then(); }), model(s), [s.facts.years, T.cars.values(s.facts.values), s.works ? T.worksN(String(s.works)) : ''].filter(Boolean).join('　'))));
      if (w && !list.children.length) list.append(el('p', { class: 'dimmed' }, M.nobody(w)));
    } catch (e) { if (mineTurn === turn) list.append(el('p', { class: 'dimmed' }, e.message)); }
  };
  find.addEventListener('input', () => { clearTimeout(timer); timer = setTimeout(others, 350); }); onEnter(find, () => { clearTimeout(timer); others(); }); find.id = 'findcar';
  const d = dialog(M.h, el('p', { class: 'dimmed' }, M.p), el('h3', {}, M.own), own('petrol', M.how.petrol), own('hybrid', M.how.hybrid), el('h3', {}, M.file), el('div', { class: 'field' }, el('label', { for: 'findcar', class: 'unseen' }, M.find), find), list, el('h3', {}, M.rest), own('electric', M.how.electric), row(!now && keep.get('looks', false), () => { keep.set('looks', true); done(null); }, M.look, M.how.look)); d.classList.add('cars'); others(); return d;
};
// An electric car nobody has made a file for: nothing can be read in it yet. That is said, and what can be done about it
export const waiting = () => { const W = T.mycar.wait, d = dialog(W.h, el('p', {}, W.p), el('ol', { class: 'ways' }, el('li', {}, link('/cars', { on: { click: () => d.close() } }, W.find)), el('li', {}, W.study, sentence(() => W.say, { main: false }).node), el('li', {}, W.free, el('div', { class: 'row' }, press(() => { d.close(); keep.set('only', true); state.cars++; nav.go('/'); }, { class: 'btn small' }, W.see))))); return d; };

// Whoever has pressed one of these with the keyboard finds it again when the list, or the piece of the page around it, has been made anew
let pressed = ''; const again = (what, then) => () => { pressed = what; then(); }, back = (what, b) => { if (pressed === what) { pressed = ''; setTimeout(() => { if (document.activeElement === document.body) b.focus({ preventScroll: true }); }); } return b; };
// the car of now, or that there is none yet: one touch leads to the dialog. ways: the same as words, with the way out beside it
export const chip = (then = nav.again) => { const m = mine(), name = m ? nameOf(m) : T.mycar.pick; return back('car', press(() => pickCar(again('car', then)), { class: 'mycar' + (m ? ' on' : ''), 'aria-haspopup': 'dialog', 'aria-label': m ? `${T.mycar.is}: ${name}` : null }, svg(CAR, '0 0 24 24', { class: 'line' }), el('span', {}, name))); };
export const ways = then => [press(() => pickCar(then), { class: 'quiet' }, T.mycar.change), press(() => drop(then), { class: 'quiet' }, T.mycar.drop)];
// above a list: the car, the switch between what works in it and everything, and how many that are
export const bar = () => {
  const M = T.mycar, m = mine(), n = el('span', { class: 'dimmed' }), node = el('div', { class: 'carbar' }, chip(), m ? back('only', press(() => { keep.set('only', !only()); change(again('only', nav.again)); }, { class: 'only', 'aria-pressed': only() }, M.only)) : keep.get('looks', false) ? null : el('span', { class: 'dimmed' }, M.lead), n, m?.key === 'electric' ? press(waiting, { class: 'quiet' }, M.wait.more) : null);
  return { node, count: r => { if (m && r.fits !== undefined) n.textContent = M.count(number(r.fits), number(r.total)); } };
};
// Nothing in a list works in their car. Where there is nothing for any other either, the car isn't the reason: then that is said. all: asks for the same list without a car, others: what to say then
export const nothing = async (all, others) => await all().catch(() => true) ? el('div', { class: 'empty' }, el('p', {}, T.mycar.empty), press(() => { keep.set('only', false); change(nav.again); }, { class: 'btn' }, T.mycar.every)) : others();
// Beside a screen in a list that shows others, too: something of it stays empty in one's own car. What the server has chosen for this car needs no second look, and in an electric car without a file it would stand everywhere. ready: asked for before
// a list is drawn
const marks = () => { const m = mine(); return m && m.key !== 'electric' ? m : null; };
export const ready = () => { const m = marks(); return m && !m.has && !only() ? values().catch(() => {}) : null; };
export const lacking = s => { const m = marks(), its = m && (m.has || have) && s.kind === 'screen' && !s.fits ? can(m, have) : null, l = its ? lacks(s, its) : []; return l.length ? el('span', { class: 'lacks' }, l.some(n => /^(raw|engine|electric)$/.test(n)) ? T.mycar.not : s.needs.some(n => its.has.has(n)) ? T.mycar.lacks : T.mycar.bare) : null; };
