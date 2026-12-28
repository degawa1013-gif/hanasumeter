// サーキットの計器: モーター・インバーター・電池・冷却水
// 適温の帯（緑）・注意（橙）・限界（赤）を針で。数字は大きく
const G = [
  { n: 'MOTOR', j: 'モーター', x: 88, y: 92, r: 72, lo: 0, hi: 140, warn: 110, red: 125, get: () => car.get('motorTemp') },
  { n: 'INV',   j: 'インバーター', x: 232, y: 92, r: 72, lo: 0, hi: 120, warn: 85, red: 100, get: () => car.get('inverterTemp') },
];
const B = [
  { j: '電池', x: 16, lo: -10, hi: 60, warn: 45, red: 50, get: () => car.temp },
  { j: '冷却水', x: 168, lo: -10, hi: 80, warn: 60, red: 70, get: () => car.get('coolantTemp') },
];
const A0 = Math.PI * 0.75, A1 = Math.PI * 2.25;
const pos = (g, v) => Math.max(0, Math.min(1, (v - g.lo) / (g.hi - g.lo)));

const back = new OffscreenCanvas(320, 240), b = back.getContext('2d');
b.fillStyle = '#050505'; b.fillRect(0, 0, 320, 240);
for (const g of G) {
  b.lineWidth = 8;
  const seg = (a, z, c) => { b.strokeStyle = c; b.beginPath(); b.arc(g.x, g.y, g.r - 4, A0 + (A1 - A0) * a, A0 + (A1 - A0) * z); b.stroke(); };
  seg(0, pos(g, g.warn), '#2b2b2b'); seg(pos(g, g.warn), pos(g, g.red), '#c77700'); seg(pos(g, g.red), 1, '#d0021b');
  b.strokeStyle = '#ddd'; b.lineWidth = 2;
  for (let v = g.lo; v <= g.hi; v += 20) {
    const a = A0 + (A1 - A0) * pos(g, v);
    b.beginPath(); b.moveTo(g.x + Math.cos(a) * (g.r - 10), g.y + Math.sin(a) * (g.r - 10)); b.lineTo(g.x + Math.cos(a) * g.r, g.y + Math.sin(a) * g.r); b.stroke();
  }
}
function color(g, v) { return v >= g.red ? '#ff3b30' : v >= g.warn ? '#ffb000' : '#fff'; }
function draw() {
  ctx.drawImage(back, 0, 0);
  ctx.textBaseline = 'alphabetic';
  ctx.fontVariantNumeric = 'tabular-nums';
  for (const g of G) {
    const v = g.get(), a = A0 + (A1 - A0) * pos(g, v);
    if (v === v) {
      ctx.strokeStyle = '#ff5a00'; ctx.lineWidth = 4; ctx.lineCap = 'round';
      ctx.beginPath(); ctx.moveTo(g.x + Math.cos(a) * 34, g.y + Math.sin(a) * 34); ctx.lineTo(g.x + Math.cos(a) * (g.r - 6), g.y + Math.sin(a) * (g.r - 6)); ctx.stroke();
    }
    ctx.textAlign = 'center';
    ctx.fillStyle = color(g, v); ctx.font = 'bold 40px "Barlow Condensed"'; ctx.textBaseline = 'middle'; ctx.fillText(v.toFixed(0), g.x, g.y);
    ctx.textBaseline = 'alphabetic';
    ctx.fillStyle = '#bbb'; ctx.font = 'bold 15px sans-serif'; ctx.fillText(g.j, g.x, g.y + 56);
  }
  for (const g of B) {
    const v = g.get();
    ctx.textAlign = 'left'; ctx.fillStyle = '#bbb'; ctx.font = 'bold 15px sans-serif'; ctx.fillText(g.j, g.x, 186);
    ctx.textAlign = 'right'; ctx.fillStyle = color(g, v); ctx.font = 'bold 34px "Barlow Condensed"'; ctx.fillText(v.toFixed(0) + '°', g.x + 136, 192);
    ctx.fillStyle = '#2b2b2b'; ctx.fillRect(g.x, 204, 136, 12);
    ctx.fillStyle = '#c77700'; ctx.fillRect(g.x + 136 * pos(g, g.warn), 204, 136 * (pos(g, g.red) - pos(g, g.warn)), 12);
    ctx.fillStyle = '#d0021b'; ctx.fillRect(g.x + 136 * pos(g, g.red), 204, 136 * (1 - pos(g, g.red)), 12);
    if (v === v) { ctx.fillStyle = '#fff'; ctx.fillRect(g.x + 136 * pos(g, v) - 2, 200, 4, 20); }
  }
}
