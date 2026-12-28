// 暖房のレシート: 暖房に払った「距離」と「お金」を、熱で印字したレシートにする。
// 日ごとの電気（kWh。h: 暖房、u: 全部）は、いっしょに入っている裏のプログラム heat が足していく。
// これまでの分は、Muse が記録（CSV）から足して渡せる: hana.data {"heat": {"2026-01-20": {"h": 1.2, "u": 8.0}, ...}}
const ago = n => { const d = new Date(Date.now() - n * 86400e3); return `${d.getFullYear()}-${d.getMonth() + 1}-${d.getDate()}`; };
const PAST = car.demo ? { [ago(2)]: { h: 1.4, u: 8.2 }, [ago(1)]: { h: 2.7, u: 10.9 }, [ago(0)]: { h: 0.8, u: 4.4 } } : data.heat ?? {};        // 見本では、作った数字
const KM = 6;                                                       // 暖房なしの電費のめやす km/kWh。自分の車の値に直す
const YEN = 31 / 0.9;                                               // 家の電気 31円/kWh、充電の目減り1割
const F = '"DotGothic16"', INK = '#2a2622';

function week() {
  const all = { ...PAST };
  for (const [k, v] of Object.entries(shared.heat ?? {})) all[k] = { h: (PAST[k]?.h ?? 0) + v.h, u: (PAST[k]?.u ?? 0) + v.u };
  const from = Date.now() - 7 * 86400e3;
  return Object.entries(all).map(([k, v]) => { const [y, m, d] = k.split('-').map(Number); return { t: +new Date(y, m - 1, d), name: `${m}/${d}`, ...v }; })
    .filter(x => x.t > from).sort((a, b) => a.t - b.t);
}
function tripHeat() {                                               // この走行の暖房 kWh
  const m = car.trip.minutes; if (!(m > 0)) return 0;
  const h = car.history('heater', m * 60, 160); let e = 0;
  for (let i = 1; i < h.length; i++) if (isFinite(h[i].v + h[i - 1].v)) e += (h[i].v + h[i - 1].v) / 2 * (h[i].t - h[i - 1].t) / 3600;
  return e;
}
const L = 12, R = 308;
function paper(night) {
  ctx.fillStyle = night ? '#0d0a08' : '#7d4a2c'; ctx.fillRect(0, 0, 320, 240);
  ctx.fillStyle = night ? '#b9a88c' : '#fbf8ef';
  ctx.beginPath(); ctx.moveTo(L, 0); ctx.lineTo(R, 0); ctx.lineTo(R, 230);
  for (let x = R, i = 0; x > L; x -= 8, i++) ctx.lineTo(x - 8, i % 2 ? 230 : 237);
  ctx.closePath(); ctx.fill();
}
const put = (s, x, y, size, align = 'left', color = INK) => { ctx.font = `${size}px ${F}`; ctx.fillStyle = color; ctx.textAlign = align; ctx.textBaseline = 'alphabetic'; ctx.fillText(s, x, y); return ctx.measureText(s).width; };
const rule = y => { ctx.fillStyle = INK; for (let x = L + 12; x < R - 12; x += 8) ctx.fillRect(x, y, 5, 1.5); };
const km = h => { const v = h * KM; return v < 0.05 ? '0' : '−' + (v < 10 ? v.toFixed(1) : Math.round(v)); };
const yen = h => Math.round(h * YEN).toLocaleString();
function pair(h, y, size) {                                         // 左に距離、右にお金
  const a = put(km(h), L + 12, y, size); put('km', L + 16 + a, y, 24);
  const u = put('円', R - 12, y, 24, 'right'); put(yen(h), R - 16 - u, y, size, 'right');
}
function draw() {
  const hr = new Date().getHours(), night = hr >= 17 || hr < 6;
  paper(night);
  const w = week(), sum = w.reduce((a, x) => a + x.h, 0), used = w.reduce((a, x) => a + x.u, 0);
  if (car.driving) {
    const h = tripHeat();
    put('この走行の暖房', L + 12, 40, 26);
    if (h * KM < 0.05 && Number.isNaN(car.heater)) { put('--円', 160, 116, 56, 'center'); put('電力が 読めていません', 160, 152, 24, 'center'); }        // 読めないのと、使っていないのは、ちがう
    else if (h * KM < 0.05) { put('まだ 0円', 160, 116, 56, 'center'); put('暖房は動いていません', 160, 152, 24, 'center'); }
    else { pair(h, 122, 64); put(car.heater > 0.05 ? `いま ${car.heater.toFixed(1)}kW` : 'いまは止まってる', 160, 160, 26, 'center'); }
    rule(178);
    put(`${w.length}日で`, L + 12, 212, 24); put(`${km(sum)}km  ${yen(sum)}円`, R - 12, 212, 26, 'right');
    return;
  }
  if (!w.length) { put('暖房のレシート', L + 12, 30, 24); put('走った日から、ここに並びます', 160, 130, 20, 'center'); return; }
  put('暖房のレシート', L + 12, 30, 24); put(`${w.length}日ぶん`, R - 12, 30, 18, 'right');
  rule(40);
  w.slice(-3).forEach((x, i) => {
    const y = 62 + i * 22;
    put(x.name, L + 12, y, 18); put(x.h.toFixed(1) + 'kWh', 142, y, 18, 'right'); put(km(x.h) + 'km', 222, y, 18, 'right'); put(yen(x.h) + '円', R - 12, y, 18, 'right');
  });
  rule(118);
  put('合計', L + 12, 136, 18);
  pair(sum, 188, 60);
  put(`使った電気の ${used > 0 ? Math.round(sum / used * 100) : 0}% が暖房`, 160, 218, 18, 'center');
}

// ===== hana.program: heat =====
// 暖房と全部の電気を、日ごとに足していく（kWh）。8 日より前は忘れる
const days = JSON.parse(localStorage.getItem('heat') ?? '{}');
let at = 0, saved = 0;
function update() {
  const now = Date.now(), hours = (now - at) / 3600e3; at = now;
  if (!car.live || hours > 20 / 3600) return;                       // 車が切れていた間は足さない
  const d = new Date(), k = `${d.getFullYear()}-${d.getMonth() + 1}-${d.getDate()}`, t = days[k] ??= { h: 0, u: 0 };
  if (car.heater > 0) t.h += car.heater * hours;
  if (car.power > 0) t.u += car.power * hours;
  if (now - saved > 60e3) {
    saved = now;
    for (const q in days) { const [y, m, n] = q.split('-').map(Number); if (now - new Date(y, m - 1, n) > 9 * 86400e3) delete days[q]; }
    localStorage.setItem('heat', JSON.stringify(days));
  }
  shared.heat = days;
}
