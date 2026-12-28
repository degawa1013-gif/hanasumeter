// エコ運転でごはんがもらえる、小さな犬のペット。おなかと点数は、いっしょに入っている裏のプログラム pet が数える。
// 走っている間は、おとなしく座っている（動くと、つい見てしまう）。停まると、しっぽをふる。
const NAME = 'こいぬ';
const BG = '#0d1412', FUR = '#e8a25c', FUR_D = '#b9733a', CREAM = '#fff1dc', INK = '#2a1a10', FG = '#f4f1e8', DIM = '#8fa39b', GREEN = '#7fd6a0';
let tapAt = 0, bark = false;

const pet = () => shared.pet || { hunger: 80, meals: 0, score: 0, mood: 'happy', eaten: 0 };
const phrase = p => ({
  eat: 'もぐもぐ', hungry: 'おなかすいた', sad: 'ごはんがほしいよ', happy: car.driving ? 'いい運転だね' : 'おでかけ まだ？',
}[p.mood] || '');

function dog(cx, cy, t, p) {
  const bob = Math.sin(t * 2.2) * 1.6;
  const wag = Math.sin(t * 9) * 9;
  const mood = p.mood;
  // しっぽ
  ctx.strokeStyle = FUR_D; ctx.lineWidth = 9; ctx.lineCap = 'round';
  ctx.beginPath(); ctx.moveTo(cx + 40, cy + 4 + bob);
  ctx.quadraticCurveTo(cx + 68, cy - 12 + bob + wag * 0.3, cx + 66 + wag * 0.4, cy - 30 + bob);
  ctx.stroke();
  // 足
  ctx.fillStyle = FUR_D;
  for (const dx of [-26, -10, 12, 28]) {
    ctx.beginPath(); ctx.roundRect(cx + dx, cy + 34 + bob, 11, 20, 5); ctx.fill();
  }
  // 胴体
  ctx.fillStyle = FUR;
  ctx.beginPath(); ctx.ellipse(cx, cy + 16 + bob, 42, 26 + bob * 0.3, 0, 0, Math.PI * 2); ctx.fill();
  ctx.fillStyle = CREAM;
  ctx.beginPath(); ctx.ellipse(cx + 6, cy + 24 + bob, 22, 12, 0, 0, Math.PI * 2); ctx.fill();
  // 耳（後ろ）
  ctx.fillStyle = FUR_D;
  ctx.beginPath(); ctx.moveTo(cx - 36, cy - 30); ctx.lineTo(cx - 40, cy - 60); ctx.lineTo(cx - 18, cy - 42); ctx.closePath(); ctx.fill();
  // 頭
  ctx.fillStyle = FUR;
  ctx.beginPath(); ctx.arc(cx - 18, cy - 20 + bob, 30, 0, Math.PI * 2); ctx.fill();
  // 耳（手前）
  ctx.fillStyle = FUR_D;
  ctx.beginPath(); ctx.moveTo(cx - 2, cy - 36 + bob); ctx.lineTo(cx + 2, cy - 62 + bob); ctx.lineTo(cx - 16, cy - 46 + bob); ctx.closePath(); ctx.fill();
  // 鼻先
  ctx.fillStyle = CREAM;
  ctx.beginPath(); ctx.ellipse(cx - 34, cy - 10 + bob, 15, 11, 0, 0, Math.PI * 2); ctx.fill();
  // 目
  ctx.fillStyle = INK;
  if (mood === 'happy' || mood === 'eat') {
    ctx.strokeStyle = INK; ctx.lineWidth = 2.5;
    for (const ex of [-28, -10]) { ctx.beginPath(); ctx.arc(cx + ex, cy - 24 + bob, 4, Math.PI * 1.1, Math.PI * 1.9); ctx.stroke(); }
  } else {
    for (const ex of [-28, -10]) { ctx.beginPath(); ctx.arc(cx + ex, cy - 24 + bob, mood === 'sad' ? 3 : 3.8, 0, 7); ctx.fill(); }
  }
  // 鼻
  ctx.beginPath(); ctx.ellipse(cx - 40, cy - 14 + bob, 4.5, 3.5, 0, 0, 7); ctx.fill();
  // 口
  ctx.strokeStyle = INK; ctx.lineWidth = 1.8;
  ctx.beginPath();
  if (mood === 'eat') ctx.arc(cx - 32, cy - 3 + bob, 5, 0, Math.PI);      // もぐもぐ
  else if (mood === 'sad') ctx.arc(cx - 32, cy + 2 + bob, 5, Math.PI, 0);  // しょんぼり
  else { ctx.moveTo(cx - 40, cy - 2 + bob); ctx.quadraticCurveTo(cx - 34, cy + 4 + bob, cx - 26, cy - 1 + bob); }
  ctx.stroke();
  // 舌（食べているとき）
  if (mood === 'eat') { ctx.fillStyle = '#ff8a9a'; ctx.beginPath(); ctx.arc(cx - 28, cy + 2 + bob, 3, 0, Math.PI); ctx.fill(); }
  // ほっぺ
  ctx.fillStyle = 'rgba(255,120,120,0.35)';
  ctx.beginPath(); ctx.ellipse(cx - 20, cy - 8 + bob, 4, 2.6, 0, 0, 7); ctx.fill();
}

