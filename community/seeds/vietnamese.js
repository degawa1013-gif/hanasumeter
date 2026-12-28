// 残りと充電（日本語＋ベトナム語）。値は車から直接読む。ベトナム語は Inter で出す。
const BG = '#0f1620', FG = '#eef4f7', DIM = '#8ea3b0', GOOD = '#5fd39b', WARN = '#ffb454', TRACK = '#243343';
const JP = px => `bold ${px}px "Zen Maru Gothic", sans-serif`;
const VI = px => `${px}px Inter, Arial, sans-serif`;
const BATT_KWH = 40;

function put(s, x, y, font, color, align = 'left') {
  ctx.font = font; ctx.fillStyle = color; ctx.textAlign = align; ctx.textBaseline = 'middle';
  ctx.fillText(s, x, y);
  return ctx.measureText(s).width;
}
function pair(jp, vi, x, y, align, color = FG) {       // 日本語の下にベトナム語を小さく
  put(jp, x, y, JP(16), color, align);
  put(vi, x, y + 18, VI(13), DIM, align);
}
const STATE = {
  driving: ['走行中', 'Đang chạy', FG], stopped: ['停車中', 'Đang đỗ', FG], charging: ['充電中', 'Đang sạc', GOOD],
  off: ['車は OFF', 'Xe đã tắt', DIM], searching: ['読み取り中', 'Đang đọc', DIM], waiting: ['読み取り中', 'Đang đọc', DIM]
};

function draw() {
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  const soc = car.soc, range = car.range, kw = car.chargeKw;
  const ok = !isNaN(soc);
  const ink = car.live ? FG : DIM;

  // 上段：今の状態
  const [sj, sv, sc] = STATE[car.state] || STATE.waiting;
  const w = put(sj, 10, 18, JP(18), sc);
  put(sv, 10 + w + 8, 19, VI(14), DIM);

  // 左：電池残量（一番大きく）
  ctx.fontVariantNumeric = 'tabular-nums';
  put(ok ? Math.round(soc) + '%' : '--', 8, 92, 'bold 60px Inter, sans-serif', ink);
  ctx.fontVariantNumeric = 'normal';
  pair('電池残量', 'Pin còn lại', 10, 134, 'left');

  // 右：航続距離
  const rs = isNaN(range) ? '--' : Math.round(range);
  put(rs, 268, 94, 'bold 48px Inter, sans-serif', ink, 'right');
  put('km', 276, 100, 'bold 20px Inter, sans-serif', DIM);
  pair('航続距離', 'Quãng đường còn lại', 310, 134, 'right');

  // 残量バー
  ctx.fillStyle = TRACK; ctx.beginPath(); ctx.roundRect(10, 166, 300, 20, 10); ctx.fill();
  const f = ok ? Math.max(0, Math.min(1, soc / 100)) : 0;
  const low = ok && soc < 20;
  if (f > 0) { ctx.fillStyle = low ? WARN : GOOD; ctx.beginPath(); ctx.roundRect(10, 166, Math.max(20, 300 * f), 20, 10); ctx.fill(); }

  // 下段：充電の見込み、または低残量の注意
  if (car.charging) {
    let jp = '満充電まで 計算中', vi = 'Đang tính thời gian sạc đầy';
    if (ok && soc >= 100) { jp = '満充電です'; vi = 'Đã sạc đầy'; }
    else if (ok && kw > 0.3) {
      const min = Math.max(1, Math.round((100 - soc) / 100 * BATT_KWH / kw * 60));
      const h = Math.floor(min / 60), m = min % 60;
      jp = `満充電まで あと約${h ? h + '時間' : ''}${m}分`;
      vi = `Còn khoảng ${h ? h + ' giờ ' : ''}${m} phút nữa là đầy`;
    }
    put(jp, 10, 204, JP(17), GOOD);
    put(vi, 10, 224, VI(13), DIM);
  } else if (low) {
    put('残りが少なめ', 10, 204, JP(17), WARN);
    put('Pin còn ít, nên sạc sớm', 10, 224, VI(13), DIM);
  } else if (/searching|waiting/.test(car.state)) {
    put('車を待っています', 10, 204, JP(17), DIM);
    put('Đang chờ xe', 10, 224, VI(13), DIM);
  } else {
    put('充電していません', 10, 204, JP(17), FG);
    put('Chưa sạc', 10, 224, VI(13), DIM);
  }
}
