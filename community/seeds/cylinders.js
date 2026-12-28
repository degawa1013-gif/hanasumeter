// エンジンのなか: 4 つの筒が「すう・ぎゅっ・ドン・はく」を順番にまわす。子どもの図鑑のように、断面で。
// 動くのは車が停まっているときだけ（本物は速すぎて見えないので、うんとゆっくり）。走っている間は、4 つの場面が 1 枚の絵になって止まっている。
// 本物の値でできているもの: 1 秒に何回まわるか、水のあたたかさ（青いほど冷たい）、火の大きさ（エンジンのがんばり）。4 気筒でない車でも、しくみは同じ
const ja = car.info.language === 'ja', INK = '#1d2b4f', GAP = 61, LEFT = 25, HEAD = 53, STROKE = 40, CRANK = 166, R = STROKE / 2, ROD = 62;
const FIRE = [0, 180, 540, 360];                              // 点火の順は 1-3-4-2。どの筒も、2 まわり（720 度）で 1 回ドンという
const SAY = ja ? ['すう', 'ぎゅっ', 'ドン！', 'はく'] : ['in', 'squash', 'BANG!', 'out'], SNORE = ja ? ['ぐう', 'すう', 'ぐう', 'すう'] : ['zzz', 'zz', 'zzz', 'zz'];
const DAY = { bg: '#bfe7da', card: '#fff8e6', ink: INK, metal: '#d5dbe6', metal2: '#aeb8ca', piston: '#f2f4f8', crank: '#7c8aa8', dim: '#4d6480' };
const NIGHT = { bg: '#0d1524', card: '#1b2740', ink: '#070b14', metal: '#5a6782', metal2: '#3d4a66', piston: '#8793ab', crank: '#4a5875', dim: '#9db0cc' };
let C = DAY, turn = 205, flame = 0.4, last = 0;
const val = n => car.has(n) ? car.get(n) : NaN, mix = (a, b, k) => { const p = parseInt(a.slice(1), 16), q = parseInt(b.slice(1), 16), f = s => Math.round((p >> s & 255) + ((q >> s & 255) - (p >> s & 255)) * k); return `rgb(${f(16)},${f(8)},${f(0)})`; };
const outline = (w = 2.4) => { ctx.strokeStyle = C.ink; ctx.lineWidth = w; ctx.lineJoin = 'round'; ctx.lineCap = 'round'; ctx.stroke(); };

