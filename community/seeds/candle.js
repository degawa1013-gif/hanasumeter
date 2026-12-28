// ろうそく: 充電中だけ炎がともって揺れ、残量のぶんだけ背が伸びる。数字は隅に小さく。
const W = 320, H = 240, CX = 156, BASE = 208, BW = 25;
const layer = new OffscreenCanvas(W, H), L = layer.getContext('2d');
let painted = '';

const wax = pct => 12 + 132 * Math.max(0, Math.min(100, pct)) / 100;   // 0% でも切り株が残る

function brass(c, x0, x1) {
  const g = c.createLinearGradient(x0, 0, x1, 0);
  g.addColorStop(0, '#4a2c10'); g.addColorStop(0.25, '#a8702a'); g.addColorStop(0.45, '#f0c46c');
  g.addColorStop(0.62, '#a06a28'); g.addColorStop(1, '#3a210c');
  return g;
}

// 部屋・燭台・ろう（残量か、ついている/いないが変わったときだけ描き直す）
function paintRoom(lit, pct) {
  const known = pct >= 0, h = known ? wax(pct) : 0, top = BASE - h;
  L.globalAlpha = 1;
  L.fillStyle = lit ? '#0e0704' : '#090b10'; L.fillRect(0, 0, W, H);
  // 壁の明かり
  const gy = top - 30, g = L.createRadialGradient(CX, gy, 6, CX, gy, 200);
  if (lit) { g.addColorStop(0, 'rgba(214,116,38,0.75)'); g.addColorStop(0.28, 'rgba(136,62,20,0.5)'); g.addColorStop(0.65, 'rgba(62,26,10,0.35)'); g.addColorStop(1, 'rgba(14,7,4,0)'); }
  else { g.addColorStop(0, 'rgba(70,86,120,0.30)'); g.addColorStop(1, 'rgba(9,11,16,0)'); }
  L.fillStyle = g; L.fillRect(0, 0, W, 216);
  // 机
  const t = L.createLinearGradient(0, 214, 0, 240);
  t.addColorStop(0, lit ? '#5a2f13' : '#1b1e27'); t.addColorStop(1, lit ? '#170b05' : '#0b0c11');
  L.fillStyle = t; L.fillRect(0, 214, W, 26);
  L.fillStyle = lit ? 'rgba(255,170,80,0.22)' : 'rgba(150,170,210,0.10)';
  L.beginPath(); L.ellipse(CX, 224, 118, 9, 0, 0, 7); L.fill();
  L.fillStyle = 'rgba(0,0,0,0.55)'; L.beginPath(); L.ellipse(CX + 4, 224, 72, 8, 0, 0, 7); L.fill();
  // 燭台
  L.strokeStyle = brass(L, CX + 58, CX + 92); L.lineWidth = 6;
  L.beginPath(); L.arc(CX + 72, 207, 11, 0, 7); L.stroke();
  L.fillStyle = brass(L, CX - 66, CX + 66);
  L.beginPath(); L.ellipse(CX, 217, 66, 11, 0, 0, 7); L.fill();
  L.fillStyle = 'rgba(30,14,4,0.55)'; L.beginPath(); L.ellipse(CX, 214, 57, 7, 0, 0, 7); L.fill();
  L.fillStyle = brass(L, CX - 32, CX + 32);
  L.beginPath(); L.moveTo(CX - 31, 202); L.lineTo(CX + 31, 202); L.lineTo(CX + 26, 216); L.quadraticCurveTo(CX, 221, CX - 26, 216); L.closePath(); L.fill();
  if (known) candle(top, h, lit);
  L.strokeStyle = 'rgba(255,220,150,0.55)'; L.lineWidth = 1.5;
  L.beginPath(); L.moveTo(CX - 31, 202); L.quadraticCurveTo(CX, 208, CX + 31, 202); L.stroke();
  if (!lit) { L.fillStyle = 'rgba(8,12,24,0.42)'; L.fillRect(0, 0, W, H); }
  // 数字は小さく
  L.textAlign = 'right'; L.textBaseline = 'alphabetic';
  if (known) {
    L.font = 'italic 24px Lora'; L.fillStyle = lit ? '#f2c78a' : '#a9b0c0';
    L.fillText(pct.toFixed(0) + '%', 308, 206);
  } else {
    L.textAlign = 'center'; L.font = '18px serif'; L.fillStyle = '#a9b0c0'; L.fillText('残量は まだ読めていません', 160, 96);
  }
}

