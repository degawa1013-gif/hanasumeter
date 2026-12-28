// マフラーを編む車: 走った 1 分が、編み物の 1 段。エンジンが休んでいた分は緑、回っていた分は、ゆっくりなら橙、忙しければ紅。半々の 1 分は、市松の段になる。
// 数字も編み込み: この走行で、エンジンが休んでいた割合。右の毛糸玉は、いまの糸。車を停めると、これまで編んだマフラーの全体が見える。
// 編んだ分は、裏のプログラム muffler が何日でも覚えている。1 段は 4 ミリ、450 段で 1 本（180cm）
const ja = car.info.language === 'ja', W = 10, H = 8, COLS = 32, ROWS = 24, TOP = 48, FULL = 450;
const WOOL = { r: '#2b7a60', a: '#e2913f', b: '#cc5733', c: '#9d2d30', o: '#cbb692', w: '#fdf6e6', n: '#2a1a16' };        // o: 編みはじめの、染めていない毛糸
const FIG = { 0: '.11111. 1111111 11...11 11...11 11...11 11...11 11...11 11...11 11...11 1111111 .11111.', 1: '...11.. ..111.. .1111.. ...11.. ...11.. ...11.. ...11.. ...11.. ...11.. .111111 .111111', 2: '.11111. 1111111 11...11 .....11 ....111 ...111. ..111.. .111... 111.... 1111111 1111111',
  3: '.11111. 1111111 11...11 .....11 ..1111. ..1111. .....11 .....11 11...11 1111111 .11111.', 4: '....111 ...1111 ..11.11 .11..11 11...11 11...11 1111111 1111111 .....11 .....11 .....11', 5: '1111111 1111111 11..... 11..... 111111. 1111111 .....11 .....11 11...11 1111111 .11111.',
  6: '..1111. .111111 111.... 11..... 111111. 1111111 11...11 11...11 11...11 1111111 .11111.', 7: '1111111 1111111 .....11 ....111 ....11. ...111. ...11.. ..111.. ..11... ..11... ..11...', 8: '.11111. 1111111 11...11 11...11 .11111. .11111. 11...11 11...11 11...11 1111111 .11111.',
  9: '.11111. 1111111 11...11 11...11 11...11 1111111 .111111 .....11 ....111 111111. .1111..', '%': '...... ...... ...... ...... 11...1 11..11 ...11. ..11.. .11... 11..11 1...11' };

// ---- 毛糸 ----
const tone = (hex, k) => { const n = parseInt(hex.slice(1), 16), f = c => Math.round(k <= 1 ? c * k : c + (255 - c) * (k - 1)); return `rgb(${f(n >> 16)},${f(n >> 8 & 255)},${f(n & 255)})`; };
function stitch(colour) {                                    // メリヤス編みの 1 目: 左右から寄りかかる、2 枚の葉
  const s = new OffscreenCanvas(W + 4, H + 8), S = s.getContext('2d');
  for (const m of [1, -1]) {
    S.save(); S.translate(W / 2 + 2, 0); S.scale(m, 1); S.translate(-W * 0.25, 7); S.rotate(-0.42);
    S.fillStyle = tone(colour, 0.5); S.beginPath(); S.ellipse(0, 0, 3.1, 6.6, 0, 0, 7); S.fill(); S.fillStyle = colour; S.beginPath(); S.ellipse(0, -0.2, 2.45, 5.9, 0, 0, 7); S.fill();
    S.lineCap = 'round'; S.strokeStyle = tone(colour, 1.35); S.lineWidth = 0.9; S.beginPath(); S.moveTo(-0.7, -4); S.lineTo(-0.7, 2.8); S.stroke(); S.strokeStyle = tone(colour, 0.78); S.lineWidth = 0.6; S.beginPath(); S.moveTo(0.9, -4); S.lineTo(0.9, 4); S.stroke(); S.restore();
  }
  return s;
}
const YARN = {}; for (const k in WOOL) YARN[k] = stitch(WOOL[k]);
// 段の符号: r 休み、a b c 回転の低い・ふつう・高い、A B C は半々で、休みと 1 目おきに
const wool = (row, i) => row === row.toUpperCase() && row !== 'O' ? (i & 1 ? 'r' : row.toLowerCase()) : row;

