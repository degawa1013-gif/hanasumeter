// SPDX-License-Identifier: MIT
// The pieces the pages are made of: the gadget with its three touch points, a card, comments, reports.
import { $, T, api, dialog, draft, el, empty, face, fail, field, area, link, meet, model, named, nav, number, press, say, state, sure, tick, told, when, busy, svg } from './kit.js';
import { Player, program, quiet, settle } from './live.js';
import { isMine, lacking, pickCar, ready } from './mycar.js';

export const PATH = { screen: 'screens', car: 'cars', wish: 'wishes' }, HOME = { screen: '/s/', car: '/c/', wish: '/w/' };
export const at = s => `/${PATH[s.kind]}/${s.id}`;
const HEART = '<path d="M12 20s-7.2-4.5-7.2-10A4.2 4.2 0 0 1 12 7.2 4.2 4.2 0 0 1 19.2 10c0 5.5-7.2 10-7.2 10z"/>';

// ties: whom somebody follows, said on one page and known on the others. pressed: the same post may stand in a list that was put away, or twice on this page (a wish has two hearts)
// had: what the server has, liked or not and how many. One question at a time, and as many as it takes until it has what was pressed last. When none gets through, the heart shows what the server has
const ties = new Map(), pressed = new Map(), show = s => { for (const b of document.querySelectorAll(`.heart[data-of="${s.id}"]`)) paint(s, b); }; export const like = async s => {
  if (!s.had && pressed.has(s.id)) [s.liked, s.likes] = pressed.get(s.id); const asks = !!s.had, [was, n] = s.had ??= [!!s.liked, s.likes]; s.liked = !s.liked; s.likes = n + s.liked - was; show(s); if (asks) return;
  try { while (s.liked !== s.had[0]) { const on = s.liked; s.had = [on, (await meet(() => api(`${at(s)}/like`, { body: { on } }))).likes]; pressed.set(s.id, s.had); } } catch (e) { fail(e); } [s.liked, s.likes] = s.had; s.had = null; show(s);
};
let whose = null; document.addEventListener('me', () => { const id = state.me?.id || null; if (id !== whose) { whose = id; pressed.clear(); ties.clear(); } });       // what one person has pressed isn't true of the next
const mineOf = s => state.me && s.by.id === state.me.id;
const paint = (s, b) => { const word = s.kind === 'wish' ? T.too : T.like; b.setAttribute('aria-pressed', !!s.liked); b.lastChild.textContent = s.likes ? number(s.likes) : word; b.setAttribute('aria-label', `${word} ${s.likes}`); };
export const heart = (s, words = false) => { const b = press(() => mineOf(s) ? say(T.likesN(number(s.likes))) : like(s), { class: 'heart', 'data-of': s.id }, svg(HEART), el('span')); paint(s, b); if (words) b.classList.add('words'); b.again = () => { const p = pressed.get(s.id); if (p) { [s.liked, s.likes] = p; paint(s, b); } }; return b; };

