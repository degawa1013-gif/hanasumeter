// エンジン音: 60 年代の英国車のタコメーター。赤いボタンで始動、鳴っている間は画面のどこを触っても即停止。
// 出力（踏み込み）と加速度で回転が上がり、車速で 5 段の変速をまねる。はじめは必ず無音。
car.refresh = 0.5;
const CX = 118, CY = 120, R = 108, TOP = [24, 44, 68, 98, 150];           // 各ギアの受け持ち速度
let v = null, rpm = 0, load = 0, gear = 0, t0 = 0, last = 0, running = false, z0 = 0, zn = 0, wasOff = false, bump = 0;

// --- 木目のパネルとメーター（昼と夜で一度ずつ） ---
const panel = new OffscreenCanvas(320, 240), P = panel.getContext('2d');
let painted = null;
const ang = r => (Math.PI * (0.75 + 1.5 * r / 8000));                       // 0 rpm が左下、8000 が右下
function paint(night) {
  const g = P.createLinearGradient(0, 0, 320, 240);
  if (night) { g.addColorStop(0, '#2c160a'); g.addColorStop(0.5, '#3a1e0e'); g.addColorStop(1, '#1c0d06'); }
  else { g.addColorStop(0, '#7b4321'); g.addColorStop(0.5, '#935429'); g.addColorStop(1, '#5a2e14'); }
  P.fillStyle = g; P.fillRect(0, 0, 320, 240);
  for (let i = 0; i < 46; i++) {                                               // 木目
    const y = i * 5.6 - 8, a = 5 + (i * 7 % 9), s = i * 1.7;
    P.strokeStyle = i % 4 ? `rgba(30,12,4,${night ? 0.35 : 0.26})` : `rgba(255,190,120,${night ? 0.07 : 0.16})`; P.lineWidth = i % 3 ? 1 : 2.2;
    P.beginPath(); P.moveTo(0, y); P.bezierCurveTo(90, y + a * Math.sin(s), 190, y - a * Math.cos(s * 0.7), 320, y + a * Math.sin(s * 0.5)); P.stroke();
  }
  const ring = P.createLinearGradient(CX - R, CY - R, CX + R, CY + R);
  ring.addColorStop(0, night ? '#a8a294' : '#fffdf5'); ring.addColorStop(0.35, '#6d6a64'); ring.addColorStop(0.55, night ? '#8d887c' : '#e6e2d8'); ring.addColorStop(1, '#3a3835');
  P.fillStyle = 'rgba(0,0,0,0.45)'; P.beginPath(); P.arc(CX + 3, CY + 4, R + 7, 0, 7); P.fill();
  P.fillStyle = ring; P.beginPath(); P.arc(CX, CY, R + 6, 0, 7); P.fill();
  const face = P.createRadialGradient(CX, CY, 20, CX, CY, R);
  face.addColorStop(0, night ? '#2a1f12' : '#26262a'); face.addColorStop(1, '#0b0b0d');
  P.fillStyle = face; P.beginPath(); P.arc(CX, CY, R - 2, 0, 7); P.fill();
  const cream = night ? '#ffcf87' : '#f6ecd2';
  P.strokeStyle = '#d5301c'; P.lineWidth = 9; P.beginPath(); P.arc(CX, CY, R - 11, ang(6500), ang(8000)); P.stroke();   // レッドゾーン
  for (let i = 0; i <= 40; i++) {
    const a = ang(i * 200), big = i % 5 === 0; P.strokeStyle = cream; P.lineWidth = big ? 3.5 : 1.3;
    P.beginPath(); P.moveTo(CX + Math.cos(a) * (R - 7), CY + Math.sin(a) * (R - 7)); P.lineTo(CX + Math.cos(a) * (R - (big ? 22 : 15)), CY + Math.sin(a) * (R - (big ? 22 : 15))); P.stroke();
  }
  P.fillStyle = cream; P.textAlign = 'center'; P.textBaseline = 'middle'; P.font = '600 27px "Barlow Condensed"';
  for (let i = 0; i <= 8; i++) { const a = ang(i * 1000); P.fillText(i, CX + Math.cos(a) * (R - 38), CY + Math.sin(a) * (R - 38)); }
  P.font = 'italic 19px Lora'; P.fillText('Hana', CX, CY - 34);
  P.font = '500 15px "Barlow Condensed"'; P.fillText('×1000 r/min', CX, CY + 40);
}

function button(on) {
  const x = 276, y = 84, g = ctx.createRadialGradient(x - 10, y - 12, 4, x, y, 36);
  ctx.fillStyle = '#d9d5ca'; ctx.beginPath(); ctx.arc(x, y, 39, 0, 7); ctx.fill(); ctx.fillStyle = '#4b4843'; ctx.beginPath(); ctx.arc(x, y, 36, 0, 7); ctx.fill();
  if (on) { g.addColorStop(0, '#6a6a70'); g.addColorStop(1, '#1b1b1f'); } else { g.addColorStop(0, '#ff8a6c'); g.addColorStop(0.5, '#d92d16'); g.addColorStop(1, '#8c1408'); }
  ctx.fillStyle = g; ctx.beginPath(); ctx.arc(x, y, 34, 0, 7); ctx.fill();
  ctx.fillStyle = '#ffffff'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle'; ctx.font = '700 26px "Barlow Condensed"'; ctx.fillText(on ? 'STOP' : 'START', x, y);
  ctx.font = 'bold 18px sans-serif'; ctx.fillStyle = '#fff3da';
  (on ? ['どこでも', 'タップで', 'すぐ止まる'] : ['音は', '切れて', 'います']).forEach((s, i) => ctx.fillText(s, x, 150 + i * 24, 86));
}