const known = x => typeof x === 'number' && !Number.isNaN(x);
const cloth = new OffscreenCanvas(320, ROWS * H + 8), K = cloth.getContext('2d'); let knitted = '';
function knit(rows, share) {                                 // rows: 新しい段が先
  const text = !known(share) ? '' : `${Math.round(share * 100)}`, grid = Array.from({ length: ROWS }, () => Array(COLS).fill('')), cells = [], wide = [...text].length * 8 - 1 + (text.length < 3 ? 8 : 0);
  let x = Math.round((COLS - wide) / 2); for (const c of text ? text + (text.length < 3 ? '%' : '') : '') { if (c === '%') x++; FIG[c].split(' ').forEach((r, j) => [...r].forEach((b, i) => { if (b === '1') cells.push([x + i, 6 + j]); })); x += 8; }
  for (const [i, j] of cells) for (let a = -1; a < 2; a++) for (let b = -1; b < 2; b++) if (grid[j + b]?.[i + a] === '') grid[j + b][i + a] = 'n'; for (const [i, j] of cells) grid[j][i] = 'w';        // 数字のまわりは、濃い糸で 1 目ふちどる
  K.fillStyle = '#1d120e'; K.fillRect(0, 0, 320, ROWS * H + 8); for (let j = 0; j < ROWS; j++) for (let i = 0; i < COLS; i++) K.drawImage(YARN[grid[j][i] || wool(rows[j] || 'o', i)], i * W - 2, j * H - 4);
}

// ---- 見本: ハイブリッドで町なかを走った、3 時間半ぶん ----
const MADE = 'rrraabrrbrrraarrArrbbarrrraabcbbarrrrArrrabbarrrraarrrBrrabbcbbbarrarrrraabrrrrAbbarrraarrrrabbcccbbabarrrraarrrArraabbrrrrabbarraarrrBbbarrrrrraabbarrrArrrabbcbbarrraabrrrrraarrrbbarrArrraabbbcbbarrrraarrrrabbarrr';
let since = performance.now();
function now() {                                             // { rows, share, part, on, yarn }
  const on = Number.isNaN(car.rpm) ? null : car.rpm > 100, M = shared.muffler; if (M && !car.demo) return { ...M, on, today: M.day === new Date().toDateString() ? M.today : 0 };       // on: null は、まだ分からない
  if (!car.demo) return { rows: '', share: NaN, part: 0, on, today: 0, done: 0 };
  const run = !(car.speed < 25); return { rows: MADE, share: 0.62, part: Math.min(1, (performance.now() - since) / 60000 + 0.4), on: car.live && run, yarn: run ? 'a' : 'r', today: 31, done: 0 };
}

