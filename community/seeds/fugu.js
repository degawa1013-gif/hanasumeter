// ターボでふくらむフグ: 染付の皿に描いたフグが、過給がかかるほど、まるくなる。夜は、るり色の皿に金で描いたものにかわる。
// 過給 = 吸気管の圧力 − 外の気圧。いちばんまるくなるのは、この車がこれまでに出した最大のところ（覚えておく）
const ja = car.info.language === 'ja', CX = 200, CY = 120, dish = new OffscreenCanvas(320, 240), D = dish.getContext('2d');
const DAY = { table: '#14284f', table2: '#0e1d3c', glaze: '#fbfcfa', glaze2: '#dfe6ea', line: '#17348c', wash: '#2f5fc4', soft: '#8fb0e4', white: '#fbfcfa', ink: '#ffffff', dim: '#a9bfe6' };
const NIGHT = { table: '#0b0a0c', table2: '#050506', glaze: '#142768', glaze2: '#0a1440', line: '#e3bd6b', wash: '#a67c33', soft: '#5d5a6c', white: '#1b3180', ink: '#e3bd6b', dim: '#a58a57' };
let C = DAY, painted = null;

function paint(night) {                                      // 皿: ふちに青海波
  const g = D.createLinearGradient(0, 0, 320, 240); g.addColorStop(0, C.table); g.addColorStop(1, C.table2); D.fillStyle = g; D.fillRect(0, 0, 320, 240);
  D.fillStyle = 'rgba(0,0,0,0.4)'; D.beginPath(); D.arc(CX + 4, CY + 6, 116, 0, 7); D.fill();
  const p = D.createRadialGradient(CX - 30, CY - 36, 20, CX, CY, 118); p.addColorStop(0, C.glaze); p.addColorStop(0.72, C.glaze); p.addColorStop(0.8, C.glaze2); p.addColorStop(0.86, C.glaze); p.addColorStop(1, C.glaze2); D.fillStyle = p; D.beginPath(); D.arc(CX, CY, 116, 0, 7); D.fill();
  D.save(); D.beginPath(); D.arc(CX, CY, 112, 0, Math.PI * 2); D.closePath(); D.moveTo(CX + 91, CY); D.arc(CX, CY, 91, 0, Math.PI * 2, true); D.closePath(); D.clip(); D.lineWidth = 1.3; const n = 34;
  for (const [r, off, a] of [[111, 0, 1], [101.5, 0.5, 1], [92, 0, 1]]) for (let i = 0; i < n; i++) {
    const t = (i + off) / n * Math.PI * 2, x = CX + r * Math.cos(t), y = CY + r * Math.sin(t); D.fillStyle = C.glaze; D.beginPath(); D.arc(x, y, 10.4, 0, 7); D.fill();
    for (const [q, w] of [[10.4, 1.5], [7, 1.2], [3.6, 1.2]]) { D.strokeStyle = q > 10 ? C.line : C.wash; D.globalAlpha = a; D.lineWidth = w; D.beginPath(); D.arc(x, y, q, 0, 7); D.stroke(); } D.globalAlpha = 1;
  }
  D.restore(); D.strokeStyle = C.line; for (const [r, w] of [[113.5, 3], [90, 1.4], [86.5, 2.6]]) { D.lineWidth = w; D.beginPath(); D.arc(CX, CY, r, 0, 7); D.stroke(); }
  D.lineCap = 'round'; for (const [w, a] of [[9, 0.2], [4, 0.45]]) { D.strokeStyle = `rgba(255,255,255,${night ? a * 0.35 : a})`; D.lineWidth = w; D.beginPath(); D.arc(CX, CY, 108, 3.7, 4.25); D.stroke(); }                                   // うわぐすりの光
}

