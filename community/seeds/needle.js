// Vintage round speedometer. Day: cream-on-charcoal; night: orange backlight on black.
const CX = 160, CY = 120, R = 114, MAX = 140, A0 = 120, A1 = 420;   // degrees, 0 = right, clockwise
const rad = d => d * Math.PI / 180, ang = v => rad(A0 + (A1 - A0) * Math.min(v, MAX) / MAX);
let needle = 0;
const faces = {};
function isNight() { const h = new Date().getHours(); return h >= 17 || h < 6; }
function pal(n) {
  return n ? { bg: '#000', face: '#0a0503', rim: '#3a1d08', tick: '#ff8a1f', num: '#ff9a33', needle: '#ff7a10', glow: '#ff6a00', hub: '#2a1408', dim: '#8a4a14' }
           : { bg: '#0c0c0c', face: '#1b1c1e', rim: '#8e8a7c', tick: '#e8e1cc', num: '#efe8d2', needle: '#e5502a', glow: null, hub: '#3a3a3a', dim: '#8f8a78' };
}
function makeFace(n) {
  const c = document.createElement('canvas'); c.width = 320; c.height = 240; const x = c.getContext('2d'); const p = pal(n);
  x.fillStyle = p.bg; x.fillRect(0, 0, 320, 240);
  // bezel
  x.beginPath(); x.arc(CX, CY, R + 6, 0, 7); x.fillStyle = p.rim; x.fill();
  x.beginPath(); x.arc(CX, CY, R + 1, 0, 7); x.fillStyle = '#000'; x.fill();
  x.beginPath(); x.arc(CX, CY, R - 2, 0, 7); x.fillStyle = p.face; x.fill();
  if (!n) { const g = x.createRadialGradient(CX - 30, CY - 40, 10, CX, CY, R); g.addColorStop(0, 'rgba(255,255,255,0.07)'); g.addColorStop(1, 'rgba(0,0,0,0)'); x.fillStyle = g; x.fill(); }
  // ticks
  for (let v = 0; v <= MAX; v += 5) {
    const major = v % 20 === 0, mid = v % 10 === 0, a = ang(v);
    const r1 = R - 8, r2 = R - (major ? 24 : mid ? 18 : 13);
    x.strokeStyle = p.tick; x.lineWidth = major ? 3 : mid ? 2 : 1.2;
    if (n) { x.shadowColor = p.glow; x.shadowBlur = 5; }
    x.beginPath(); x.moveTo(CX + Math.cos(a) * r1, CY + Math.sin(a) * r1); x.lineTo(CX + Math.cos(a) * r2, CY + Math.sin(a) * r2); x.stroke();
  }
  x.shadowBlur = 0;
  x.fillStyle = p.num; x.font = '700 19px "Oswald"'; x.textAlign = 'center'; x.textBaseline = 'middle';
  if (n) { x.shadowColor = p.glow; x.shadowBlur = 6; }
  for (let v = 0; v <= MAX; v += 20) { const a = ang(v); x.fillText(v, CX + Math.cos(a) * (R - 40), CY + Math.sin(a) * (R - 40)); }
  x.shadowBlur = 0;
  x.fillStyle = p.dim; x.font = '600 13px "Oswald"'; x.letterSpacing = '2px';
  x.fillText('km/h', CX, CY + 36);
  return c;
}
function draw(t) {
  const n = isNight(), p = pal(n);
  faces[n] ||= makeFace(n);
  ctx.drawImage(faces[n], 0, 0);
  const sp = isNaN(car.speed) ? 0 : car.speed;
  needle += (sp - needle) * 0.18;                    // eased, smooth sweep
  if (Math.abs(sp - needle) > 0.05) requestAnimationFrame(() => draw());
  const a = ang(needle);
  ctx.save(); ctx.translate(CX, CY); ctx.rotate(a);
  if (n) { ctx.shadowColor = p.glow; ctx.shadowBlur = 10; }
  else { ctx.shadowColor = 'rgba(0,0,0,0.6)'; ctx.shadowBlur = 4; ctx.shadowOffsetY = 2; }
  ctx.fillStyle = p.needle;
  ctx.beginPath(); ctx.moveTo(-22, -3); ctx.lineTo(R - 14, -1.2); ctx.lineTo(R - 14, 1.2); ctx.lineTo(-22, 3); ctx.closePath(); ctx.fill();
  ctx.restore();
  ctx.beginPath(); ctx.arc(CX, CY, 9, 0, 7); ctx.fillStyle = p.hub; ctx.fill();
  ctx.strokeStyle = p.rim; ctx.lineWidth = 2; ctx.stroke();
  // odometer window
  const odo = isNaN(car.odo) ? '------' : String(Math.round(car.odo)).padStart(6, '0');
  ctx.fillStyle = '#000'; ctx.fillRect(CX - 40, CY + 54, 80, 22);
  ctx.strokeStyle = p.dim; ctx.lineWidth = 1; ctx.strokeRect(CX - 40, CY + 54, 80, 22);
  ctx.fillStyle = n ? p.num : '#efe8d2'; ctx.font = '600 17px "Share Tech Mono"'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
  ctx.letterSpacing = '2px'; ctx.fillText(odo, CX + 1, CY + 66);
}
