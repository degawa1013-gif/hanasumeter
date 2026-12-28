// 鉄瓶: エンジンの水温を、火にかけた鉄瓶で見せる。冷たいうちは静かで、あたたまると湯気が立つ。
// エンジンのある車なら、どれでも（標準の番号 coolantTemp・engineLoad・fuelLevel と回転）。その車が答えない値は出さない。
const val = n => car.has(n) ? car.get(n) : NaN;
const KX = 90, KY = 134;                                     // 鉄瓶のまんなか
const room = new OffscreenCanvas(320, 240), R = room.getContext('2d');
let painted = null, warm = 0, last = 0;

// --- 動かないもの（壁、炉、鉄瓶）は、昼と夜で 1 度だけ描いておく ---
function paint(night) {
  const wall = R.createLinearGradient(0, 0, 0, 200);
  wall.addColorStop(0, night ? '#15110f' : '#e9e0cf'); wall.addColorStop(1, night ? '#231a15' : '#d8c9af');
  R.fillStyle = wall; R.fillRect(0, 0, 320, 240);
  R.fillStyle = night ? '#0d0a09' : '#8a7354'; R.fillRect(0, 204, 320, 36);                     // 炉のふち
  R.fillStyle = night ? '#2b2019' : '#a98f6b'; R.fillRect(0, 204, 320, 3);
  const iron = R.createLinearGradient(KX - 74, KY - 50, KX + 60, KY + 60);
  iron.addColorStop(0, night ? '#4b4a4c' : '#6a6a6c'); iron.addColorStop(0.35, night ? '#2a292b' : '#38383a'); iron.addColorStop(1, night ? '#0f0f10' : '#1c1c1e');
  R.strokeStyle = night ? '#38373a' : '#2c2c2e'; R.lineWidth = 7; R.lineCap = 'round';           // 弦（つる）
  R.beginPath(); R.moveTo(KX - 52, KY - 34); R.bezierCurveTo(KX - 60, KY - 122, KX + 60, KY - 122, KX + 52, KY - 34); R.stroke();
  R.fillStyle = iron;
  R.beginPath(); R.moveTo(KX - 58, KY - 18); R.lineTo(KX - 88, KY - 40); R.lineTo(KX - 78, KY - 46); R.lineTo(KX - 50, KY - 32); R.closePath(); R.fill();      // 口
  R.beginPath(); R.ellipse(KX, KY, 70, 50, 0, 0, 7); R.fill();                                   // 胴
  R.beginPath(); R.ellipse(KX, KY - 42, 40, 11, 0, 0, 7); R.fill();                              // 肩と蓋
  R.fillStyle = night ? '#5a595c' : '#7b7b7e'; R.beginPath(); R.ellipse(KX, KY - 47, 27, 6, 0, 0, 7); R.fill();
  R.fillStyle = night ? '#6b5a3a' : '#a78a4e'; R.beginPath(); R.arc(KX, KY - 56, 6, 0, 7); R.fill();
  for (let row = 0; row < 5; row++) {                                                            // 霰（あられ）の粒
    const y = KY - 20 + row * 9, half = Math.sqrt(Math.max(0, 1 - ((y - KY) / 50) ** 2)) * 70 - 12, n = Math.floor(half / 6);
    for (let i = -n; i <= n; i++) {
      const x = KX + i * 12 * (half / (n * 12 + 1)) + (row % 2 ? 5 : 0), s = 1 - Math.abs(x - KX) / 90;
      if (Math.abs(x - KX) > half) continue;
      R.fillStyle = `rgba(255,255,255,${(night ? 0.13 : 0.2) * s})`; R.beginPath(); R.arc(x - 0.6, y - 0.8, 1.9 * s + 0.6, 0, 7); R.fill();
    }
  }
}

