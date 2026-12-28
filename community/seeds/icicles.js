// けさのつらら: エンジンをかけるとき、12V の電池はぐっと下がる。その深さを、軒のつららにした。毎朝 1 本。長くなってきたら、電池が弱ってきたしるし。
// 測るのは裏のプログラム starts（車を切っても、14 回ぶん覚えている）。読めるのは 1 秒に数回なので、いちばん下がった瞬間を少し見のがすことがある。だから、いつもの自分の車と比べる
const ja = car.info.language === 'ja', KEEP = 13, TOP = 13.0, LIMIT = 9.6, EAVE = 41, ROPE = 146;                                              // 9.6V: 電池の点検で、始動中に下回ってはいけないとされる目安（21℃ のとき）
// 寒い朝は、元気な電池でも深く下がる。点検でも、気温ごとに低くてよい表を使う。そのぶんを差し引いてから、長さと良し悪しを決める（数字は、測ったまま）
const COLD = [[-18, 8.5], [-12, 8.7], [-7, 8.9], [-1, 9.1], [4, 9.3], [10, 9.4], [21, 9.6]], warm = s => s.v + (typeof s.out === 'number' ? LIMIT - sci.interp(COLD.map(c => c[0]), COLD.map(c => c[1]), Math.max(-18, Math.min(21, s.out))) : 0);
const len = v => (TOP - v) / (TOP - LIMIT) * (ROPE - EAVE);
const DAWN = { sky: [[0, '#1f3f73'], [0.42, '#6f7fb4'], [0.72, '#e5a5a0'], [1, '#ffd79c']], fir: '#3a4a7c', far: '#7f82b2', wood: ['#5b3a22', '#2f1c10'], snow: ['#f3f6ff', '#b9c6e6'], ground: ['#fff6ee', '#cfd8ee'], ice: ['#f4faff', '#a9cdef', '#ffcf9f'], edge: '#3f6db0', rope: '#e2381f', ink: '#12264d', soft: '#4a5f8c', red: '#c4240f' };
const NIGHT = { sky: [[0, '#03060f'], [0.6, '#0c1734'], [1, '#1c2c56']], fir: '#060b1a', far: '#111d3d', wood: ['#1c120b', '#0b0704'], snow: ['#6d82b4', '#2d3d69'], ground: ['#56699b', '#2b3a63'], ice: ['#dbe8ff', '#6f8fc6', '#9fb7e6'], edge: '#27406f', rope: '#ff6a55', ink: '#eef3ff', soft: '#bccbee', red: '#ffb3a6' };
let C = DAWN, painted = null; const sky = new OffscreenCanvas(320, 240), S = sky.getContext('2d');
let seed = 11; const rnd = () => (seed = seed * 16807 % 2147483647) / 2147483647, FLAKES = Array.from({ length: 24 }, () => [rnd() * 320, rnd() * 130, 0.8 + rnd() * 1.5, 6 + rnd() * 11]);

