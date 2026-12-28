// SPDX-License-Identifier: MIT
// Running screens. A handful of frames for what is in sight, pictures for the rest, and one knob for all: what the car is doing, day or night.
import { T, api, el, keep, phone, press, state, svg, visit } from './kit.js';
import { readCarFile } from './carfile.js';
import { giveFont } from './fonts.js';
import { showCar } from './tags.js';

const h = new Date().getHours();
// scene '': every screen in the situation its maker chose
export const view = { scene: '', night: keep.get('night') ?? (h >= 18 || h < 6), still: keep.get('still') ?? (matchMedia('(prefers-reduced-motion: reduce)').matches || !!navigator.connection?.saveData) };
const MOST = () => phone.matches ? 3 : 9, near = new Set(), players = new Map(), kept = new Map();
// what a post is known by when its program was stopped: the same in a list and on its own page
export const markOf = s => `${s.kind} ${s.id} ${s.updated}`;
// the program of a post, asked for once
export const program = s => { const k = s.id + s.updated; if (!kept.has(k)) kept.set(k, api(`/play/${s.id}?v=${s.updated}`).then(p => s.kind === 'car' ? { code: CAR, sample: { car: cardOf(s, p.code) } } : p).then(p => ({ ...p, mark: markOf(s) })).catch(e => { kept.delete(k); throw e; })); return kept.get(k); };

// On the operators' page nothing starts by itself: whatever a program does, they must be able to take it down. They see its picture, and a touch starts it
export const quiet = () => location.pathname.startsWith('/admin');

// ---- programs that were stopped because they took all the time or memory, and what was said then. They don't start again by themselves on this visit: not in a list, not on their own page, not after a reload ----
const spent = new Map(visit.get('spent', [])), sum = s => { let h = s.length; for (let i = 0; i < s.length; i++) h = Math.imul(h, 31) + s.charCodeAt(i) | 0; return h; }, mark = p => p.what.mark ??= sum(p.what.code);
const remember = (marks, how) => { for (const k of marks) spent.set(k, how); visit.set('spent', [...spent].slice(-50)); };
// What a program piles up in ordinary objects and text no browser tells. When its memory is full, Chrome ends the frames, and others throw the whole page away and load it again. What ran at that moment counts as stopped, too
const running = () => visit.set('running', document.hidden ? null : [...players.values()].filter(p => p.ran).map(mark)); addEventListener('pagehide', () => visit.set('running', null));
if (performance.getEntriesByType('navigation')[0]?.type === 'reload') remember(visit.get('running', null) || [], [T.full, 0]);
// a frame that is alive says so every two seconds (host.js)
setInterval(() => { if (!document.hidden) for (const p of players.values()) if (p.ran && ++p.silent > 4) { remember([mark(p)], [T.full, 0]); p.halt([T.full, 0]); } }, 2500);

