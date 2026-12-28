// 電費を円で: 走っている間はスーパーの値札「1kmあたり 4.8円」、止まっている間はレシート「ここまで 64円」。
const YEN = 31, LOSS = 1.1;                          // 円/kWh と、充電で逃げる約 1 割(README の計算のしかた)
const COST = YEN * LOSS;
car.refresh = 1;

const DAY = { bg: '#ffd600', band: '#141414', bandInk: '#ffd600', price: '#d6000f', edge: '#ffffff', ink: '#141414', burst: '#d6000f', burstInk: '#ffffff',
  desk: '#b89a6a', paper: '#fffdf5', print: '#23262b', faint: '#6a6a6a' };
const NIGHT = { bg: '#000000', band: '#2a0703', bandInk: '#ff8a5a', price: '#ff4a22', edge: null, ink: '#e8693f', burst: '#7a1508', burstInk: '#ffc2a0',
  desk: '#000000', paper: '#1c0905', print: '#ff8052', faint: '#b8563a' };
const isNight = () => { const h = new Date().getHours(); return h >= 17 || h < 6; };
let C = DAY;

// ---- the price: the last 300 m or so, at least 12 s, at most 2 minutes ----
function price() {
  const v = car.history('speed', 120, 120), p = car.history('power', 120, 120);
  if (v.length < 2 || p.length < 2) return NaN;
  let km = 0, from = 0;
  for (let i = v.length - 1; i > 0; i--) {
    km += (v[i].v + v[i - 1].v) / 2 * (v[i].t - v[i - 1].t) / 3600;
    from = v[i - 1].t;
    if (km >= 0.3 && from <= -12) break;
  }
  if (!(km >= 0.1)) return NaN;                      // just moved off: too little road for a price
  let kwh = 0;
  for (let i = p.length - 1; i > 0 && p[i].t > from; i--) kwh += (p[i].v + p[i - 1].v) / 2 * (p[i].t - p[i - 1].t) / 3600;
  return kwh / km * COST;
}

const verdict = y => y < 0 ? 'もうけ' : y < 3 ? '激安!' : y < 4.5 ? '得!' : y < 6.5 ? '定価' : y < 9 ? '割高' : '高い!';

function put(s, x, y, font, color, align = 'left') {
  ctx.font = font; ctx.fillStyle = color; ctx.textAlign = align; ctx.textBaseline = 'alphabetic'; ctx.fillText(s, x, y);
  return ctx.measureText(s).width;
}

function burst(x, y, r, word) {
  ctx.save(); ctx.translate(x, y); ctx.rotate(-0.16);
  ctx.beginPath();
  for (let i = 0; i < 32; i++) { const a = i * Math.PI / 16, q = i % 2 ? r * 0.82 : r; ctx.lineTo(Math.cos(a) * q, Math.sin(a) * q); }
  ctx.closePath(); ctx.fillStyle = C.burst; ctx.fill();
  ctx.textBaseline = 'middle'; ctx.textAlign = 'center'; ctx.fillStyle = C.burstInk;
  ctx.font = `900 ${word.length > 2 && !word.endsWith('!') ? 24 : 31}px "Zen Maru Gothic"`;
  ctx.fillText(word, 0, 0);
  ctx.restore();
}

function tag(y, label) {
  ctx.fillStyle = C.bg; ctx.fillRect(0, 0, 320, 240);
  ctx.fillStyle = C.band; ctx.fillRect(0, 0, 320, 52);
  put(label, 14, 39, '900 32px "Zen Maru Gothic"', C.bandInk);

  const [whole, part] = Number.isNaN(y) ? ['--', ''] : y.toFixed(1).replace('-', '−').split('.');
  const big = '900 100px "Zen Maru Gothic"', parts = part ? '.' + part : '';
  ctx.font = big;
  const a = ctx.measureText(whole).width, b = ctx.measureText(parts).width;
  const k = Math.min(1.9, 250 / (a + b * 0.6));      // whole yen as large as fits, decimals smaller, as on a price tag
  const size = Math.round(100 * k), small = Math.round(60 * k), base = 218;
  ctx.textAlign = 'left'; ctx.textBaseline = 'alphabetic'; ctx.lineJoin = 'round';
  const x0 = 12, x1 = x0 + a * k;
  for (const [s, x, px] of [[whole, x0, size], [parts, x1, small]]) {
    ctx.font = `900 ${px}px "Zen Maru Gothic"`;
    if (C.edge) { ctx.fillStyle = '#00000055'; ctx.fillText(s, x + 5, base + 5); ctx.strokeStyle = C.edge; ctx.lineWidth = 10; ctx.strokeText(s, x, base); }
    ctx.fillStyle = C.price; ctx.fillText(s, x, base);
  }
  put('円', 310, base, '900 44px "Zen Maru Gothic"', C.ink, 'right');
  if (!Number.isNaN(y)) burst(264, 82, 50, verdict(y));
}