// ---- フグ。k: 0 すんなり、1 まんまる ----
function fin(x, y, turn, len, wide, rays) {
  ctx.save(); ctx.translate(x, y); ctx.rotate(turn); ctx.beginPath(); ctx.moveTo(0, -wide * 0.24); ctx.quadraticCurveTo(len * 0.5, -wide * 0.7, len, -wide * 0.5); ctx.quadraticCurveTo(len * 0.86, 0, len, wide * 0.5); ctx.quadraticCurveTo(len * 0.5, wide * 0.7, 0, wide * 0.24); ctx.closePath();
  ctx.fillStyle = C.soft; ctx.fill(); ctx.strokeStyle = C.line; ctx.lineWidth = 2; ctx.stroke(); ctx.lineWidth = 1.2; ctx.beginPath(); for (let i = 1; i < rays; i++) { const v = i / rays - 0.5; ctx.moveTo(len * 0.18, v * wide * 0.4); ctx.lineTo(len * 0.88, v * wide * 0.86); } ctx.stroke(); ctx.restore();
}
function fugu(k, t) {
  const rx = 58 + 13 * k, ry = 25 + 45 * k, x = CX - 4, y = CY + 1, wag = Math.sin(t / 260) * 0.12, at = a => [x + rx * Math.cos(a), y + ry * Math.sin(a)];
  fin(x + rx - 3, y, wag, 25 - 7 * k, 32 - 4 * k, 6); { const [a, b] = at(-0.95); fin(a, b + 3, -0.75 - 0.35 * k, 17, 15, 4); } { const [a, b] = at(0.95); fin(a, b - 3, 0.75 + 0.35 * k, 15, 13, 4); }
  if (k > 0.3) { ctx.strokeStyle = C.line; ctx.lineCap = 'round'; ctx.lineWidth = 1.8; ctx.beginPath(); const q = (k - 0.3) / 0.7; for (let i = 0; i < 40; i++) { const a = i / 40 * Math.PI * 2; if (Math.abs(Math.cos(a)) > 0.94) continue; const [u, v] = at(a), nx = Math.cos(a) / rx, ny = Math.sin(a) / ry, l = Math.hypot(nx, ny), d = 3 + 6.5 * q; ctx.moveTo(u, v); ctx.lineTo(u + nx / l * d, v + ny / l * d); } ctx.stroke(); }      // とげ
  ctx.save(); ctx.beginPath(); ctx.ellipse(x, y, rx, ry, 0, 0, 7); ctx.fillStyle = C.white; ctx.fill(); ctx.clip();
  const g = ctx.createLinearGradient(0, y - ry, 0, y + ry * 0.35); g.addColorStop(0, C.line); g.addColorStop(0.5, C.wash); g.addColorStop(0.8, C.soft); g.addColorStop(1, C.white); ctx.fillStyle = g; ctx.beginPath(); ctx.moveTo(x - rx, y - ry); ctx.lineTo(x + rx, y - ry); ctx.lineTo(x + rx, y + ry * 0.05); ctx.quadraticCurveTo(x, y + ry * (0.1 + 0.32 * k), x - rx, y + ry * 0.12); ctx.fill();         // 背中のだみ
  for (const [u, v, r] of [[0.28, -0.5, 8], [0.62, -0.3, 6], [-0.05, -0.68, 6], [0.05, -0.25, 5], [0.42, -0.1, 4], [-0.32, -0.74, 4]]) { ctx.fillStyle = C.line; ctx.beginPath(); ctx.ellipse(x + u * rx, y + v * ry, r + 2.6, (r + 2.6) * (0.55 + 0.45 * k), 0, 0, 7); ctx.fill(); ctx.strokeStyle = C.white; ctx.lineWidth = 1.5; ctx.stroke(); }      // もよう
  ctx.fillStyle = C.wash; for (let i = 0; i < 26; i++) { const u = -0.7 + (i * 0.37 % 1.42), v = 0.34 + (i * 0.61 % 0.56); if (u * u + v * v < 0.86) { ctx.beginPath(); ctx.arc(x + u * rx, y + v * ry, 1.1, 0, 7); ctx.fill(); } }
  ctx.restore(); ctx.strokeStyle = C.line; ctx.lineWidth = 3; ctx.beginPath(); ctx.ellipse(x, y, rx, ry, 0, 0, 7); ctx.stroke();
  fin(x - rx * 0.12, y + ry * 0.2, 0.25 + 0.5 * k + wag, 20, 20, 5);                                                                                            // むなびれ
  const ex = x - rx * 0.6, ey = y - ry * (0.2 + 0.08 * k), er = 7 + 3.4 * k; ctx.fillStyle = C.white; ctx.strokeStyle = C.line; ctx.lineWidth = 2.2; ctx.beginPath(); ctx.arc(ex, ey, er, 0, 7); ctx.fill(); ctx.stroke(); ctx.fillStyle = C.line; ctx.beginPath(); ctx.arc(ex - 1.5, ey + 0.6, er * 0.52, 0, 7); ctx.fill(); ctx.fillStyle = C.white; ctx.beginPath(); ctx.arc(ex - 2.6, ey - 1.4, er * 0.18, 0, 7); ctx.fill();
  const mx = x - rx, my = y + ry * 0.1; ctx.fillStyle = C.soft; ctx.lineWidth = 2; for (const s of [-1, 1]) { ctx.beginPath(); ctx.ellipse(mx - 1, my + s * 3.4, 5, 3.6, s * 0.3, 0, 7); ctx.fill(); ctx.stroke(); }                                        // 口
}

