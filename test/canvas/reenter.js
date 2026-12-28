// SPDX-License-Identifier: MIT
// What a program can do to the drawing engine while the engine is reading an argument: valueOf, toString and getters run the program's own code. Here every method and property gets such an
// argument, and that code changes the very thing that is being worked on (saves, restores, resets, resizes it, draws on it ...). The same with setters in Object.prototype and with the built-in
// constructors replaced. Nothing may read or write memory that has moved: test/test_canvas.py runs this with address and undefined-behaviour checks, in parts (shared.from, shared.to).
const from = shared.from ?? 0, to = shared.to ?? 0, jobs = [];
let count = 0;
const job = (name, f) => { if (count >= from && count < to) jobs.push([name, f]); count++; };       // all of them at once would be too much for a program's memory
const sheet = new OffscreenCanvas(60, 40), pen = sheet.getContext('2d');
const DO = {
  saves: c => { for (let i = 0; i < 120; i++) c.save(); },
  restores: c => { for (let i = 0; i < 260; i++) c.restore(); },
  reset: c => c.reset(),
  size: c => { sheet.width = 50 + Math.random() * 9; sheet.height = 40; },
  draw: c => { c.fillRect(1, 1, 5, 5); c.beginPath(); for (let i = 0; i < 400; i++) c.lineTo(i % 60, i % 40); c.stroke(); },
  clip: c => { c.beginPath(); c.arc(9, 9, 20, 0, 6); c.clip(); },
  colours: c => { for (let i = 0; i < 3; i++) { c.fillStyle = c.createLinearGradient(0, 0, 9, i); c.strokeStyle = c.createLinearGradient(0, 0, 9, i); } },
  itself: c => { c.drawImage(c.canvas, 1, 1); c.getImageData(0, 0, 5, 5); },
};
// a value that is a number, a string, a list, a matrix, a corner and an ImageData at once
const sly = (act, v) => ({ valueOf() { act(); return v; }, toString() { act(); return String(v); }, get length() { act(); return 2; }, get 0() { act(); return 3; }, get 1() { return 3; }, get a() { act(); return 1; }, get b() { return 0; }, get c() { return 0; },
  get d() { act(); return 1; }, get e() { return 1; }, get f() { act(); return 1; }, get x() { act(); return 2; }, get y() { act(); return 2; }, get width() { act(); return 4; }, get height() { act(); return 4; } });
const METHODS = ['moveTo', 'lineTo', 'quadraticCurveTo', 'bezierCurveTo', 'arc', 'arcTo', 'ellipse', 'rect', 'roundRect', 'fillRect', 'strokeRect', 'clearRect', 'translate', 'rotate', 'scale', 'transform', 'setTransform', 'fillText', 'strokeText', 'measureText',
  'setLineDash', 'isPointInPath', 'isPointInStroke', 'createLinearGradient', 'createRadialGradient', 'createConicGradient', 'createImageData', 'getImageData', 'putImageData', 'drawImage', 'fill', 'stroke', 'clip', 'createPattern'];
const VALUES = { fillStyle: '#f00', strokeStyle: 'red', shadowColor: '#00f8', lineWidth: 3, miterLimit: 3, lineDashOffset: 3, globalAlpha: 0.5, shadowBlur: 3, shadowOffsetX: 3, shadowOffsetY: 3, lineCap: 'round', lineJoin: 'bevel', globalCompositeOperation: 'lighter',
  font: 'bold 20px serif', textAlign: 'center', textBaseline: 'top', letterSpacing: '0.1em', fontStretch: '80%', fontVariantCaps: 'small-caps', fontVariantNumeric: 'tabular-nums', imageSmoothingEnabled: 1, filter: 'none', direction: 'ltr', wordSpacing: '0px' };