// --- 火。エンジンが強く働くほど赤い ---
function coals(t, load, on) {
  const glow = on ? 0.45 + Math.min(1, (load || 0) / 80) * 0.55 : 0.12;
  for (let i = 0; i < 9; i++) {
    const x = KX - 56 + i * 14, k = glow * (0.8 + 0.2 * Math.sin(t / 240 + i * 1.7)), y = 197 + (i % 2) * 3;
    ctx.fillStyle = `rgb(${Math.round(70 + 185 * k)},${Math.round(34 + 88 * k * k)},${Math.round(26 + 14 * k)})`;
    ctx.beginPath(); ctx.ellipse(x, y, 9, 6, i % 2 ? 0.3 : -0.25, 0, 7); ctx.fill();
  }
}
// --- 湯気。本数と高さは、あたたまりぐあいのとおり ---
function steam(t, k, night) {
  ctx.lineCap = 'round';
  for (let i = 0; i < 4; i++) {
    const a = Math.max(0, Math.min(1, k * 4 - i)) * 0.55; if (a <= 0) continue;
    const x0 = KX - 24 + i * 16, h = 34 + 26 * k, s = t / 900 + i * 2.1;
    ctx.strokeStyle = night ? `rgba(226,232,238,${a})` : `rgba(255,255,255,${Math.min(1, a * 1.6)})`; ctx.lineWidth = 5 - i * 0.6;
    ctx.beginPath(); ctx.moveTo(x0, KY - 60);
    ctx.bezierCurveTo(x0 + 11 * Math.sin(s), KY - 60 - h * 0.35, x0 - 13 * Math.sin(s + 0.9), KY - 60 - h * 0.7, x0 + 9 * Math.sin(s + 1.8), KY - 60 - h); ctx.stroke();
  }
}

function draw(t) {
  const h = new Date().getHours(), night = h >= 18 || h < 6, on = car.rpm > 300, c = val('coolantTemp'), dt = Math.min(1, (t - last) / 1000); last = t;
  if (painted !== night) { paint(night); painted = night; }
  const want = c > 40 ? Math.min(1, (c - 40) / 42) : 0; warm += (want - warm) * Math.min(1, dt * 1.2);
  ctx.drawImage(room, 0, 0); coals(t, val('engineLoad'), on); steam(t, warm, night);

  const ink = night ? '#f1e3cd' : '#2b2119', dim = night ? '#a3917a' : '#6d5a45';
  ctx.textBaseline = 'alphabetic'; ctx.textAlign = 'right';
  const cold = c < 50, ready = c >= 75;
  ctx.fillStyle = cold ? (night ? '#8fc4e8' : '#1f5f8f') : ink;
  ctx.font = 'bold 76px "Zen Maru Gothic", sans-serif'; ctx.fillText(Number.isNaN(c) ? '--' : c.toFixed(0), 296, 112);
  ctx.font = 'bold 26px "Zen Maru Gothic", sans-serif'; ctx.fillText('°', 312, 76);
  ctx.font = 'bold 24px "Zen Maru Gothic", sans-serif';
  ctx.fillText(!car.live ? 'お休み中' : Number.isNaN(c) ? '水温なし' : ready ? 'あったまった' : cold ? 'まだ冷たい' : 'もう少し', 312, 148);
  ctx.fillStyle = dim; ctx.font = '20px "Zen Maru Gothic", sans-serif';
  const fuel = val('fuelLevel'); if (!Number.isNaN(fuel)) ctx.fillText('燃料 ' + fuel.toFixed(0) + '%', 312, 178);
  ctx.fillStyle = night ? '#c9b79d' : '#f3e9d8'; ctx.textAlign = 'left'; ctx.fillText(car.live ? car.speed.toFixed(0) + ' km/h' : '--', 14, 230);
  if (on) { ctx.textAlign = 'right'; ctx.fillText(Math.round(car.rpm / 50) * 50 + ' 回転', 306, 230); }
}
requestAnimationFrame(function loop(t) { draw(t); requestAnimationFrame(loop); });