function cylinder(i, deg, water, power, alive) {
  const x = LEFT + i * GAP + 10, a = (deg + FIRE[i]) % 720, stage = Math.floor(a / 180), k = a % 180 / 180, th = a * Math.PI / 180;      // 0 度: いちばん上
  const pinX = x + R * Math.sin(th), pinY = CRANK - R * Math.cos(th), top = HEAD + 12 + (CRANK - R - ROD) - (HEAD + 12), y = pinY - Math.sqrt(ROD * ROD - (pinX - x) ** 2) - 8, w = 40;
  // 水の通り道と筒
  ctx.fillStyle = C.metal2; ctx.beginPath(); ctx.roundRect(x - w / 2 - 9, HEAD - 14, w + 18, 88, 7); ctx.fill(); outline(); ctx.fillStyle = water; ctx.beginPath(); ctx.roundRect(x - w / 2 - 6, HEAD + 8, 5.5, 60, 2.5); ctx.roundRect(x + w / 2 + 0.5, HEAD + 8, 5.5, 60, 2.5); ctx.fill();
  ctx.fillStyle = C.card; ctx.fillRect(x - w / 2, HEAD, w, 73);
  // ガスの色: 吸った空気、つぶされた空気、火、けむり
  const gas = alive ? [['#8fd3ff', 0.35 + 0.35 * k], ['#6a7df0', 0.4 + 0.5 * k], [mix('#ff5a1f', '#ffc53a', k), 1 - 0.35 * k], ['#9a8f8a', 0.65 - 0.25 * k]][stage] : ['#8fd3ff', 0.18]; ctx.save(); ctx.beginPath(); ctx.rect(x - w / 2, HEAD, w, Math.max(0, y - HEAD)); ctx.clip(); ctx.globalAlpha = gas[1]; ctx.fillStyle = gas[0]; ctx.fillRect(x - w / 2, HEAD, w, 90); ctx.globalAlpha = 1;
  if (stage === 2 && alive) { const f = (10 + 26 * power) * (1 - 0.45 * k), cy = HEAD + 2 + (y - HEAD) * 0.35; ctx.fillStyle = '#fff3b0'; ctx.beginPath(); for (let j = 0; j < 20; j++) { const q = j / 20 * Math.PI * 2, r = j % 2 ? f * 0.5 : f * (0.92 + 0.16 * (j % 3)); ctx.lineTo(x + r * Math.cos(q), cy + r * 0.8 * Math.sin(q)); } ctx.fill(); }
  else if (alive) for (let j = 0; j < 7; j++) { const u = (j * 0.37 + 0.13) % 1, v = (j * 0.61 + 0.2) % 1; ctx.fillStyle = stage === 3 ? '#5f5652' : '#2f6fd0'; ctx.beginPath(); ctx.arc(x - w / 2 + 5 + u * (w - 10), HEAD + 6 + v * Math.max(4, y - HEAD - 12), stage === 3 ? 2.6 : 1.8, 0, 7); ctx.fill(); }
  ctx.restore();
  // つなぎ棒、クランク、ピストン
  ctx.fillStyle = C.crank; ctx.beginPath(); ctx.arc(x, CRANK, R + 7, 0, 7); ctx.fill(); outline(2); ctx.fillStyle = C.metal; ctx.beginPath(); ctx.arc(x - Math.sin(th) * 9, CRANK + Math.cos(th) * 9, 13, 0, 7); ctx.fill();
  ctx.strokeStyle = C.ink; ctx.lineWidth = 11; ctx.beginPath(); ctx.moveTo(x, y + 9); ctx.lineTo(pinX, pinY); ctx.stroke(); ctx.strokeStyle = C.metal; ctx.lineWidth = 6.5; ctx.stroke(); ctx.fillStyle = C.piston; ctx.beginPath(); ctx.arc(pinX, pinY, 6, 0, 7); ctx.fill(); outline(2);
  ctx.fillStyle = C.piston; ctx.beginPath(); ctx.roundRect(x - w / 2 + 1, y, w - 2, 24, 3); ctx.fill(); outline(2.2); ctx.lineWidth = 1.6; ctx.beginPath(); ctx.moveTo(x - w / 2 + 2, y + 5.5); ctx.lineTo(x + w / 2 - 2, y + 5.5); ctx.moveTo(x - w / 2 + 2, y + 9.5); ctx.lineTo(x + w / 2 - 2, y + 9.5); ctx.stroke();
  // 弁とプラグ
  for (const [s, open, c] of [[-1, stage === 0, '#3f9be0'], [1, stage === 3, '#d9685a']]) { const d = open ? 7 * Math.sin(k * Math.PI) : 0, vx = x + s * 11; ctx.strokeStyle = C.ink; ctx.lineWidth = 2.6; ctx.beginPath(); ctx.moveTo(vx, HEAD - 18); ctx.lineTo(vx, HEAD + d); ctx.stroke(); ctx.fillStyle = c; ctx.beginPath(); ctx.moveTo(vx - 7, HEAD + 2 + d); ctx.lineTo(vx + 7, HEAD + 2 + d); ctx.lineTo(vx + 2, HEAD - 3 + d); ctx.lineTo(vx - 2, HEAD - 3 + d); ctx.closePath(); ctx.fill(); outline(1.6); }
  ctx.fillStyle = C.card; ctx.beginPath(); ctx.roundRect(x - 3, HEAD - 20, 6, 18, 2); ctx.fill(); outline(1.6); if (stage === 2 && k < 0.2 && alive) { ctx.fillStyle = '#ffe14d'; ctx.beginPath(); ctx.arc(x, HEAD + 3, 5, 0, 7); ctx.fill(); }
  // 何をしているところか
  ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic'; const bang = alive && stage === 2; ctx.font = `900 ${ja ? bang ? 21 : 18 : bang ? 19 : 15}px "Zen Maru Gothic"`; ctx.fillStyle = bang ? C === DAY ? '#d6301a' : '#ff8a5c' : C === DAY ? INK : '#dbe6f7'; ctx.fillText((alive ? SAY : SNORE)[alive ? stage : i], x, 24);
}
function draw() {
  const now = performance.now(), dt = Math.min(0.1, (now - last) / 1000); last = now; const h = new Date().getHours(); C = h >= 18 || h < 6 ? NIGHT : DAY;
  const r = car.rpm, none = car.info.kind === 'electric', on = r > 100 && !none, still = !(car.speed > 0), w = val('coolantTemp'), load = val('engineLoad'); if (on && still) turn = (turn + dt * r * 6 / 30) % 720;              // 30 分の 1 の速さ
  flame += ((Number.isNaN(load) ? 0.4 : Math.min(1, load / 90)) - flame) * Math.min(1, dt * 4); const water = Number.isNaN(w) ? C.metal : w < 45 ? mix('#2f86ff', '#8accff', Math.max(0, w) / 45) : w < 68 ? mix('#8accff', '#ffdf7e', (w - 45) / 23) : mix('#ffdf7e', '#ff7043', Math.min(1, (w - 68) / 18));      // 青、黄、橙
  ctx.fillStyle = C.bg; ctx.fillRect(0, 0, 320, 240); ctx.fillStyle = C.ink; ctx.fillRect(12, CRANK - 4, 296, 8); ctx.fillStyle = C.metal; ctx.fillRect(12, CRANK - 2, 296, 4);
  for (let i = 0; i < 4; i++) cylinder(i, turn, water, flame, on);
  // はずみ車と、水のあたたかさ
  const x = 288, a = turn * Math.PI / 180, ink = C === DAY ? INK : '#e9f0fb', red = C === DAY ? '#d6301a' : '#ff9a6e'; ctx.fillStyle = C.crank; ctx.beginPath(); ctx.arc(x, CRANK, 25, 0, 7); ctx.fill(); outline(); ctx.fillStyle = C.bg; for (let j = 0; j < 3; j++) { ctx.beginPath(); ctx.arc(x + 13 * Math.cos(a + j * 2.094), CRANK + 13 * Math.sin(a + j * 2.094), 5, 0, 7); ctx.fill(); }
  ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic';
  if (!Number.isNaN(w)) { ctx.fillStyle = water; ctx.beginPath(); ctx.moveTo(x - 4, 44); ctx.bezierCurveTo(x + 4, 57, x + 13, 65, x + 13, 77); ctx.arc(x - 4, 77, 17, 0, Math.PI); ctx.bezierCurveTo(x - 21, 65, x - 12, 57, x - 4, 44); ctx.fill(); outline(); ctx.fillStyle = 'rgba(255,255,255,0.75)'; ctx.beginPath(); ctx.ellipse(x - 11, 79, 3, 6, 0.3, 0, 7); ctx.fill(); ctx.fillStyle = ink; ctx.font = '900 22px "Zen Maru Gothic"'; ctx.fillText((car.info.units.temperature === 'F' ? w * 1.8 + 32 : w).toFixed(0) + '°', x - 1, 119, 58); }
  // 下の帯: 子どもに分かる数字
  ctx.fillStyle = C.card; ctx.beginPath(); ctx.roundRect(8, 198, 304, 38, 10); ctx.fill(); outline(); ctx.fillStyle = ink;
  const say = none ? ja ? 'この車に エンジンは ないよ' : 'this car has no engine' : !car.live ? ja ? 'エンジンは おやすみ' : 'the engine is asleep' : !car.has('rpm') ? ja ? 'まわる数は ないしょ だって' : 'it keeps its turns a secret' : Number.isNaN(r) ? ja ? 'かぞえているところ' : 'counting …' : !on ? ja ? 'いまは とまってる' : 'it has stopped' : null; ctx.font = '900 22px "Zen Maru Gothic"'; if (say) { ctx.fillText(say, 160, 225); return; }
  const n = String(Math.round(r / 60)); ctx.textAlign = 'left'; ctx.fillText(ja ? '1びょうに' : 'every second', 20, 225); ctx.textAlign = 'right'; ctx.fillText(ja ? 'かい まわる' : 'turns', 301, 225); ctx.font = '900 40px "Zen Maru Gothic"'; ctx.textAlign = 'center'; ctx.fillStyle = red; ctx.fillText(n, ja ? 150 : 198, 232);
}
requestAnimationFrame(function loop() { if (!(car.speed > 0)) draw(); requestAnimationFrame(loop); });
