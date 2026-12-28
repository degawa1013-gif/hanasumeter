// データロガー: 取れる値ぜんぶを 12px のドット文字で 3 列 19 段に。変わったマスが光って、ゆっくり消える。
// タップで 2 枚目（96 セルの電圧）と行き来する。
car.refresh = 1;
const F = '12px PixelMplus12', FB = 'bold 12px PixelMplus12';
const BG = '#050607', HEAD = '#c8b26a', LABEL = '#93a08f', UNIT = '#7c8779', INK = '#f3f1e4', OLD = '#9a9c94', LINE = '#1c211e';
const HOT = ['#4a3a08', '#7a5c08', '#ffc21a', '#ffe27a'];        // 消えかけ … 変わった直後
const STATE = { driving: '走行', stopped: '停車', charging: '充電', off: 'OFF', searching: '探索', waiting: '待ち' };
const PLUG = ['なし', '半差', '接続'];
const f = (v, d = 0) => (v ?? NaN).toFixed(d);

// [見出し, 値, 単位, 光らせない]
const COLS = [[
  ['残量', () => f(car.dash), '%'], ['SOC', () => f(car.soc, 2), '%'], ['出力', () => f(car.power, 1), 'kW'], ['車速', () => f(car.speed), 'km/h'],
  ['ギア', () => car.gear || '--', ''], ['電圧', () => f(car.volts, 1), 'V'], ['電流', () => f(car.amps, 1), 'A'],
  ['電池1', () => f(car.temps[0], 1), '℃'], ['電池2', () => f(car.temps[1], 1), '℃'], ['電池4', () => f(car.temps[2], 1), '℃'],
  ['セル低', () => f(car.cellMin), 'mV'], ['セル高', () => f(car.cellMax), 'mV'], ['セル差', () => f(car.cells), 'mV'],
  ['健康度', () => f(car.soh, 1), '%'], ['容量', () => f(car.ahr, 1), 'Ah'], ['Hx', () => f(car.hx, 1), '%'],
  ['12V', () => f(car.v12, 2), 'V'], ['12V', () => f(car.a12, 1), 'A'], ['プラグ', () => PLUG[car.plug] ?? '--', ''],
], [
  ['回転', () => f(car.rpm), 'rpm'], ['トルク', () => f(car.torque), 'Nm'], ['補機', () => f(car.aux, 1), 'kW'], ['空調', () => f(car.ac, 2), 'kW'],
  ['暖房', () => f(car.heater, 2), 'kW'], ['外気', () => f(car.outside, 1), '℃'], ['車内', () => f(shared.cabin, 1), '℃'], ['湿度', () => f(shared.cabinRh), '%'],
  ['航続', () => f(car.range), 'km'], ['総距離', () => f(car.odo), 'km'], ['充電器', () => f(car.chargeKw, 1), 'kW'],
  ['急速', () => f(car.quickCharges), '回'], ['普通', () => f(car.normalCharges), '回'], ['状態', () => STATE[car.state] ?? '--', ''],
  ['G 左右', () => f(device.accel?.x, 2), 'g', 1], ['G 上下', () => f(device.accel?.y, 2), 'g', 1], ['G 前後', () => f(device.accel?.z, 2), 'g', 1],
  ['本体', () => f(device.battery), '%'], ['更新', () => car.age < 1000 ? f(car.age) : '--', '秒前', 1],
], [
  ['距離', () => f(car.trip.km, 2), 'km'], ['時間', () => f(car.trip.minutes, 1), '分', 1], ['走行中', () => f(car.trip.movingMinutes, 1), '分', 1],
  ['平均', () => f(car.trip.avgSpeed, 1), 'km/h'], ['最高', () => f(car.trip.maxSpeed), 'km/h'], ['使用', () => f(car.trip.used, 2), 'kWh'],
  ['回生', () => f(car.trip.regen, 2), 'kWh'], ['差引', () => f(car.trip.net, 2), 'kWh'], ['充電', () => f(car.trip.charged, 2), 'kWh'],
  ['電費km', () => f(car.trip.kmPerKwh, 2), '/kWh'], ['最大', () => f(car.trip.maxPower, 1), 'kW'], ['回生大', () => f(car.trip.maxRegen, 1), 'kW'],
  ['始SOC', () => f(car.trip.socStart, 1), '%'], ['使SOC', () => f(car.trip.socUsed, 1), '%'], ['始温', () => f(car.trip.tempStart, 1), '℃'],
  ['最高温', () => f(car.trip.tempMax, 1), '℃'], ['音量', () => f(device.volume), '%'], ['明るさ', () => f(device.brightness), '%'], ['起動', () => f(device.uptime / 60), '分前', 1],
]];
const CX = [1, 108, 215], CW = 105, TOP = 12, ROW = 12;