const yen = kwh => Number.isNaN(kwh) ? '--' : Math.round(kwh * COST).toLocaleString();
const DOT = px => `${px}px DotGothic16`;

function receipt(title, total, note, small) {
  ctx.fillStyle = C.desk; ctx.fillRect(0, 0, 320, 240);
  ctx.fillStyle = C.paper; ctx.beginPath(); ctx.moveTo(16, 0); ctx.lineTo(304, 0); ctx.lineTo(304, 224);
  for (let x = 304; x > 16; x -= 12) { ctx.lineTo(x - 6, 234); ctx.lineTo(x - 12, 224); }
  ctx.closePath(); ctx.fill();
  put(title, 160, 40, DOT(32), C.print, 'center');
  ctx.strokeStyle = C.faint; ctx.lineWidth = 2; ctx.setLineDash([6, 5]);
  ctx.beginPath(); ctx.moveTo(30, 54); ctx.lineTo(290, 54); ctx.moveTo(30, 154); ctx.lineTo(290, 154); ctx.stroke(); ctx.setLineDash([]);
  const px = total.length > 3 ? 64 : 80;
  ctx.font = DOT(px); const w = ctx.measureText(total).width;
  const x = 160 - (w + 52) / 2;
  put(total, x, 136, DOT(px), C.price);
  put('円', x + w + 6, 134, DOT(48), C.print);
  put(note, 160, 188, DOT(32), C.print, 'center');
  put(small, 160, 214, DOT(16), C.faint, 'center');
}

function sign(big, small) {                          // a wooden plate on the shop door
  ctx.fillStyle = C === DAY ? '#3b2a1a' : '#000'; ctx.fillRect(0, 0, 320, 240);
  ctx.strokeStyle = C.faint; ctx.lineWidth = 3; ctx.beginPath(); ctx.moveTo(160, 8); ctx.lineTo(70, 62); ctx.moveTo(160, 8); ctx.lineTo(250, 62); ctx.stroke();
  ctx.fillStyle = C === DAY ? '#e9cf9b' : '#1c0905'; ctx.beginPath(); ctx.roundRect(28, 58, 264, 112, 10); ctx.fill();
  put(big, 160, 138, '900 66px "Zen Maru Gothic"', C === DAY ? '#4a1b0c' : '#ff6a3a', 'center');
  put(small, 160, 212, '500 26px "Zen Maru Gothic"', C === DAY ? '#f2e2c0' : '#d9643c', 'center');
}

let stillSince = 0, showing = NaN, shownAt = 0;
function draw() {
  C = isNight() ? NIGHT : DAY;
  const T = car.trip, now = Date.now();
  if (car.state === 'off') return sign('閉店', T.km > 0 ? `さっきは ${T.km.toFixed(1)}km で ${yen(T.net)}円` : 'また明日どうぞ');
  if (!car.live) return sign('準備中', '車をさがしています');
  if (car.state === 'charging') return receipt('仕入れ中', yen(T.charged), '充電したぶん', `${T.charged.toFixed(1)}kWh × ${YEN}円 (充電ロスこみ)`);

  if (car.speed < 1) stillSince ||= now; else if (car.speed > 3) stillSince = 0;
  const avg = T.km > 0.3 ? T.net / T.km * COST : NaN;
  if (car.state === 'stopped' || stillSince && now - stillSince > 1500 || car.speed === 0 && !shownAt)
    return receipt(car.state === 'stopped' ? 'お会計' : 'ここまで', yen(T.net), `1kmあたり ${avg.toFixed(1)}円`, `${T.km.toFixed(1)}km ${T.net.toFixed(1)}kWh × ${YEN}円 (充電ロスこみ)`);

  if (now - shownAt > 1800) { showing = price(); shownAt = now; }   // digits that change every 2 s can be read
  if (Number.isNaN(showing)) tag(avg, '平均 1kmあたり'); else tag(showing, 'いま 1kmあたり');
}
