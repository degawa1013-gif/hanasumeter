// 使う／回生を、色なしでも分かるように。色は青とオレンジ（色覚でも区別しやすい組）だけ補助にする。
// 向き（右＝使う、左＝回生）・縞模様・矢じり・言葉の3つで区別する。
const BG = '#0d1117', FG = '#f2f5f7', DIM = '#9aa6b2', USE = '#4aa3ff', REGEN = '#ffb14a', LINE = '#2a3340';

function put(s, x, y, font, color, align = 'left') {
  ctx.font = font; ctx.fillStyle = color; ctx.textAlign = align; ctx.textBaseline = 'middle';
  ctx.fillText(s, x, y);
}
function arrow(x, y, dir, size, color) {                 // dir: 1 = 右向き, -1 = 左向き
  ctx.fillStyle = color; ctx.beginPath();
  ctx.moveTo(x + dir * size, y); ctx.lineTo(x - dir * size * 0.6, y - size); ctx.lineTo(x - dir * size * 0.6, y + size);
  ctx.closePath(); ctx.fill();
}

function draw() {
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  const kw = car.live ? car.power : NaN;
  const ok = !isNaN(kw);
  const charging = car.charging;
  let word = '止まっています', wcol = DIM, mode = 'none';
  if (!ok) { word = '読み取り中'; }
  else if (charging) { word = '充電しています'; wcol = FG; mode = 'charge'; }
  else if (kw > 0.5) { word = '使っています'; wcol = USE; mode = 'use'; }
  else if (kw < -0.5) { word = '回生して戻しています'; wcol = REGEN; mode = 'regen'; }

  // 大きな言葉（色のほかに文字で示す）
  put(word, 10, 26, 'bold 24px "Zen Maru Gothic", sans-serif', wcol);

  // 数字：符号つき
  ctx.fontVariantNumeric = 'tabular-nums';
  const sign = !ok ? '' : kw > 0.05 ? '+' : kw < -0.05 ? '−' : '';
  put(ok ? sign + Math.abs(kw).toFixed(1) : '--', 10, 96, 'bold 66px Inter, sans-serif', ok ? FG : DIM);
  ctx.fontVariantNumeric = 'normal';
  put('kW', 250, 96, 'bold 22px Inter, sans-serif', DIM);

  // メーター：中央が 0。右へ伸びるのが「使う」、左が「回生」
  const cx = 160, y = 150, h = 22, maxUse = 110, maxRegen = 40;
  ctx.fillStyle = LINE; ctx.beginPath(); ctx.roundRect(10, y, 300, h, 6); ctx.fill();
  if (mode === 'use') {
    const w = Math.max(8, 150 * Math.min(kw / maxUse, 1));
    ctx.fillStyle = USE; ctx.beginPath(); ctx.roundRect(cx, y, w, h, 4); ctx.fill();
    arrow(cx + w + 6, y + h / 2, 1, 8, USE);
  } else if (mode === 'regen') {
    const w = Math.max(8, 150 * Math.min(-kw / maxRegen, 1));
    ctx.save();
    ctx.beginPath(); ctx.roundRect(cx - w, y, w, h, 4); ctx.clip();
    ctx.fillStyle = REGEN; ctx.fillRect(cx - w, y, w, h);
    ctx.fillStyle = BG;                                  // 斜めの縞：色がなくても「戻す」の形に見える
    for (let x = cx - w - h; x < cx + 2; x += 9) {
      ctx.beginPath(); ctx.moveTo(x, y + h); ctx.lineTo(x + 5, y + h); ctx.lineTo(x + 5 + h, y); ctx.lineTo(x + h, y); ctx.closePath(); ctx.fill();
    }
    ctx.restore();
    arrow(cx - w - 6, y + h / 2, -1, 8, REGEN);
  } else if (mode === 'charge') {
    ctx.fillStyle = FG; ctx.fillRect(cx - 1, y - 4, 2, h + 8);
  }
  ctx.fillStyle = FG; ctx.fillRect(cx - 1, y - 6, 2, h + 12);   // 0 の線

  put('← 回生（戻す）', 10, 190, 'bold 16px "Zen Maru Gothic", sans-serif', REGEN);
  put('使う →', 310, 190, 'bold 16px "Zen Maru Gothic", sans-serif', USE, 'right');

  // 今回の合計（ふつうの数字、単位つき）
  const t = car.trip, used = t.used, regen = t.regen;
  put(`今回  使った ${isNaN(used) ? '--' : used.toFixed(1)} kWh`, 10, 220, '15px "Zen Maru Gothic", sans-serif', FG);
  put(`戻した ${isNaN(regen) ? '--' : regen.toFixed(1)}`, 310, 220, '15px "Zen Maru Gothic", sans-serif', REGEN, 'right');
}