function candle(top, h, lit) {
  const l = CX - BW, r = CX + BW, d = Math.min(1, h / 70);
  // 本体と、たれたろう
  const body = new Path2D();
  body.moveTo(l, 206); body.lineTo(l, top + 6);
  body.quadraticCurveTo(l, top - 2, l + 7, top - 2); body.lineTo(r - 7, top - 2);
  body.quadraticCurveTo(r, top - 2, r, top + 6); body.lineTo(r, 206);
  body.quadraticCurveTo(CX, 213, l, 206); body.closePath();
  const g = L.createLinearGradient(l, 0, r, 0);
  g.addColorStop(0, '#a2713f'); g.addColorStop(0.2, '#e2bd88'); g.addColorStop(0.45, '#f8e6c4'); g.addColorStop(0.75, '#dcb27a'); g.addColorStop(1, '#8f5f33');
  L.fillStyle = g; L.fill(body);
  const v = L.createLinearGradient(0, top, 0, BASE);
  if (lit) { v.addColorStop(0, 'rgba(255,196,92,0.95)'); v.addColorStop(Math.min(0.9, 30 / h), 'rgba(255,150,52,0.55)'); v.addColorStop(1, 'rgba(70,26,6,0.55)'); }
  else { v.addColorStop(0, 'rgba(120,130,160,0.25)'); v.addColorStop(1, 'rgba(30,30,50,0.5)'); }
  L.fillStyle = v; L.fill(body);
  const drip = (x, w, len, c) => {
    if (len < 6) return;
    L.fillStyle = c; L.beginPath(); L.moveTo(x - w - 3, top + 1);
    L.quadraticCurveTo(x - w, top + 4, x - w, top + 10); L.lineTo(x - w * 0.9, top + len - w);
    L.arc(x, top + len - w, w * 1.05, Math.PI, 0, true); L.lineTo(x + w, top + 10);
    L.quadraticCurveTo(x + w, top + 4, x + w + 3, top + 1); L.closePath(); L.fill();
  };
  const c1 = lit ? '#ffd896' : '#cfc3ae', c2 = lit ? '#ffe7b8' : '#ddd3c0', c3 = lit ? '#f2b566' : '#a99b86';
  drip(CX - 17, 4.5, 52 * d, c1); drip(CX - 5, 3.5, 25 * d, c2); drip(CX + 15, 5, 72 * d, c3);
  // 溶けたろうの池
  L.fillStyle = lit ? '#ffe2a0' : '#d6ccb8'; L.beginPath(); L.ellipse(CX, top, BW - 1, 6, 0, 0, 7); L.fill();
  L.fillStyle = lit ? '#ffb648' : '#b9ad97'; L.beginPath(); L.ellipse(CX, top + 0.5, BW - 7, 3.6, 0, 0, 7); L.fill();
}

// 炎の明かりのにじみ（一度だけ描いて、濃さを揺らす）
const halo = new OffscreenCanvas(120, 120), A = halo.getContext('2d');
{
  const g = A.createRadialGradient(60, 60, 2, 60, 60, 60);
  g.addColorStop(0, 'rgba(255,214,130,0.85)'); g.addColorStop(0.3, 'rgba(255,150,56,0.42)'); g.addColorStop(0.65, 'rgba(220,92,26,0.14)'); g.addColorStop(1, 'rgba(200,80,20,0)');
  A.fillStyle = g; A.fillRect(0, 0, 120, 120);
}

