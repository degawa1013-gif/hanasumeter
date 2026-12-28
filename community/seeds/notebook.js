// the car's notes, written on a ruled notebook page by hand. Battery left, range, outside temperature.
const known = v => typeof v === 'number' && !Number.isNaN(v);
const HAND = 'Caveat, "Zen Maru Gothic", sans-serif';
const rnd = n => { const x = Math.sin(n * 12.9898) * 43758.5453; return x - Math.floor(x); };

// hand-lettered text: every character sits a little off the line and tilts a little
function hand(s, x, y, size, color, align = 'left', seed = 1) {
  ctx.font = `${size}px ${HAND}`; ctx.fillStyle = color; ctx.textBaseline = 'alphabetic'; ctx.textAlign = 'left';
  const total = ctx.measureText(s).width;
  let cx = align === 'right' ? x - total : x;
  let i = 0;
  for (const ch of s) {
    const cw = ctx.measureText(ch).width;
    const r = rnd(seed * 31 + i * 7 + ch.charCodeAt(0));
    ctx.save();
    ctx.translate(cx + cw / 2, y + (r - 0.5) * 2.4);
    ctx.rotate((rnd(r * 97 + i) - 0.5) * 0.14);
    ctx.fillText(ch, -cw / 2, 0);
    ctx.restore();
    cx += cw; i++;
  }
  return total;
}

// a wobbly pen stroke through points
function pen(points, color, width, seed) {
  ctx.beginPath();
  points.forEach(([x, y], i) => {
    const j = (rnd(seed + i) - 0.5) * 1.6;
    i === 0 ? ctx.moveTo(x, y + j) : ctx.lineTo(x, y + j);
  });
  ctx.strokeStyle = color; ctx.lineWidth = width; ctx.lineCap = 'round'; ctx.lineJoin = 'round'; ctx.stroke();
}

function draw() {
  const night = new Date().getHours() >= 18 || new Date().getHours() < 6;
  const PAPER = night ? '#2a2519' : '#fbf7ec';
  const RULE = night ? '#4a4128' : '#b9cbe8';
  const MARGIN = night ? '#5a3026' : '#eeb1aa';
  const INK = night ? '#f3dc9a' : '#1f3a8a';
  const PENCIL = night ? '#c9b98c' : '#4a4a4a';
  const RED = night ? '#ff8a6e' : '#d6453d';

  ctx.fillStyle = PAPER; ctx.fillRect(0, 0, 320, 240);
  for (let y = 52; y < 240; y += 26) { ctx.fillStyle = RULE; ctx.fillRect(0, y, 320, 1); }
  ctx.fillStyle = MARGIN; ctx.fillRect(40, 0, 1, 240);

  // header: the date, and whose notes these are
  const now = new Date();
  const days = ['日', '月', '火', '水', '木', '金', '土'];
  hand(`${now.getMonth() + 1}/${now.getDate()}（${days[now.getDay()]}）`, 50, 40, 28, INK, 'left', 3);
  hand('車のメモ', 306, 40, 22, PENCIL, 'right', 5);
  pen([[50, 48], [120, 46], [200, 49], [270, 45]], PENCIL, 1.2, 11);

  const pct = known(car.dash) ? String(Math.round(car.dash)) : '--';
  const km = known(car.range) ? String(Math.round(car.range)) : '--';
  const c = known(car.outside) ? String(Math.round(car.outside)) : '--';

  // row 1: battery
  let w = hand('のこり', 52, 104, 26, INK, 'left', 21);
  const nx = 52 + w + 10;
  w = hand(pct, nx, 104, 60, INK, 'left', 22);
  hand('%', nx + w + 4, 104, 26, INK, 'left', 23);
  // a red circle drawn round the battery number
  pen(Array.from({ length: 13 }, (_, i) => {
    const a = i / 12 * Math.PI * 2 + 0.3;
    const rx = w / 2 + 14 + (rnd(i + 40) - 0.5) * 3, ry = 32 + (rnd(i + 50) - 0.5) * 3;
    return [nx + w / 2 + Math.cos(a) * rx, 84 + Math.sin(a) * ry];
  }), RED, 2.2, 60);

  // row 2: range
  w = hand('あと', 52, 156, 26, INK, 'left', 31);
  const kx = 52 + w + 10;
  w = hand(km, kx, 156, 60, INK, 'left', 32);
  hand('km', kx + w + 6, 156, 26, INK, 'left', 33);

  // row 3: outside temperature
  w = hand('そとは', 52, 208, 26, INK, 'left', 41);
  const tx = 52 + w + 10;
  w = hand(c, tx, 208, 60, INK, 'left', 42);
  hand('℃', tx + w + 4, 208, 26, INK, 'left', 43);

  // a small pencil tick at the end of the battery row when it is low
  if (known(car.dash) && car.dash < 20) hand('！', 282, 104, 30, RED, 'left', 51);
}

function tick() { draw(); }
draw();