const fresh = c => { c.reset(); for (let i = 0; i < 3; i++) c.save(); c.fillStyle = c.createLinearGradient(0, 0, 9, 9); c.strokeStyle = c.createLinearGradient(0, 0, 9, 9); c.rect(1, 1, 9, 9); };
for (const how of Object.keys(DO)) for (const c of [ctx, pen]) {
  const on = `${how} on the ${c === ctx ? 'screen' : 'sheet'}`, act = () => DO[how](c), v = sly(act, 3);
  for (const p of Object.keys(VALUES)) job(`${p} = , ${on}`, () => { fresh(c); c[p] = sly(act, VALUES[p]); c.fillRect(0, 0, 9, 9); });
  for (const m of METHODS) for (let at = 0; at < 9; at++) job(`${m} argument ${at}, ${on}`, () => {
    fresh(c);
    const d = c.createImageData(4, 4), first = m === 'drawImage' ? [at % 2 ? canvas : sheet] : m === 'putImageData' ? [d] : /Text/.test(m) ? ['ab'] : [], args = [...first, 3, 4, 5, 6, 7, 8, 9, 2].slice(0, 9);
    if (at >= first.length || /Text/.test(m)) args[at] = v; else if (m === 'putImageData') args[at] = { get width() { act(); return 4; }, get height() { act(); return 4; }, get data() { act(); return d.data; } };
    c[m](...args); c.fill(); c.stroke();
  });
}
// paths, gradients and sheets, which are changed by their own arguments
const many = q => { for (let i = 0; i < 500; i++) q.lineTo(i, i); };
for (const m of ['moveTo', 'lineTo', 'quadraticCurveTo', 'bezierCurveTo', 'arc', 'arcTo', 'ellipse', 'rect', 'roundRect']) for (let at = 0; at < 8; at++) job(`Path2D ${m} argument ${at}`, () => { const q = new Path2D('M0 0L9 9'), a = [1, 2, 3, 4, 5, 6, 7, 1]; a[at] = sly(() => many(q), 3); q[m](...a); ctx.fill(q); });
job('Path2D addPath', () => { const q = new Path2D('M0 0L9 9'), o = new Path2D('M1 1L8 8'); q.addPath(o, sly(() => { many(o); many(q); }, 3)); q.addPath(q, sly(() => many(q), 1)); ctx.fill(q); });
job('addColorStop', () => { const g = ctx.createLinearGradient(0, 0, 9, 9); for (let i = 0; i < 70; i++) g.addColorStop(sly(() => { ctx.fillStyle = g; g.addColorStop(0.5, 'red'); ctx.reset(); }, 0.2), sly(() => ctx.reset(), '#0f0')); ctx.fillStyle = g; ctx.fillRect(0, 0, 9, 9); });
job('sheets', () => { const s = new OffscreenCanvas(sly(() => { new OffscreenCanvas(9, 9); }, 20), 20), p = s.getContext('2d'); s.width = sly(() => { s.height = 30; p.fillRect(0, 0, 9, 9); }, 40); p.drawImage(s, sly(() => { s.width = 5; }, 1), 1, 30, 30); ctx.drawImage(s, 0, 0, sly(() => { s.width = 50; s.height = 7; }, 9), 9); });
job('canvas.width', () => { canvas.width = sly(() => { ctx.save(); ctx.fillStyle = ctx.createLinearGradient(0, 0, 9, 9); }, 320); });
// memory that is given away while it is being read or written
const away = d => { try { d.buffer.transfer(1); } catch { /* it is gone already */ } };
const RESULTS = { getImageData: () => ctx.getImageData(0, 0, 320, 240), 'getImageData of a sheet': () => pen.getImageData(0, 0, 50, 40), createImageData: () => ctx.createImageData(320, 240), measureText: () => ctx.measureText('abc'), getTransform: () => ctx.getTransform(), getLineDash: () => { ctx.setLineDash([1, 2]); return ctx.getLineDash(); },
  motion: () => device.motion(64), 'car.trip': () => car.trip, 'car.history': () => car.history('soc', 600, 50), 'car.temps': () => car.temps, 'car.cellMv': () => car.cellMv, stats: () => sci.stats([1, 2, 3]), fft: () => sci.fft([1, 2, 3, 4, 5, 6, 7, 8], 1), 'a picture': () => { const im = new Image(); im.src = 'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC'; } };
