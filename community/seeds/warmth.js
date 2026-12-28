// 電池はあったまってるか: 画面が窓ガラス。電池が冷たいほど霜が広がり、あたたまると溶けて奥の灯りが見える。
let seed = 7; const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
const segs = [];                                                    // [x1, y1, x2, y2, 出てくる冷たさ 0-1, 太さの組]
function fern(x, y, a, len, depth, birth, reach) {
  const n = Math.max(2, Math.round(len / 6)), step = len / n;
  for (let i = 0; i < n; i++) {
    a += (rnd() - 0.5) * 0.12;
    const nx = x + Math.cos(a) * step, ny = y + Math.sin(a) * step, b = birth + (i / n) * reach;
    segs.push([x, y, nx, ny, b, depth]);
    x = nx; y = ny;
    if (depth < 2) [-1, 1].forEach(s => { if (rnd() < 0.85) fern(x, y, a + s * 1.02, (len - i * step) * (depth ? 0.34 : 0.4) * (0.7 + rnd() * 0.5), depth + 1, b + 0.03, reach * 0.35); });
  }
}
for (let i = 0; i < 26; i++) {
  const p = (i + rnd() * 0.7) / 26 * 1120, L = 34 + rnd() * 60;
  const [x, y] = p < 320 ? [p, 0] : p < 560 ? [320, p - 320] : p < 880 ? [880 - p, 240] : [0, 1120 - p];
  fern(x, y, Math.atan2(120 - y, 160 - x) + (rnd() - 0.5) * 0.9, L, 0, 0, 1);
}
let paths = null, pathsFor = -1;
function frost(f) {                                                 // f: 0 なし .. 1 いちめん
  if (Math.abs(f - pathsFor) > 0.02) {
    pathsFor = f; paths = [[], [], []]; const n = [0, 0, 0];
    for (const [x1, y1, x2, y2, b, d] of segs) if (b < f * 1.05) {
      if (n[d]++ % 2000 === 0) paths[d].push(new Path2D());         // 1 つの Path に描けるのは 24,000 点まで。太さのある線は、1 本で何点にもなる
      paths[d].at(-1).moveTo(x1, y1); paths[d].at(-1).lineTo(x2, y2);
    }
  }
  const g = ctx.createRadialGradient(160, 120, 40 + (1 - f) * 110, 160, 120, 205);
  g.addColorStop(0, 'rgba(190,220,240,0)'); g.addColorStop(1, `rgba(200,226,244,${0.15 + f * 0.45})`);
  ctx.fillStyle = g; ctx.fillRect(0, 0, 320, 240);
  ctx.strokeStyle = '#eef8ff'; ctx.lineCap = 'round';
  [[1.8, 0.9], [1.1, 0.7], [0.7, 0.5]].forEach(([w, al], i) => { ctx.lineWidth = w; ctx.globalAlpha = al; paths[i].forEach(p => ctx.stroke(p)); });
  ctx.globalAlpha = 1;
}
const mix = (a, b, k) => 'rgb(' + a.map((v, i) => Math.round(v + (b[i] - v) * k)).join(',') + ')';
const put = (s, x, y, size, w, color, halo) => {
  ctx.font = `${w} ${size}px "Zen Maru Gothic"`; ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic';
  if (halo) { ctx.strokeStyle = halo; ctx.lineWidth = 7; ctx.lineJoin = 'round'; ctx.strokeText(s, x, y); }
  ctx.fillStyle = color; ctx.fillText(s, x, y);
};
function draw() {
  const T = car.temp, known = isFinite(T);
  const warm = known ? Math.max(0, Math.min(1, (T - 2) / 20)) : 0, f = known ? Math.max(0, Math.min(1, (22 - T) / 22)) : 0;
  const night = (h => h >= 17 || h < 6)(new Date().getHours()), hot = known && T >= 45;
  // 窓の奥: 冷たい夜の青から、あたたかい灯りへ
  const g = ctx.createRadialGradient(160, 130, 10, 160, 130, 210), dim = night ? 0.8 : 1;
  const near = hot ? [190, 34, 16] : [214, 104, 20], far = hot ? [80, 6, 6] : [104, 34, 10];
  g.addColorStop(0, mix([22, 62, 104].map(v => v * dim), near.map(v => v * dim), warm));
  g.addColorStop(1, mix([8, 26, 52].map(v => v * dim), far.map(v => v * dim), warm));
  ctx.fillStyle = g; ctx.fillRect(0, 0, 320, 240);
  if (!known) { put('電池の温度は', 160, 112, 30, 700, '#dbe8f2'); put('車をONにすると出ます', 160, 152, 26, 500, '#dbe8f2'); return; }
  if (f > 0) frost(f);
  const halo = mix([14, 42, 74].map(v => v * dim), near.map(v => v * dim * 0.62), warm);
  const [word, note] = T < 0 ? ['こごえてる', '走れる。距離は短め'] : T < 10 ? ['冷えてる', '走るのは大丈夫。急速は遅め']
    : T < 20 ? ['まだ少し冷たい', '大丈夫。急速はやや遅め'] : T < 45 ? ['あったまってる', '電池は元気。急速もOK'] : ['熱い', '急速は少し休ませてから'];
  put(word, 160, 66, word.length > 6 ? 36 : 42, 900, '#ffffff', halo);
  const s = Math.round(T) + '', y = 158;
  put(s, 146, y, 100, 900, '#ffffff', halo);
  ctx.font = '900 100px "Zen Maru Gothic"'; const w = ctx.measureText(s).width;
  put('℃', 146 + w / 2 + 26, y, 40, 700, '#ffffff', halo);
  const d = car.trip.tempMax >= 0 || car.trip.tempMax < 0 ? T - car.trip.tempStart : NaN;
  put(car.driving && d >= 1 ? `出発から ${Math.round(d)}℃ 上がった` : note, 160, 202, 24, 700, '#ffffff', halo);
}
