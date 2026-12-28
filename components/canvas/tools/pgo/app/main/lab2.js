// バッテリー解析ラボ: 出力の波形・96 セルの棒・統計・イベント表（LLM が書きそうな書き方で）
const W = 320, H = 240;
const C = {
  bg: '#05080f', grid: '#17233a', text: '#d7e3f4', dim: '#6f86a8',
  ok: '#3ddc97', warn: '#ffb454', bad: '#ff5c7a', line: '#4cc9f0', regen: '#90be6d',
};
const HISTORY = 160;

class Ring {
  constructor(n) { this.n = n; this.buf = new Float32Array(n); this.i = 0; this.len = 0; }
  push(v) { this.buf[this.i] = v; this.i = (this.i + 1) % this.n; if (this.len < this.n) this.len++; }
  at(k) { return this.buf[(this.i - this.len + k + this.n) % this.n]; }
  *[Symbol.iterator]() { for (let k = 0; k < this.len; k++) yield this.at(k); }
}

class Stats {
  constructor() { this.reset(); }
  reset() { this.n = 0; this.mean = 0; this.m2 = 0; this.min = Infinity; this.max = -Infinity; }
  add(x) {
    this.n++;
    const d = x - this.mean;
    this.mean += d / this.n;
    this.m2 += d * (x - this.mean);
    if (x < this.min) this.min = x;
    if (x > this.max) this.max = x;
  }
  get sd() { return this.n > 1 ? Math.sqrt(this.m2 / (this.n - 1)) : 0; }
}

const power = new Ring(HISTORY);
const volts = new Ring(HISTORY);
const stats = { kw: new Stats(), v: new Stats() };
const events = [];
let lastState = null;

const clamp = (x, a, b) => Math.max(a, Math.min(b, x));
const map = (x, a, b, c, d) => c + (d - c) * (x - a) / (b - a);
const fmt = (x, n = 1) => (x == null || Number.isNaN(x) ? '--' : x.toFixed(n));

function logEvent(t, text, level = 'ok') {
  events.unshift({ t, text, level });
  if (events.length > 5) events.pop();
}

function analyse(cells) {
  const sorted = [...cells].sort((a, b) => a - b);
  const median = sorted[sorted.length >> 1];
  const lo = sorted[0], hi = sorted[sorted.length - 1];
  const weak = cells
    .map((v, i) => ({ i, dv: median - v }))
    .filter(({ dv }) => dv > 6)
    .sort((a, b) => b.dv - a.dv)
    .slice(0, 3);
  return { median, lo, hi, spread: hi - lo, weak };
}

function panel(ctx, x, y, w, h, title) {
  ctx.fillStyle = '#0b1322';
  ctx.fillRect(x, y, w, h);
  ctx.strokeStyle = C.grid;
  ctx.lineWidth = 1;
  ctx.strokeRect(x + 0.5, y + 0.5, w - 1, h - 1);
  ctx.fillStyle = C.dim;
  ctx.font = '10px sans-serif';
  ctx.textAlign = 'left';
  ctx.fillText(title, x + 5, y + 11);
}

function chart(ctx, { x, y, w, h, ring, min, max, color, unit }) {
  ctx.save();
  ctx.beginPath();
  ctx.rect(x, y, w, h);
  ctx.clip();
  ctx.strokeStyle = C.grid;
  for (let g = 0; g <= 4; g++) {
    const gy = Math.round(y + (h * g) / 4) + 0.5;
    ctx.beginPath();
    ctx.moveTo(x, gy);
    ctx.lineTo(x + w, gy);
    ctx.stroke();
  }
  const zero = map(0, min, max, y + h, y);
  ctx.beginPath();
  let k = 0;
  for (const v of ring) {
    const px = x + (k * w) / (HISTORY - 1);
    const py = clamp(map(v, min, max, y + h, y), y, y + h);
    k === 0 ? ctx.moveTo(px, py) : ctx.lineTo(px, py);
    k++;
  }
  ctx.strokeStyle = color;
  ctx.lineWidth = 1.5;
  ctx.stroke();
  ctx.lineTo(x + ((k - 1) * w) / (HISTORY - 1), zero);
  ctx.lineTo(x, zero);
  ctx.closePath();
  ctx.globalAlpha = 0.18;
  ctx.fillStyle = color;
  ctx.fill();
  ctx.restore();
  ctx.fillStyle = C.dim;
  ctx.textAlign = 'right';
  ctx.fillText(`${max}${unit}`, x + w - 2, y + 9);
  ctx.fillText(`${min}${unit}`, x + w - 2, y + h - 2);
}

