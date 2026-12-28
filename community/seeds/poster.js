// a Bauhaus poster of one number, the range.
// The red disc IS the range: it is as wide as the distance left, and sinks to a dot as the car runs dry.
// The figures are constructed on one 24-unit stroke from circles and straight lines only.
const FIG = {
  0: [84, 'M12 42A30 30 0 0 1 72 42V90A30 30 0 0 1 12 90Z'],
  1: [44, 'M0 12H32V132'],
  2: [84, 'M12 50V42A30 30 0 0 1 66 60L21 120H84'],
  3: [78, 'M12 39A27 27 0 1 1 39 66A27 27 0 1 1 12 93'],
  4: [84, 'M56 -14L14 92H84M58 56V132'],
  5: [82, 'M76 12H18V60H40A30 30 0 0 1 40 120H4'],
  6: [84, 'M65 -10L16 75M72 90A30 30 0 1 1 12 90A30 30 0 1 1 72 90Z'],
  7: [80, 'M0 12H64L20 146'],
  8: [78, 'M66 39A27 27 0 1 1 12 39A27 27 0 1 1 66 39ZM66 93A27 27 0 1 1 12 93A27 27 0 1 1 66 93Z'],
  9: [84, 'M19 142L68 57M72 42A30 30 0 1 1 12 42A30 30 0 1 1 72 42Z'],
  '-': [70, 'M4 66H60'],
};
for (const k in FIG) FIG[k][1] = new Path2D(FIG[k][1]);
const X = 18, Y = 88, GAP = 10;

function figures(s, color) {
  ctx.strokeStyle = color; ctx.lineWidth = 24; ctx.lineCap = 'butt'; ctx.lineJoin = 'miter'; ctx.miterLimit = 6;
  let x = X;
  for (const c of s) {
    ctx.save(); ctx.translate(x, Y);
    ctx.beginPath(); ctx.rect(-4, 0, 96, 132); ctx.clip();
    ctx.stroke(FIG[c][1]); ctx.restore();
    x += FIG[c][0] + GAP;
  }
  return x - GAP;
}

function draw() {
  const h = new Date().getHours(), night = h >= 18 || h < 6;
  const C = night
    ? { paper: '#000000', ink: '#c9a978', red: '#8f2416', on: '#f0cf98', blue: '#1b3a66', yellow: '#94690f' }
    : { paper: '#efe6d3', ink: '#17150f', red: '#d8321f', on: '#efe6d3', blue: '#1d4a92', yellow: '#efb31c' };
  const km = car.range, s = Number.isFinite(km) ? String(Math.round(km)) : '--';
  const r = Number.isFinite(km) ? 14 + Math.min(km, 300) * 0.42 : 0;

  ctx.fillStyle = C.paper; ctx.fillRect(0, 0, 320, 240);
  // the road: one diagonal, passing behind everything
  ctx.fillStyle = C.yellow; ctx.beginPath(); ctx.moveTo(18, 0); ctx.lineTo(62, 0); ctx.lineTo(18, 44); ctx.closePath(); ctx.fill();
  ctx.fillStyle = C.blue; ctx.fillRect(0, 226, 320, 14);

  const disc = () => { ctx.beginPath(); ctx.arc(222, 92, r, 0, Math.PI * 2); };
  ctx.fillStyle = C.red; disc(); ctx.fill();
  const end = figures(s, C.ink);
  ctx.save(); disc(); ctx.clip(); figures(s, C.on); ctx.restore();   // overprint: paper shows through the disc
}
