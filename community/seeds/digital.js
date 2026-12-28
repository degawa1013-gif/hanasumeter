// あのころのデジパネ: 回転が坂をのぼっていく、80 年代の蛍光表示管のメーター。キーを入れると、いちど全部がともる。
// どの車でも出る値だけで動く。燃料と水温は、教えてくれない車では出さない
const mi = car.info.units.distance === 'mi';
let MAX = 8000, RED = 6500;                                  // 目盛りのおわりと、赤い所の始まり。車によってちがうので、自分の車の値に直す。ディーゼルと分かれば、6000 と 4500 にかわる
const ON = '#63ffe2', AMBER = '#ffb23e', HOT = '#ff4e2b', OFF = '#0b2b29', BARS = 50, LEAN = 0.14;
// 坂の形: u は 0（左）から 1（右）。下のふちと、帯の太さ
const X0 = 12, X1 = 300, low = u => 130 - 82 * u ** 1.75, thick = u => 15 + 25 * u ** 1.2, xAt = u => X0 + (X1 - X0) * u;
const tint = (u, plain = ON) => u * MAX >= RED - 1 ? HOT : u * MAX >= RED - 2000 ? AMBER : plain;

// ---- 光のにじみは描くのに時間がかかるので、先に用意しておく。lit: ともった帯、face: それ以外の全部（数字が変わったときだけ描き直す）。動くときは、この 2 枚を重ねるだけ ----
const lit = new OffscreenCanvas(320, 240), face = new OffscreenCanvas(320, 240), F = face.getContext('2d');
function band(c, glow) {
  for (let i = 0; i < BARS; i++) {
    const u = i / BARS, w = (X1 - X0) / BARS - 1.7, x = xAt(u), b = low(u), h = thick(u), s = h * LEAN * 1.6; if (glow) { c.shadowColor = tint(u); c.shadowBlur = 7; } c.fillStyle = glow ? tint(u) : u * MAX >= RED - 1 ? '#34110b' : OFF;
    c.beginPath(); c.moveTo(x, b); c.lineTo(x + s, b - h); c.lineTo(x + s + w, b - h); c.lineTo(x + w, b); c.closePath(); c.fill();
  }
  c.shadowBlur = 0;
}
band(lit.getContext('2d'), true);