export class Player {
  // alone: the one screen a page is about. asked: a person wants it to run now
  constructor(glass, get, opt = {}) { Object.assign(this, { glass, get, opt, sound: false, asked: !!opt.asked }); players.set(glass, this); if (!opt.alone) { seen.observe(glass); if (quiet()) this.rest(); } }
  async on() {
    if (this.frame || this.rests) return; const f = this.frame = el('iframe', { sandbox: 'allow-scripts', title: this.opt.title || '', tabindex: this.opt.touch ? '0' : '-1', src: '/play/', allow: 'autoplay', loading: 'eager' });
    this.hear = e => { if (e.source === f.contentWindow) this.got(e.data || {}); }; addEventListener('message', this.hear); this.glass.append(f);
    try { this.what = await this.get(); } catch { this.off(); return; } this.play();
  }
  post(m) { if (this.frame && this.ready) this.frame.contentWindow.postMessage(m, '*'); }
  got(m) {
    this.silent = 0;
    if (m.hana === 'here') { this.ready = true; this.play(); }
    else if (m.hana === 'font' || m.hana === 'file') { const f = this.frame; giveFont(m, a => { if (this.frame === f) this.post(a); }); }
    else if (m.hana === 'cannot') { this.off(); this.opt.cannot && this.opt.cannot(); }
    else if (m.hana === 'drawn') { this.lit = true; this.glass.classList.add('on'); if (view.still && !this.opt.alone && !this.asked) this.post({ do: 'pause', on: true }); if (!this.wrong && this.opt.drawn) this.opt.drawn(); }
    else if (m.hana === 'error') { const how = [String(m.message).slice(0, 300), +m.line || 0]; if (m.spent && this.ran) { remember([mark(this)], how); this.halt(how); } else { this.wrong = true; this.opt.error && this.opt.error(...how, !!m.tapping); } }
    else if (m.hana === 'note') this.opt.note && this.opt.note(String(m.kind), String(m.what || ''));
    else if (m.hana === 'tapped') this.opt.tapped && this.opt.tapped();
    else if (m.hana === 'brightness') this.frame.style.filter = `brightness(${(.62 + .38 * Math.min(100, Math.max(0, +m.value || 80)) / 100).toFixed(2)})`;
    else if (m.hana === 'act') this.opt.acts && this.opt.acts(String(m.name), String(m.detail || ''));
    else if (m.hana === 'parts') this.opt.parts && this.opt.parts(Array.isArray(m.list) ? m.list : null);
    else if (m.hana === 'shot' && this.wait) { this.wait(typeof m.url === 'string' && m.url.startsWith('data:image/png;base64,') ? m.url : null); this.wait = null; }
  }
  // ten seconds without a picture, in sight of somebody: that is a fault, too
  dark() { clearTimeout(this.slow); if (this.opt.dark) this.slow = setTimeout(() => { if (!this.frame || this.wrong || this.lit) return; if (document.hidden) return this.dark(); this.wrong = true; this.opt.dark(); }, 10e3); }
  play() {
    if (!this.ready || !this.what || !this.frame) return; const how = !this.asked && spent.get(mark(this)); if (how) return this.halt(how); this.start?.remove(); this.wrong = this.lit = false; this.ran = true; running(); this.dark();
    this.frame.style.filter = ''; this.post({ do: 'run', code: this.what.code, data: this.what.sample || {}, car: this.what.madeFor || null, scene: this.opt.scene || view.scene || this.opt.own || 'driving', hour: this.opt.hour ?? (view.night ? 21.5 : 12), lang: state.lang, sound: this.sound, offset: this.opt.offset || 0, steady: !!this.opt.steady });
  }
  // its program was stopped, now or before
  halt(how) { this.wrong = true; this.rest(); this.opt.error && this.opt.error(...how); }
  // Nothing runs until somebody touches it. The memory comes back only when the frame goes; the workbench gets a fresh one, for its lists of colours and words. In a list, where the glass is a link, only the picture is left
  rest() {
    const own = this.opt.alone, ran = this.ran; this.asked = false; this.glass.classList.remove('on'); if (ran || !own) this.off(); if (!own) this.rests = true; else if (ran) this.on(); if (this.glass.localName === 'a') return;
    this.start ||= press(() => { this.start.remove(); this.rests = false; this.asked = true; this.frame ? this.play() : this.on(); }, { class: 'start', 'aria-label': own ? null : `${T.move}: ${this.opt.title}` }, svg('<path d="M8 5.500l11 6.500-11 6.500z"/>'), own ? el('span', {}, T.again) : null); this.glass.append(this.start);
  }
  // the situation changes while the program goes on, as in a real car
  scene() { if (this.wrong || !this.ready || !this.what || (view.still && !this.opt.alone)) return this.play(); this.post({ do: 'scene', scene: view.scene || this.opt.own || 'driving' }); }
  show(what) { this.asked &&= what.code === this.what?.code; this.what = what; this.get = async () => what; this.play(); }
  loud(v) { this.sound = v; this.post({ do: 'sound', on: v }); }
  parts(code) { this.post({ do: 'parts', code }); }
  // twenty touches all over the screen, as in the gadget's rehearsal
  taps() { this.post({ do: 'taps' }); }
  shot() { return new Promise(r => { this.wait = r; this.post({ do: 'shot' }); setTimeout(() => { if (this.wait === r) { this.wait = null; r(null); } }, 2500); }); }
  off() { if (!this.frame) return; clearTimeout(this.slow); removeEventListener('message', this.hear); this.glass.classList.remove('on'); this.frame.remove(); this.frame = null; this.ready = this.ran = false; running(); }
  end() { this.off(); this.start?.remove(); players.delete(this.glass); seen.unobserve(this.glass); }
  // its page was put away and is back
  again() { players.set(this.glass, this); if (!this.opt.alone) seen.observe(this.glass); }
}
let soon; export const settle = () => { clearTimeout(soon); soon = setTimeout(() => {
  const mid = innerHeight / 2, order = [...near].filter(g => g.isConnected).map(g => [Math.abs(g.getBoundingClientRect().top + g.offsetHeight / 2 - mid), g]).sort((a, b) => a[0] - b[0]).map(x => x[1]), live = new Set(document.hidden ? [] : order.slice(0, MOST()));
  for (const [g, p] of players) if (!g.isConnected) p.end(); else if (!p.opt.alone) live.has(g) ? p.on() : quiet() ? p.rests || p.rest() : p.off();
}, 140); };
const seen = new IntersectionObserver(es => { for (const e of es) e.isIntersecting ? near.add(e.target) : near.delete(e.target); settle(); }, { rootMargin: '60px' });
addEventListener('scroll', settle, { passive: true }); addEventListener('resize', settle); document.addEventListener('visibilitychange', () => { for (const p of players.values()) if (p.opt.alone) p.post({ do: 'pause', on: document.hidden }); running(); settle(); });
export const turn = only => { for (const p of players.values()) if (!p.opt.scene) only === 'scene' ? p.scene() : p.play(); };
export const calm = () => { for (const p of players.values()) if (!p.opt.alone) p.post({ do: 'pause', on: view.still }); };
export const clear = keepers => { for (const p of [...players.values()]) if (!keepers.some(k => k.contains(p.glass))) p.end(); };