const form = new OffscreenCanvas(320, 240), p = form.getContext('2d');   // 見出しと単位は一度だけ描く
p.fillStyle = BG; p.fillRect(0, 0, 320, 240); p.textBaseline = 'top'; p.font = F;
COLS.forEach((c, i) => c.forEach(([name, , unit], r) => {
  const y = TOP + r * ROW;
  if (r % 2) { p.fillStyle = '#0d100e'; p.fillRect(CX[i], y, CW, ROW); }
  p.fillStyle = LABEL; p.fillText(name, CX[i] + 1, y); p.fillStyle = UNIT; p.fillText(unit, CX[i] + 80, y);
}));
p.fillStyle = LINE; p.fillRect(106, TOP, 1, 228); p.fillRect(213, TOP, 1, 228);

const seen = new Map();                                         // 名前 → {文字, 変わった時刻}
let hot = false, view = 0;
function heat(key, text, now, quiet) {
  let s = seen.get(key);
  if (!s) seen.set(key, s = { text, at: -1e9 });
  if (s.text !== text) { if (!quiet && !text.startsWith('--') && !s.text.startsWith('--')) s.at = now; s.text = text; }
  const a = now - s.at, k = a < 350 ? 3 : a < 900 ? 2 : a < 1400 ? 1 : a < 1900 ? 0 : -1;
  if (k >= 0) hot = true;
  return k;
}

function header(right) {
  const old = !car.live;
  ctx.fillStyle = old ? '#6d6858' : HEAD; ctx.fillRect(0, 0, 320, 11);
  ctx.fillStyle = '#050607'; ctx.font = F; ctx.textAlign = 'left'; ctx.textBaseline = 'top';
  const h = car.age / 3600, ago = h >= 1 ? h.toFixed(0) + '時間前' : (car.age / 60).toFixed(0) + '分前';
  ctx.fillText(car.live ? 'DATA LOGGER  ' + STATE[car.state] : car.state === 'off' ? 'OFF 最後に読めた値 ' + ago : '車を探しています', 3, 0);
  ctx.textAlign = 'right'; ctx.fillText(right + ' ' + new Date().toLocaleTimeString('ja-JP', { hour: '2-digit', minute: '2-digit', second: '2-digit' }), 318, 0);
}

function table(now) {
  ctx.drawImage(form, 0, 0);
  ctx.font = F; ctx.textBaseline = 'top'; ctx.textAlign = 'right';
  const ink = car.live ? INK : OLD;
  COLS.forEach((c, i) => c.forEach(([name, get, , quiet], r) => {
    const s = get(), y = TOP + r * ROW, k = heat(i * 100 + r, s, now, quiet);
    if (k >= 0) { ctx.fillStyle = HOT[k]; ctx.fillRect(CX[i] + 36, y, 43, ROW); }
    ctx.fillStyle = k >= 2 ? '#100b00' : ink; ctx.fillText(s, CX[i] + 78, y);
  }));
}

function cells(now) {
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  const mv = car.cellMv, st = sci.stats(mv), ink = car.live ? INK : OLD;
  ctx.font = F; ctx.textBaseline = 'top';
  ctx.fillStyle = UNIT; ctx.textAlign = 'right';
  for (let c = 0; c < 8; c++) ctx.fillText('+' + c, 56 + c * 37, 13);
  for (let r = 0; r < 12; r++) {
    const y = 27 + r * 16;
    if (r % 2) { ctx.fillStyle = '#0d100e'; ctx.fillRect(0, y - 2, 320, 16); }
    ctx.fillStyle = LABEL; ctx.textAlign = 'right'; ctx.fillText(r * 8 + 1, 20, y);
    for (let c = 0; c < 8; c++) {
      const n = r * 8 + c, v = mv[n], s = f(v), k = heat(1000 + n, s, now), x = 56 + c * 37;
      if (k >= 0) { ctx.fillStyle = HOT[k]; ctx.fillRect(x - 26, y - 1, 28, 14); }
      ctx.fillStyle = k >= 2 ? '#100b00' : v === st.min ? '#7cc4ff' : v === st.max ? '#ff9a7a' : ink;
      ctx.fillText(s, x, y);
      if (v === st.min || v === st.max) ctx.fillRect(x - 25, y + 12, 25, 1);
    }
  }
  ctx.textAlign = 'left'; ctx.fillStyle = '#7cc4ff'; ctx.fillText('低 ' + f(st.min), 3, 226);
  ctx.fillStyle = '#ff9a7a'; ctx.fillText('高 ' + f(st.max), 62, 226);
  ctx.fillStyle = ink; ctx.fillText(`差 ${f(st.max - st.min)}  平均 ${f(st.mean, 1)}  σ ${f(st.std, 2)} mV`, 121, 226);
}

function draw() {
  const now = performance.now(); hot = false;
  if (view) cells(now); else table(now);
  header(view ? 'セル 2/2' : '1/2');
}
canvas.addEventListener('click', () => { view ^= 1; draw(); });
function loop() { draw(); if (hot) requestAnimationFrame(loop); else setTimeout(loop, 200); }
loop();
