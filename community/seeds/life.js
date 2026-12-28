// この車のこれまで
const PAPER = '#f3ead8', INK = '#2b2118', RED = '#b5361f', DIM = '#8b7a63';
const text = (s, x, y, f, c = INK, a = 'left') => { ctx.font = f; ctx.fillStyle = c; ctx.textAlign = a; ctx.textBaseline = 'alphabetic'; ctx.fillText(s, x, y); };
const n = v => v === v ? Math.round(v).toLocaleString() : '--';
function draw() {
  ctx.fillStyle = PAPER; ctx.fillRect(0, 0, 320, 240);
  const years = car.get('battAgeDays') / 365.25, starts = car.get('starts'), h = car.get('readyHours');
  text('この車のこれまで', 14, 24, 'bold 16px serif', DIM);
  text(n(car.odo), 14, 66, '900 42px "Playfair Display"');
  const w = ctx.measureText(n(car.odo)).width; text('km', 20 + w, 66, 'bold 18px serif', DIM);
  text(`${years.toFixed(1)}年`, 306, 40, 'bold 22px serif', RED, 'right');
  text(`${n(starts)}回 乗った`, 306, 66, 'bold 16px serif', INK, 'right');
  text(`走れる状態 ${n(h)}時間・平均 ${(car.odo / h).toFixed(0)}km/h`, 14, 88, '14px serif', DIM);
  // 充電を始めたときの残量
  const c = car.get('chargesBySoc'), L = ['20未満', '20', '30', '40', '50', '60', '70', '85以上'];
  text(`充電 ふつう${n(car.normalCharges)}・急速${n(car.quickCharges)}・満充電まで${n(car.get('fullCharges'))}`, 14, 112, 'bold 14px serif');
  const m = Math.max(1, ...c);
  for (let i = 0; i < c.length; i++) {
    const x = 14 + i * 37, hh = 62 * c[i] / m;
    ctx.fillStyle = i >= 7 ? RED : INK; ctx.fillRect(x, 196 - hh, 31, hh);
    text(String(c[i]), x + 15, 192 - hh, '11px serif', DIM, 'center');
    text(L[i], x + 15, 210, '11px serif', DIM, 'center');
  }
  text('充電を始めたときの残量（%）と回数', 160, 230, '12px serif', DIM, 'center');
}