// ---- a car has no screen of its own, so the gadget shows what it reads there ----
const cardOf = (s, code) => { const f = readCarFile(code), nice = f.sigs.filter(x => x.typ !== null && x.count === 1 && x.unit), role = Object.fromEntries(Object.entries(f.roles).map(([k, n]) => [n, k])), charge = s.car !== 'standard-obd', SEEN = ['speed', ...(charge ? ['dash', 'soc'] : []), 'range', 'rpm', 'coolantTemp', 'fuelLevel', 'outside', 'temp1', 'volts', 'amps', 'v12', 'soh', 'odo', 'engineLoad', 'oilTemp'], at = x => SEEN.indexOf(role[x.name] || x.name) + 1 || 99, l = nice.sort((a, b) => at(a) - at(b)).slice(0, 24); const [make, model] = showCar(s.maker, s.facts, state.lang); return { maker: make, model: model || s.title, n: f.sigs.length, power: charge ? s.facts?.power : 'petrol', ja: state.lang === 'ja', rows: l.map(x => [state.lang === 'ja' ? x.ja || x.about : x.about, x.typ, x.unit]) }; };
const CAR = `const C = data.car || { maker: '', model: '', n: 0, rows: [] }, TONE = { petrol: '#ffb23e', diesel: '#ffb23e', hybrid: '#5fd08a', plugin: '#5fd08a', electric: '#5bb8ff' }[C.power] || '#cfd8dc';
const cut = (s, w) => { s = String(s).split(/[（(:;,]/)[0].trim(); if (ctx.measureText(s).width <= w) return s; while (s.length > 1 && ctx.measureText(s + '…').width > w) s = s.slice(0, -1); return s + '…'; };
function draw(t) {
  const night = new Date().getHours() >= 18, bg = night ? '#0a0d0f' : '#eef1f0', ink = night ? '#e8eeee' : '#1b2327', dim = night ? '#7d8a90' : '#66737a', on = car.live;
  ctx.fillStyle = bg; ctx.fillRect(0, 0, 320, 240); ctx.fillStyle = night ? TONE : ink; ctx.fillRect(0, 0, 320, 62);
  ctx.textBaseline = 'alphabetic'; ctx.fillStyle = bg; ctx.textAlign = 'left'; ctx.font = '15px sans-serif'; ctx.fillText(C.maker, 14, 21);
  let px = 30; do ctx.font = 'bold ' + px-- + 'px sans-serif'; while (px > 15 && ctx.measureText(C.model).width > 220); ctx.fillText(C.model, 14, 51);
  ctx.textAlign = 'right'; ctx.font = 'bold 32px "Barlow Condensed"'; ctx.fillText(String(C.n), 306, 40); ctx.font = '12px sans-serif'; ctx.fillText(C.ja ? '項目' : 'values', 306, 55);
  const per = 5, pages = Math.max(1, Math.ceil(C.rows.length / per)), page = Math.floor(t / 3200) % pages;
  C.rows.slice(page * per, page * per + per).forEach((r, i) => { const y = 92 + i * 31, v = !on ? NaN : r[1] * (1 + .02 * Math.sin(t / 600 + i * 2)), big = Math.abs(r[1]);
    ctx.fillStyle = dim; ctx.textAlign = 'left'; ctx.font = '15px sans-serif'; ctx.fillText(cut(r[0], 160), 14, y); ctx.fillStyle = ink; ctx.textAlign = 'right'; ctx.font = 'bold 23px "Barlow Condensed"'; ctx.fillText(v.toFixed(big >= 100 || Number.isInteger(r[1]) && big > 9 ? 0 : big >= 10 ? 1 : 2), 264, y + 2); ctx.fillStyle = dim; ctx.textAlign = 'left'; ctx.font = '13px sans-serif'; ctx.fillText(r[2], 271, y);
    ctx.fillStyle = night ? '#1a2125' : '#d8dedd'; ctx.fillRect(14, y + 10, 292, 1); });
}
requestAnimationFrame(function loop(t) { draw(t); setTimeout(() => requestAnimationFrame(loop), 180); });`;