function cellBars(ctx, x, y, w, h, cells, a) {
  const bw = w / cells.length;
  const top = a.hi + 4, bottom = a.lo - 4;
  const weak = new Set(a.weak.map(c => c.i));
  cells.forEach((mv, i) => {
    const bh = map(mv, bottom, top, 1, h);
    ctx.fillStyle = weak.has(i) ? C.bad : mv < a.median - 3 ? C.warn : C.ok;
    ctx.fillRect(x + i * bw, y + h - bh, Math.max(1, bw - 0.6), bh);
  });
  const my = y + h - map(a.median, bottom, top, 1, h);
  ctx.setLineDash([3, 3]);
  ctx.strokeStyle = '#ffffff80';
  ctx.beginPath();
  ctx.moveTo(x, my);
  ctx.lineTo(x + w, my);
  ctx.stroke();
  ctx.setLineDash([]);
}

// 2 ページ目: 96 セルの色分けと、出力の分布
let page = 0;
const hist = new Map();
function onTouch({ type, x, y }) {
  if (type === 'down') page = (page + 1) % 2;
}

function heatColor(dv) {
  const k = clamp((dv + 10) / 20, 0, 1);
  const [r, g, b] = [255 * k, 200 - 120 * k, 255 * (1 - k)].map(Math.round);
  return `rgb(${r}, ${g}, ${b})`;
}

function page2(ctx, cells, a) {
  panel(ctx, 4, 34, 200, 200, 'セルの地図（中央との差 mV）');
  ctx.font = '9px sans-serif';
  ctx.textAlign = 'center';
  for (let r = 0; r < 12; r++) {
    for (let c = 0; c < 8; c++) {
      const i = r * 8 + c;
      if (i >= cells.length) break;
      const dv = cells[i] - a.median;
      const x = 8 + c * 24, y = 50 + r * 15;
      ctx.fillStyle = heatColor(-dv);
      ctx.fillRect(x, y, 22, 13);
      ctx.fillStyle = '#000';
      ctx.fillText(dv > 0 ? `+${dv}` : `${dv}`, x + 11, y + 10);
    }
  }
  panel(ctx, 208, 34, 108, 200, '出力の分布');
  const rows = [...hist.entries()].sort(([p], [q]) => q - p).slice(0, 12);
  const peak = Math.max(1, ...rows.map(([, n]) => n));
  rows.forEach(([bin, n], i) => {
    const y = 50 + i * 15;
    ctx.fillStyle = C.dim;
    ctx.textAlign = 'right';
    ctx.fillText(`${bin}`, 232, y + 10);
    ctx.fillStyle = bin < 0 ? C.regen : C.line;
    ctx.fillRect(236, y, (n / peak) * 74, 12);
  });
}