function tear(y, w, h, lean, belly) {           // しずく形
  const tip = CX + lean * h, mid = CX + lean * h * 0.32;
  ctx.beginPath(); ctx.moveTo(CX, y);
  ctx.bezierCurveTo(CX - w * 1.15, y - h * 0.02, mid - w * belly, y - h * 0.52, tip, y - h);
  ctx.bezierCurveTo(mid + w * belly, y - h * 0.52, CX + w * 1.15, y - h * 0.02, CX, y);
}

function flame(top, s, strength) {
  const gust = 0.55 + 0.45 * Math.sin(s * 0.41) * Math.sin(s * 0.27 + 2);
  const lean = 0.30 * gust * (0.6 * Math.sin(s * 1.9) + 0.3 * Math.sin(s * 3.7 + 1.3) + 0.18 * Math.sin(s * 8.1 + 0.4));
  const h = 52 * strength * (1 + 0.09 * Math.sin(s * 4.7) + 0.05 * Math.sin(s * 11.3 + 2) - 0.25 * Math.abs(lean));
  const y = top - 4;
  ctx.globalAlpha = 0.72 + 0.2 * Math.sin(s * 4.7 + 0.5) + 0.08 * Math.sin(s * 11.3);
  ctx.drawImage(halo, CX - 60 + lean * 26, y - 82);
  ctx.globalAlpha = 1;
  let g = ctx.createLinearGradient(0, y, 0, y - h);
  g.addColorStop(0, 'rgba(70,110,255,0.55)'); g.addColorStop(0.16, 'rgba(255,140,40,0.75)'); g.addColorStop(0.6, 'rgba(255,150,36,0.95)'); g.addColorStop(1, 'rgba(255,96,16,0.55)');
  ctx.fillStyle = g; tear(y, 13, h, lean, 0.95); ctx.fill();
  g = ctx.createLinearGradient(0, y, 0, y - h * 0.86);
  g.addColorStop(0, 'rgba(255,190,90,0)'); g.addColorStop(0.22, 'rgba(255,206,96,0.95)'); g.addColorStop(0.7, '#ffe58c'); g.addColorStop(1, 'rgba(255,196,70,0.8)');
  ctx.fillStyle = g; tear(y - 2, 9.5, h * 0.84, lean * 0.95, 0.9); ctx.fill();
  g = ctx.createLinearGradient(0, y - 6, 0, y - h * 0.62);
  g.addColorStop(0, 'rgba(255,250,225,0)'); g.addColorStop(0.3, '#fff6d6'); g.addColorStop(1, 'rgba(255,246,200,0.7)');
  ctx.fillStyle = g; tear(y - 6, 6, h * 0.58, lean * 0.8, 0.9); ctx.fill();
}

function wick(top, lit) {
  ctx.strokeStyle = lit ? '#3a1a08' : '#15151a'; ctx.lineWidth = 3; ctx.lineCap = 'round';
  ctx.beginPath(); ctx.moveTo(CX, top); ctx.quadraticCurveTo(CX - 1, top - 6, CX + 2, top - 11); ctx.stroke();
  if (lit) { ctx.fillStyle = '#ff7a2a'; ctx.beginPath(); ctx.arc(CX + 2, top - 12, 1.8, 0, 7); ctx.fill(); }
}

function draw() {
  const lit = car.charging, pct = car.dash, key = lit + '/' + pct;
  if (key !== painted) { paintRoom(lit, pct); painted = key; }
  ctx.drawImage(layer, 0, 0);
  if (!(pct >= 0)) return;
  const top = BASE - wax(pct);
  if (lit) {
    const kw = car.power < 0 ? -car.power : 3;                         // 急速充電では炎も大きい
    flame(top, performance.now() / 1000, Math.min(1.12, 0.92 + kw / 120));
  }
  wick(top, lit);
}
function loop() { draw(); if (car.charging) requestAnimationFrame(loop); else setTimeout(loop, 500); }
loop();
