// Oscilloscope: V / A / kW stacked, tap to freeze, then tap or drag to place the cursor.
const BG = '#050a07', GRID = '#12301f', GRID2 = '#1d4a30', TXT = '#9fe8b4', DIM = '#4f8a65';
const CH = [
  { key: 'volts', name: 'V', unit: 'V', col: '#ffe14d', lo: 300, hi: 400 },
  { key: 'amps',  name: 'A', unit: 'A', col: '#4de1ff', lo: -60, hi: 250 },
  { key: 'power', name: 'kW', unit: 'kW', col: '#ff6fb5', lo: -40, hi: 100 },
];
const SPAN = 600, N = 160, PX = 62, PW = 252, TOP = 20, PH = 66, GAP = 0;
let held = false, snap = null, cur = N - 1;

function grab() {
  return CH.map(c => car.history(c.key, SPAN, N).map(p => p.v));
}
function range(vals, c) {
  const f = vals.filter(Number.isFinite);
  if (!f.length) return [c.lo, c.hi];
  let lo = Math.min(...f), hi = Math.max(...f);
  if (c.key === 'power' || c.key === 'amps') { lo = Math.min(lo, 0); hi = Math.max(hi, 0); }
  const pad = Math.max((hi - lo) * 0.12, c.key === 'volts' ? 4 : 5);
  const t = sci.ticks(lo - pad, hi + pad, 3);
  return [Math.min(lo - pad, t[0]), Math.max(hi + pad, t[t.length - 1])];
}
function setCur(x) { cur = Math.max(0, Math.min(N - 1, Math.round((x - PX) / PW * (N - 1)))); }

canvas.addEventListener('click', e => {
  if (e.offsetY < TOP + 2) { held = !held; snap = held ? grab() : null; cur = N - 1; draw(); return; }
  if (!held) { held = true; snap = grab(); setCur(e.offsetX); draw(); return; }
  if (e.offsetX >= PX - 8) { setCur(e.offsetX); draw(); }
  else { held = false; snap = null; draw(); }
});
canvas.addEventListener('pointermove', e => { if (held && e.buttons !== 0 && e.offsetX >= PX - 8) { setCur(e.offsetX); draw(); } });

function fmt(v, c) { return Number.isFinite(v) ? (c.key === 'volts' ? v.toFixed(1) : v.toFixed(1)) : '--'; }

