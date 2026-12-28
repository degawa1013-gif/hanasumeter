// Dad's gas pump: the numbers roll as the engine burns, in dollars and gallons since the last reset.
// The little wheel behind the glass turns while fuel flows, and stands still when you coast downhill in gear.
// The price comes from Muse: hana.data {"set": {"gas": {"price": 3.19}}}. Hold a finger on it while the truck stands: back to zero, like the crank on the side.
const GALLON = 3.785412;                                    // litres. For a pump in litres write 1 here and in the program at the end, and LITRES on the plate
const pan = new OffscreenCanvas(320, 240), B = pan.getContext('2d');
let painted = null;

// ---- everything that doesn't move, once for the day and once for the night ----
const PLATE = [16, 12, 288, 166], BIG = { y: 40, h: 72, w: 52 }, LOW = { y: 138, h: 32, w: 21 };
function paint(night) {
  const g = B.createLinearGradient(0, 0, 0, 240);
  for (const [at, c] of night ? [[0, '#5e1210'], [0.12, '#7c1a16'], [0.2, '#4a0d0c'], [1, '#210606']] : [[0, '#e2483a'], [0.1, '#f4766a'], [0.17, '#cf2a1f'], [0.7, '#b91d16'], [1, '#8d120e']]) g.addColorStop(at, c);
  B.fillStyle = g; B.fillRect(0, 0, 320, 240);
  const [x, y, w, h] = PLATE, chrome = B.createLinearGradient(0, y - 7, 0, y + h + 7);
  for (const [at, c] of night ? [[0, '#8d887c'], [0.06, '#2f2c28'], [0.5, '#57534b'], [0.94, '#1b1917'], [1, '#6d685e']] : [[0, '#ffffff'], [0.05, '#8c8a86'], [0.3, '#f4f2ee'], [0.55, '#a5a29c'], [0.93, '#5f5c57'], [1, '#d9d6cf']]) chrome.addColorStop(at, c);
  B.fillStyle = 'rgba(0,0,0,0.35)'; B.beginPath(); B.roundRect(x - 7, y - 4, w + 14, h + 14, 16); B.fill();
  B.fillStyle = chrome; B.beginPath(); B.roundRect(x - 7, y - 7, w + 14, h + 14, 16); B.fill();
  B.fillStyle = night ? '#b88f50' : '#f6eed9'; B.beginPath(); B.roundRect(x, y, w, h, 10); B.fill();
  if (night) { const l = B.createRadialGradient(160, 40, 10, 160, 90, 190); l.addColorStop(0, 'rgba(255,226,160,0.75)'); l.addColorStop(1, 'rgba(90,50,14,0.5)'); B.fillStyle = l; B.beginPath(); B.roundRect(x, y, w, h, 10); B.fill(); }      // the bulb behind the plate
}
const INK = '#1a1613';
function label(s, x, y, px, gap) { ctx.font = `600 ${px}px Oswald`; ctx.letterSpacing = gap + 'px'; ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic'; ctx.fillStyle = INK; ctx.fillText(s, x + gap / 2, y); ctx.letterSpacing = '0px'; }

// ---- drums. The digits are painted once, one below the other, and a window looks at a piece of the strip ----
const strip = (w, h, paper, ink) => {
  const s = new OffscreenCanvas(w, h * 11), S = s.getContext('2d'); S.fillStyle = paper; S.fillRect(0, 0, w, h * 11);
  S.fillStyle = ink; S.font = `500 ${Math.round(h * 0.92)}px Oswald`; S.textAlign = 'center'; S.textBaseline = 'middle'; for (let i = 0; i < 11; i++) S.fillText(i % 10, w / 2, h * (i + 0.53)); return s;
};
BIG.strip = strip(BIG.w, BIG.h, '#171514', '#fbf6e8'); LOW.strip = strip(LOW.w, LOW.h, '#171514', '#fbf6e8'); const RED = strip(LOW.w, LOW.h, '#f7f3e8', '#c3160f');
// how far each drum has turned: the last one glides (or rests on a digit and then goes over at once), the others move along while the one behind them goes from 9 to 0
function turns(value, n, rest) {
  const out = []; let v = Math.max(0, value), carry = v - Math.floor(v); v = Math.floor(v); if (rest) carry = Math.max(0, carry - rest) / (1 - rest);
  for (let i = 0; i < n; i++) { const d = v % 10; out.unshift(d + carry); carry = d === 9 ? carry : 0; v = Math.floor(v / 10); } return out;
}
function drum(s, x, d, y, w, h, white) {
  if (Number.isNaN(d)) { ctx.fillStyle = '#171514'; ctx.fillRect(x, y, w, h); ctx.fillStyle = '#fbf6e8'; ctx.fillRect(x + w * 0.28, y + h * 0.48, w * 0.44, h * 0.07); } else ctx.drawImage(s, 0, d * h, w, h, x, y, w, h);
  const g = ctx.createLinearGradient(0, y, 0, y + h), k = white ? 0.55 : 0.85;                                       // round, like a drum
  g.addColorStop(0, `rgba(0,0,0,${k})`); g.addColorStop(0.24, 'rgba(0,0,0,0)'); g.addColorStop(0.42, `rgba(255,255,255,${white ? 0 : 0.1})`); g.addColorStop(0.7, 'rgba(0,0,0,0)'); g.addColorStop(1, `rgba(0,0,0,${k})`);
  ctx.fillStyle = g; ctx.fillRect(x, y, w, h);
}
function row(value, whole, part, x, at, rest) {             // whole drums, a point, then part drums
  const l = turns(value * 10 ** part, whole + part, rest), gap = 2, dot = at.w * 0.3; ctx.fillStyle = '#0a0908';
  ctx.fillRect(x - 3, at.y - 3, (whole + part) * (at.w + gap) + dot + 4, at.h + 6);
  l.forEach((d, i) => { const red = part === 3 && i === whole + 2; drum(red ? RED : at.strip, x, Number.isNaN(value) ? NaN : d, at.y, at.w, at.h, red); x += at.w + gap; if (i === whole - 1) { ctx.fillStyle = '#fbf6e8'; ctx.beginPath(); ctx.arc(x + dot / 2 - 1, at.y + at.h * 0.86, Math.max(1.8, at.w * 0.075), 0, 7); ctx.fill(); x += dot; } });
}
const across = (whole, part, w) => (whole + part) * (w + 2) + w * 0.3 - 2;

// ---- the wheel behind the glass ----
let angle = 0;
function glass(x, y, r, flow, night) {
  ctx.fillStyle = night ? '#6d685e' : '#d9d6cf'; ctx.beginPath(); ctx.arc(x, y, r + 5, 0, 7); ctx.fill(); ctx.fillStyle = night ? '#1b1917' : '#5f5c57'; ctx.beginPath(); ctx.arc(x, y, r + 2, 0, 7); ctx.fill();
  const g = ctx.createRadialGradient(x - r * 0.4, y - r * 0.5, 1, x, y, r); g.addColorStop(0, night ? '#ffdf8e' : '#fff1c2'); g.addColorStop(1, night ? '#a8640f' : '#e09a26'); ctx.fillStyle = g; ctx.beginPath(); ctx.arc(x, y, r, 0, 7); ctx.fill();
  ctx.save(); ctx.translate(x, y); ctx.rotate(angle); ctx.fillStyle = flow > 0 ? '#c3160f' : '#7d4a14';
  for (let i = 0; i < 4; i++) { ctx.rotate(Math.PI / 2); ctx.beginPath(); ctx.moveTo(0, 0); ctx.quadraticCurveTo(r * 0.55, -r * 0.5, r * 0.84, -r * 0.08); ctx.quadraticCurveTo(r * 0.45, r * 0.02, 0, 0); ctx.fill(); }
  ctx.restore(); ctx.fillStyle = INK; ctx.beginPath(); ctx.arc(x, y, 3.4, 0, 7); ctx.fill();
  ctx.fillStyle = 'rgba(255,255,255,0.45)'; ctx.beginPath(); ctx.ellipse(x - r * 0.36, y - r * 0.46, r * 0.36, r * 0.2, -0.7, 0, 7); ctx.fill();
}

// ---- what the engine burns, in litres an hour. Trucks tell it in different ways; est: worked out from the air it breathes (petrol only) ----
function burning() {
  const v = n => car.has(n) ? car.get(n) : NaN, rate = v('fuelRate'), grams = v('fuelGrams'), air = v('airFlow'), diesel = [4, 19].includes(v('fuelType'));
  if (rate >= 0) return { lph: rate }; if (grams >= 0) return { lph: grams * 3600 / (diesel ? 832 : 745) };                // grams in a litre
  if (air >= 0 && !diesel) return { lph: air / 14.7 * 3600 / 745, est: true };
  return { lph: NaN };
}
let gal = NaN, from = 0, spun = 0, last = 0, rolling = true; // gal: what the drums show. from and spun: the crank
canvas.addEventListener('contextmenu', () => { if (car.speed > 0 || !(gal > 0)) return; from = gal; spun = performance.now(); shared.pumpZero = Date.now(); hana.vibrate(60); draw(); });
function step() {
  const now = performance.now(), dt = Math.min(0.5, (now - last) / 1000); last = now;
  const P = shared.pump, f = burning(), flow = car.live && f.lph > 0.05 ? f.lph : 0;
  let want = P ? P.gal : Number.isNaN(gal) ? (car.demo ? 1.337 : 0) : gal + flow / GALLON * dt / 3600;                // without its program in the background, as in a rehearsal, the screen counts by itself
  if (spun) { const k = (now - spun) / 1400; if (k >= 1) spun = 0; want = k < 1 ? from * (1 - k) ** 2 : 0; gal = want; }
  else gal = Number.isNaN(gal) || want < gal || want > gal + 0.05 ? want : gal + (want - gal) * Math.min(1, dt * 3);
  angle += dt * Math.min(9, 1.5 + flow * 0.5) * (flow > 0); rolling = flow > 0 || spun > 0 || Math.abs(want - gal) > 1e-5; return { ...f, flow };
}
function draw() {
  const hour = new Date().getHours(), night = hour >= 18 || hour < 6; if (painted !== night) { paint(night); painted = night; }
  const blind = !['fuelRate', 'fuelGrams', 'airFlow'].some(n => car.has(n)), f = step(), g = blind ? NaN : gal;            // blind: this truck doesn't tell what it burns. Then no number at all
  const price = +data.gas?.price || NaN, paid = !Number.isNaN(price), sum = paid ? g * price : g;
  ctx.drawImage(pan, 0, 0);
  // above: the money. If nobody has told the price, the gallons
  label(paid ? 'THIS SALE' : 'GALLONS', 160, 32, 19, 2);
  const whole = Math.max(2, String(Math.floor(sum || 0)).length), part = whole > 3 ? 0 : whole > 2 ? 1 : 2, w = across(whole, part, BIG.w), x = 160 - w / 2 + (paid ? 16 : 0);
  if (paid) { ctx.font = '500 50px Oswald'; ctx.textAlign = 'right'; ctx.textBaseline = 'middle'; ctx.fillStyle = INK; ctx.fillText('$', x - 9, BIG.y + BIG.h / 2 + 2); }
  row(sum, whole, part, x, BIG, 0.88);
  // below: gallons with their quick last drum, and the price
  if (paid) { const n = Math.max(2, String(Math.floor(g || 0)).length); label('GALLONS', 90, 131, 13, 1.5); row(g, n, Math.max(0, 5 - n), 90 - across(2, 3, LOW.w) / 2, LOW); label('PRICE PER GALLON', 230, 131, 13, 1); row(price, 1, 2, 230 - across(1, 2, LOW.w) / 2, LOW); }
  else { label('PRICE PER GALLON', 160, 137, 14, 1.5); ctx.font = '500 21px Oswald'; ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic'; ctx.fillStyle = night ? '#5c0b06' : '#a3150f'; ctx.fillText('Tell Muse what you paid', 160, 164); }
  // the grade, in the script of those days: here it says what the engine is doing
  const say = car.state === 'off' ? 'Thank you' : !car.live ? 'One moment' : blind ? 'No reading' : Number.isNaN(f.lph) ? 'One moment' : car.speed > 0 ? f.flow === 0 ? 'Free ride' : car.get('engineLoad') > 80 ? 'Thirsty' : 'Regular' : f.flow > 0 ? 'Idling' : 'Resting';
  glass(44, 211, 17, f.flow, night);
  ctx.textAlign = 'center'; ctx.textBaseline = 'middle'; ctx.font = '35px Lobster'; ctx.fillStyle = night ? 'rgba(0,0,0,0.5)' : 'rgba(80,0,0,0.55)'; ctx.fillText(say, 178, 214); ctx.fillStyle = night ? '#f3d9a4' : '#fff6e0'; ctx.fillText(say, 176, 212);
  if (f.est) { ctx.font = '500 13px Oswald'; ctx.textAlign = 'right'; ctx.fillText('EST.', 306, 214); }
}
setInterval(() => { if (rolling) draw(); }, 100);

// ===== hana.program: pump =====
// counts the fuel, also while another page is on view, and keeps the sum when the truck is switched off
const GALLON = 3.785412;
let gal = +(localStorage.getItem('gal') ?? (car.demo ? 1.337 : 0)), at = Date.now(), saved = 0, zero = shared.pumpZero;
function burning() {
  const v = n => car.has(n) ? car.get(n) : NaN, rate = v('fuelRate'), grams = v('fuelGrams'), air = v('airFlow'), diesel = [4, 19].includes(v('fuelType'));
  return rate >= 0 ? rate : grams >= 0 ? grams * 3600 / (diesel ? 832 : 745) : air >= 0 && !diesel ? air / 14.7 * 3600 / 745 : 0;
}
function update() {
  const now = Date.now(), s = Math.min(10, (now - at) / 1000); at = now;
  if (shared.pumpZero !== zero) { zero = shared.pumpZero; gal = 0; saved = 0; }
  if (car.live) gal += burning() / GALLON * s / 3600;
  if (now - saved > 60e3) { saved = now; localStorage.setItem('gal', String(gal)); }
  shared.pump = { gal };
}
