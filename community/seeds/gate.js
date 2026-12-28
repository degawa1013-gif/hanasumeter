// いま何速？: アルミの板のみぞを、木の玉が動く。いまの段は、右に大きく。
// 段を教えてくれる車は少ない。でも「回転 ÷ 速さ」は段ごとにいつも同じなので、裏のプログラム gears が、走るうちに見つけて覚える（10 分ほど。車を切っても忘れない）。
// 覚えた段から、板の数字に墨が入る。クラッチを切っている間と停まっている間は、分からないので「–」
const ja = car.info.language === 'ja', X = [47, 99, 151], TOP = 58, MID = 119, END = 180, SLOT = 21;
const plate = new OffscreenCanvas(320, 240), B = plate.getContext('2d');
// 彫った数字。丸い刃で彫るので、線の太さは同じで、端はまるい（100 x 140 の枠）
const FIG = { 1: 'M30 34L56 14V126', 2: 'M16 42C16 4 84 4 84 42C84 72 18 92 16 126H86', 3: 'M18 14H80L48 56C98 56 94 126 48 126C30 126 18 116 14 102', 4: 'M64 126V14L12 90H90', 5: 'M80 14H28L20 64C40 48 86 54 86 90C86 134 28 136 14 106', 6: 'M72 14C32 28 14 62 14 90C14 138 86 138 86 90C86 48 24 48 15 82', '–': 'M22 72H78', R: 'M20 126V14H52C90 14 90 70 52 70H20M52 70L86 126' };
for (const k in FIG) FIG[k] = new Path2D(FIG[k]);
let painted = '';

function engrave(c, what, x, y, size, ink, night, full) {     // x: まんなか、y: 上
  const k = size / 140, line = full ? 20 : 21; c.save(); c.translate(x - 50 * k, y); c.scale(k, k); c.lineCap = 'round'; c.lineJoin = 'round'; c.lineWidth = line;
  c.save(); c.translate(1.2 / k, 1.6 / k); c.strokeStyle = night ? 'rgba(255,255,255,0.12)' : 'rgba(255,255,255,0.95)'; c.stroke(FIG[what]); c.restore();       // 下のふちが光る
  c.strokeStyle = night ? '#0c0d0e' : '#7d848a'; c.stroke(FIG[what]);
  if (ink) { c.lineWidth = line - 1.6 / k; c.strokeStyle = ink; c.stroke(FIG[what]); }
  c.restore();
}
function paint(night, known, six) {
  const g = B.createLinearGradient(0, 0, 320, 240);
  for (const [at, c] of night ? [[0, '#3a3e42'], [0.5, '#25282b'], [1, '#33373a']] : [[0, '#e6e9eb'], [0.35, '#c3c8cc'], [0.6, '#dfe3e5'], [1, '#b2b8bd']]) g.addColorStop(at, c);
  B.fillStyle = g; B.fillRect(0, 0, 320, 240);
  let s = 7; const rnd = () => (s = s * 16807 % 2147483647) / 2147483647;                   // ヘアライン
  for (let y = 0; y < 240; y++) { const v = rnd(); B.fillStyle = v > 0.5 ? `rgba(255,255,255,${(v - 0.5) * (night ? 0.07 : 0.5)})` : `rgba(20,30,40,${(0.5 - v) * (night ? 0.3 : 0.16)})`; B.fillRect(0, y, 320, 1); }
  // みぞ
  const slots = (dx, dy, w, c) => { B.save(); B.translate(dx, dy); B.lineWidth = w; B.strokeStyle = c; B.lineCap = 'round'; B.beginPath(); for (const x of X) { B.moveTo(x, TOP); B.lineTo(x, END); } B.stroke(); B.lineCap = 'butt'; B.beginPath(); B.moveTo(X[0], MID); B.lineTo(X[2], MID); B.stroke(); B.restore(); };
  slots(1.2, 1.8, SLOT + 1, night ? 'rgba(255,255,255,0.16)' : '#ffffff'); slots(-0.6, -0.8, SLOT + 1, night ? '#000' : '#858c92'); slots(0, 0, SLOT, '#17191c'); slots(0.8, 1.6, SLOT - 7, '#24272b');
  for (const [x, y] of [[13, 13], [307, 13], [13, 227], [307, 227]]) {                       // 六角穴のねじ
    B.fillStyle = night ? '#17191b' : '#8d949a'; B.beginPath(); B.arc(x, y, 7.5, 0, 7); B.fill(); B.fillStyle = night ? '#4a4f54' : '#eef0f1'; B.beginPath(); B.arc(x - 0.5, y - 0.7, 6.3, 0, 7); B.fill();
    B.fillStyle = night ? '#0c0d0e' : '#30353a'; B.beginPath(); for (let i = 0; i < 6; i++) B.lineTo(x + 3.4 * Math.cos(i * Math.PI / 3 + 0.3), y + 3.4 * Math.sin(i * Math.PI / 3 + 0.3)); B.fill();
  }
  const ink = night ? '#e8a13c' : '#17191c'; ['1', '2', '3', '4', '5', six ? '6' : 'R'].forEach((n, i) => engrave(B, n, X[i >> 1], i % 2 ? 210 : 8, 22, known.includes(+n) ? ink : null, night));
}

