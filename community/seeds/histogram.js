// Power histogram, calm: one chart and three numbers. Tap = every statistic as a quiet table.
const BG = '#14120f', INK = '#f3ede2', DIM = '#9b9284', USE = '#e8a04a', REG = '#6cc4a0', MARK = '#fff4d6';
let table = false;
canvas.addEventListener('click', () => { table = !table; draw(); });
const f1 = v => Number.isFinite(v) ? v.toFixed(1) : '--';

function draw() {
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  const vals = car.history('power', 14400, 400).map(p => p.v).filter(Number.isFinite);
  ctx.textBaseline = 'alphabetic'; ctx.textAlign = 'left';
  ctx.font = '15px sans-serif'; ctx.fillStyle = DIM; ctx.fillText('出力のばらつき', 12, 24);
  ctx.textAlign = 'right'; ctx.fillText(vals.length + ' 回の読み取り', 308, 24);
  if (vals.length < 10) { ctx.textAlign = 'center'; ctx.font = '20px sans-serif'; ctx.fillText('データを集めています', 160, 130); return; }
  const s = sci.stats(vals);
  if (table) {
    const rows = [['平均', s.mean], ['中央値', s.median], ['標準偏差', s.std], ['最小', s.min], ['最大', s.max], ['下位10%', s.p10], ['上位10%', s.p90], ['実効値', s.rms]];
    rows.forEach(([n, v], i) => {
      const col = i % 2, row = Math.floor(i / 2), x = 12 + col * 152, y = 66 + row * 42;
      ctx.textAlign = 'left'; ctx.font = '14px sans-serif'; ctx.fillStyle = DIM; ctx.fillText(n, x, y - 14);
      ctx.font = 'bold 26px sans-serif'; ctx.fillStyle = INK; ctx.fillText(f1(v), x, y + 10);
      ctx.font = '13px sans-serif'; ctx.fillStyle = DIM; ctx.fillText('kW', x + ctx.measureText(f1(v)).width * 0 + 84, y + 10);
    });
    ctx.textAlign = 'center'; ctx.font = '12px sans-serif'; ctx.fillStyle = DIM; ctx.fillText('タップで図へ', 160, 234);
    return;
  }
  // histogram
  const B = 20, h = sci.histogram(vals, B), lo = h.edge[0], hi = h.edge[B];
  const PX = 12, PW = 296, PY = 36, PH = 100, base = PY + PH;
  const X = v => PX + (v - lo) / (hi - lo) * PW, mx = Math.max(...h.count);
  const bw = PW / B;
  for (let i = 0; i < B; i++) {
    const mid = (h.edge[i] + h.edge[i + 1]) / 2, bh = h.count[i] / mx * PH;
    ctx.fillStyle = mid < 0 ? REG : USE; ctx.globalAlpha = 0.9;
    ctx.fillRect(PX + i * bw + 1, base - bh, bw - 2, bh);
  }
  ctx.globalAlpha = 1;
  // zero line, mean and median
  ctx.strokeStyle = '#4a443a'; ctx.lineWidth = 1;
  if (lo < 0 && hi > 0) { ctx.beginPath(); ctx.moveTo(Math.round(X(0)) + .5, PY); ctx.lineTo(Math.round(X(0)) + .5, base + 4); ctx.stroke(); }
  ctx.fillStyle = '#3a352c'; ctx.fillRect(PX, base, PW, 1);
  ctx.strokeStyle = MARK; ctx.lineWidth = 2; ctx.beginPath(); ctx.moveTo(X(s.mean), PY - 2); ctx.lineTo(X(s.mean), base); ctx.stroke();
  ctx.fillStyle = MARK; ctx.beginPath(); ctx.moveTo(X(s.median) - 5, base + 1); ctx.lineTo(X(s.median) + 5, base + 1); ctx.lineTo(X(s.median), base - 7); ctx.fill();
  ctx.font = '12px sans-serif'; ctx.fillStyle = DIM; ctx.textAlign = 'center';
  sci.ticks(lo, hi, 5).forEach(v => { if (v >= lo && v <= hi) ctx.fillText(String(v), X(v), base + 16); });
  ctx.textAlign = 'right'; ctx.fillText('kW', 308, base + 30);
  ctx.textAlign = 'left'; ctx.fillStyle = REG; ctx.fillText('回生', 12, base + 30); ctx.fillStyle = USE; ctx.fillText('使用', 46, base + 30);
  // three numbers
  const big = [['平均', s.mean, '│'], ['中央値', s.median, '▲'], ['標準偏差', s.std, '']];
  big.forEach(([n, v, m], i) => {
    const x = 12 + i * 100;
    ctx.textAlign = 'left'; ctx.font = '14px sans-serif'; ctx.fillStyle = DIM; ctx.fillText(n + (m ? ' ' + m : ''), x, 186);
    ctx.font = 'bold 34px sans-serif'; ctx.fillStyle = INK; ctx.fillText(f1(v), x, 222);
  });
}