// the gadget: glass above, three points below. Each point is one thing to do
export const unit = (s, opt = {}) => {
  const words = told(s), glass = opt.touch ? el('div', { class: 'glass touch' }) : quiet() && s.kind !== 'wish' ? el('div', { class: 'glass' }) : link(s.url, { class: 'glass', 'aria-label': words.title, tabindex: '-1' }), box = el('div', { class: 'unit' }, glass);
  if (s.kind === 'wish') { glass.classList.add('asks'); glass.append(el('p', {}, words.title)); }
  else {
    if (s.poster) glass.append(el('img', { src: s.poster, alt: '', loading: 'lazy', width: 640, height: 480 })); else glass.append(el('span', { class: 'plain' }, words.title));
    if (opt.live !== false) box.player = new Player(glass, opt.get || (() => program(s)), { offset: [...s.id].reduce((a, c) => a + c.charCodeAt(0), 0) % 60 - 20, title: words.title, own: s.scene, ...opt.player });
  }
  if (opt.points !== false) {
    const go = (hash, word, n) => opt.touch ? el('a', { href: hash }, el('span', {}, n ? `${word} ${number(n)}` : word)) : link(s.url + hash, {}, el('span', {}, n ? `${word} ${number(n)}` : word));
    box.append(el('div', { class: 'points' }, heart(s), ...(s.kind === 'screen' ? [go('#get', T.put), go('#mix', T.remix)] : s.kind === 'car' ? [go('#get', T.use), go('#tried', T.tried.works, s.works)] : [go('#make', T.build), go('#talk', T.talk, s.comments)])));
  }
  return box;
};
// What a program does besides drawing is shown, not done: words on the glass, a shake, and sound only when the visitor asks for it. The page of a screen and the workbench both have it
export const voice = box => {
  const note = el('div', { class: 'note', hidden: true }); let t, busy = 0; box.firstChild.append(note); const show = (w, ms = 2600) => { note.textContent = w; note.hidden = !w; clearTimeout(t); if (w && ms) t = setTimeout(() => { note.hidden = true; }, ms); };
  const loud = press(() => { const on = loud.getAttribute('aria-pressed') !== 'true'; loud.setAttribute('aria-pressed', on); loud.textContent = on ? T.soundOn : T.sound; box.player.loud(on); }, { class: 'btn small', 'aria-pressed': 'false' }, T.sound);
  return { show, loud: el('div', { class: 'row' }, loud), hears: acts => { loud.parentNode.hidden = !(acts || []).some(a => a === 'sound' || a === 'any'); }, acts: (n, d) => { if (n === 'vibrate') { box.classList.remove('shake'); void box.offsetWidth; box.classList.add('shake'); } const words = /^(notify|ask|mark)$/.test(n); if (T.acts[n] && (words || Date.now() > busy)) show(`${T.acts[n]} ${words ? d : ''}`); if (words) busy = Date.now() + 2600; } };       // a sound that comes with a notice doesn't cover its words
};
export const person = (p, more) => p.name ? link('/u/' + p.id, { class: 'who' }, face(p.id), el('span', {}, p.name), more) : el('span', { class: 'who' }, T.nobody);
export const facts = s => [s.picked ? el('span', { class: 'mark' }, T.pick) : null, s.kind === 'screen' && s.installs ? el('span', {}, T.installsN(number(s.installs))) : null, s.kind === 'car' && s.works ? el('span', {}, T.worksN(number(s.works))) : null, s.kind !== 'car' && s.remixes ? el('span', {}, s.kind === 'wish' ? T.wishes.made(number(s.remixes)) : T.remixN(number(s.remixes))) : null, s.state !== 'open' ? el('span', { class: 'mark dim' }, T.state[s.state]) : null];
export const caption = s => { const w = told(s); return el('div', { class: 'cap' }, link(s.url, { class: 'name' }, w.title), w.wish ? el('p', { class: 'wish' }, w.wish) : null, el('div', { class: 'by' }, person(s.by), s.kind === 'car' ? el('span', {}, model(s)) : null, s.kind === 'car' && isMine(s) ? el('span', { class: 'mark' }, T.mycar.is) : null, s.kind === 'wish' ? el('span', {}, when(s.listed)) : null, facts(s)), lacking(s)); };
export const card = s => el('article', { class: 'dev ' + s.kind }, unit(s), s.kind === 'wish' ? el('div', { class: 'cap' }, el('div', { class: 'by' }, person(s.by), el('span', {}, when(s.listed)), facts(s))) : caption(s));

// The operators have closed the door for posts, or only for cars. That is said where somebody begins, not by the last button after an hour of work (operators themselves may go on)
export const closed = car => (state.site.posting === false || (car && state.site.cars === false)) && state.me?.role !== 'admin' ? el('div', { class: 'state' }, el('b', {}, T.closed.h), el('p', {}, T.closed.p)) : null;

// a list that grows: ask(from) gives { screens|cars|wishes: [...], more, next }. next: where it goes on (a page can be empty and more follow: in a car that shows next to nothing). keys: whoever asks for more with the keyboard goes on with the first new one, not with the foot of the page
export const wall = (ask, none, draw = card) => {
  const grid = el('div', { class: 'grid' }), foot = el('div', { class: 'more' }); let from = 0, shown = 0, first = null;
  const load = async () => { const keys = foot.contains(document.activeElement); foot.replaceChildren(el('span', { class: 'dots', role: 'status', 'aria-label': T.loading })); try { let r, l; do { const going = first; first = null; [r] = await Promise.all([going || ask(from), ready()]); l = (r.screens || r.cars || r.wishes || []).map(draw); from = r.next; } while (!l.length && r.more); grid.append(...l); if (keys && l[0] && document.activeElement === document.body) (l[0].querySelector('.name') || l[0].querySelector('.glass')).focus({ preventScroll: true }); shown += l.length; foot.replaceChildren(...(!shown ? [await (none ? none() : empty(T.none))] : r.more ? [press(load, { class: 'btn' }, T.more)] : [])); settle(); } catch (e) { foot.replaceChildren(empty(e.message, e.code === 'car_gone' ? press(() => pickCar(), { class: 'btn' }, T.mycar.change) : press(load, { class: 'btn' }, T.retry))); } };
  return { nodes: [grid, foot], load, early: () => { first = ask(0); first.catch(() => {}); } };       // early: ask already, while the page still waits for something else
};

export const report = (path, what) => {
  let why = ''; const text = area('', { rows: 3, maxlength: 500 }), how = field(T.report.text, text), go = press(() => { if (!why) return tick($('input[name=why]', d), T.report.none); busy(go, async () => { await api(path + '/report', { body: { why, text: text.value } }); d.close(); say(T.report.sent); }); }, { class: 'btn main' }, T.report.send);
  const d = dialog(T.report.h, el('p', { class: 'dimmed' }, what), el('fieldset', { class: 'picks' }, el('legend', {}, T.report.which), Object.entries(T.report.why).filter(([k]) => k !== 'broken' || path.startsWith('/screens') || path.startsWith('/cars')).map(([k, w]) => el('label', {}, el('input', { type: 'radio', name: 'why', value: k, on: { change: () => { why = k; how.firstChild.textContent = k === 'broken' ? T.report.toMaker : T.report.text; } } }), el('span', {}, w)))), how, el('div', { class: 'row' }, go, press(() => d.close(), { class: 'btn' }, T.cancel)));
};

