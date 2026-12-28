// a red scanner that sweeps side to side like a night-rider bar, while the car is parked. On the road something that runs about draws the eye, so there the light stays in the middle, and the faster the car, the wider it is.
car.refresh = 0.5;                               // speed is read about twice a second while this screen is shown
const known = v => typeof v === 'number' && !Number.isNaN(v);
const N = 36, X0 = 14, PITCH = 8.5, LW = 6.5, Y = 92, H = 28;   // 36 lamps across the 320 px width
const WEIGHT = [1, 0.55, 0.3, 0.16, 0.08, 0.04];  // the trail behind the head
const LAG = 0.22;                                 // radians between trail samples
let phase = 0, last = 0;

function lamp(i, I, dim) {
  const k = Math.min(1, I);
  const r = Math.round(40 + 215 * k), g = Math.round(8 + 70 * k * k), b = Math.round(6 + 40 * k * k);
  return `rgb(${r * dim | 0},${g * dim | 0},${b * dim | 0})`;
}

function draw() {
  const now = Date.now();
  const dt = last ? Math.min(0.1, (now - last) / 1000) : 0; last = now;

  phase += dt * 1.6;                             // about 1 swing in 4 s
  const dim = car.live ? 1 : 0.6, road = car.driving, half = Math.min(1, (known(car.speed) ? car.speed : 0) / 120) * N / 2;

  ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240);

  // where the head is now and where it was a moment ago, in lamp units
  const pos = ph => (0.5 - 0.5 * Math.cos(ph)) * (N - 1);
  const heads = WEIGHT.map((w, k) => ({ x: pos(phase - k * LAG), w }));

  for (let i = 0; i < N; i++) {
    let I = 0;
    if (road) I = 1.1 - 0.9 * Math.max(0, Math.abs(i - (N - 1) / 2) - 1) / Math.max(1, half); else for (const h of heads) I += h.w * Math.exp(-((i - h.x) ** 2) / 4);
    I = Math.max(0, Math.min(1, I)) * dim;
    const x = X0 + i * PITCH;
    if (I > 0.2) {                               // soft halo around the lit lamps
      ctx.globalAlpha = 0.28 * I;
      ctx.fillStyle = '#ff2a1a';
      ctx.fillRect(x - 3, Y - 3, LW + 6, H + 6);
      ctx.globalAlpha = 1;
    }
    ctx.fillStyle = I > 0.85 ? '#ffd2c6' : I > 0.02 ? lamp(i, I, 1) : '#2a0806';
    ctx.fillRect(x, Y, LW, H);
  }

  // floor reflection line and the speed, read plainly
  ctx.fillStyle = '#3a0a06'; ctx.fillRect(14, Y + H + 10, 292, 2);
  ctx.fillStyle = '#ff3b2a'; ctx.font = '42px "Share Tech Mono", monospace';
  ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic';
  ctx.fillText(known(car.speed) ? car.speed.toFixed(0) : '--', 146, 206);
  ctx.font = '20px "Share Tech Mono", monospace'; ctx.textAlign = 'left';
  ctx.fillText('km/h', 200, 206);
}

function frame() { if (!car.driving) draw(); requestAnimationFrame(frame); }
frame();