function bowl(x, y) {
  ctx.fillStyle = '#7d8a85';
  ctx.beginPath(); ctx.ellipse(x, y, 10, 4, 0, 0, Math.PI * 2); ctx.fill();
  ctx.beginPath(); ctx.moveTo(x - 10, y); ctx.quadraticCurveTo(x, y + 9, x + 10, y); ctx.fill();
}

function draw() {
  const p = pet();
  const now = Date.now(), t = moving() ? 0 : now / 1000;
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  ctx.textBaseline = 'middle';
  // 上：名前と、ごはんの数
  ctx.textAlign = 'left'; ctx.fillStyle = FG; ctx.font = 'bold 17px sans-serif';
  ctx.fillText(NAME, 14, 22);
  ctx.textAlign = 'right'; ctx.fillStyle = DIM; ctx.font = '15px sans-serif';
  ctx.fillText('ごはん', 262, 22);
  bowl(278, 24);
  ctx.fillStyle = GREEN; ctx.font = 'bold 17px sans-serif'; ctx.textAlign = 'left';
  ctx.fillText('×' + p.meals, 288, 22);

  // 犬（ふわっと上下に揺れる）
  dog(152, 116, t, p);
  if (now - tapAt < 1600) {
    ctx.fillStyle = FG; ctx.textAlign = 'center'; ctx.font = 'bold 18px sans-serif';
    ctx.fillText('ワン！', 262, 72);
  }
  const say = phrase(p);
  if (say) {
    ctx.fillStyle = 'rgba(244,241,232,0.9)'; ctx.font = '14px sans-serif'; ctx.textAlign = 'center';
    ctx.fillText(say, 152, 44);
  }

  // 下：おなか（満腹の度合い）とエコ（次のごはんまで）
  const bx = 84, bw = 220;
  ctx.textAlign = 'left'; ctx.font = '13px sans-serif'; ctx.fillStyle = DIM;
  ctx.fillText('おなか', 14, 196);
  ctx.fillStyle = '#22302b'; ctx.beginPath(); ctx.roundRect(bx, 190, bw, 12, 6); ctx.fill();
  ctx.fillStyle = FUR; ctx.beginPath(); ctx.roundRect(bx, 190, bw * Math.max(0, Math.min(1, p.hunger / 100)), 12, 6); ctx.fill();

  ctx.fillStyle = DIM; ctx.fillText('エコ運転', 14, 218);
  ctx.fillStyle = '#22302b'; ctx.beginPath(); ctx.roundRect(bx, 212, bw, 12, 6); ctx.fill();
  ctx.fillStyle = GREEN; ctx.beginPath(); ctx.roundRect(bx, 212, bw * Math.max(0, Math.min(1, p.score / 150)), 12, 6); ctx.fill();
}

const moving = () => car.driving && car.speed > 0;
function loop() { if (!moving()) draw(); requestAnimationFrame(loop); }       // 走っている間は、読み値が来たときの draw() だけ

canvas.addEventListener('click', () => { if (!moving()) tapAt = Date.now(); });
loop();

// ===== hana.program: pet =====
// やさしく走ると点がたまり、150 でごはん 1 回。急な加速や急ブレーキで点が減る。おなかは、走って 8 時間ほどで空になる
const p = { hunger: 72, meals: 0, score: car.demo ? 118 : 0, ...JSON.parse(localStorage.getItem('pet') ?? '{}') };
let at = 0, saved = 0, eating = 0, rough = 0, last = { v: NaN, t: 0 };
function update() {
  const now = Date.now(), s = Math.min(5, (now - at) / 1000); at = now;
  if (car.speed !== last.v) {
    const pull = (car.speed - last.v) / 3.6 / Math.max(.5, (now - last.t) / 1000);       // m/s²
    if (now - last.t < 8000 && Math.abs(pull) > 1.6) rough = now + 6000;
    last = { v: car.speed, t: now };
  }
  if (car.driving && car.speed > 5) p.score = Math.max(0, p.score + (now < rough ? -3 : 1) * s);
  if (car.driving) p.hunger = Math.max(0, p.hunger - s / 290);
  if (p.score >= 150) { p.score = 0; p.meals++; p.hunger = Math.min(100, p.hunger + 30); eating = now + 8000; }
  shared.pet = { hunger: p.hunger, meals: p.meals, score: p.score, mood: now < eating ? 'eat' : p.hunger < 15 ? 'hungry' : now < rough ? 'sad' : 'happy' };
  if (now - saved > 60e3) { saved = now; localStorage.setItem('pet', JSON.stringify(p)); }
}