export const talk = (s, open = true) => {
  const list = el('ul', { class: 'talk' }), foot = el('div', {}), box = draft(area('', { rows: 2, maxlength: 400, 'aria-label': T.talkAsk, placeholder: T.talkAsk }), 'talk.' + s.id), go = el('button', { class: 'btn small', type: 'submit' }, T.talkSend); let last;
  const row = x => { const li = el('li', { class: x.tone, 'data-id': x.id }, el('div', { class: 'by' }, person(x.by, x.maker ? el('i', {}, T.maker) : null), x.tone ? el('b', { class: x.tone }, T.tried[x.tone]) : null, el('time', {}, when(x.at)), x.state !== 'open' ? el('span', { class: 'mark dim' }, T.state[x.state === 'wait' ? 'wait' : 'held']) : null), el('p', {}, x.text), el('div', { class: 'row tiny' }, x.mine ? press(() => sure(T.talkDel, T.talkDelP(x.text), T.talkDel, async () => { await api('/comments/' + x.id, { method: 'DELETE' }); li.remove(); }), { class: 'quiet' }, T.talkDel) : null, x.by.id !== state.me?.id ? press(() => report('/comments/' + x.id, x.text), { class: 'quiet' }, T.report.h) : null)); return li; };
  const load = async () => { try { const r = await api(`${at(s)}/comments${last ? '?before=' + last : ''}`); list.append(...r.comments.map(row)); if (r.comments.length) last = r.comments.at(-1).id; foot.replaceChildren(...(!list.children.length ? [el('p', { class: 'dimmed' }, T.talkNone)] : r.more ? [press(load, { class: 'quiet' }, T.talkMore)] : [])); } catch (e) { foot.replaceChildren(press(load, { class: 'quiet' }, T.retry)); } };
  // the same one may stand there already: sent again because the answer was lost
  const add = x => { $(`[data-id="${x.id}"]`, list)?.remove(); list.prepend(row(x)); $('.dimmed', foot)?.remove(); };
  const send = (o = {}) => named(() => busy(go, async () => { try { const x = await api(`${at(s)}/comments`, { body: { text: box.value, ...o } }); box.value = ''; box.sent(); add(x); } catch (e) { if (e.code !== 'private') throw e; askPrivate(e.more.found, () => send({ ...o, sure: true })); } }));
  const node = el('section', { id: 'talk', class: 'talks' }, el('h2', { class: 'sec' }, T.talkH), open && state.site.comments !== false ? el('form', { class: 'write', on: { submit: e => { e.preventDefault(); if (box.value.trim()) send(); else box.focus(); } } }, box, go) : el('p', { class: 'dimmed' }, T.talkOff), list, foot); return { node, load, add };
};
// something looks private: show what and where, and let the person decide
const leaking = l => el('ul', { class: 'found' }, l.map(f => el('li', {}, el('b', {}, T.form.leak[f.what] || f.what), ' ', el('code', {}, f.text), f.where === 'code' ? ` ${T.form.line(f.line)}` : '')));
export const askPrivate = (found, yes) => { const d = dialog(T.form.private, el('p', {}, T.form.privateP), leaking(found), el('div', { class: 'row' }, press(() => d.close(), { class: 'btn main' }, T.edit), press(() => { d.close(); yes(); }, { class: 'btn' }, T.form.sure))); };

// what looked private is gone from the new version, but not from earlier ones: offer to take those away, too
export const older = (path, old) => { if (!old?.versions.length) return; const d = dialog(T.older.h, el('p', {}, T.older.p(old.versions.map(n => T.version(n)).join(T.and))), leaking(old.found), el('div', { class: 'row' }, press(async () => { d.close(); try { for (const n of old.versions) await api(`${path}/versions/${n}`, { method: 'DELETE', body: {} }); say(T.deleted); nav.again(); } catch (e) { fail(e); } }, { class: 'btn main' }, T.older.go), press(() => d.close(), { class: 'btn' }, T.older.keep))); };
export const dropVersion = (path, n, then) => sure(T.dropVersion, T.dropVersionP(n), T.delYes, async () => { await api(`${path}/versions/${n}`, { method: 'DELETE', body: {} }); say(T.deleted); then(); });

// again: the page was put away, and meanwhile they were followed on another one
export const followButton = (id, on) => { const b = press(() => busy(b, async () => { on = (await meet(() => api(`/people/${id}/follow`, { body: { on: !on } }))).on; ties.set(id, on); state.tied++; show(); }), { class: 'btn small' }), show = () => { b.textContent = on ? T.following : T.follow; b.setAttribute('aria-pressed', on); }; b.again = () => { on = ties.get(id) ?? on; show(); }; show(); return b; };
export const goto = s => nav.go(s.url);