function draw() {
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  const data = held && snap ? snap : grab();
  // header
  ctx.textBaseline = 'middle'; ctx.textAlign = 'left';
  ctx.fillStyle = held ? '#ff5a4d' : '#5bd66a';
  ctx.beginPath(); if (held) ctx.rect(8, 6, 8, 8); else ctx.arc(12, 10, 4, 0, 7); ctx.fill();
  ctx.font = 'bold 13px "Share Tech Mono", monospace'; ctx.fillStyle = held ? '#ff8a80' : TXT;
  ctx.fillText(held ? '停止  タップで線を動かす' : '実行中  タップで停止', 22, 10);
  ctx.textAlign = 'right'; ctx.fillStyle = DIM; ctx.font = '12px "Share Tech Mono", monospace';
  ctx.fillText('10分', 314, 10);

  CH.forEach((c, i) => {
    const y0 = TOP + i * (PH + GAP + 1), y1 = y0 + PH;
    const vals = data[i], [lo, hi] = range(vals, c);
    const Y = v => y1 - 3 - (v - lo) / (hi - lo) * (PH - 6);
    // frame + grid
    ctx.fillStyle = '#0a140e'; ctx.fillRect(PX, y0, PW, PH);
    ctx.strokeStyle = GRID; ctx.lineWidth = 1; ctx.beginPath();
    for (let k = 1; k < 10; k++) { const x = Math.round(PX + PW * k / 10) + .5; ctx.moveTo(x, y0); ctx.lineTo(x, y1); }
    const tk = sci.ticks(lo, hi, 3);
    tk.forEach(v => { const y = Math.round(Y(v)) + .5; if (y > y0 && y < y1) { ctx.moveTo(PX, y); ctx.lineTo(PX + PW, y); } });
    ctx.stroke();
    if (lo < 0 && hi > 0) { ctx.strokeStyle = GRID2; ctx.beginPath(); const y = Math.round(Y(0)) + .5; ctx.moveTo(PX, y); ctx.lineTo(PX + PW, y); ctx.stroke(); }
    ctx.strokeStyle = GRID2; ctx.strokeRect(PX + .5, y0 + .5, PW - 1, PH - 1);
    // axis numbers (inside, tiny)
    ctx.font = '10px "Share Tech Mono", monospace'; ctx.fillStyle = DIM; ctx.textAlign = 'left';
    tk.forEach(v => { const y = Y(v); if (y > y0 + 6 && y < y1 - 6) ctx.fillText(String(v), PX + 2, y - 5); });
    // trace
    ctx.save(); ctx.beginPath(); ctx.rect(PX, y0, PW, PH); ctx.clip();
    ctx.strokeStyle = c.col; ctx.lineWidth = 1.6; ctx.lineJoin = 'round'; ctx.shadowColor = c.col; ctx.shadowBlur = 4;
    ctx.beginPath(); let pen = false;
    vals.forEach((v, k) => {
      if (!Number.isFinite(v)) { pen = false; return; }
      const x = PX + k / (N - 1) * (PW - 1), y = Y(v);
      if (pen) ctx.lineTo(x, y); else { ctx.moveTo(x, y); pen = true; }
    });
    ctx.stroke(); ctx.restore();
    // left readout
    const shown = held ? vals[cur] : vals[N - 1];
    ctx.textAlign = 'left'; ctx.fillStyle = c.col;
    ctx.font = 'bold 13px "Share Tech Mono", monospace'; ctx.fillText(c.name, 6, y0 + 10);
    ctx.font = 'bold 20px "Share Tech Mono", monospace'; ctx.fillStyle = Number.isFinite(shown) ? '#fff' : DIM;
    ctx.textAlign = 'left'; ctx.fillText(fmt(shown, c), 6, y0 + 33);
    ctx.font = '11px "Share Tech Mono", monospace'; ctx.fillStyle = DIM; ctx.fillText(c.unit, 6, y0 + 52);
    if (held && Number.isFinite(shown)) {
      const x = PX + cur / (N - 1) * (PW - 1), y = Y(shown);
      ctx.fillStyle = c.col; ctx.beginPath(); ctx.arc(x, y, 3.5, 0, 7); ctx.fill();
    }
  });
  if (held) {
    const x = Math.round(PX + cur / (N - 1) * (PW - 1)) + .5;
    ctx.strokeStyle = '#ffffff'; ctx.lineWidth = 1; ctx.setLineDash([3, 3]);
    ctx.beginPath(); ctx.moveTo(x, TOP); ctx.lineTo(x, TOP + 3 * (PH + 1)); ctx.stroke(); ctx.setLineDash([]);
    const tt = car.history('power', SPAN, N)[cur]?.t;
    const sec = Math.round(-(snap ? car.history('power', SPAN, N)[cur]?.t ?? 0 : 0));
    ctx.font = 'bold 12px "Share Tech Mono", monospace'; ctx.textAlign = x > 250 ? 'right' : 'left';
    ctx.fillStyle = '#fff'; ctx.fillText(sec === 0 ? '今' : sec + '秒前', x + (x > 250 ? -4 : 4), TOP + 3 * (PH + 1) + 11);
  } else {
    ctx.font = '12px "Share Tech Mono", monospace'; ctx.fillStyle = DIM; ctx.textAlign = 'right';
    ctx.fillText('今 →', 314, TOP + 3 * (PH + 1) + 11);
  }
}
