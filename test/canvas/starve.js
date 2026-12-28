// starve.py 用: いろいろな機能をひと通り使う。メモリがどこで足りなくなっても、落ちずに間違いとして返ること
class Shape { #n = 0; static count = 0; constructor(x) { this.x = x; Shape.count++; } get area() { return this.#n + this.x ** 2; } *[Symbol.iterator]() { yield this.x; yield* [1, 2]; } }
class Box extends Shape { constructor(x, y) { super(x); this.y = y; } toString() { return `Box(${this.x}, ${this.y})`; } }
const bag = {}, seen = new Map(), set = new Set(), weak = new WeakMap(), list = [];
const sheet = new OffscreenCanvas(90, 60), pen = sheet.getContext('2d');
const wait = ms => new Promise(r => setTimeout(r, ms));
let ticks = 0, log = '';
(async () => { for (let i = 0; i < 4; i++) { await wait(60); ticks += i; } try { await Promise.reject(new Error('expected')); } catch (e) { log += e.message; } finally { ticks++; } await Promise.all([wait(10), Promise.resolve(3)]); })();
canvas.addEventListener('click', e => { list.push([e.offsetX, e.offsetY]); });
const bus = new EventTarget(); bus.addEventListener('x', e => { bag.last = e.detail; });
let turn = 0;
function work() {
  turn++;
  for (let i = 0; i < 40; i++) bag['key' + (turn * 7 + i) % 90] = { i, s: 'v'.repeat(i % 9), a: [i, i / 3] };
  const b = [...Array(12).keys()].map(i => new Box(i, i * 2)), [first, , third, ...rest] = b;
  weak.set(first, third);
  for (const s of rest) for (const v of s) set.add(v * s.area);
  seen.set(turn, rest.map(String).join('|').replace(/(\d+), (\d+)/g, (m, x, y) => y + ':' + x).split('|').filter(s => /1/.test(s)));
  const t = JSON.parse(JSON.stringify({ bag, n: [...seen.keys()], d: new Date(0) }));
  Object.entries(t.bag).sort(([a], [c]) => a < c ? -1 : 1).slice(0, 9).forEach(([k, v]) => { list.push(k.length + (v?.a?.length ?? 0)); });
  if (list.length > 200) list.splice(0, 100);
  const f = new Float32Array(300).map((_, i) => Math.sin(i / 9) * turn), q = sci.stats(f), sp = sci.fft(Array.from(f.subarray(0, 128)), 10);
  bag.fit = sci.polyfit([1, 2, 3, 4], [2, 4, 6, 8.1], 1).slope + q.mean + sp.mag[1];
  try { null.x; } catch ({ name }) { bag.err = name; }
  bag.text = `${new Date(1e12).toLocaleDateString('ja-JP', { month: 'long', day: 'numeric', weekday: 'short' })} ${(12345.6).toLocaleString()} ${'ｶﾞ'.normalize('NFKC')}`;
  bus.dispatchEvent(new CustomEvent('x', { detail: structuredClone({ m: new Map([[1, [2]]]) }) }));
  shared.turn = turn; shared.list = list.slice(-5); localStorage.t = turn; hana.log('row', { a: turn, b: [1, 2, 3] });
  const g = (function* () { let i = 0; while (i < 5) yield i++; })(); bag.sum = [...g].reduce((a, c) => a + c, 0);
}
function draw(t) {
  work();
  const g = ctx.createLinearGradient(0, 0, 320, 240); g.addColorStop(0, '#123'); g.addColorStop(1, 'hsl(200 50% 30%)');
  ctx.fillStyle = turn % 3 ? g : 'rgba(0,0,0,.2)'; ctx.fillRect(0, 0, 320, 240);
  pen.globalCompositeOperation = turn % 2 ? 'source-over' : 'destination-out'; pen.fillStyle = '#f80a'; pen.beginPath(); pen.arc(20 + turn * 3 % 60, 30, 18, 0, 7); pen.fill();
  ctx.save(); ctx.beginPath(); ctx.ellipse(160, 120, 120, 80, .3, 0, 7); ctx.clip(); ctx.shadowColor = '#0ff'; ctx.shadowBlur = 9; ctx.strokeStyle = '#fff'; ctx.lineWidth = 3; ctx.setLineDash([8, 5]);
  const h = car.history('power', 300, 60); ctx.beginPath(); h.forEach((p, i) => ctx.lineTo(i * 5, 120 - p.v)); ctx.stroke(); ctx.restore();
  ctx.drawImage(sheet, 10, 10, 120, 80); ctx.fillStyle = '#fff'; ctx.font = `bold ${30 + turn % 5}px "Zen Maru Gothic"`; ctx.fillText(bag.text, 10, 150 + turn % 7); ctx.fillText('🔋' + car.dash.toFixed(1), 10, 200);
  ctx.globalCompositeOperation = 'multiply'; ctx.fill(new Path2D('M10 10 h 80 v 40 a 20 20 0 0 1 -40 10 z')); ctx.globalCompositeOperation = 'source-over';
  if (turn % 4 === 1) { const d = ctx.getImageData(0, 0, 60, 40); for (let i = 0; i < d.data.length; i += 4) d.data[i] ^= 255; ctx.putImageData(d, 250, 190); }
  if (turn % 5 === 2) ctx.drawImage(canvas, -2, 0);
}