function paint(night) {                                      // 空、とど松の林、軒と雪、地面の雪
  seed = 5; const grad = (y0, y1, l) => { const g = S.createLinearGradient(0, y0, 0, y1); l.forEach(([at, c], i) => g.addColorStop(Array.isArray(l[0]) ? at : i, c)); return g; }, two = (y0, y1, [a, b]) => grad(y0, y1, [[0, a], [1, b]]);
  S.fillStyle = grad(36, 166, C.sky); S.fillRect(0, 0, 320, 240); if (night) { S.fillStyle = '#c9d8ff'; for (let i = 0; i < 34; i++) { S.globalAlpha = 0.3 + rnd() * 0.6; S.fillRect(rnd() * 320, 44 + rnd() * 80, 1.3, 1.3); } S.globalAlpha = 1; }
  const firs = (n, base, h, c) => { S.fillStyle = c; for (let i = 0; i < n; i++) { const x = (i + rnd() * 0.8) * 320 / n, k = h * (0.55 + rnd() * 0.6), y = base + rnd() * 3; S.beginPath(); S.moveTo(x, y - k); for (let j = 1; j < 5; j++) { const w = k * 0.085 * j + 1, v = y - k + k * j / 4; S.lineTo(x + w, v); S.lineTo(x + w * 0.5, v - 0.5); } S.lineTo(x, y + 4); for (let j = 4; j > 0; j--) { const w = k * 0.085 * j + 1, v = y - k + k * j / 4; S.lineTo(x - w * 0.5, v - 0.5); S.lineTo(x - w, v); } S.fill(); } };
  S.fillStyle = C.far; S.fillRect(0, 152, 320, 30); firs(44, 158, 22, C.far); firs(26, 168, 38, C.fir); S.fillStyle = C.fir; S.fillRect(0, 164, 320, 20);
  S.fillStyle = two(162, 240, C.ground); S.beginPath(); S.moveTo(0, 168); S.bezierCurveTo(60, 152, 130, 164, 190, 166); S.bezierCurveTo(240, 168, 280, 152, 320, 160); S.lineTo(320, 240); S.lineTo(0, 240); S.fill();
  S.fillStyle = two(20, EAVE, C.wood); S.fillRect(0, 18, 320, EAVE - 18);
  const roof = (y, c, dy) => { S.fillStyle = c; S.beginPath(); S.moveTo(0, 0); S.lineTo(0, y); let x = 0; for (const w of [46, 70, 38, 62, 52, 58]) { S.bezierCurveTo(x + w * 0.2, y + dy, x + w * 0.75, y + dy * 1.25, x + w, y + (w % 5) - 2); x += w; } S.lineTo(320, 0); S.fill(); }; roof(24, C.snow[1], 8); roof(20, C.snow[0], 8);
  S.fillStyle = C.ice[1]; S.globalAlpha = 0.8; S.fillRect(0, EAVE - 3, 320, 3); S.globalAlpha = 1;
}
function icicle(x, l, w, fresh, n) {                         // 根もとは太く、少しずつ波うって、先はするどく
  const at = k => w / 2 * ((1 - k) ** 0.75) * (1 + 0.16 * Math.sin(k * 13 + n) * (1 - k)) + 0.7, y = k => EAVE - 2 + l * k; ctx.beginPath(); for (let i = 0; i <= 12; i++) ctx.lineTo(x - at(i / 12), y(i / 12)); for (let i = 12; i >= 0; i--) ctx.lineTo(x + at(i / 12), y(i / 12)); ctx.closePath();
  const g = ctx.createLinearGradient(0, EAVE, 0, EAVE + l); g.addColorStop(0, C.ice[0]); g.addColorStop(0.5, C.ice[1]); g.addColorStop(1, C.ice[2]); ctx.globalAlpha = fresh ? 1 : 0.86; ctx.fillStyle = g; ctx.fill();
  ctx.strokeStyle = C.edge; ctx.lineWidth = fresh ? 1.7 : 1.1; ctx.beginPath(); for (let i = 0; i <= 12; i++) ctx.lineTo(x + at(i / 12), y(i / 12)); ctx.stroke();                                          // 陰の側
  ctx.strokeStyle = '#ffffff'; ctx.lineWidth = fresh ? 3 : 1.8; ctx.lineCap = 'round'; ctx.beginPath(); for (let i = 1; i <= 8; i++) ctx.lineTo(x - at(i / 12) * 0.42, y(i / 12)); ctx.stroke(); ctx.globalAlpha = 1;      // 光の側
}
function text(s, x, y, px, c, align = 'left', most) { ctx.font = `900 ${px}px sans-serif`; ctx.textAlign = align; ctx.textBaseline = 'alphabetic'; ctx.fillStyle = c; ctx.fillText(s, x, y, most); }

