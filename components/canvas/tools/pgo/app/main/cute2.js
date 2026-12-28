// ゆるい画面: リーフくんが走る。雲・木・しっぽの粒・表情（電力で変わる）
const TAU = Math.PI * 2;
const rand = (a, b) => a + Math.random() * (b - a);
const clouds = Array.from({ length: 4 }, (_, i) => ({ x: i * 90, y: rand(20, 60), s: rand(0.6, 1.2) }));
const trees = Array.from({ length: 5 }, (_, i) => ({ x: i * 80, h: rand(20, 40), hue: rand(90, 150) }));
let dust = [];
let blink = 0;

const say = kw => kw > 40 ? 'がんばるぞー！' : kw < -5 ? 'でんき もどってきた♪' : kw < 1 ? 'ひとやすみ…' : 'きょうも あんぜんに';

const cloud = (ctx, { x, y, s }) => {
  ctx.save();
  ctx.translate(x, y);
  ctx.scale(s, s);
  ctx.fillStyle = 'rgba(255,255,255,0.9)';
  ctx.beginPath();
  for (const [cx, cy, r] of [[0, 0, 14], [14, -6, 16], [30, 0, 13]]) {
    ctx.moveTo(cx + r, cy);
    ctx.arc(cx, cy, r, 0, TAU);
  }
  ctx.fill();
  ctx.restore();
};

function face(ctx, t, kw) {
  const happy = kw < -5 || (kw > 1 && kw < 40);
  if (t > blink + 160) blink = t + rand(1200, 4000);
  const closed = t > blink;
  ctx.fillStyle = '#333';
  for (const ex of [-16, 16]) {
    ctx.beginPath();
    if (closed) ctx.ellipse(ex, -4, 5, 1, 0, 0, TAU);
    else ctx.arc(ex, -4, 4.5, 0, TAU);
    ctx.fill();
  }
  ctx.strokeStyle = '#333';
  ctx.lineWidth = 2;
  ctx.beginPath();
  happy ? ctx.arc(0, 2, 8, 0.15 * Math.PI, 0.85 * Math.PI) : ctx.arc(0, 12, 6, 1.15 * Math.PI, 1.85 * Math.PI);
  ctx.stroke();
  ctx.fillStyle = 'rgba(255,120,120,0.5)';
  [-26, 26].forEach(x => { ctx.beginPath(); ctx.arc(x, 5, 5, 0, TAU); ctx.fill(); });
}

function draw0(ctx, t, { kw, speed = 30, soc }) {
  const g = ctx.createLinearGradient(0, 0, 0, 170);
  g.addColorStop(0, '#8fd3f4');
  g.addColorStop(1, '#e0f7ff');
  ctx.fillStyle = g;
  ctx.fillRect(0, 0, 320, 170);
  ctx.fillStyle = '#9ad28b';
  ctx.fillRect(0, 170, 320, 70);
  ctx.fillStyle = '#777';
  ctx.fillRect(0, 185, 320, 26);

  const dx = speed / 20;
  clouds.forEach(c => { c.x -= dx * 0.3; if (c.x < -60) c.x = 340; cloud(ctx, c); });
  trees.forEach(tr => {
    tr.x -= dx;
    if (tr.x < -20) { tr.x = 340; tr.h = rand(20, 40); }
    ctx.fillStyle = '#8b5a2b';
    ctx.fillRect(tr.x - 2, 170 - tr.h * 0.4, 4, tr.h * 0.4);
    ctx.fillStyle = `hsl(${tr.hue | 0}, 50%, 45%)`;
    ctx.beginPath();
    ctx.arc(tr.x, 170 - tr.h * 0.7, tr.h * 0.4, 0, TAU);
    ctx.fill();
  });

  dust.push({ x: 110, y: 200, vx: -rand(1, 3), vy: -rand(0, 1), life: 1 });
  dust = dust.map(p => ({ ...p, x: p.x + p.vx, y: p.y + p.vy, life: p.life - 0.05 })).filter(p => p.life > 0);
  for (const { x, y, life } of dust) {
    ctx.globalAlpha = life;
    ctx.fillStyle = kw < 0 ? '#ffe066' : '#ddd';
    ctx.beginPath();
    ctx.arc(x, y, 3 + (1 - life) * 6, 0, TAU);
    ctx.fill();
  }
  ctx.globalAlpha = 1;

  ctx.save();
  ctx.translate(160, 170 + Math.sin(t / 120) * 2);
  ctx.rotate(Math.sin(t / 300) * 0.03);
  ctx.fillStyle = '#4fc3f7';
  ctx.beginPath();
  ctx.moveTo(-60, 20);
  ctx.quadraticCurveTo(-64, -10, -36, -14);
  ctx.bezierCurveTo(-26, -40, 26, -40, 38, -14);
  ctx.quadraticCurveTo(62, -10, 60, 20);
  ctx.closePath();
  ctx.fill();
  ctx.save();
  ctx.translate(0, 2);
  face(ctx, t, kw);
  ctx.restore();
  for (const wx of [-34, 34]) {
    ctx.save();
    ctx.translate(wx, 22);
    ctx.rotate(t / 1000 * speed / 5);
    ctx.fillStyle = '#333';
    ctx.beginPath(); ctx.arc(0, 0, 11, 0, TAU); ctx.fill();
    ctx.fillStyle = '#ccc';
    for (let k = 0; k < 5; k++) { ctx.rotate(TAU / 5); ctx.fillRect(-1, 0, 2, 8); }
    ctx.restore();
  }
  ctx.restore();

  ctx.fillStyle = '#fff';
  ctx.beginPath();
  ctx.roundRect(70, 70, 180, 30, 14);
  ctx.fill();
  ctx.fillStyle = '#333';
  ctx.font = '16px sans-serif';
  ctx.textAlign = 'center';
  ctx.fillText(say(kw), 160, 91);
  ctx.font = 'bold 14px sans-serif';
  ctx.fillText(`のこり ${soc.toFixed(0)}%`, 160, 232);
}

let frame = 0;
const cells = Array.from({ length: 96 }, (_, i) => 3700 + (i * 7919) % 12);
function draw(t) {
  const f = frame++;
  if (f % 15 === 0) for (let i = 0; i < 96; i++) cells[i] = 3700 + (i * 7919 + f) % 12;
  draw0(ctx, f * 100, { kw: 30 * Math.sin(f * 0.05) + 5, volts: 365.5 - 5 * Math.sin(f * 0.05), amps: 80 * Math.sin(f * 0.05), soc: 71.3 - f * 0.001, speed: 40, gids: 212, temps: [18.5, 19.5, 20.5, 21.5], cells });
}
