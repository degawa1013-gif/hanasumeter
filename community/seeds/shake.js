// Steering shake at ~80 km/h: vibration spectrum from the dashboard + where tyre rotation falls.
// Read-only for a passenger / parked; the big line is a one-glance verdict.
const BG = '#0c1014', INK = '#eef2f4', DIM = '#8f9ba3', LINE = '#2b3640', SPEC = '#7fd1ff', WHL = '#ffb454', PEAK = '#ff6f91';
const FMAX = 30;
function sampleSpec() {          // only for the "demo" picture: labelled as a sample
  const hz = [], mag = []; for (let i = 0; i <= 80; i++) { const f = i * FMAX / 80; hz.push(f); mag.push(0.004 + 0.003 * Math.random() + 0.04 * Math.exp(-((f - 11.2) ** 2) / 0.8) + 0.012 * Math.exp(-((f - 22.4) ** 2) / 1.5)); }
  return { hz, mag, peakHz: 11.2, peakMag: 0.044, wheelHz: 11.3, speed: 80, rate: 100, t: Date.now() };
}
function draw() {
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  let v = shared.vib, demo = false;
  if (!v && car.demo) { v = sampleSpec(); demo = true; }
  ctx.textBaseline = 'alphabetic'; ctx.textAlign = 'left';
  ctx.font = '15px sans-serif'; ctx.fillStyle = DIM; ctx.fillText('ふるえの周波数', 10, 22);
  if (demo) { ctx.textAlign = 'right'; ctx.fillStyle = WHL; ctx.fillText('見本', 310, 22); }
  if (!v) { ctx.textAlign = 'center'; ctx.fillStyle = DIM; ctx.font = '20px sans-serif'; ctx.fillText('計測を始めています', 160, 120); return; }
  const speed = demo ? v.speed : car.speed, moving = speed > 20;
  const wheel = moving ? speed / 3.6 / 1.97 : NaN;
  // big readout
  ctx.textAlign = 'left'; ctx.font = 'bold 54px sans-serif'; ctx.fillStyle = INK;
  const pk = moving ? v.peakHz : NaN;
  ctx.fillText(Number.isFinite(pk) ? pk.toFixed(1) : '--', 10, 76);
  const w = ctx.measureText(Number.isFinite(pk) ? pk.toFixed(1) : '--').width;
  ctx.font = 'bold 20px sans-serif'; ctx.fillStyle = DIM; ctx.fillText('Hz', 14 + w, 76);
  ctx.font = '16px sans-serif'; ctx.textAlign = 'right'; ctx.fillStyle = INK; ctx.fillText(Number.isFinite(speed) ? speed.toFixed(0) + ' km/h' : '-- km/h', 310, 50);
  ctx.fillStyle = WHL; ctx.fillText('タイヤ1回転 ' + (Number.isFinite(wheel) ? wheel.toFixed(1) : '--') + ' Hz', 310, 74);
  // spectrum
  const PX = 10, PW = 300, PY = 90, PH = 90, base = PY + PH;
  const X = f => PX + f / FMAX * PW;
  const n = v.hz.findIndex(h => h > FMAX), m = n < 0 ? v.hz.length : n;
  let mx = 0.02; for (let i = 1; i < m; i++) mx = Math.max(mx, v.mag[i]);
  ctx.fillStyle = '#10171d'; ctx.fillRect(PX, PY, PW, PH);
  ctx.strokeStyle = LINE; ctx.lineWidth = 1; ctx.beginPath();
  for (let f = 0; f <= FMAX; f += 5) { const x = Math.round(X(f)) + .5; ctx.moveTo(x, PY); ctx.lineTo(x, base); }
  ctx.stroke();
  if (Number.isFinite(wheel)) [1, 2].forEach(k => {
    if (wheel * k > FMAX) return; ctx.strokeStyle = WHL; ctx.globalAlpha = k === 1 ? 0.9 : 0.4; ctx.lineWidth = 1.5; ctx.setLineDash([4, 3]);
    ctx.beginPath(); ctx.moveTo(X(wheel * k), PY); ctx.lineTo(X(wheel * k), base); ctx.stroke();
  });
  ctx.setLineDash([]); ctx.globalAlpha = 1;
  ctx.beginPath(); ctx.moveTo(X(v.hz[1]), base);
  for (let i = 1; i < m; i++) ctx.lineTo(X(v.hz[i]), base - Math.min(v.mag[i] / mx, 1) * (PH - 8));
  ctx.lineTo(X(v.hz[m - 1]), base); ctx.closePath();
  ctx.fillStyle = 'rgba(127,209,255,0.28)'; ctx.fill();
  ctx.strokeStyle = SPEC; ctx.lineWidth = 1.6; ctx.beginPath();
  for (let i = 1; i < m; i++) { const x = X(v.hz[i]), y = base - Math.min(v.mag[i] / mx, 1) * (PH - 8); i === 1 ? ctx.moveTo(x, y) : ctx.lineTo(x, y); }
  ctx.stroke();
  if (Number.isFinite(pk) && pk <= FMAX) { ctx.fillStyle = PEAK; ctx.beginPath(); ctx.arc(X(pk), base - Math.min(v.peakMag / mx, 1) * (PH - 8), 4, 0, 7); ctx.fill(); }
  ctx.font = '12px sans-serif'; ctx.fillStyle = DIM; ctx.textAlign = 'center';
  for (let f = 0; f <= FMAX; f += 5) ctx.fillText(String(f), X(f), base + 14);
  ctx.textAlign = 'right'; ctx.fillText('Hz', 310, base + 28);
  // verdict
  let msg = '20 km/h 以上で測ります', col = DIM;
  if (Number.isFinite(pk)) {
    const r = pk / wheel;
    if (Math.abs(r - 1) < 0.1) { msg = 'タイヤの回転と一致：バランス疑い'; col = WHL; }
    else if (Math.abs(r - 2) < 0.15) { msg = 'タイヤ2回転分：ゆがみ・摩耗'; col = WHL; }
    else { msg = 'タイヤの回転とは別のふるえ'; col = INK; }
  }
  ctx.textAlign = 'left'; ctx.font = 'bold 15px sans-serif'; ctx.fillStyle = col; ctx.fillText(msg, 10, 228);
}

// ===== hana.program: vib =====
// 本体の揺れを 1 秒に 2 回、細かさ（周波数）に分ける。20 km/h より速いときだけ
setInterval(() => {
  if (car.demo) return;                                             // 見本の車は揺れない。画面が見本の形を出す
  const m = device.motion(512); if (m.z.length < 256 || !(car.speed > 20)) return;
  const f = sci.fft(m.z, m.hz), old = shared.vib, mag = old && old.mag.length === f.mag.length ? Array.from(f.mag, (v, i) => old.mag[i] * .8 + v * .2) : Array.from(f.mag);
  let k = 0; f.hz.forEach((hz, i) => { if (hz > 4 && hz < 30 && (!k || mag[i] > mag[k])) k = i; });
  shared.vib = { hz: Array.from(f.hz), mag, peakHz: f.hz[k], peakMag: mag[k], speed: car.speed, rate: m.hz, t: Date.now() };
}, 500);