// ---- どう言うか ----
const MADE = [10.9, 11.0, 10.8, 10.9, 10.7, 10.8, 10.5, 10.6, 10.3, 10.5, 10.2, 10.4].map((v, i) => ({ v, t: Date.now() - (11 - i) * 86400e3 }));      // 見本
const mean = l => l.reduce((a, b) => a + warm(b), 0) / l.length;
function verdict(l) {                                        // 目安と、いつもの自分との、両方で見る
  const now = mean(l.slice(-3)), usual = l.length > 6 ? mean(l.slice(0, 5)) : NaN; if (l.length > 1 && l.slice(-2).every(s => warm(s) < LIMIT)) return 'bad'; return now < LIMIT + 0.4 || usual - now > 0.6 ? 'weak' : 'good';
}
const SAY = ja ? { good: ['元気', 62, ''], weak: ['弱ってきた', 38, '早めに見てもらって'], bad: ['替えどき', 46, 'かからなくなる前に'], flat: ['充電してない', 33, 'すぐ点検へ'] } : { good: ['fine', 60, ''], weak: ['weaker', 46, 'have it tested soon'], bad: ['replace it', 38, 'before it won’t start'], flat: ['not charging', 31, 'to a garage, now'] };
function draw() {
  const h = new Date().getHours(), night = h >= 18 || h < 6; if (painted !== night) { C = night ? NIGHT : DAWN; paint(night); painted = night; } ctx.drawImage(sky, 0, 0);
  const l = car.demo ? MADE : shared.starts ?? [], ready = !car.demo && car.live && shared.startsReady, now = performance.now() / 1000;
  if (['stopped', 'charging', 'off'].includes(car.state)) { ctx.fillStyle = 'rgba(255,255,255,0.9)'; for (const [x, y, r, v] of FLAKES) { ctx.beginPath(); ctx.arc((x + 9 * Math.sin(now * 0.7 + y) + 320) % 320, 42 + (y + now * v) % 120, r, 0, 7); ctx.fill(); } }      // 雪が降るのは、停まっている間だけ
  ctx.strokeStyle = C.rope; ctx.lineWidth = 2.4; ctx.beginPath(); ctx.moveTo(0, ROPE - 3); ctx.quadraticCurveTo(160, ROPE + 4, 320, ROPE - 3); ctx.stroke();                                                         // ここまで伸びたら替えどき: 赤いひもと、小さな旗
  ctx.fillStyle = C.rope; ctx.beginPath(); ctx.moveTo(8, ROPE - 3); ctx.lineTo(ja ? 48 : 60, ROPE - 2); ctx.lineTo(ja ? 48 : 60, ROPE + 17); ctx.lineTo(8, ROPE + 17); ctx.fill(); text(ja ? '交換' : 'swap', ja ? 28 : 34, ROPE + 13, 15, night ? '#1a0a08' : '#ffffff', 'center');
  l.slice(-KEEP).forEach((s, i, all) => { const fresh = i === all.length - 1; icicle(302 - (all.length - 1 - i) * 23, Math.max(8, Math.min(ROPE + 16 - EAVE, len(warm(s)))), fresh ? 24 : 15 + (i * 7 % 5), fresh, i * 2.1); });
  if (!l.length) { const no = car.info.kind === 'electric', can = !no && car.has('v12') && car.has('rpm'); text(ready ? ja ? 'どうぞ、かけて' : 'start it now' : can ? ja ? 'つららは、つぎの朝から' : 'the first one tomorrow' : ja ? 'この車では測れません' : 'can’t measure this car', 160, 203, 26, C.ink, 'center', 300); text(ready ? ja ? 'いちばん下がった所を測ります' : 'ready to catch the lowest point' : can ? ja ? 'エンジンをかけるたびに 1 本' : 'one for every start' : no ? ja ? 'かけるエンジンがない車です' : 'it has no engine to start' : ja ? '12V か回転を教えてくれない車です' : 'it doesn’t tell its 12 V or revs', 160, 231, can ? 19 : 17, C.soft, 'center', 300); return; }
  const flat = car.rpm > 400 && car.driving && car.v12 < 12, last = l.at(-1), v = flat ? 'flat' : verdict(l), [word, size, advice] = SAY[v], hint = ready ? ja ? 'どうぞ、かけて' : 'ready: start it now' : advice, px = hint ? Math.min(46, size) : size;         // flat: 走っているのに 12V を切る。発電していない
  text(word, 12, hint ? 205 : 223, px, v === 'good' ? C.ink : C.red); if (hint) text(hint, 13, 231, 18, ready ? C.ink : C.red);
  const days = Math.round((new Date().setHours(0, 0, 0, 0) - new Date(last.t).setHours(0, 0, 0, 0)) / 86400e3), when = days < 1 ? ja ? 'けさ' : 'today' : days < 2 ? ja ? 'きのう' : 'yesterday' : ja ? `${days}日前` : `${days} days ago`;
  text(flat ? ja ? 'いま' : 'now' : when, 308, 191, 19, C.soft, 'right'); text((flat ? car.v12 : last.v).toFixed(1) + 'V', 309, 226, 35, flat ? C.red : C.ink, 'right');
}
setInterval(() => { if (['stopped', 'charging', 'off'].includes(car.state)) draw(); }, 150);

// ===== hana.program: starts =====
// エンジンが止まっている間から 12V を細かく読み、かかったら、いちばん下がった値を 1 本ぶんとして覚える
const degrees = () => [car.outside, car.has('intakeTemp') ? car.get('intakeTemp') : NaN].find(t => !Number.isNaN(t)) ?? null;                // 外の気温。出ない車では、吸いこむ空気の温度
let list = JSON.parse(localStorage.getItem('starts') ?? '[]'), before = NaN, low = NaN, stop = null, lastRun = 0, seen = 0; shared.starts = list;
const see = x => { if (x > 6 && !(x > low)) low = x; };
function look() {                                            // 1 秒に 5 回まで。車のファイルに ENGINE という名の装置がなければ、ふつうの間隔の値だけで見る
  try { return car.watch('ENGINE', '0142', 0.2, b => { if (b) see((b[0] * 256 + b[1]) / 1000); }); } catch { return () => {}; }
}
function update() {
  if (car.demo || car.info.kind === 'electric') return; const run = car.rpm > 400, now = Date.now(), v = car.v12;
  if (car.live && !run && car.speed < 1 && now - lastRun > 600e3) {                       // 10 分より長く休んだあとの、かける前
    if (v > 8 && !(v < before)) before = v; see(v); seen = now; stop ??= look();
  } else if (stop) { stop(); stop = null; }                  // かかった、または読めなくなった: 細かく読むのは、ここまで
  if (run) {
    if (low < before - 0.4) { list = [...list, { v: +low.toFixed(2), t: now, rest: +before.toFixed(2), out: degrees() }].slice(-14); localStorage.setItem('starts', JSON.stringify(list)); shared.starts = list; }
    before = low = NaN; lastRun = now;
  } else if (now - seen > 120e3) before = low = NaN;         // かかる瞬間にアダプタが切れても、2 分はとっておく
  shared.startsReady = !!stop && before > 8;                 // 画面が「どうぞ」と言う
}