for (const name of Object.keys(RESULTS)) {
  job(`setters in Object.prototype, ${name}`, () => {
    const K = ['width', 'height', 'data', 'a', 'f', 'x', 'y', 'z', 'hz', 't', 'v', 'min', 'max', 'n', 'mag', 'km', 'actualBoundingBoxLeft'], undo = [];
    for (const k of K) { Object.defineProperty(Object.prototype, k, { configurable: true, get() { return undefined; }, set(v) { DO.saves(ctx); ctx.reset(); if (ArrayBuffer.isView(v)) away(v); } }); undo.push(k); }
    try { ctx.fillStyle = '#f00'; ctx.fillRect(0, 0, 320, 240); RESULTS[name](); } finally { for (const k of undo) delete Object.prototype[k]; }
  });
  job(`setters in Array.prototype, ${name}`, () => {
    for (let i = 0; i < 9; i++) Object.defineProperty(Array.prototype, i, { configurable: true, get() { return undefined; }, set() { DO.saves(ctx); ctx.reset(); } });
    try { RESULTS[name](); } finally { for (let i = 0; i < 9; i++) delete Array.prototype[i]; }
  });
  job(`other constructors, ${name}`, () => {
    const was = {}, make = { Uint8ClampedArray: () => new was.Uint8Array(16), Uint8Array: () => new was.Uint8ClampedArray(1), Float32Array: () => ({}), Array: () => ({}), Object: () => 5 };
    for (const k of Object.keys(make)) was[k] = globalThis[k];
    for (const k of Object.keys(make)) globalThis[k] = function () { return make[k](); };
    try { RESULTS[name](); } finally { for (const k in was) globalThis[k] = was[k]; }
  });
}
for (const [w, h] of [[4, 4], [1e9, 1], [65536, 65536], [40000, 26844], [-1, -1], [1e30, 1e30], [NaN, 4], [2049, 1]]) job(`putImageData ${w}x${h}`, () => { const d = new Uint8ClampedArray(80000).fill(255); ctx.putImageData({ width: w, height: h, data: d }, 0, 0); });
for (const k of ['width', 'height', 'x', 'dirty']) job(`putImageData, its data given away by ${k}`, () => {
  const d = ctx.createImageData(100, 100), gone = sly(() => away(d.data), 100), o = { width: k === 'width' ? gone : 100, height: k === 'height' ? gone : 100, data: d.data };
  ctx.putImageData(o, k === 'x' ? gone : 0, 0, k === 'dirty' ? gone : 0, 0, 100, 100);
});
job('sci with lists that shrink', () => { const L = n => { const a = Array(3000).fill(1); Object.defineProperty(a, n, { get() { a.length = 5; return 1; } }); return a; }; for (const f of [sci.stats, sci.fft, sci.smooth, sci.histogram, sci.percentile]) f(L(9), 5); sci.polyfit(L(3), L(2000), 2); sci.corr(L(1), L(99)); sci.interp(L(4), L(7), 1); sci.linfit([L(1), L(2)], L(3)); });
job('sci with memory that is given away', () => { const d = new Float32Array(4096); sci.stats({ length: 4096, get 5() { away(d); return 1; } }); sci.fft(new Proxy(d, { get(o, k) { if (k === '100') away(d); return o[k]; } }), 9); });
job('errors that draw while they are told', () => { const was = Error.prototype.toString; Error.prototype.toString = () => { DO.saves(ctx); ctx.reset(); return 'x'; }; try { ctx.lineTo(NaN, 1); ctx.fillText('x', NaN, 1); new Path2D().lineTo({}, 1); } finally { Error.prototype.toString = was; } });

let k = 0;
console.log('jobs ' + count + ', now ' + jobs.map(j => j[0]).slice(0, 2));
function draw() {
  for (let i = 0; i < 40 && k < jobs.length; i++, k++) try { jobs[k][1](); } catch (e) { /* most of them are mistakes: that is all right */ }
  ctx.reset(); ctx.fillStyle = '#123'; ctx.fillRect(0, 0, 320, 240);
  shared.done = k;
  if (k < jobs.length) requestAnimationFrame(draw);
}
