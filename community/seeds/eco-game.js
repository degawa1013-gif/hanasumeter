// エコ運転スコア（ゲーム風）。点は、いっしょに入っている裏のプログラム eco が数える。
const BG = '#0d1a14', FG = '#f3fbf6', DIM = '#8fb3a0', GOLD = '#ffd166', LEAF = '#4fcf8a', DARK = '#1f7a57', TRACK = '#1f3a2e';
const FONT = (px, w = 'bold') => `${w} ${px}px "Zen Maru Gothic", sans-serif`;

function text(s, x, y, font, color, align = 'left') {
  ctx.font = font; ctx.fillStyle = color; ctx.textAlign = align; ctx.textBaseline = 'middle';
  ctx.fillText(s, x, y);
}

function sprite(x, y, r, happy) {           // 葉っぱのキャラ。レベルで大きくなり、コンボ中は笑う
  ctx.save();
  ctx.translate(x, y); ctx.rotate(-0.5);
  ctx.fillStyle = LEAF;
  ctx.beginPath(); ctx.ellipse(0, 0, r * 0.62, r, 0, 0, Math.PI * 2); ctx.fill();
  ctx.strokeStyle = DARK; ctx.lineWidth = 3;
  ctx.beginPath(); ctx.moveTo(0, r * 0.9); ctx.lineTo(0, -r * 0.8); ctx.stroke();
  ctx.restore();
  ctx.fillStyle = BG; ctx.strokeStyle = BG; ctx.lineWidth = 3; ctx.lineCap = 'round';
  ctx.beginPath(); ctx.arc(x - r * 0.22, y + r * 0.02, r * 0.1, 0, Math.PI * 2); ctx.fill();
  ctx.beginPath(); ctx.arc(x + r * 0.22, y + r * 0.02, r * 0.1, 0, Math.PI * 2); ctx.fill();
  ctx.beginPath();
  if (happy) ctx.arc(x, y + r * 0.22, r * 0.2, 0.15 * Math.PI, 0.85 * Math.PI);
  else { ctx.moveTo(x - r * 0.14, y + r * 0.32); ctx.lineTo(x + r * 0.14, y + r * 0.32); }
  ctx.stroke();
}

function draw() {
  const e = shared.eco || {};
  const n = v => (Number.isFinite(v) ? v : 0);
  const lv = n(e.level) || 1, mult = n(e.mult) || 1, combo = n(e.combo);
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);

  // 上段：レベルと倍率
  text(e.flash ? 'レベルアップ！' : `Lv${lv} ${e.name || 'たまご'}`, 10, 18, FONT(18), e.flash ? GOLD : LEAF);
  text(`x${mult.toFixed(1)}`, 310, 18, FONT(18), GOLD, 'right');

  // 中央：この走りのポイント（一番大きく）
  text('今回', 10, 46, FONT(16, '500'), DIM);
  ctx.fontVariantNumeric = 'tabular-nums';
  text(n(e.trip).toLocaleString(), 8, 100, FONT(64), FG);
  ctx.fontVariantNumeric = 'normal';
  text('pt', 222, 100, FONT(20), DIM);

  // 右：キャラ（コンボ中は笑う）
  sprite(270, 62, 30 + lv * 3, combo >= 10);

  // コンボ
  const cFrac = Math.min(1, combo / 120);
  text(`コンボ ${combo}秒`, 10, 136, FONT(18), FG);
  text(`ガツン ${n(e.hard)}`, 310, 136, FONT(16, '500'), DIM, 'right');
  ctx.fillStyle = TRACK; ctx.beginPath(); ctx.roundRect(10, 150, 300, 14, 7); ctx.fill();
  if (cFrac > 0) { ctx.fillStyle = GOLD; ctx.beginPath(); ctx.roundRect(10, 150, Math.max(14, 300 * cFrac), 14, 7); ctx.fill(); }

  // 下段：累計と次のレベルまで
  text(`累計 ${n(e.total).toLocaleString()}`, 10, 184, FONT(18, '500'), FG);
  const toNext = n(e.toNext);
  text(toNext > 0 ? `次まで ${toNext}` : '最高レベル', 310, 184, FONT(16, '500'), DIM, 'right');
  ctx.fillStyle = TRACK; ctx.beginPath(); ctx.roundRect(10, 204, 300, 22, 11); ctx.fill();
  const f = Math.max(0, Math.min(1, n(e.frac)));
  if (f > 0) { ctx.fillStyle = LEAF; ctx.beginPath(); ctx.roundRect(10, 204, Math.max(22, 300 * f), 22, 11); ctx.fill(); }
  text(`Lv${lv + 1}へ`, 160, 215, FONT(14, '500'), BG, 'center');
}

// ===== hana.program: eco =====
// やさしく走るほど点がたまる。続けると倍率が上がり、急な加速や急ブレーキ（1.8 m/s² より強い）で 1 に戻る
const LEVELS = [[0, 'たまご'], [600, 'ふたば'], [2500, 'わかば'], [8000, 'このは'], [20000, 'わかぎ'], [50000, 'たいじゅ']];
let total = +(localStorage.getItem('eco') ?? (car.demo ? 430 : 0)), trip = 0, combo = car.demo ? 40 : 0, hard = 0, at = 0, saved = 0, flash = 0, was = -1, began = car.trip.start, last = { v: NaN, t: 0 };
function update() {
  const now = Date.now(), s = Math.min(5, (now - at) / 1000); at = now;
  if (Math.abs(car.trip.start - began) > 60e3) { began = car.trip.start; trip = combo = hard = 0; }          // 新しい走行
  if (car.speed !== last.v) {
    const pull = (car.speed - last.v) / 3.6 / Math.max(.5, (now - last.t) / 1000);
    if (now - last.t < 8000 && Math.abs(pull) > 1.8) { hard++; combo = 0; }
    last = { v: car.speed, t: now };
  }
  const mult = 1 + Math.min(2, combo / 120);
  if (car.driving && car.speed > 5) { combo += s; trip += s * mult; total += s * mult; }
  let lv = 0; LEVELS.forEach((l, i) => { if (total >= l[0]) lv = i; });
  if (was >= 0 && lv > was) flash = now + 6000; was = lv;
  const from = LEVELS[lv][0], next = LEVELS[lv + 1]?.[0];
  shared.eco = { level: lv + 1, name: LEVELS[lv][1], mult, combo: Math.round(combo), hard, trip: Math.round(trip), total: Math.round(total), toNext: next ? Math.ceil(next - total) : 0, frac: next ? (total - from) / (next - from) : 1, flash: now < flash };
  if (now - saved > 60e3) { saved = now; localStorage.setItem('eco', String(Math.round(total))); }
}
