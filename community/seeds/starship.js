// 宇宙船のコックピット。速いほど、星が中心から手前へ長い筋になる。走っている間は流さない: 動くものは、つい見入ってしまう。停まっていると、ゆっくり漂う
const BG = '#02040a', HUD = '#8af4ff', HUD_DIM = '#3f7480', FRAME = '#131d27', EDGE = '#2c4251', AMBER = '#ffb35c';
const WIN = { x: 10, y: 10, w: 300, h: 220, r: 34 };      // 窓の形
const VX = 160, VY = 100;                                  // 消失点（星の出どころ）
const N = 150;
const val = v => (typeof v === 'number' && !isNaN(v)) ? v : null;

const moving = () => car.driving && car.speed > 0;
const stars = [];
const fresh = (z) => ({ x: Math.random() * 2 - 1, y: Math.random() * 2 - 1, z: z ?? 1 });
for (let i = 0; i < N; i++) stars.push(fresh(Math.random()));

function step() {
  const drift = moving() ? 0 : 0.0015;                     // 1コマに手前へ進む量
  const trail = 0.002 + (moving() ? Math.min(1, car.speed / 110) * 0.3 : 0);      // 筋の長さ
  const k = 150;
  for (const s of stars) {
    s.z -= drift;
    if (s.z < 0.02) { Object.assign(s, fresh(1)); continue; }
    const x = VX + s.x / s.z * k, y = VY + s.y / s.z * k;
    if (x < -20 || x > 340 || y < -20 || y > 260) { Object.assign(s, fresh(1)); continue; }
    const pz = s.z + trail;
    const px = VX + s.x / pz * k, py = VY + s.y / pz * k;
    s.px = px; s.py = py; s.cx = x; s.cy = y; s.depth = 1 - s.z;
  }
}

function render() {
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  // 窓の中だけ星を描く
  ctx.save();
  ctx.beginPath(); ctx.roundRect(WIN.x, WIN.y, WIN.w, WIN.h, WIN.r); ctx.clip();
  ctx.lineCap = 'round';
  for (const s of stars) {
    if (s.px === undefined) continue;
    const a = 0.3 + s.depth * 0.7;
    ctx.strokeStyle = `rgba(200,240,255,${a.toFixed(2)})`;
    ctx.lineWidth = 0.6 + s.depth * 1.8;
    ctx.beginPath(); ctx.moveTo(s.px, s.py); ctx.lineTo(s.cx, s.cy); ctx.stroke();
  }
  // 窓の中の照準
  ctx.strokeStyle = 'rgba(138,244,255,0.35)'; ctx.lineWidth = 1;
  ctx.beginPath(); ctx.moveTo(VX - 10, VY); ctx.lineTo(VX - 3, VY); ctx.moveTo(VX + 3, VY); ctx.lineTo(VX + 10, VY);
  ctx.moveTo(VX, VY - 10); ctx.lineTo(VX, VY - 3); ctx.moveTo(VX, VY + 3); ctx.lineTo(VX, VY + 10); ctx.stroke();
  // 窓の下の速度表示のための、暗いガラス
  const grd = ctx.createLinearGradient(0, 160, 0, 230);
  grd.addColorStop(0, 'rgba(2,4,10,0)'); grd.addColorStop(1, 'rgba(2,4,10,0.85)');
  ctx.fillStyle = grd; ctx.fillRect(0, 160, 320, 80);
  ctx.restore();

  // 枠（コックピットの縁）
  ctx.lineWidth = 16; ctx.strokeStyle = FRAME;
  ctx.beginPath(); ctx.roundRect(WIN.x - 8, WIN.y - 8, WIN.w + 16, WIN.h + 16, WIN.r + 8); ctx.stroke();
  ctx.lineWidth = 1.5; ctx.strokeStyle = EDGE;
  ctx.beginPath(); ctx.roundRect(WIN.x, WIN.y, WIN.w, WIN.h, WIN.r); ctx.stroke();
  // 窓の枠のリベット
  ctx.fillStyle = EDGE;
  for (const [x, y] of [[24, 24], [296, 24], [24, 216], [296, 216]]) { ctx.beginPath(); ctx.arc(x, y, 2.5, 0, 7); ctx.fill(); }

  // 文字（HUD）
  ctx.textBaseline = 'middle';
  const soc = val(car.soc), sp = val(car.speed);
  ctx.font = '13px "B612", sans-serif'; ctx.fillStyle = HUD_DIM; ctx.textAlign = 'left';
  ctx.fillText('ENERGY ' + (soc === null ? '--' : Math.round(soc)) + '%', 22, 30);
  ctx.textAlign = 'right';
  ctx.fillText(new Date().toLocaleTimeString('ja-JP', { hour: '2-digit', minute: '2-digit' }), 298, 30);
  ctx.textAlign = 'center';
  ctx.fillText(car.gear || '-', 160, 30);

  ctx.save();
  ctx.shadowColor = HUD; ctx.shadowBlur = 12;
  ctx.fillStyle = HUD; ctx.font = 'bold 66px "B612", sans-serif'; ctx.textAlign = 'center';
  ctx.fillText(sp === null ? '--' : Math.round(sp), 150, 190);
  ctx.restore();
  ctx.font = '15px "B612", sans-serif'; ctx.fillStyle = AMBER; ctx.textAlign = 'left';
  ctx.fillText('km/h', 214, 190);
  ctx.fillStyle = car.charging ? '#5bd6a2' : HUD_DIM; ctx.textAlign = 'left';
  ctx.font = '12px "B612", sans-serif';
  ctx.fillText(car.charging ? 'CHARGING' : (car.driving ? 'WARP' : 'STANDBY'), 22, 222);
}

// 読み値が来たときと 1 秒ごとに draw。停まっている間は、星を漂わせるために loop も
function draw() { step(); render(); }
function loop() { if (!moving()) draw(); requestAnimationFrame(loop); }
loop();
