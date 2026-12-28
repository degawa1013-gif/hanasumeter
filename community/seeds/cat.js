// 寝ている猫。ブレーキで減速すると、びくっとして目が開き、しばらくしてまた寝る。それだけ。
const BG_TOP = '#0b0f1e', BG_BOT = '#17203a', FUR = '#9aa3b4', FUR_D = '#6d7689', EAR_IN = '#e7a7b0', INK = '#20242f';
const JOLT_MS = 1500;
let joltAt = -1e9, prevSp = NaN, prevKey = '';

// ブレーキの検出：2回の読み値の間に 6km/h 以上落ちた、または回生が 25kW を超えた
function sense() {
  const key = car.speed + '|' + car.power;
  if (key === prevKey) return;
  prevKey = key;
  const sp = car.speed, pw = car.power, now = Date.now();
  if (car.driving && !isNaN(sp) && !isNaN(prevSp) && now - joltAt > 3000) {
    if (prevSp - sp >= 6 || (!isNaN(pw) && pw < -25)) joltAt = now;
  }
  if (!isNaN(sp)) prevSp = sp;
}

function cat(t, jolt) {
  const bob = Math.sin(t * 1.3) * 1.5;                     // 寝息
  const up = jolt > 0 ? -18 * Math.min(1, jolt / 0.15) * (jolt < 0.15 ? 1 : Math.max(0, 1 - (jolt - 0.15) / 0.5)) : 0;
  const open = jolt > 0;                                    // びっくりしたら目が開く
  ctx.save();
  ctx.translate(0, up);
  // しっぽ（体の前に巻く）
  ctx.strokeStyle = FUR; ctx.lineWidth = 13; ctx.lineCap = 'round';
  ctx.beginPath(); ctx.moveTo(224, 170 + bob); ctx.quadraticCurveTo(270, 204, 196, 198); ctx.stroke();
  // 体
  ctx.fillStyle = FUR;
  ctx.beginPath(); ctx.ellipse(160, 160 + bob, 86, 40 + bob * 0.3, 0, 0, Math.PI * 2); ctx.fill();
  // 背中の縞
  ctx.strokeStyle = FUR_D; ctx.lineWidth = 3;
  for (const x of [130, 152, 174]) { ctx.beginPath(); ctx.moveTo(x, 124 + bob); ctx.quadraticCurveTo(x + 4, 132 + bob, x + 2, 140 + bob); ctx.stroke(); }
  // 耳（驚くと寝かせる → 立てる）
  ctx.fillStyle = FUR;
  const ear = open ? 0 : 1;
  ctx.beginPath(); ctx.moveTo(76, 112 + bob); ctx.lineTo(74 - 4 * ear, 70 - 10 * ear + bob); ctx.lineTo(104, 94 + bob); ctx.closePath(); ctx.fill();
  ctx.beginPath(); ctx.moveTo(102, 94 + bob); ctx.lineTo(120 + 4 * ear, 66 - 12 * ear + bob); ctx.lineTo(128, 108 + bob); ctx.closePath(); ctx.fill();
  ctx.fillStyle = EAR_IN;
  ctx.beginPath(); ctx.moveTo(84, 104 + bob); ctx.lineTo(82, 80 - 8 * ear + bob); ctx.lineTo(98, 96 + bob); ctx.closePath(); ctx.fill();
  // 頭
  ctx.fillStyle = FUR;
  ctx.beginPath(); ctx.arc(104, 128 + bob, 36, 0, Math.PI * 2); ctx.fill();
  // 頭の縞
  ctx.strokeStyle = FUR_D; ctx.lineWidth = 2.5;
  ctx.beginPath(); ctx.moveTo(100, 96 + bob); ctx.lineTo(100, 106 + bob); ctx.moveTo(108, 95 + bob); ctx.lineTo(108, 105 + bob); ctx.stroke();
  // 目
  if (open) {
    ctx.fillStyle = '#ffffff';
    for (const ex of [90, 116]) { ctx.beginPath(); ctx.arc(ex, 122 + bob, 8, 0, Math.PI * 2); ctx.fill(); }
    ctx.fillStyle = INK;
    for (const ex of [90, 116]) { ctx.beginPath(); ctx.arc(ex, 122 + bob, 4.5, 0, Math.PI * 2); ctx.fill(); }
  } else {
    ctx.strokeStyle = INK; ctx.lineWidth = 2.5; ctx.lineCap = 'round';
    for (const ex of [90, 116]) { ctx.beginPath(); ctx.arc(ex, 124 + bob, 6, Math.PI * 0.15, Math.PI * 0.85); ctx.stroke(); }
  }
  // 鼻と口
  ctx.fillStyle = EAR_IN;
  ctx.beginPath(); ctx.moveTo(98, 136 + bob); ctx.lineTo(106, 136 + bob); ctx.lineTo(102, 141 + bob); ctx.closePath(); ctx.fill();
  // 前足
  ctx.fillStyle = FUR;
  ctx.beginPath(); ctx.ellipse(84, 160 + bob, 14, 8, 0, 0, Math.PI * 2); ctx.fill();
  ctx.restore();
}

function draw() {
  const now = Date.now(), t = now / 1000;
  sense();
  const jolt = (now - joltAt) / 1000 < JOLT_MS / 1000 ? (now - joltAt) / 1000 : -1;
  // 夜の部屋のような背景
  const g = ctx.createLinearGradient(0, 0, 0, 240);
  g.addColorStop(0, BG_TOP); g.addColorStop(1, BG_BOT);
  ctx.fillStyle = g; ctx.fillRect(0, 0, 320, 240);
  // 寝ている間の Z
  if (jolt < 0) {
    ctx.fillStyle = 'rgba(200,215,255,0.7)'; ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
    for (let i = 0; i < 3; i++) {
      const k = ((t * 0.25 + i / 3) % 1);
      ctx.globalAlpha = Math.sin(k * Math.PI) * 0.8;
      ctx.font = `bold ${14 + i * 4}px sans-serif`;
      ctx.fillText('z', 146 + i * 14 + k * 10, 92 - k * 30 - i * 12);
    }
    ctx.globalAlpha = 1;
  }
  // びくっ
  cat(t, jolt);
  if (jolt >= 0 && jolt < 0.9) {
    ctx.globalAlpha = 1 - jolt / 0.9;
    ctx.fillStyle = '#ffb35c'; ctx.font = 'bold 30px sans-serif'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
    ctx.fillText('!', 78, 52);
    ctx.globalAlpha = 1;
  }
  // 床の影
  ctx.fillStyle = 'rgba(0,0,0,0.25)';
  ctx.beginPath(); ctx.ellipse(160, 206, 96, 8, 0, 0, Math.PI * 2); ctx.fill();
}

function loop() { draw(); requestAnimationFrame(loop); }
loop();