// ---- 過給 ----
const val = n => car.has(n) ? car.get(n) : NaN;
function boost() {
  if (car.demo && car.live) return car.speed > 0 ? (val('accelerator') - 24) * 1.15 : -62;                                                   // 見本の車にはターボがないので、アクセルから作る
  const air = val('airPressure'), a = val('intakePressure'), b = val('boost'); return (a >= 250 && b > a ? b : Number.isNaN(a) ? b : a) - (Number.isNaN(air) ? 101 : air);
}
let k = 0, want = 0, most = +localStorage.getItem('most') || 0, kept = most, last = 0;
function draw() {
  const now = performance.now(), dt = Math.min(0.3, (now - last) / 1000); last = now; const h = new Date().getHours(), night = h >= 18 || h < 6; if (painted !== night) { C = night ? NIGHT : DAY; paint(night); painted = night; }
  const p = car.live ? boost() : NaN; if (p > most) most = p; if (most > kept + 2) { kept = most; localStorage.setItem('most', String(Math.round(most))); }
  want = p > 0 ? Math.min(1, p / Math.max(45, most)) : 0; k += (want - k) * Math.min(1, dt * 5);
  ctx.drawImage(dish, 0, 0); fugu(k, car.speed === 0 && car.live ? now : 0);
  const X = 42, can = car.demo || car.has('intakePressure') || car.has('boost'); ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic'; ctx.fillStyle = C.dim; ctx.font = '22px serif'; ctx.fillText(ja ? '過給' : 'boost', X, 40);
  ctx.fillStyle = C.ink; const n = p > 0 ? Math.round(p) : 0; ctx.font = '70px serif'; ctx.fillText(Number.isNaN(p) ? '–' : n, X, 104, 78); ctx.fillStyle = C.dim; ctx.font = '20px serif'; ctx.fillText('kPa', X, 128);
  const say = car.state === 'off' ? ja ? ['また', 'あした'] : ['good', 'night'] : !car.live ? ja ? ['車を', '待ってる'] : ['waiting', 'for you'] : !can ? ja ? ['この車は', '圧を', '言わない'] : ['this car', 'doesn’t', 'say'] : k > 0.7 ? ja ? ['ぷくーっ'] : ['puffed!'] : k > 0.12 ? ja ? ['ふくれて', 'きた'] : ['filling', 'up'] : ja ? ['すいすい'] : ['easy', 'does it'];
  ctx.fillStyle = C.ink; ctx.font = 'bold 20px serif'; say.forEach((s, i) => ctx.fillText(s, X, 166 + i * 25, 78)); if (most > 5 && car.live && say.length < 3) { ctx.fillStyle = C.dim; ctx.font = '18px serif'; ctx.fillText((ja ? '最大 ' : 'top ') + Math.round(most), X, 226, 78); }
}
requestAnimationFrame(function loop() { if (Math.abs(want - k) > 0.004 || (car.speed === 0 && car.live)) draw(); requestAnimationFrame(loop); });       // ひれが動くのは、停まっている間だけ
car.refresh = 0.5;