const table = (night, h = 240) => { ctx.fillStyle = night ? '#1a120d' : '#efe5d2'; ctx.fillRect(0, 0, 320, h); };
function ball(x, y, r, colour) {                             // 毛糸玉: 向きのちがう 3 巻き
  ctx.save(); ctx.beginPath(); ctx.arc(x, y, r, 0, 7); ctx.fillStyle = tone(colour, 0.62); ctx.fill(); ctx.clip(); ctx.translate(x, y); ctx.lineWidth = r * 0.15;
  for (const [turn, from, k] of [[0.35, -1.1, 0.88], [-0.95, 0, 1], [1.15, 0.25, 1.1]]) {
    ctx.save(); ctx.rotate(turn); ctx.beginPath(); ctx.rect(-r * 1.2, r * from, r * 2.4, r * 2.4); ctx.clip(); if (from > -1) { ctx.fillStyle = tone(colour, 0.55); ctx.fillRect(-r * 1.2, r * from, r * 2.4, r * 2.4); }
    for (let i = 0; i < 9; i++) { const v = r * (from + 0.1 + i * 0.2); ctx.strokeStyle = tone(colour, i & 1 ? k * 0.92 : Math.min(1.25, k * 1.06)); ctx.beginPath(); ctx.moveTo(-r * 1.1, v + r * 0.1); ctx.quadraticCurveTo(0, v - r * 0.3, r * 1.1, v + r * 0.1); ctx.stroke(); } ctx.restore();
  }
  ctx.restore();
}
function road(m, night) {
  const key = m.rows.slice(-ROWS) + Math.round(m.share * 100); if (key !== knitted) { knit([...m.rows.slice(-ROWS)].reverse().join(''), m.share); knitted = key; }
  table(night, TOP + 4); const colour = m.on ? m.yarn && m.yarn !== 'r' ? m.yarn : 'a' : 'r', y = 38, edge = Math.round(COLS * (1 - Math.min(1, m.part || 0)));
  ctx.strokeStyle = WOOL[colour]; ctx.lineWidth = 3.4; ctx.lineCap = 'round'; ctx.beginPath(); ctx.moveTo(edge * W + 6, y + 6); ctx.bezierCurveTo(edge * W + 40, y - 26, 240, y + 2, 276, 26); ctx.stroke(); ball(289, 21, 20, WOOL[colour]);        // 玉からのびる糸
  ctx.drawImage(cloth, 0, TOP);
  for (let i = edge; i < COLS; i++) ctx.drawImage(YARN[colour], i * W - 2, TOP - H - 4);                                                                   // 編んでいる段は、右から
  const g = ctx.createLinearGradient(0, y - 5, 0, y + 6); g.addColorStop(0, '#f3dcae'); g.addColorStop(0.45, '#cf9f5c'); g.addColorStop(1, '#7c5226'); ctx.fillStyle = g; ctx.beginPath(); ctx.roundRect(-10, y - 5, 256, 10, 5); ctx.fill();         // 竹の針
  ctx.lineWidth = 3; for (let i = 0; i < 24; i++) { ctx.strokeStyle = tone(WOOL[i >= edge ? colour : wool(m.rows.at(-1) || 'o', i)], i & 1 ? 0.92 : 1.08); ctx.beginPath(); ctx.moveTo(i * W + 3, y + 8); ctx.quadraticCurveTo(i * W + 1, y - 9, i * W + 7, y - 6); ctx.stroke(); }
  if (night) { ctx.fillStyle = 'rgba(8,4,2,0.42)'; ctx.fillRect(0, TOP - 14, 320, 206); }
  ctx.textBaseline = 'alphabetic'; ctx.textAlign = 'left'; ctx.fillStyle = night ? '#e4cfa9' : '#43291e'; ctx.font = '26px "Klee One"'; ctx.fillText(m.on === null ? car.has('rpm') ? ja ? '読んでいます' : 'reading' : ja ? '回転を言わない車' : 'no engine speed' : m.on ? ja ? 'エンジン 仕事中' : 'engine at work' : ja ? 'エンジン お休み' : 'engine resting', 10, 25);
  if (!known(m.share)) return; const say = ja ? 'エンジンが休んだ割合' : 'engine at rest, this drive'; ctx.font = '17px "Klee One"'; const w = ctx.measureText(say).width + 26, x = 160 - w / 2;                                    // 縫いつけた布のふだ
  ctx.fillStyle = 'rgba(20,8,4,0.4)'; ctx.fillRect(x + 1, 209, w, 25); ctx.fillStyle = night ? '#8f8068' : '#f7efdc'; ctx.fillRect(x, 207, w, 25); ctx.fillStyle = '#3a231a'; ctx.textAlign = 'center'; ctx.fillText(say, 160, 225);
  ctx.strokeStyle = WOOL.c; ctx.lineWidth = 1.6; ctx.setLineDash([3, 3]); ctx.beginPath(); ctx.moveTo(x + 5, 209); ctx.lineTo(x + 5, 231); ctx.moveTo(x + w - 5, 209); ctx.lineTo(x + w - 5, 231); ctx.stroke(); ctx.setLineDash([]);
}
// ---- 走っていないときは、これまでの全部。まんなかで折って、壁の釘に掛けてある ----
const STEP = 0.78, PEG = [84, 24];                           // 1 段の高さ
const hang = (y, side) => { const k = Math.min(1, y / 46), e = k * k * (3 - 2 * k); return [PEG[0] + side * (6 + 19 * e + y * 0.05), 22 + 27 * e]; };      // [まんなか, 幅]
function shadow(n, side) { ctx.beginPath(); for (let y = 0; y <= n * STEP + 9; y += 6) { const [x, w] = hang(y, side); ctx.lineTo(x - w / 2 + 6, PEG[1] + y + 6); } for (let y = n * STEP + 9; y >= 0; y -= 6) { const [x, w] = hang(y, side); ctx.lineTo(x + w / 2 + 6, PEG[1] + y + 6); } ctx.fill(); }
function tail(rows, side, night) {                           // rows: 折り目から先へ
  const n = rows.length, dim = night ? 0.66 : 1, end = n * STEP, [ex, ew] = hang(end, side); ctx.lineCap = 'round'; ctx.lineWidth = 2.2;
  for (let i = 0; i < 11; i++) { const x = ex - ew / 2 + 2.5 + i * (ew - 5) / 10; ctx.strokeStyle = tone(WOOL[wool(rows[n - 1] ?? 'o', i)], (i & 1 ? 0.82 : 1) * dim); ctx.beginPath(); ctx.moveTo(x, PEG[1] + end - 1); ctx.quadraticCurveTo(x + side, PEG[1] + end + 6, x + (i % 3 - 1) * 1.6, PEG[1] + end + 14); ctx.stroke(); }
  for (let i = 0; i < n; i++) { const y = i * STEP, [x, w] = hang(y, side), r = rows[i]; ctx.fillStyle = tone(WOOL[wool(r, i)], dim * (side < 0 ? 1 : 0.86)); ctx.fillRect(x - w / 2, PEG[1] + y, w, STEP + 0.6); }
  for (let j = 0; j < 8; j++) { const fold = j === 2 || j === 5; ctx.strokeStyle = `rgba(30,10,4,${fold ? 0.3 : 0.13})`; ctx.lineWidth = fold ? 3 : 1; ctx.beginPath(); for (let y = 0; y <= end; y += 8) { const [x, w] = hang(y, side); ctx.lineTo(x - w / 2 + w * (j + 0.5) / 8, PEG[1] + y); } ctx.stroke(); }      // 編み目のうねと、布のたるみ
}
function whole(m, night) {
  table(night); const n = Math.min(FULL, m.rows.length), half = Math.ceil(n / 2), ink = night ? '#e7cfa6' : '#43291e', soft = night ? '#a58e6c' : '#7d6349', low = PEG[1] + FULL / 2 * STEP, x = 172;
  ctx.strokeStyle = night ? '#6e5a41' : '#a68c6a'; ctx.lineWidth = 1.5; ctx.setLineDash([5, 5]); ctx.beginPath(); ctx.moveTo(26, low); ctx.lineTo(150, low); ctx.stroke(); ctx.setLineDash([]); ctx.textBaseline = 'alphabetic'; ctx.textAlign = 'left';
  ctx.fillStyle = soft; ctx.font = '17px "Klee One"'; ctx.fillText(ja ? 'ここまで編んだら完成' : 'finished when it’s here', 24, low + 21);
  if (n) { ctx.fillStyle = night ? 'rgba(0,0,0,0.4)' : 'rgba(70,40,20,0.2)'; shadow(half, 1); shadow(n - half, -1); tail(m.rows.slice(0, half), 1, night); tail([...m.rows.slice(half)].reverse().join(''), -1, night); }
  const g = ctx.createRadialGradient(PEG[0] - 4, PEG[1] - 6, 1, PEG[0], PEG[1], 13); g.addColorStop(0, night ? '#a5713e' : '#e3ad6e'); g.addColorStop(1, '#5a3214'); ctx.fillStyle = 'rgba(30,12,4,0.3)'; ctx.beginPath(); ctx.arc(PEG[0] + 2, PEG[1] + 3, 12, 0, 7); ctx.fill(); ctx.fillStyle = g; ctx.beginPath(); ctx.arc(PEG[0], PEG[1], 12, 0, 7); ctx.fill();      // 釘
  const cm = Math.round(n * 0.4), t = Math.round((m.today || 0) * 0.4); ctx.fillStyle = ink; ctx.font = `${cm > 99 ? 58 : 84}px "Klee One"`; ctx.fillText(cm, x - 4, 104); const w = ctx.measureText(String(cm)).width; ctx.font = '26px "Klee One"'; ctx.fillText('cm', x + w, 104);
  ctx.font = '22px "Klee One"'; const l = [!car.live && car.state !== 'off' ? ja ? '車を待ってる' : 'no car yet' : t ? ja ? `きょう ${t}cm` : `today ${t} cm` : ja ? 'まだこれから' : 'just begun', ja ? `あと ${180 - cm}cm` : `${180 - cm} cm to go`]; if (m.done) l.push(ja ? `${m.done} 本できた` : `finished: ${m.done}`);
  l.forEach((s, i) => ctx.fillText(s, x, 144 + i * 29));
}
function none(night) {                                       // 電気自動車: 毛糸玉だけ
  table(night); for (const [x, y, r, c] of [[118, 84, 40, 'a'], [204, 88, 36, 'r'], [160, 116, 34, 'c']]) ball(x, y, r, WOOL[c]); if (night) { ctx.fillStyle = 'rgba(8,4,2,0.42)'; ctx.fillRect(0, 0, 320, 240); } ctx.textBaseline = 'alphabetic'; ctx.textAlign = 'center'; ctx.fillStyle = night ? '#e7cfa6' : '#43291e'; ctx.font = '26px "Klee One"';
  (ja ? ['エンジンのない車では', '編むものがありません'] : ['no engine in this car,', 'so nothing to knit']).forEach((s, i) => ctx.fillText(s, 160, 188 + i * 32));
}
function draw() { const h = new Date().getHours(), night = h >= 18 || h < 6; if (car.info.kind === 'electric') return none(night); const m = now(); if (car.state === 'driving') road(m, night); else whole(m, night); }

