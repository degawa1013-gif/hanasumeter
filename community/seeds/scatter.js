// 出力 vs 車速の散布図。XY モードのオシロスコープ風: 新しい点ほど明るい残光、橙が回帰直線
car.refresh = 1;                                        // 点を細かくとる
const X0 = 42, X1 = 312, Y0 = 34, Y1 = 208;             // 目盛の枠
const SPAN = 1200;                                      // 秒: 直近 20 分
const G = '#39ff7a', DIM = '#4f9c69', AMBER = '#ffb02e';
const mono = (px, w = '') => `${w} ${px}px "Share Tech Mono"`;
const grid = new OffscreenCanvas(320, 240), g = grid.getContext('2d');
let gridKey = '';

function paintGrid(ax, ay) {
  const X = v => X0 + (v - ax.min) / (ax.max - ax.min) * (X1 - X0), Y = v => Y1 - (v - ay.min) / (ay.max - ay.min) * (Y1 - Y0);
  g.fillStyle = '#020503'; g.fillRect(0, 0, 320, 240);
  const v = g.createRadialGradient(177, 120, 20, 177, 120, 190);
  v.addColorStop(0, '#0a2113'); v.addColorStop(1, '#030a06');
  g.fillStyle = v; g.fillRect(X0, Y0, X1 - X0, Y1 - Y0);
  g.lineWidth = 1; g.font = mono(14); g.fillStyle = '#7fd79b';
  g.textBaseline = 'middle'; g.textAlign = 'right';
  for (const t of ay.ticks) {
    const y = Math.round(Y(t)) + 0.5;
    g.strokeStyle = t === 0 ? '#3f8a5a' : '#143824'; g.beginPath(); g.moveTo(X0, y); g.lineTo(X1, y); g.stroke();
    g.fillText(String(t).replace('-', '−'), X0 - 5, Math.min(y, Y1 - 5));
  }
  g.textAlign = 'center'; g.textBaseline = 'alphabetic';
  for (const t of ax.ticks) {
    const x = Math.round(X(t)) + 0.5;
    g.strokeStyle = '#143824'; g.beginPath(); g.moveTo(x, Y0); g.lineTo(x, Y1); g.stroke();
    if (t < ax.max) g.fillText(t, Math.max(x, X0 + 5), Y1 + 16);
  }
  g.strokeStyle = '#2f6b45'; g.strokeRect(X0 + 0.5, Y0 + 0.5, X1 - X0, Y1 - Y0);
  g.fillStyle = DIM; g.textAlign = 'right'; g.fillText('km/h', X1, Y1 + 16);
  g.textAlign = 'left'; g.fillText('kW', 8, Y0 - 6);
}

const spot = new OffscreenCanvas(17, 17);               // いちばん新しい点のにじみ
{ const c = spot.getContext('2d'), r = c.createRadialGradient(8.5, 8.5, 0, 8.5, 8.5, 8.5);
  r.addColorStop(0, '#ffffff'); r.addColorStop(0.25, '#d8ffe2'); r.addColorStop(0.45, 'rgba(90,255,140,0.55)'); r.addColorStop(1, 'rgba(40,255,110,0)');
  c.fillStyle = r; c.fillRect(0, 0, 17, 17); }

function draw() {
  const hs = car.history('speed', SPAN, 400), hp = car.history('power', SPAN, 400);
  const at = new Map(hp.map(p => [p.t, p.v])), x = [], y = [], age = [];
  for (const p of hs) { const w = at.get(p.t); if (p.v >= 1 && w === w && w !== undefined) { x.push(p.v); y.push(w); age.push(-p.t); } }   // 止まっている間は入れない
  const n = x.length;
  const ax = sci.range(0, Math.max(60, ...x), 5), ay = sci.range(Math.min(-20, ...y), Math.max(40, ...y), 6);
  const key = [ax.max, ay.min, ay.max].join();
  if (key !== gridKey) { paintGrid(ax, ay); gridKey = key; }
  ctx.drawImage(grid, 0, 0);
  const X = v => X0 + (v - ax.min) / (ax.max - ax.min) * (X1 - X0), Y = v => Y1 - (v - ay.min) / (ay.max - ay.min) * (Y1 - Y0);

  // 点: 古いものから。明るさ 6 段
  const tone = ['#14512c', '#1c7540', '#279a54', '#34c46b', '#5cf08f', '#c9ffd9'], edge = [900, 600, 300, 120, 30, -1];
  for (let i = 0; i < n; i++) {
    let k = 0; while (age[i] <= edge[k] && k < 5) k++;
    const s = k > 3 ? 4 : 3;
    ctx.fillStyle = tone[k]; ctx.fillRect(Math.round(X(x[i]) - s / 2), Math.round(Y(y[i]) - s / 2), s, s);
  }
  const now = car.live && car.speed >= 1;
  if (now) ctx.drawImage(spot, X(car.speed) - 8.5, Y(car.power) - 8.5);

  ctx.textBaseline = 'alphabetic';
  if (n >= 10) {
    const f = sci.polyfit(x, y, 1), lo = Math.min(...x), hi = Math.max(...x);
    ctx.save(); ctx.beginPath(); ctx.rect(X0, Y0, X1 - X0, Y1 - Y0); ctx.clip();
    ctx.strokeStyle = AMBER; ctx.lineWidth = 2; ctx.shadowColor = AMBER; ctx.shadowBlur = 5;
    ctx.beginPath(); ctx.moveTo(X(lo), Y(f.intercept + f.slope * lo)); ctx.lineTo(X(hi), Y(f.intercept + f.slope * hi)); ctx.stroke(); ctx.restore();
    ctx.fillStyle = AMBER; ctx.font = mono(19); ctx.textAlign = 'left';
    const sign = f.intercept < 0 ? '−' : '+';
    ctx.fillText(`P=${f.slope.toFixed(2).replace('-', '−')}v${sign}${Math.abs(f.intercept).toFixed(1)}`, X0, 22);
    ctx.textAlign = 'right'; ctx.fillText(`R²=${f.r2.toFixed(3)}`, X1, 22);
    ctx.fillStyle = DIM; ctx.font = mono(14); ctx.textAlign = 'center';
  } else {
    ctx.fillStyle = AMBER; ctx.font = '18px sans-serif'; ctx.textAlign = 'center';
    ctx.fillText('走ると点がたまります', (X0 + X1) / 2, 112);
  }
  ctx.fillStyle = DIM; ctx.font = mono(14); ctx.textAlign = 'left';
  ctx.fillText(`n=${n}`, 8, 236);
  ctx.textAlign = 'right';
  ctx.fillText(now ? `NOW ${car.speed.toFixed(0)}km/h ${car.power.toFixed(1).replace('-', '−')}kW` : 'HOLD', X1, 236);
}
