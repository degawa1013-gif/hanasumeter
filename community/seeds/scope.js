// 緑のオシロスコープ: 電流が波になって流れる。
// 高さ = 電流の大きさ、流れる向き = 使う(右へ) / 回生・充電(左へ)。変わるとバネのように行き過ぎて戻る。
// 走っている間は流さない: 動くものは、つい見入ってしまう。トリガーをかけた本物と同じに、波は止まって見え、高さだけが変わる。
car.refresh = 0.5;                                   // the wave should answer the pedal

const W = 320, H = 240, CY = 120, D = 29, LEFT = 15; // graticule: 10 x 8 divisions of 29 px
const INK = '80,255,140', GLASS = '#04160b';

// ---- the tube, painted once; the words are baked onto a copy of it when they change ----
const tube = new OffscreenCanvas(W, H), face = new OffscreenCanvas(W, H);
{
  const g = tube.getContext('2d');
  g.fillStyle = '#000'; g.fillRect(0, 0, W, H);
  g.beginPath(); g.roundRect(1, 1, W - 2, H - 2, 30); g.clip();
  const r = g.createRadialGradient(150, 100, 10, 160, 120, 210);
  r.addColorStop(0, '#0a2c17'); r.addColorStop(0.55, '#051b0d'); r.addColorStop(1, '#010502');
  g.fillStyle = r; g.fillRect(0, 0, W, H);
  g.lineWidth = 1;
  g.strokeStyle = `rgba(${INK},0.17)`; g.beginPath();
  for (let i = 0; i <= 10; i++) { const x = LEFT + i * D + 0.5; g.moveTo(x, 4); g.lineTo(x, 236); }
  for (let i = 0; i <= 8; i++) { const y = 4 + i * D + 0.5; g.moveTo(LEFT, y); g.lineTo(LEFT + 10 * D, y); }
  g.stroke();
  g.strokeStyle = `rgba(${INK},0.40)`; g.beginPath();
  g.moveTo(LEFT, CY + 0.5); g.lineTo(LEFT + 10 * D, CY + 0.5);
  g.moveTo(160.5, 4); g.lineTo(160.5, 236);
  for (let i = 0; i <= 50; i++) { const x = LEFT + Math.round(i * D / 5) + 0.5, h = i % 5 ? 2 : 5; g.moveTo(x, CY - h); g.lineTo(x, CY + h + 1); }
  for (let i = 0; i <= 40; i++) { const y = 4 + Math.round(i * D / 5) + 0.5, h = i % 5 ? 2 : 5; g.moveTo(160 - h, y); g.lineTo(161 + h, y); }
  g.stroke();
}

// ---- the wave ----
const STEP = 8, N = W / STEP + 1, WAVE = 2 * Math.PI / 110;
let env = new Float32Array(N), next = new Float32Array(N);
let stretch = 0, pull = 0, inlet = 0;                // springy height (px, signed), its speed, height that enters
let flow = 40, phase = 0, before = 0, reach = 0;     // reach: half height of the band painted last time
let ghost = null;

const height = a => a > -999 ? Math.sign(a) * 100 * Math.sqrt(Math.min(Math.abs(a), 330) / 330) : 0;

const calm = () => car.driving && car.speed > 0;
function swing(dt) {
  const goal = height(car.amps);
  if (calm()) { stretch = goal * .8; pull = phase = 0; env.fill(inlet = Math.abs(stretch)); return inlet; }
  for (let i = 0; i < 4; i++) {                      // a weakly damped spring: びよーん
    pull += ((goal - stretch) * 60 - pull * 3.2) * dt / 4;
    stretch += pull * dt / 4;
  }
  const h = Math.min(Math.abs(stretch), 110);
  inlet += (h - inlet) * Math.min(1, dt * 4);
  flow += ((stretch < 0 ? -1 : 1) * (40 + 1.2 * h) - flow) * Math.min(1, dt * 5);
  const shift = flow * dt / STEP;                    // heights travel along with the wave
  for (let i = 0; i < N; i++) {
    const s = i - shift, k = Math.floor(s);
    next[i] = k < 0 || k >= N - 1 ? inlet : env[k] + (env[k + 1] - env[k]) * (s - k);
  }
  [env, next] = [next, env];
  phase = (phase + 2 * flow * dt) % 110;
  return h;
}