// --- 音 ---
function start() { v = [['sawtooth', 60], ['square', 30], ['sawtooth', 121], ['noise', 900]].map(([type, hz]) => hana.sound({ type, hz, volume: 0 })); t0 = performance.now(); rpm = 0; load = 0; gear = 0; bump = 0; }
function stop() { if (v) v.forEach(s => { s.volume = 0; s.stop(); }); v = null; }
function engine(now, dt) {
  const speed = car.speed || 0, a = device.accel;
  if (a && car.speed === 0 && zn < 400) { zn++; z0 += (a.z - z0) / zn; }                       // 止まっている間に傾きを覚える
  const push = a && zn > 20 ? Math.max(0, (z0 - a.z) / 0.28) : 0;                                // 加速は −z。車の値より早く分かる
  const want = Math.min(1, Math.max((car.power || 0) / 55, speed > 0 ? push * 0.9 : 0));
  load += (want - load) * Math.min(1, dt * (want > load ? 7 : 3));
  while (gear < 4 && speed > TOP[gear] * (0.72 + 0.28 * load)) { gear++; bump = 1; }
  while (gear > 0 && speed < TOP[gear - 1] * (0.55 + 0.28 * load)) gear--;
  const sec = (now - t0) / 1000;
  let target = Math.max(850, speed / TOP[gear] * 5200) + load * 1700;
  if (sec < 0.7) target = 260; else if (sec < 1.05) target = 2600;                              // キュルル、ブォン
  rpm += (Math.min(7400, target) - rpm) * Math.min(1, dt * (sec < 1.05 ? 14 : 5));
  bump = Math.max(0, bump - dt * 4);
  const s = now / 1000, idle = Math.max(0, 1 - rpm / 2500), wob = 1 + idle * (0.03 * Math.sin(s * 23) + 0.02 * Math.sin(s * 37.7));
  const crank = sec < 0.7 ? 0.45 + 0.55 * Math.max(0, Math.sin(s * 50)) : 1, f = Math.max(26, rpm / 60 * 4 * wob), k = crank * (1 - bump * 0.6);
  v[0].hz = f; v[1].hz = f / 2; v[2].hz = f * 2.015; v[3].hz = 500 + rpm / 4;
  v[0].volume = k * (0.12 + 0.16 * load); v[1].volume = k * (0.09 + 0.08 * load); v[2].volume = k * (0.05 + 0.12 * load); v[3].volume = k * (0.015 + 0.06 * load);
}

function paintAll() {
  const h = new Date().getHours(), night = h >= 18 || h < 6;
  if (painted !== night) { paint(night); painted = night; }
  ctx.drawImage(panel, 0, 0);
  if (v) {                                                                    // ギアの窓
    ctx.fillStyle = '#050505'; ctx.beginPath(); ctx.roundRect(CX - 15, CY + 52, 30, 32, 4); ctx.fill();
    ctx.fillStyle = '#ffb347'; ctx.font = '700 28px "Barlow Condensed"'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle'; ctx.fillText(gear + 1, CX, CY + 69);
  }
  const a = ang(rpm), c = Math.cos(a), s = Math.sin(a);
  ctx.fillStyle = '#ff4a1c'; ctx.beginPath(); ctx.moveTo(CX + c * (R - 16), CY + s * (R - 16)); ctx.lineTo(CX - s * 5 - c * 18, CY + c * 5 - s * 18); ctx.lineTo(CX + s * 5 - c * 18, CY - c * 5 - s * 18); ctx.closePath(); ctx.fill();
  ctx.fillStyle = '#17171a'; ctx.beginPath(); ctx.arc(CX, CY, 13, 0, 7); ctx.fill(); ctx.strokeStyle = '#8f8b82'; ctx.lineWidth = 2; ctx.stroke();
  button(!!v);
}
function tick() {
  const now = performance.now(), dt = Math.min(0.1, (now - last) / 1000 || 0.05); last = now;
  const off = car.state === 'off'; if (off && !wasOff) stop(); wasOff = off;   // 車を切ったらエンジンも切れる
  if (v) engine(now, dt); else rpm += (0 - rpm) * Math.min(1, dt * 6);
  paintAll();
  if (v || rpm > 20) requestAnimationFrame(tick); else { rpm = 0; running = false; }
}
function go() { if (!running) { running = true; last = performance.now(); requestAnimationFrame(tick); } }
canvas.addEventListener('pointerdown', () => { if (v) stop(); else start(); go(); });
canvas.addEventListener('click', () => {});
function draw() { if (!running) paintAll(); }