function draw0(ctx, t, car) {
  const { kw, volts: v, amps, soc, cells, temps = [], state = 'drive', gids } = car;
  power.push(kw);
  volts.push(v);
  stats.kw.add(kw);
  stats.v.add(v);
  if (state !== lastState) {
    logEvent(t, `状態: ${lastState ?? '起動'} → ${state}`);
    lastState = state;
  }
  const bin = Math.round(kw / 10) * 10;
  hist.set(bin, (hist.get(bin) ?? 0) + 1);
  const a = analyse(cells);
  if (a.spread > 40 && events[0]?.level !== 'bad') logEvent(t, `セル差 ${a.spread}mV`, 'bad');

  ctx.fillStyle = C.bg;
  ctx.fillRect(0, 0, W, H);

  // 見出し
  ctx.font = 'bold 22px sans-serif';
  ctx.fillStyle = kw < 0 ? C.regen : C.text;
  ctx.textAlign = 'left';
  ctx.fillText(`${fmt(kw)} kW`, 8, 24);
  ctx.font = '12px sans-serif';
  ctx.fillStyle = C.dim;
  ctx.fillText(`${fmt(v)} V  ${fmt(amps)} A`, 118, 14);
  ctx.fillText(`平均 ${fmt(stats.kw.mean)}  σ ${fmt(stats.kw.sd, 2)}  最大 ${fmt(stats.kw.max, 0)}`, 118, 28);
  ctx.textAlign = 'right';
  ctx.font = 'bold 18px sans-serif';
  ctx.fillStyle = soc < 20 ? C.bad : C.ok;
  ctx.fillText(`${fmt(soc, 1)}%`, W - 8, 22);

  if (page === 1) return page2(ctx, cells, a);

  // 波形
  panel(ctx, 4, 34, 200, 84, '出力 kW');
  chart(ctx, { x: 6, y: 48, w: 196, h: 68, ring: power, min: -40, max: 80, color: C.line, unit: '' });
  panel(ctx, 208, 34, 108, 84, '電圧 V');
  chart(ctx, { x: 210, y: 48, w: 104, h: 68, ring: volts, min: 330, max: 400, color: C.warn, unit: '' });

  // セル
  panel(ctx, 4, 122, 312, 66, `セル電圧  差 ${a.spread} mV  中央 ${a.median} mV`);
  cellBars(ctx, 8, 138, 304, 46, cells, a);

  // 温度と表
  temps.forEach((c, i) => {
    const x = 4 + i * 40;
    ctx.fillStyle = c > 45 ? C.bad : c > 35 ? C.warn : '#1d3557';
    ctx.beginPath();
    ctx.roundRect(x, 192, 36, 20, 4);
    ctx.fill();
    ctx.fillStyle = C.text;
    ctx.textAlign = 'center';
    ctx.font = '11px sans-serif';
    ctx.fillText(`${Math.round(c)}°`, x + 18, 206);
  });
  ctx.textAlign = 'left';
  events.slice(0, 3).forEach(({ t: et, text, level }, i) => {
    const sec = Math.floor(et / 1000);
    const stamp = `${String(Math.floor(sec / 60)).padStart(2, '0')}:${String(sec % 60).padStart(2, '0')}`;
    ctx.fillStyle = C[level] ?? C.text;
    ctx.fillText(`${stamp} ${text}`, 170, 202 + i * 13);
  });
  if (a.weak.length) {
    ctx.fillStyle = C.bad;
    ctx.fillText('弱い: ' + a.weak.map(({ i, dv }) => `#${i + 1}(-${dv})`).join(' '), 4, 232);
  } else {
    ctx.fillStyle = C.dim;
    ctx.fillText(`残り ${gids ?? '--'} Gid`, 4, 232);
  }
}

let frame = 0;
const cells = Array.from({ length: 96 }, (_, i) => 3700 + (i * 7919) % 12);
function draw(t) {
  const f = frame++;
  if (f % 15 === 0) for (let i = 0; i < 96; i++) cells[i] = 3700 + (i * 7919 + f) % 12;
  draw0(ctx, f * 100, { kw: 30 * Math.sin(f * 0.05) + 5, volts: 365.5 - 5 * Math.sin(f * 0.05), amps: 80 * Math.sin(f * 0.05), soc: 71.3 - f * 0.001, speed: 40, gids: 212, temps: [18.5, 19.5, 20.5, 21.5], cells });
}