// ---- words ----
const word = () => {
  if (!car.live) return '車をさがしています';
  if (car.state === 'charging') return '充電中';
  if (car.state === 'stopped') return '停車中';
  if (car.amps < -2) return '← 回生';
  if (car.speed === 0) return '待ってる';
  return car.amps > 2 ? '使用 →' : '惰性';
};
const num = v => Number.isNaN(v) ? '--' : String(Math.round(v) + 0).replace('-', '−');

function say(g, s, x, y, size, align = 'left', font = '"Share Tech Mono", sans-serif') {
  g.font = `${size}px ${font}`; g.textAlign = align; g.textBaseline = 'alphabetic'; g.lineJoin = 'round';
  g.strokeStyle = GLASS; g.lineWidth = 8; g.strokeText(s, x, y);
  g.fillStyle = '#aaffc8'; g.fillText(s, x, y);
  return g.measureText(s).width;
}

let written = '';
function words() {                                   // returns true when something changed
  const now = [word(), num(car.amps), num(car.dash), car.live].join('|');
  if (now === written) return false;
  written = now;
  const g = face.getContext('2d');
  g.drawImage(tube, 0, 0);
  say(g, word(), 24, 38, 26, 'left', 'sans-serif');
  if (car.live) {
    const w = say(g, num(car.amps), 24, 226, 52);
    say(g, 'A', 24 + w + 4, 226, 30);
    say(g, `${num(car.dash)}%`, 296, 226, 30, 'right');
  }
  return true;
}

function off() {                                     // switched off: the picture has shrunk to a dot
  written = ''; ghost = null;
  ctx.fillStyle = '#000'; ctx.fillRect(0, 0, W, H);
  ctx.globalAlpha = 0.45; ctx.drawImage(tube, 0, 0); ctx.globalAlpha = 1;
  const g = ctx.createRadialGradient(160, 120, 0, 160, 120, 22);
  g.addColorStop(0, '#eafff1'); g.addColorStop(0.15, `rgba(${INK},0.9)`); g.addColorStop(1, `rgba(${INK},0)`);
  ctx.fillStyle = g; ctx.fillRect(138, 98, 44, 44);
  say(ctx, '車は OFF', 160, 62, 30, 'center', 'sans-serif');
  say(ctx, `さいごの電池 ${num(car.dash)}%`, 160, 200, 26, 'center', 'sans-serif');
}

function draw() {
  const now = performance.now(), dt = Math.min(0.25, Math.max(0.001, (now - before) / 1000)); before = now;
  if (car.state === 'off') { off(); return; }

  const h = swing(dt), hum = car.live ? 0 : 9;       // nothing connected: only hum
  const p = new Path2D();
  let top = 0;
  for (let i = 0; i < N; i++) {
    const y = (env[i] * 0.55 + h * 0.45) * Math.sin((i * STEP - phase) * WAVE) + (hum ? (Math.random() - 0.5) * hum : 0);
    if (Math.abs(y) > top) top = Math.abs(y);
    if (i) p.lineTo(i * STEP, CY - y); else p.moveTo(0, CY - y);
  }

  // repaint only the band the wave has moved in
  const band = Math.min(120, Math.ceil(top) + 8), all = words(), b = all ? 120 : Math.max(band, reach);
  ctx.drawImage(face, 0, CY - b, W, 2 * b, 0, CY - b, W, 2 * b);
  reach = band;

  ctx.lineCap = 'butt'; ctx.lineJoin = 'miter';
  if (ghost) { ctx.strokeStyle = `rgba(${INK},0.22)`; ctx.lineWidth = 2; ctx.stroke(ghost); }
  ctx.strokeStyle = `rgba(${INK},0.30)`; ctx.lineWidth = 9; ctx.stroke(p);
  ctx.strokeStyle = '#c4ffd8'; ctx.lineWidth = 2.5; ctx.stroke(p);
  ghost = p;
}

function loop() { draw(); if (car.state !== 'off' && !calm()) requestAnimationFrame(loop); else setTimeout(loop, 500); }
loop();