// ---- 木の玉。となりの列へは、いちどまんなかの横みぞまで戻ってから ----
let px = X[1], py = MID, tx = X[1], ty = MID, last = 0, busy = false;
function ball(night) {
  ctx.fillStyle = 'rgba(0,0,0,0.38)'; ctx.beginPath(); ctx.ellipse(px + 5, py + 8, 23, 21, 0, 0, 7); ctx.fill();
  const g = ctx.createRadialGradient(px - 8, py - 10, 2, px, py, 23);
  for (const [at, c] of night ? [[0, '#c98a52'], [0.35, '#7a4420'], [1, '#2a1408']] : [[0, '#f2b877'], [0.3, '#b5692f'], [0.75, '#7c3f18'], [1, '#45210b']]) g.addColorStop(at, c);
  ctx.fillStyle = g; ctx.beginPath(); ctx.arc(px, py, 22, 0, 7); ctx.fill();
  ctx.save(); ctx.beginPath(); ctx.arc(px, py, 21, 0, 7); ctx.clip(); ctx.strokeStyle = 'rgba(60,24,6,0.28)'; ctx.lineWidth = 1.4;                                   // 木目
  for (let i = 0; i < 5; i++) { ctx.beginPath(); ctx.ellipse(px + 14, py + 16, 9 + i * 7, 6 + i * 6, -0.7, 0, 7); ctx.stroke(); } ctx.restore();
  ctx.fillStyle = night ? 'rgba(255,230,190,0.4)' : 'rgba(255,255,255,0.75)'; ctx.beginPath(); ctx.ellipse(px - 8, py - 11, 6.5, 4, -0.6, 0, 7); ctx.fill();
}
function move(dt) {
  let left = dt * 620; const go = (from, to) => { const d = to - from, s = Math.sign(d) * Math.min(Math.abs(d), left); left -= Math.abs(s); return from + s; };
  if (px !== tx) { if (py !== MID) py = go(py, MID); if (left > 0) px = go(px, tx); }
  if (px === tx && left > 0) py = go(py, ty);
  return px !== tx || py !== ty;
}

// ---- いまの段 ----
const SAMPLE = { k: [[1, 125], [2, 70], [3, 46], [4, 35], [5, 28]] };      // 見本の車は、よくある 5 段のつもり
let shown = 0, begun = false, heard = '', heardAt = 0, lastK = NaN, hush = 0;
function gear(l) {                                           // l: [何速, 回転 ÷ 速さ] の表
  const v = car.speed, r = car.rpm; if (!(v > 5) || !(r > 600)) { lastK = NaN; return 0; }
  const now = performance.now(); if (`${v} ${r}` === heard && now - heardAt < 900) return shown; heard = `${v} ${r}`; heardAt = now;
  const k = Math.log(r / v), two = l.find(([g]) => g === 2); let g = 0, off = 9;
  if (two && k > Math.log(two[1]) + 0.27) g = 1;             // 2 速よりずっと大きい: 1 速（半クラッチも）
  else for (const [n, x] of l) { const d = Math.abs(k - Math.log(x)), room = Math.min(0.4, ...l.filter(o => o[0] !== n).map(o => Math.abs(Math.log(o[1] / x)))); if (d < off && (car.demo || d < Math.min(0.16, room * 0.42))) { off = d; g = n; } }
  const calm = car.demo || g === 1 || Math.abs(k - lastK) < 0.09; lastK = k; hush = calm && g ? 0 : hush + 1;                   // 2 回つづけて同じ比なら、つながっている
  return calm && g ? g : hush > 2 ? 0 : shown;               // 1 回だけ外れた読みで、玉を戻さない
}
function draw() {
  const h = new Date().getHours(), night = h >= 18 || h < 6, G = car.demo ? SAMPLE : shared.gears, none = car.info.kind === 'electric', l = G?.k ?? [], known = l.map(([g]) => g); if (known.includes(2)) known.push(1);
  const key = `${night} ${known}`; if (key !== painted) { paint(night, known, known.includes(6)); painted = key; }
  shown = none ? 0 : gear(l); tx = shown ? X[Math.min(2, (shown - 1) >> 1)] : X[1]; ty = shown ? shown % 2 ? TOP : END : MID; if (!begun) { begun = true; px = tx; py = ty; } if (px !== tx || py !== ty) go();
  ctx.drawImage(plate, 0, 0); engrave(ctx, shown || '–', 254, 34, 132, night ? '#ffb347' : '#17191c', night, true); ball(night);
  const say = car.state === 'off' ? ja ? 'おつかれさま' : 'see you' : !car.live ? ja ? '車を待ってる' : 'waiting' : none ? ja ? '段のない車' : 'no gears here' : !car.has('rpm') ? ja ? '回転が出ない' : 'no revs given' : shown ? ja ? '速' : 'gear' : G?.mixed ? ja ? '段がない車？' : 'no steps?' : !l.length ? ja ? 'おぼえ中' : 'learning' : car.speed < 1 ? ja ? '停車中' : 'standing' : ja ? 'クラッチ' : 'clutch';
  ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic'; ctx.fillStyle = night ? '#d9a55f' : '#2a2f34'; ctx.font = `bold ${shown ? 32 : 22}px sans-serif`; ctx.fillText(say, 254, 212, 112);
}
function go() { if (busy) return; busy = true; last = performance.now(); requestAnimationFrame(function step() { const now = performance.now(), more = move(Math.min(0.1, (now - last) / 1000)); last = now; draw(); if (more) requestAnimationFrame(step); else busy = false; }); }
car.refresh = 0.5;

