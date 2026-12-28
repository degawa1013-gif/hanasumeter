// SPDX-License-Identifier: MIT
// The frame around one running screen. It starts a Worker (runner.js) for the program and one for each background program that came along, asks them for a turn up to 20 times a second, shows the picture,
// passes on touches, plays sounds, passes on the fonts the page gives it, and ends them when they don't answer. The page of the site talks only to this file, with messages.
'use strict';
(() => {
  const el = document.getElementById('screen'), cx = el.getContext('2d', { alpha: false }), W = 320, H = 240, PATIENCE = 3600;
  const up = m => parent.postMessage(m, '*');
  const able = () => { try { return typeof Worker === 'function' && !!new OffscreenCanvas(1, 1).getContext('2d').drawImage && typeof OffscreenCanvas.prototype.transferToImageBitmap === 'function'; } catch { return false; } };
  if (!able()) { up({ hana: 'cannot' }); return; }
  // all of it stands inside one function: a program may use any name it likes for its own things
  const url = URL.createObjectURL(new Blob(['(() => {\n', ...[...document.querySelectorAll('script[type="text/plain"]')].map(s => s.textContent + '\n'), '})();'], { type: 'text/javascript' }));

  // ---- engines: one Worker for each program, as on the gadget. It is born with its program and ends with it, so nothing that a program did to its world is there for the next one ----
  let crew = [], order = null, shared = new Map(), last = 0, steady = false, paused = false, shown = false, began = 0, sound = false;
  const say = (e, m, give) => e.w.postMessage(m, give || []), stop = () => { for (const e of crew) { e.w.onmessage = e.w.onerror = null; e.w.terminate(); } crew = []; hush(); };
  // spent: it took too much time or memory. The page doesn't start such a program again by itself
  const broke = (message, more) => { const m = { hana: 'error', line: 0, spent: '', ...more, message: String(message || 'the program could not start').slice(0, 300) }; stop(); order = null; up(m); }, words = (ja, en) => order?.lang === 'en' ? en : ja;
  const born = p => { const e = { w: new Worker(url), code: p.code, back: !!p.name, on: false, busy: false, asked: 0, took: 0, waited: 0, many: 0, sheets: new Set(), files: new Set() }; e.w.onmessage = x => heard(e, x.data || {}); e.w.onerror = x => { x.preventDefault(); broke(x.message); }; return e; };
  // a posted file may bring background programs along: each stands below a line  // ===== hana.program: NAME =====  (the same as in server/code.mjs). Empty lines in front, so the numbers in error messages stay right
  const PART = /^\/\/ ={3,} hana\.program: ([A-Za-z0-9_-]{1,16}) =*[ \t]*$/;
  const split = code => { const l = [{ name: '', code: [] }]; code.split('\n').forEach((x, i) => { const m = PART.exec(x); if (m) l.push({ name: m[1], code: Array(i + 1).fill('') }); else l.at(-1).code.push(x); }); return l.map(p => ({ name: p.name, code: p.code.join('\n') })); };
  // the background programs first, as on the gadget, where they have been running for long: the screen begins when each of them has had its first turn
  const go = e => { e.on = true; say(e, { ...order, do: 'run', code: e.code, back: e.back, shared: [...shared] }); };
  const run = m => { stop(); order = m; shared = new Map(Object.entries(m.shared || {}).map(([k, v]) => [k, typeof v === 'number' ? v : JSON.stringify(v)])); began = performance.now(); shown = false; const [own, ...back] = split(m.code); crew = [...back, own].map(born); crew.filter(e => e.back || crew.length === 1).forEach(go); };

  // ---- turns and pictures. After a turn a program rests twice as long as it took: so none keeps a phone busy for more than a third of the time ----
  const tick = now => {
    const gap = Math.min(100, now - last); last = now; if (paused || !order) return;
    for (const e of crew) if (!e.on) continue; else if (e.busy) { if ((e.waited += gap) > PATIENCE) return broke(words('計算が終わらないので止めました', 'it kept computing without end, so it was stopped'), { spent: 'time' }); }
      else if (now - e.asked >= Math.max(45, e.took * 3)) { e.asked = now; e.busy = true; e.waited = e.many = 0; say(e, { do: 'tick' }); }
  };
  const frame = now => { requestAnimationFrame(frame); tick(now); };
  requestAnimationFrame(frame); setInterval(() => up({ hana: 'alive' }), 2000);       // the page can't see it otherwise when a browser has ended this frame, because its memory was full
  // a browser slows down or stops the frames of whatever is out of sight. That is right for a list, but not where a program is being tried
  setInterval(() => { if (steady) tick(performance.now()); }, 50);
  const some = (l, most) => Array.isArray(l) ? l.slice(0, most) : [], pairs = (o, most) => { const l = []; for (const k in o) { if (l.length === most) break; l.push([k, o[k]]); } return l; }, short = x => typeof x === 'string' || typeof x === 'number' ? String(x).slice(0, 300) : '';
  const heard = (e, m) => {
    // one answer comes for each turn, and besides it only questions for fonts. More than that is an attempt to keep the page busy
    if (++e.many > 400) return broke(words('知らせが多すぎるので止めました', 'it sent far too many messages, so it was stopped'), { spent: 'time' });
    if (m.hana === 'frame') {
      e.busy = false; e.took = performance.now() - e.asked; if (m.picture) { cx.drawImage(m.picture, 0, 0, el.width, el.height); m.picture.close(); if (!shown && (!m.waiting || performance.now() - began > 2500)) { shown = true; up({ hana: 'drawn' }); } }
      // runner.js sends few of each, and short ones. A program lives in the same world as runner.js and can change its tools (slice, String). Whoever gets past it sends no more to the page either, and nothing longer
      for (const b of some(m.beeps, 40)) beep(b); for (const [id, t] of pairs(m.tones, 8)) tone(id, t); for (const [name, detail] of pairs(m.acts, 32)) up({ hana: 'act', name: short(name), detail: short(detail) }); for (const [level, text] of some(m.logs, 60)) up({ hana: 'log', level: short(level), text: short(text) }); for (const [kind, what] of some(m.notes, 60)) up({ hana: 'note', kind: short(kind), what: short(what) });
      if (m.bright) up({ hana: 'brightness', value: +m.bright || 0 }); if (m.tapped) up({ hana: 'tapped' });
      // what programs share: the others hear of it, and one that starts later finds it
      const others = crew.filter(x => x !== e && x.on); if (m.shared) { const l = some(m.shared, 200); for (const [k, v] of l) v === undefined ? shared.delete(k) : shared.set(k, v); for (const x of others) say(x, { do: 'shared', list: l }); } if (m.puts) { const l = some(m.puts, 20); for (const x of others) say(x, { do: 'puts', list: l }); }
      if (e.back) { e.back = 'ready'; const own = crew.at(-1); if (!own.on && crew.every(x => x === own || x.back === 'ready')) go(own); }
    } else if (m.hana === 'font') { e.sheets.add(short(m.q)); ask(e, 'font', short(m.q)); } else if (m.hana === 'file') { e.files.add(short(m.url)); ask(e, 'file', short(m.url)); }
    // its fonts have come: once more from the beginning, now with everything at hand
    else if (m.hana === 'again') run({ ...order, again: true, fonts: { sheets: [...e.sheets].map(q => got.get('font' + q)).filter(Boolean), files: [...e.files].map(q => got.get('file' + q)).filter(Boolean) } });
    else if (m.hana === 'error') broke(m.message, { line: +m.line || 0, spent: short(m.spent), tapping: !!m.tapping });
  };

  // ---- fonts: this frame has no network. The page around it is asked for them, once for each ----
  const got = new Map(), askers = new Map(), ask = (e, what, q) => { const k = what + q; if (got.has(k)) return say(e, got.get(k)); if (askers.has(k)) return void askers.get(k).add(e); askers.set(k, new Set([e])); up({ hana: what, q }); };
  const give = (k, m) => { got.set(k, m); for (const e of askers.get(k) || []) if (crew.includes(e)) say(e, m); askers.delete(k); };

  // ---- sounds, quieter than the program thinks, and only when the visitor wants them ----
  let audio = null, free = 0; const tones = new Map(), loud = (v, most) => Math.min(most, Math.max(0, +v || 0) * most);
  const sounding = () => { try { audio ||= new (window.AudioContext || window.webkitAudioContext)(); if (audio.state === 'suspended') audio.resume(); return audio; } catch { return null; } };
  const quiet = id => { try { tones.get(id)?.o.stop(); } catch { /* already */ } tones.delete(id); }, hush = () => { for (const id of [...tones.keys()]) quiet(id); };
  const beep = ([hz, ms, volume]) => {                 // one after another, however quickly they are asked for
    if (!sound || !sounding()) return; const at = Math.max(audio.currentTime + .02, free), d = Math.min(5, Math.max(.005, ms / 1000)); if (at - audio.currentTime > 10) return; free = at + d; if (!(hz >= 20 && hz <= 12000)) return;
    const o = audio.createOscillator(), g = audio.createGain(), v = loud(volume, .25); o.frequency.value = hz; g.gain.setValueAtTime(0, at); g.gain.linearRampToValueAtTime(v, at + .004); g.gain.setValueAtTime(v, at + d - .004); g.gain.linearRampToValueAtTime(0, at + d); o.connect(g).connect(audio.destination); o.start(at); o.stop(at + d);
  };
  const tone = (id, [type, hz, volume]) => {
    if (!(volume > 0)) return quiet(id); if (!sound || !sounding()) return; let t = tones.get(id); if (t && t.type !== type) { quiet(id); t = null; }
    if (!t) { if (tones.size >= 4) return; const g = audio.createGain(); let o; if (type === 'noise') { const n = audio.createBuffer(1, audio.sampleRate, audio.sampleRate), d = n.getChannelData(0); for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1; o = audio.createBufferSource(); o.buffer = n; o.loop = true; } else { o = audio.createOscillator(); if (/^(sine|triangle|square|sawtooth)$/.test(type)) o.type = type; } g.gain.value = 0; o.connect(g).connect(audio.destination); o.start(); tones.set(id, t = { o, g, type }); }
    if (t.o.frequency) t.o.frequency.setTargetAtTime(Math.min(12000, Math.max(20, +hz || 20)), audio.currentTime, .02); t.g.gain.setTargetAtTime(loud(volume, .2), audio.currentTime, .02);
  };

  // ---- touches, told apart as on the gadget (hana_ui.c): a finger that stays within 14 pixels is a tap, or a long press after 0.7 seconds, and then no tap any more ----
  const TAP = 14, spot = e => { const r = el.getBoundingClientRect(), at = (v, from, size, most) => Math.max(0, Math.min(most - 1, Math.round((v - from) / size * most))); return [at(e.clientX, r.left, r.width, W), at(e.clientY, r.top, r.height, H)]; };
  let from = null, now = null, held = 0, long = false; const touch = (kind, [x, y]) => { const e = crew.at(-1); if (e?.on) say(e, { do: 'touch', kind, x, y }); }, still = () => Math.abs(now[0] - from[0]) < TAP && Math.abs(now[1] - from[1]) < TAP;
  el.addEventListener('pointerdown', e => { if (sound) sounding(); from = now = spot(e); long = false; try { el.setPointerCapture(e.pointerId); } catch { /* fine without */ } touch('down', from); clearTimeout(held); held = setTimeout(() => { if (from && still()) { long = true; touch('hold', from); } }, 700); });
  el.addEventListener('pointermove', e => { if (!from) return; const p = spot(e); if (Math.abs(p[0] - now[0]) > 2 || Math.abs(p[1] - now[1]) > 2) { now = p; touch('move', p); } });
  for (const t of ['pointerup', 'pointercancel']) el.addEventListener(t, () => { if (!from) return; clearTimeout(held); touch('up', now); if (t === 'pointerup' && !long && still()) touch('tap', from); from = null; });
  el.addEventListener('contextmenu', e => e.preventDefault());

  // ---- orders from the page ----
  const ORDERS = {
    run(m) { sound = !!m.sound; steady = !!m.steady; paused = false; run({ code: String(m.code), car: m.car && typeof m.car === 'object' ? m.car : null, scene: m.scene, hour: m.hour, offset: m.offset, lang: m.lang, data: m.data, shared: m.shared, storage: m.storage }); },
    scene(m) { if (order) order.scene = m.scene; for (const e of crew) if (e.on) say(e, { do: 'scene', scene: m.scene }); },
    pause(m) { paused = !!m.on; if (paused) hush(); }, sound(m) { sound = !!m.on; if (sound) sounding(); else hush(); }, stop() { order = null; stop(); }, taps() { const e = crew.at(-1); if (e?.on) say(e, { do: 'taps' }); },
    shot(m) { let u = null; try { u = shown ? el.toDataURL('image/png') : null; } catch { /* none then */ } up({ hana: 'shot', id: m.id, url: u }); },
    // which colours and words are in a program: that needs a Worker, but none that is running something
    parts(m) { const w = new Worker(url), end = list => { w.terminate(); clearTimeout(late); up({ hana: 'parts', id: m.id, list }); }, late = setTimeout(() => end(null), 8000); w.onmessage = e => end(e.data.list); w.onerror = e => { e.preventDefault(); end(null); }; w.postMessage({ do: 'parts', code: String(m.code) }); },
    faces(m) { give('font' + m.q, { do: 'faces', q: String(m.q), list: m.list || [] }); }, file(m) { give('file' + m.q, { do: 'file', url: String(m.q), data: m.data || null }); },
  };
  addEventListener('message', e => { const m = e.data || {}; if (e.source === parent && Object.hasOwn(ORDERS, m.do)) ORDERS[m.do](m); });
  up({ hana: 'here' });
})();
