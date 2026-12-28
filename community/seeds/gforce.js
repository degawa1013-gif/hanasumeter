// G meter: ball in a circle, max G kept per direction
const CX = 110, CY = 124, R = 100, FULL = 0.6;   // outer ring = 0.6 g
let off = { x: NaN, z: NaN }, bx = 0, by = 0, trail = [];           // what the sensor says when the car stands: gravity, and how the gadget leans
let mx = { f: 0, b: 0, l: 0, r: 0 }, clearedAt = 0, zeroAt = 0;
try { Object.assign(mx, JSON.parse(localStorage.getItem('gmax') || '{}')); Object.assign(off, JSON.parse(localStorage.getItem('goff') || '{}')); } catch (e) {}
const save = () => { try { localStorage.setItem('gmax', JSON.stringify(mx)); localStorage.setItem('goff', JSON.stringify(off)); } catch (e) {} };
canvas.addEventListener('click', e => {           // tap: this is "level" now
  const a = device.accel || {}; if (isNaN(a.x)) return;
  off = { x: a.x, z: a.z }; zeroAt = Date.now(); save(); draw();
});
canvas.addEventListener('contextmenu', e => {     // long press: forget max
  mx = { f: 0, b: 0, l: 0, r: 0 }; clearedAt = Date.now(); save(); hana.vibrate(80); draw();
});
function loop() { draw(); requestAnimationFrame(loop); }
function draw(t) {
  const a = device.accel || {};
  if (isNaN(off.x) && !isNaN(a.x)) off = { x: a.x, z: a.z };
  if (car.speed === 0 && !isNaN(a.x)) { off.x += (a.x - off.x) * .02; off.z += (a.z - off.z) * .02; }      // standing still: learn what level is
  const gx = (a.x - off.x) || 0, gy = (off.z - a.z) || 0;   // x: a right-hand bend +, z out of the glass: speeding up -, braking +
  bx += (gx - bx) * 0.25; by += (gy - by) * 0.25;
  if (by > mx.f) mx.f = by; if (-by > mx.b) mx.b = -by;
  if (bx > mx.r) mx.r = bx; if (-bx > mx.l) mx.l = -bx;
  if (Math.random() < 0.02) save();
  ctx.fillStyle = '#0b0e12'; ctx.fillRect(0, 0, 320, 240);
  // dial
  const g = ctx.createRadialGradient(CX, CY, 0, CX, CY, R);
  g.addColorStop(0, '#151b22'); g.addColorStop(1, '#0d1116');
  ctx.fillStyle = g; ctx.beginPath(); ctx.arc(CX, CY, R, 0, 7); ctx.fill();
  ctx.strokeStyle = '#2b3642'; ctx.lineWidth = 1.5;
  for (const f of [1 / 3, 2 / 3, 1]) { ctx.beginPath(); ctx.arc(CX, CY, R * f, 0, 7); ctx.stroke(); }
  ctx.beginPath(); ctx.moveTo(CX - R, CY); ctx.lineTo(CX + R, CY); ctx.moveTo(CX, CY - R); ctx.lineTo(CX, CY + R); ctx.stroke();
  ctx.fillStyle = '#5d6e7f'; ctx.font = '12px Inter'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
  ctx.fillText('0.2', CX + 3, CY - R / 3 + 8); ctx.fillText('0.4', CX + 3, CY - R * 2 / 3 + 8);
  // max marks (diamonds on each axis)
  const mark = (x, y, c) => { ctx.save(); ctx.translate(x, y); ctx.rotate(Math.PI / 4); ctx.fillStyle = c; ctx.fillRect(-5, -5, 10, 10); ctx.restore(); };
  const k = R / FULL, cl = v => Math.min(v, FULL) * k;
  mark(CX, CY - cl(mx.f), '#ffb02e'); mark(CX, CY + cl(mx.b), '#ff5a4d');
  mark(CX - cl(mx.l), CY, '#4fc3f7'); mark(CX + cl(mx.r), CY, '#4fc3f7');
  // trail
  trail.push([bx, by]); if (trail.length > 14) trail.shift();
  trail.forEach((p, i) => {
    const d = Math.hypot(p[0], p[1]); const s = Math.min(1, R / (Math.max(d, 1e-6) * k));
    ctx.fillStyle = `rgba(120,220,160,${i / trail.length * 0.35})`;
    ctx.beginPath(); ctx.arc(CX + p[0] * k * s, CY - p[1] * k * s, 4 + i * 0.4, 0, 7); ctx.fill();
  });
  // ball (stays inside the ring)
  const d = Math.hypot(bx, by), s = Math.min(1, R * 0.93 / (Math.max(d, 1e-6) * k));
  ctx.save(); ctx.shadowColor = '#5cf0a0'; ctx.shadowBlur = 12;
  const bg = ctx.createRadialGradient(CX + bx * k * s - 3, CY - by * k * s - 3, 1, CX + bx * k * s, CY - by * k * s, 11);
  bg.addColorStop(0, '#d9ffe9'); bg.addColorStop(1, '#2ecf7c');
  ctx.fillStyle = bg; ctx.beginPath(); ctx.arc(CX + bx * k * s, CY - by * k * s, 10, 0, 7); ctx.fill(); ctx.restore();
  // right column: now + maxes
  ctx.textAlign = 'left'; ctx.fillStyle = '#8a97a4'; ctx.font = '600 15px "Zen Maru Gothic"';
  ctx.fillText('いま', 222, 28);
  ctx.fillStyle = '#fff'; ctx.font = '700 40px Inter'; ctx.fontVariantNumeric = 'tabular-nums';
  ctx.fillText(Math.hypot(bx, by).toFixed(2), 222, 62);
  ctx.fillStyle = '#8a97a4'; ctx.font = '600 15px "Zen Maru Gothic"'; ctx.fillText('最大 G', 222, 106);
  const row = (lbl, v, c, y) => {
    ctx.fillStyle = c; ctx.font = '600 16px "Zen Maru Gothic"'; ctx.fillText(lbl, 222, y);
    ctx.textAlign = 'right'; ctx.fillStyle = '#fff'; ctx.font = '700 22px Inter'; ctx.fillText(v.toFixed(2), 312, y); ctx.textAlign = 'left';
  };
  row('加速', mx.f, '#ffb02e', 132); row('減速', mx.b, '#ff5a4d', 160);
  row('左', mx.l, '#4fc3f7', 188); row('右', mx.r, '#4fc3f7', 216);
  const now = Date.now();
  if (now - clearedAt < 1500 || now - zeroAt < 1500) {
    ctx.fillStyle = 'rgba(11,14,18,0.85)'; ctx.fillRect(CX - 80, CY - 18, 160, 36);
    ctx.fillStyle = '#fff'; ctx.textAlign = 'center'; ctx.font = '700 18px "Zen Maru Gothic"';
    ctx.fillText(now - clearedAt < 1500 ? '最大を消しました' : '水平に合わせました', CX, CY);
  }
}
loop();
