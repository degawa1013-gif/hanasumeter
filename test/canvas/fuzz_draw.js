// 乱数で部品を並べ、コマごとに少しだけ変える。
let S = 1, items = [], over = 0;
const rnd = () => { S = (S * 1103515245 + 12345) & 0x7fffffff; return S / 0x7fffffff; };
const R = (a, b) => a + (b - a) * rnd(), I = (a, b) => Math.floor(R(a, b + 1)), pick = a => a[I(0, a.length - 1)];
const color = () => `hsla(${I(0, 359)}, ${I(20, 100)}%, ${I(15, 85)}%, ${pick([1, 1, 1, .5, .2])})`;
const KINDS = ['rect', 'frect', 'arc', 'ring', 'text', 'big', 'rot', 'line', 'grad', 'glow', 'clip', 'sheet', 'poly', 'round', 'blend', 'dash', 'mode', 'layer', 'imgshadow', 'erase'];
const make = () => ({ kind: pick(KINDS), x: R(-20, 300), y: R(-20, 220), w: R(4, 150), h: R(4, 90), a: R(0, 6), c: color(), d: color(), n: I(0, 999), s: R(8, 60), f: I(0, 1e6) });
// 部品ごとに決まった選び方（コマごとには変わらない）
const FACES = ['sans-serif', '"Zen Maru Gothic"', 'serif', 'Orbitron, sans-serif', '"DSEG7 Classic"', '"Press Start 2P"', '"DotGothic16"', '"Material Icons"', 'Pacifico', '"Bebas Neue"', 'monospace', 'NoSuchFont'];
const by = (o, k, a) => a[Math.floor(o.f / (k * 7 + 1)) % a.length];
const sheet = new OffscreenCanvas(70, 50), sc = sheet.getContext('2d');
const layer = new OffscreenCanvas(120, 90), lc = layer.getContext('2d');      // 描き足していく紙
const MODES = ['multiply', 'screen', 'overlay', 'darken', 'source-atop', 'destination-over', 'destination-out', 'xor', 'difference', 'hue', 'luminosity', 'soft-light', 'color-dodge'];
function one(o) {
  ctx.save();
  ctx.fillStyle = ctx.strokeStyle = o.c;
  switch (o.kind) {
    case 'rect': ctx.fillRect(Math.round(o.x), Math.round(o.y), Math.round(o.w), Math.round(o.h)); break;
    case 'frect': ctx.fillRect(o.x, o.y, o.w, o.h); ctx.lineWidth = 1 + o.a; ctx.strokeRect(o.x + 5, o.y + 5, o.w, o.h); break;
    case 'arc': ctx.beginPath(); ctx.arc(o.x, o.y, o.w / 2, 0, 7); ctx.fill(); break;
    case 'ring': ctx.lineWidth = o.h / 6; ctx.lineCap = 'round'; ctx.beginPath(); ctx.arc(o.x, o.y, o.w / 2, o.a, o.a + 4); ctx.stroke(); break;
    case 'text': ctx.font = `${by(o, 1, ['', 'italic ', 'condensed '])}${by(o, 2, [100, 300, 400, 500, 700, 900])} ${o.s / 3 + 8}px ${by(o, 0, FACES)}`; ctx.textAlign = by(o, 3, ['left', 'center', 'right']); ctx.textBaseline = by(o, 4, ['top', 'middle', 'alphabetic', 'bottom']); ctx.letterSpacing = by(o, 5, ['0px', '0px', '2px', '-1px']); ctx.fillText(by(o, 6, [`値 ${o.n} kW`, `bolt ${o.n}`, `⚡🔋☀️${o.n}🐱`, 'Wave ＡＢ ㎞/h']), o.x, o.y); break;
    case 'big': ctx.font = `bold ${o.s + 20}px ${by(o, 0, FACES)}`; ctx.fillText(String(o.n), o.x, o.y + 40); break;
    case 'rot': ctx.translate(o.x, o.y); ctx.rotate(o.a); ctx.font = `${o.s / 2 + 8}px ${by(o, 0, FACES)}`; ctx.fillText('回転🔥' + o.n, 0, 0); break;
    case 'line': ctx.lineWidth = 1.5; ctx.beginPath(); for (let i = 0; i < 40; i++) ctx.lineTo(o.x + i * 4, o.y + 20 * Math.sin(i * o.a)); ctx.stroke(); break;
    case 'grad': { const g = o.n % 3 ? ctx.createLinearGradient(o.x, o.y, o.x + o.w, o.y + o.h) : ctx.createRadialGradient(o.x + 30, o.y + 30, 0, o.x + 30, o.y + 30, o.w); g.addColorStop(0, o.c); g.addColorStop(1, o.d); ctx.fillStyle = g; ctx.fillRect(o.x, o.y, o.w, o.h); break; }
    case 'glow': ctx.shadowColor = o.d; ctx.shadowBlur = o.s / 3; ctx.shadowOffsetX = o.a; ctx.lineWidth = 3; ctx.beginPath(); ctx.moveTo(o.x, o.y); ctx.lineTo(o.x + o.w, o.y + o.h); ctx.stroke(); break;
    case 'clip': ctx.beginPath(); ctx.ellipse(o.x + 40, o.y + 30, 40, 25, o.a, 0, 7); ctx.clip(); for (let i = 0; i < 6; i++) { ctx.fillStyle = i % 2 ? o.c : o.d; ctx.fillRect(o.x + i * 14, o.y, 14, 70); } break;
    case 'sheet': sc.clearRect(0, 0, 70, 50); sc.fillStyle = o.c; sc.beginPath(); sc.arc(35, 25, 20, 0, 7); sc.fill(); ctx.drawImage(sheet, o.x, o.y, 70 + o.n % 40, 50); break;
    case 'poly': ctx.beginPath(); for (let i = 0; i < 5; i++) ctx.lineTo(o.x + 40 * Math.cos(o.a + i * 2.5), o.y + 40 * Math.sin(o.a + i * 2.5)); ctx.closePath(); ctx.fill(o.n % 2 ? 'evenodd' : 'nonzero'); break;
    case 'round': ctx.beginPath(); ctx.roundRect(o.x, o.y, o.w, o.h, 9); ctx.fill(); ctx.strokeStyle = o.d; ctx.lineWidth = 2; ctx.stroke(); break;
    case 'blend': ctx.globalCompositeOperation = pick(['lighter']); ctx.globalAlpha = .6; ctx.fillRect(o.x, o.y, o.w, o.h); break;
    case 'mode': ctx.globalCompositeOperation = by(o, 1, MODES); ctx.globalAlpha = .7; ctx.beginPath(); ctx.arc(o.x, o.y, o.w / 2, 0, 7); ctx.fill(); break;
    case 'layer': lc.globalAlpha = .1; lc.globalCompositeOperation = 'destination-out'; lc.fillRect(0, 0, 120, 90); lc.globalAlpha = 1; lc.globalCompositeOperation = 'source-over'; lc.fillStyle = o.c; lc.fillRect(o.n % 110, o.n % 70, 14, 14); if (o.n % 5 === 0) lc.drawImage(layer, -3, 2); ctx.drawImage(layer, o.x, o.y); break;
    case 'imgshadow': ctx.shadowColor = o.d; ctx.shadowBlur = o.s / 4; ctx.shadowOffsetY = 4; ctx.drawImage(sheet, o.x, o.y, o.w, o.h); break;
    case 'erase': ctx.translate(o.x, o.y); ctx.rotate(o.a); ctx.clearRect(0, 0, o.w, o.h / 2); break;
    case 'dash': ctx.setLineDash([6, 4]); ctx.lineDashOffset = o.a * 3; ctx.lineWidth = 2; ctx.strokeRect(o.x, o.y, o.w, o.h); break;
  }
  ctx.restore();
}
function setup(seed, share) { S = seed * 7919 + 1; over = share; for (let i = 0; i < 14; i++) items.push(make()); }
function draw() {
  const adding = rnd() < over;      // 全面を塗らずに描き足すコマ
  if (adding && rnd() < .3) { ctx.fillStyle = 'rgba(16,20,24,.15)'; ctx.fillRect(0, 0, 320, 240); }      // 残像
  if (adding && rnd() < .2) ctx.drawImage(canvas, I(-4, 4), I(-3, 3));                                     // 画面をずらす
  if (!adding && rnd() < .25) ctx.clearRect(0, 0, 320, 240);
  else if (!adding) { ctx.fillStyle = '#101418'; ctx.fillRect(0, 0, 320, 240); }
  for (let i = I(0, 3); i > 0 && items.length; i--) { const o = pick(items); o.x += R(-6, 6); o.y += R(-4, 4); o.n = I(0, 999); if (rnd() < .2) Object.assign(o, make()); }
  if (rnd() < .2 && items.length < 24) items.splice(I(0, items.length), 0, make());
  if (rnd() < .2) items.splice(I(0, items.length - 1), 1);
  (adding ? [pick(items)] : items).forEach(o => o && one(o));
}
