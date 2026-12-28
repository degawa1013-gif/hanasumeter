// a glass of water on the dashboard. Harsh driving sloshes it over the rim; the G meter says how hard.
const BG = '#f4ecdc', WOOD = '#b98a5a', WOOD_D = '#a57a4a', GLASS = '#7fb8d8', WATER = '#4fb3e6', WATER_HI = '#c4ecff', INK = '#3a2e24', DIM = '#8a7a66';
const CX = 118, RIM = 46, BOT = 196, TOPW = 132, BOTW = 100, CH = BOT - RIM;
const halfW = y => (TOPW + (BOTW - TOPW) * (y - RIM) / CH) / 2;
const ASCALE = 2.2;                              // surface slope per g: 0.4 g tips the surface about 40 degrees
const known = v => typeof v === 'number' && !Number.isNaN(v);

let bias = null, ax = 0, az = 0, G = 0;
let slope = 0, slopeV = 0, level = 100, levelV = 0, base = 100;
let drops = [], spills = 0, spilling = false, last = 0, tripStart = null;

function readG() {
  const a = device.accel;
  if (!a) return;
  if (!bias) bias = { x: a.x, z: a.z };
  if (car.speed === 0) {                          // parked: learn where "level" is for this mounting
    bias.x = bias.x * 0.98 + a.x * 0.02;
    bias.z = bias.z * 0.98 + a.z * 0.02;
  }
  ax = a.x - bias.x; az = a.z - bias.z;
  G = Math.hypot(ax, az);
}

function step(dt) {
  readG();
  // a new drive starts with a full glass
  const ts = car.trip.start;
  if (known(ts) && ts !== tripStart) { tripStart = ts; base = 100; spills = 0; drops = []; }

  // the surface tips toward the side the water is pushed to, and rocks back like a spring
  const target = ax * ASCALE;
  slopeV += (target - slope) * 0.12; slopeV *= 0.86; slope += slopeV;
  // hard acceleration or braking lifts the surface a little
  const lift = base - 22 * Math.min(Math.abs(az), 0.6);
  levelV += (lift - level) * 0.1; levelV *= 0.85; level += levelV;

  // water over the rim on whichever side is higher
  const edgeL = level - slope * 66, edgeR = level + slope * 66;
  const over = (RIM + 4) - Math.min(edgeL, edgeR);
  if (over > 0) {
    if (!spilling) { spills++; spilling = true; }
    level += over * 0.2;                          // water leaves the glass
    base = Math.min(175, base + over * 0.03);     // and the glass stays emptier after that
    if (Math.random() < Math.min(0.9, over * 0.05)) {
      const side = edgeL < edgeR ? -1 : 1;
      drops.push({ x: CX + side * 66, y: RIM + 2, vx: side * (0.6 + Math.random() * 1.6), vy: -0.5 - Math.random() });
    }
  } else spilling = false;
  drops.forEach(d => { d.vy += 0.35; d.x += d.vx; d.y += d.vy; });
  drops = drops.filter(d => d.y < 240 && d.x > -10 && d.x < 330).slice(-60);
}

function cupPath() {
  ctx.beginPath();
  ctx.moveTo(CX - TOPW / 2, RIM); ctx.lineTo(CX - BOTW / 2, BOT);
  ctx.lineTo(CX + BOTW / 2, BOT); ctx.lineTo(CX + TOPW / 2, RIM); ctx.closePath();
}

function surfaceY(u, t) {
  return level + slope * u + Math.sin(u * 0.12 + t * 5) * (1.2 + Math.min(5, Math.abs(slopeV) * 60));
}

function text(s, x, y, font, color, align = 'left') {
  ctx.font = font; ctx.fillStyle = color; ctx.textAlign = align; ctx.textBaseline = 'alphabetic';
  ctx.fillText(s, x, y);
  return ctx.measureText(s).width;
}

function draw() {
  const now = Date.now();
  const dt = last ? Math.min(0.1, (now - last) / 1000) : 0.05; last = now;
  step(dt);
  const t = now / 1000;

  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  ctx.fillStyle = WOOD; ctx.fillRect(0, BOT + 2, 320, 40);
  ctx.fillStyle = WOOD_D; ctx.fillRect(0, BOT + 2, 320, 3);

  // water inside the glass
  ctx.save();
  cupPath(); ctx.clip();
  ctx.beginPath();
  for (let u = -90; u <= 90; u += 3) {
    const y = surfaceY(u, t);
    u === -90 ? ctx.moveTo(CX + u, y) : ctx.lineTo(CX + u, y);
  }
  ctx.lineTo(CX + 90, BOT + 10); ctx.lineTo(CX - 90, BOT + 10); ctx.closePath();
  ctx.fillStyle = WATER; ctx.fill();
  ctx.beginPath();
  for (let u = -90; u <= 90; u += 3) {
    const y = surfaceY(u, t);
    u === -90 ? ctx.moveTo(CX + u, y) : ctx.lineTo(CX + u, y);
  }
  ctx.strokeStyle = WATER_HI; ctx.lineWidth = 3; ctx.stroke();
  ctx.restore();

  // glass: body, rim and a highlight down the left wall
  cupPath(); ctx.strokeStyle = GLASS; ctx.lineWidth = 3; ctx.stroke();
  ctx.beginPath(); ctx.ellipse(CX, RIM, TOPW / 2, 5, 0, 0, Math.PI * 2);
  ctx.strokeStyle = GLASS; ctx.lineWidth = 3; ctx.stroke();
  ctx.beginPath(); ctx.moveTo(CX - TOPW / 2 + 12, RIM + 14); ctx.lineTo(CX - BOTW / 2 + 12, BOT - 16);
  ctx.strokeStyle = 'rgba(255,255,255,0.8)'; ctx.lineWidth = 4; ctx.lineCap = 'round'; ctx.stroke();

  // spilled drops
  ctx.fillStyle = WATER;
  drops.forEach(d => { ctx.beginPath(); ctx.arc(d.x, d.y, 3, 0, Math.PI * 2); ctx.fill(); });

  // right column: G, a bar, how it feels, and how often the water went over
  const g = known(G) ? G : 0;
  const label = !known(G) ? '' : g < 0.15 ? 'なめらか' : g < 0.35 ? 'ふつう' : g < 0.5 ? 'あらい!' : 'かなり あらい!!';
  const col = g < 0.35 ? '#2f9e6b' : g < 0.5 ? '#e08a1e' : '#d9432b';
  const dw = text(known(G) ? g.toFixed(1) : '--', 222, 84, 'bold 48px sans-serif', INK);
  text('G', 222 + dw + 4, 84, 'bold 24px sans-serif', DIM);
  ctx.fillStyle = '#e4d8c2'; ctx.fillRect(222, 100, 84, 10);
  ctx.fillStyle = col; ctx.fillRect(222, 100, Math.min(84, 84 * g / 0.6), 10);
  text(label, 222, 136, 'bold 17px sans-serif', col);
  text('こぼれ ' + spills + '回', 222, 176, '16px sans-serif', DIM);
  if (known(car.speed) && car.speed === 0) text('ちゅうしゃ中', 222, 200, '14px sans-serif', DIM);
}

function tick() { draw(); requestAnimationFrame(tick); }
tick();