// ===== hana.program: gears =====
// 段をおぼえる。クラッチがつながっていれば、回転 ÷ 速さ は段ごとに決まった値になる。その値を集めて、大きい順にならべると 1、2、3 速 ...
// 1 速はすぐ終わるので、値が落ち着かない。そこで、走り出しの回転と速さから見当をつけておく
car.refresh = 0.5;
let { sets, starts } = JSON.parse(localStorage.getItem('gears') ?? '{"sets":[],"starts":[]}');       // sets: 段ごとに { k: 比の対数, n: 見た回数, e: ばらつき }、starts: 走り出しの比。1 速の見当
const WIDEST = [1, 0.74, 0.56, 0.43, 0.37, 0.31];            // 1→2、2→3 ... の開き（比の対数）は、どの車でもこれより小さい
let was = { k: NaN, v: 0, r: 0, at: 0 }, off = null, heard = '', saved = 0;
function meet(k) {                                           // 近い値の組に入れる。なければ新しい組。近づきすぎた組は、ひとつにする
  let s = sets.find(s => Math.abs(s.k - k) < 0.05); if (!s) { if (sets.length > 13) sets.splice(sets.indexOf(sets.reduce((a, b) => b.n < a.n ? b : a)), 1); sets.push(s = { k, n: 0, e: 0 }); }
  s.n++; s.e += (Math.abs(k - s.k) - s.e) / Math.min(s.n, 60); s.k += (k - s.k) / Math.min(s.n, 60); const o = sets.find(o => o !== s && Math.abs(o.k - s.k) < 0.08);
  if (o) { s.e = (s.e * s.n + o.e * o.n) / (s.n + o.n); s.k = (s.k * s.n + o.k * o.n) / (s.n + o.n); s.n += o.n; sets.splice(sets.indexOf(o), 1); }
}
// 段があれば、比は 1 % もばらつかない。段のない変速機（CVT）では、どの値も同じくらい出るので、ばらつきが大きい
const loose = () => { let n = 0, e = 0; for (const s of sets) if (s.n >= 10) { n += s.n; e += s.n * s.e; } return n > 150 && e / n > 0.015; };
function known() {
  const all = sets.reduce((a, s) => a + s.n, 0), l = sets.filter(s => s.n >= 10 && s.n > all * 0.012).map(s => s.k).sort((a, b) => b - a); if (!l.length || starts.length < 3) return [];
  // いちばん大きい値が 1 速の見当からどれだけ離れているかで、何速から見えているかが分かる。走り出しの比は、2 速に入ったあとの小さいものが混じるので、大きいほうを取る
  const far = [...starts].sort((a, b) => a - b)[Math.floor(starts.length * 0.75)] - l[0]; let g = far < 0.36 ? 1 : far < 0.86 ? 2 : 3, step = 1; const out = [[g, l[0]]];
  for (let i = 1; i < l.length; i++) { const d = l[i - 1] - l[i]; g += d > Math.min(WIDEST[g] ?? 0.28, step * 1.25) ? 2 : 1; step = d; out.push([g, l[i]]); }       // となりの段との開きは、上の段ほど小さい。急に開いたら、あいだの段をまだ見ていない
  return out.filter(([g]) => g < 8).map(([g, k]) => [g, Math.exp(k)]);
}
function update() {
  if (car.info.kind === 'electric') return; const v = car.speed, r = car.rpm, now = Date.now(); if (car.demo || !car.live || Number.isNaN(v + r) || `${v} ${r}` === heard) return; heard = `${v} ${r}`;
  if (v < 1) { off = { r: 0, v: 0 }; was.k = NaN; return; }
  const k = Math.log(r / v);
  if (off) { if (r >= off.r) off = { r, v }; else { if (off.v >= 9 && off.r > 1300) { starts.push(+Math.log(off.r / off.v).toFixed(3)); if (starts.length > 21) starts.shift(); } off = null; } }      // 走り出してから、回転がはじめて落ちるまでが 1 速
  if (v >= 9 && r > 1000 && Math.abs(k - was.k) < 0.035 && now - was.at < 4000) meet((k + was.k) / 2);                       // 前の読みと同じ比: つながっている
  was = { k, v, r, at: now };
  const mixed = loose(); shared.gears = { k: mixed ? [] : known(), mixed };
  if (now - saved > 60e3) { saved = now; localStorage.setItem('gears', JSON.stringify({ sets: sets.map(s => ({ k: +s.k.toFixed(4), n: Math.min(s.n, 5000), e: +s.e.toFixed(4) })), starts })); }
}