// ---- 7 つの線の数字。角を落として、少し傾ける ----
const SEG = { a: 0, b: 1, c: 2, d: 3, e: 4, f: 5, g: 6 }, SHOW = ['abcdef', 'bc', 'abged', 'abgcd', 'fgbc', 'afgcd', 'afgedc', 'abc', 'abcdefg', 'abcdfg'];
function digit(c, n, x, y, w, h, t, colour, ghost) {         // n: 0-9、または空き（null）
  const m = h / 2, q = t / 2, k = 1.1, bar = (x1, y1, x2, y2) => { const a = Math.atan2(y2 - y1, x2 - x1), dx = Math.cos(a), dy = Math.sin(a), nx = -dy * q, ny = dx * q; c.moveTo(x1 + dx * k, y1 + dy * k); c.lineTo(x1 + dx * (q + k) + nx, y1 + dy * (q + k) + ny); c.lineTo(x2 - dx * (q + k) + nx, y2 - dy * (q + k) + ny); c.lineTo(x2 - dx * k, y2 - dy * k); c.lineTo(x2 - dx * (q + k) - nx, y2 - dy * (q + k) - ny); c.lineTo(x1 + dx * (q + k) - nx, y1 + dy * (q + k) - ny); c.closePath(); };
  const L = [[q, q, w - q, q], [w - q, q, w - q, m], [w - q, m, w - q, h - q], [q, h - q, w - q, h - q], [q, m, q, h - q], [q, q, q, m], [q, m, w - q, m]];
  c.save(); c.transform(1, 0, -LEAN, 1, x + h * LEAN, y); if (ghost) { c.fillStyle = OFF; c.beginPath(); for (const l of L) bar(...l); c.fill(); }
  if (n !== null) { c.fillStyle = colour; c.shadowColor = colour; c.shadowBlur = t > 5 ? 9 : 4; c.beginPath(); for (const s of n === '-' ? 'g' : SHOW[n]) bar(...L[SEG[s]]); c.fill(); c.shadowBlur = 0; } c.restore();
}
function gauge(icon, y, n, colour) {                         // 燃料と水温: 8 つの目盛り
  F.font = '21px "Material Icons"'; F.textAlign = 'left'; F.textBaseline = 'middle'; F.fillStyle = colour; F.fillText(icon, 11, y + 8);
  for (let i = 0; i < 8; i++) { const x = 37 + i * 9.6; F.fillStyle = i < n ? colour : OFF; F.beginPath(); F.moveTo(x, y + 16); F.lineTo(x + 2.6, y); F.lineTo(x + 9.8, y); F.lineTo(x + 7.2, y + 16); F.fill(); }
}
const marks = part => Math.max(0, Math.min(8, Math.ceil(part * 8 - 0.05)));
function paint(on, speed, clock, fuel, heat, dim) {          // on: 車とつながっている。fuel と heat は、ともる目盛りの数（出ない車では null）
  const g = F.createLinearGradient(0, 0, 0, 240), quiet = '#2f7f74'; g.addColorStop(0, '#04110f'); g.addColorStop(1, '#010504'); F.fillStyle = g; F.fillRect(0, 0, 320, 240); band(F, false);
  F.textAlign = 'center'; F.textBaseline = 'alphabetic'; F.font = '13px Michroma'; for (let k = 1; k < MAX / 1000; k++) { const q = k * 1000 / MAX, h = thick(q); F.fillStyle = on ? tint(q) : quiet; F.fillText(k, xAt(q) + h * LEAN * 1.6 - 3, low(q) - h - 6); }
  for (let i = 0; i < 3; i++) digit(F, speed[i] === ' ' ? null : speed[i] === '-' ? '-' : +speed[i], 117 + i * 61, 112, 53, 98, 11.5, ON, true);
  F.fillStyle = on ? ON : quiet; F.font = '14px Michroma'; F.textAlign = 'right'; F.fillText(mi ? 'mph' : 'km/h', 304, 231);
  [...clock].forEach((x, i) => { if (x !== ' ') digit(F, +x, 14 + i * 18 + (i > 1 ? 8 : 0), 16, 14, 25, 3.4, ON); }); F.fillStyle = ON; F.fillRect(52.5, 23, 3, 3); F.fillRect(51.5, 32, 3, 3);
  F.textAlign = 'left'; F.font = '11px Michroma'; F.fillStyle = on ? '#3fb5a4' : quiet; F.fillText('×1000 r/min', 12, 147);
  if (fuel !== null) gauge('local_gas_station', 168, fuel, fuel < 2 ? AMBER : ON); if (heat !== null) gauge('device_thermostat', 208, heat, heat > 7 ? HOT : ON);
  if (dim) { F.fillStyle = `rgba(0,0,0,${dim})`; F.fillRect(0, 0, 320, 240); }
}
let shown = 0, level = NaN, woke = -9e9, was = false, last = 0, painted = '';
function draw() {
  if (MAX > 6000 && car.has('fuelType') && [4, 19].includes(car.get('fuelType'))) { MAX = 6000; RED = 4500; const c = lit.getContext('2d'); c.clearRect(0, 0, 320, 240); band(c, true); painted = ''; }
  const now = performance.now(), dt = Math.min(0.3, (now - last) / 1000), on = car.live; last = now; if (on && !was) woke = now; was = on;
  const t = (now - woke) / 1000, test = t < 0.55, sweep = t < 0.9 ? 1 - Math.max(0, t - 0.55) / 0.35 : 0;                                      // キーを入れたとき
  // 数字と目盛り。変わったときだけ描き直す
  const d = new Date(), v = on ? car.speed / (mi ? 1.609344 : 1) : NaN, f = car.has('fuelLevel') ? car.get('fuelLevel') : NaN, w = car.has('coolantTemp') ? car.get('coolantTemp') : NaN; if (!Number.isNaN(f)) level = Number.isNaN(level) ? f : level + (f - level) * Math.min(1, dt * 0.2);      // 燃料は曲がると波うつので、ゆっくり
  const face1 = [on, test ? '888' : Number.isNaN(v) ? ' --' : v.toFixed(0).padStart(3, ' '), `${d.getHours()}`.padStart(2, ' ') + `${d.getMinutes()}`.padStart(2, '0'), Number.isNaN(level) || !car.has('fuelLevel') ? null : test ? 8 : marks(level / 100), Number.isNaN(w) ? null : test ? 8 : w > 112 ? 8 : Math.min(7, marks((w - 35) / 88)), !on ? 0.4 : d.getHours() >= 18 || d.getHours() < 6 ? 0.28 : 0];
  if (painted !== face1.join()) { painted = face1.join(); paint(...face1); } ctx.drawImage(face, 0, 0);
  // 回転の帯
  const r = on && car.rpm > 0 ? car.rpm : 0; shown += (r - shown) * Math.min(1, dt * 9); const u = Math.max(sweep, Math.min(1, shown / MAX)), n = Math.ceil(u * BARS - 0.2);
  if (n > 0) { const q = n / BARS, x = xAt(q) - 0.8, top = thick(q), s = top * LEAN * 1.6; ctx.save(); ctx.beginPath(); ctx.moveTo(0, 0); ctx.lineTo(x + s + 8, 0); ctx.lineTo(x + s, low(q) - top); ctx.lineTo(x, low(q)); ctx.lineTo(x, 240); ctx.lineTo(0, 240); ctx.clip(); ctx.globalAlpha = 1 - face1[5]; ctx.drawImage(lit, 0, 0); ctx.restore(); }
  return Math.abs(r - shown) > 12 || t < 1;
}
let busy = false; const go = () => { if (busy) return; busy = true; requestAnimationFrame(function loop() { if (draw()) requestAnimationFrame(loop); else busy = false; }); };
addEventListener('car', () => go()); go(); car.refresh = 0.5;