// ===== hana.program: muffler =====
// 1 分ごとに 1 段。エンジンが休んでいた秒と回っていた秒を数え、長かったほうの糸で編む。覚えるのは、段の色の並びだけ
let { rows, day, today, done } = JSON.parse(localStorage.getItem('muffler') ?? '{"rows":"","day":"","today":0,"done":0}');
let rest = 0, run = 0, turns = 0, at = Date.now(), trip = [0, 0], start = car.info.kind === 'electric' ? 0 : car.trip.start;
const run1 = () => { const r = turns / Math.max(1, run); return r < 1500 ? 'a' : r < 2300 ? 'b' : 'c'; };
function tell() { const all = trip[0] + trip[1]; shared.muffler = { rows, share: all > 60 ? trip[0] / all : null, part: (rest + run) / 60, yarn: run ? run1() : 'a', day, today, done }; }
if (!car.demo) tell();                                       // 起きたらすぐ、編みかけを見せる
function update() {
  const now = Date.now(), s = Math.min(6, (now - at) / 1000); at = now; if (car.info.kind === 'electric' || car.demo || !car.driving || Number.isNaN(car.rpm)) return;
  if (Math.abs(car.trip.start - start) > 60e3) { start = car.trip.start; trip = [0, 0]; }                                       // 新しい走行
  if (car.rpm > 100) { run += s; trip[1] += s; turns += car.rpm * s; } else { rest += s; trip[0] += s; }
  if (rest + run >= 60) {
    const k = rest / (rest + run), d = new Date().toDateString(); if (d !== day) { day = d; today = 0; } today++;
    rows += k > 0.65 ? 'r' : k > 0.35 ? run1().toUpperCase() : run1(); if (rows.length > 450) { done++; rows = rows.slice(450); }
    rest = run = turns = 0; localStorage.setItem('muffler', JSON.stringify({ rows, day, today, done }));
  }
  tell();
}
