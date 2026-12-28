// 画面の中の風鈴: 時と分のあいだに、時計の「:」のかわりに下がっている。曲がるとゆれて、舌（ぜつ）がガラスに当たると、ちりんと鳴る。どの車でも。使うのは、動きのセンサーと時計だけ。
// ガラスの絵と庭の色は季節で、短冊のことば（二十四節気）は半月ごとにかわる。画面をさわると、音を止めたり戻したり
const ja = car.info.language === 'ja', X = 160, TOP = 38, R = 47, CUT = 36;                   // CUT: 玉のまんなかから、口まで
const TERMS = [[105, '小寒', 'lesser cold'], [120, '大寒', 'greater cold'], [204, '立春', 'spring begins'], [219, '雨水', 'rain, not snow'], [305, '啓蟄', 'insects wake'], [320, '春分', 'spring equinox'], [404, '清明', 'clear and bright'], [420, '穀雨', 'rain for grain'], [505, '立夏', 'summer begins'], [521, '小満', 'ears fill'], [605, '芒種', 'grain in beard'], [621, '夏至', 'summer solstice'],
  [707, '小暑', 'lesser heat'], [722, '大暑', 'greater heat'], [807, '立秋', 'autumn begins'], [823, '処暑', 'heat retires'], [907, '白露', 'white dew'], [923, '秋分', 'autumn equinox'], [1008, '寒露', 'cold dew'], [1023, '霜降', 'first frost'], [1107, '立冬', 'winter begins'], [1122, '小雪', 'light snow'], [1207, '大雪', 'heavy snow'], [1222, '冬至', 'winter solstice']];      // 日は、年によって 1 日ずれる
const GARDEN = { spring: ['#fdeef0', '#e9f4e2', '#f5b9c8', '#c5e0a8', '#ffffff'], summer: ['#dff4f0', '#f2fae6', '#7cc58d', '#8ed0de', '#ffffff'], autumn: ['#fdf1de', '#fbe3cd', '#e58a4a', '#d9b45a', '#fff6e0'], winter: ['#e4edf6', '#f8f6f3', '#a9c2dc', '#d3b9ae', '#ffffff'] };
const STRIP = { spring: '#e8849c', summer: '#2f8fc4', autumn: '#c9612f', winter: '#b32f3c' };
let night = false, season = '', painted = ''; const garden = new OffscreenCanvas(320, 240), G = garden.getContext('2d'), bell = new OffscreenCanvas(120, 116), B = bell.getContext('2d');

// ---- 庭: ピントの合わない、まるい光 ----
function paintGarden() {
  const c = GARDEN[season], g = G.createLinearGradient(0, 0, 60, 240); g.addColorStop(0, night ? '#070d1f' : c[0]); g.addColorStop(1, night ? '#16203a' : c[1]); G.fillStyle = g; G.fillRect(0, 0, 320, 240);
  let s = 23; const rnd = () => (s = s * 16807 % 2147483647) / 2147483647; for (let i = 0; i < 22; i++) { const x = rnd() * 330 - 5, y = 60 + rnd() * 190, r = 14 + rnd() * 30, k = c[2 + i % 3], a = night ? 0.1 + rnd() * 0.12 : 0.16 + rnd() * 0.24, q = G.createRadialGradient(x, y, r * 0.2, x, y, r); G.globalAlpha = a; q.addColorStop(0, k); q.addColorStop(0.86, k); q.addColorStop(1, k + '00'); G.fillStyle = q; G.beginPath(); G.arc(x, y, r, 0, 7); G.fill(); } G.globalAlpha = 1;
  for (let y = 0; y < 22; y += 3.6) { G.fillStyle = night ? '#4a3b22' : '#d9bd85'; G.fillRect(0, y, 320, 2.4); G.fillStyle = night ? '#2b2113' : '#a98a52'; G.fillRect(0, y + 2, 320, 0.9); } G.fillStyle = night ? '#241b10' : '#8f7140'; for (const x of [38, 146, 254]) G.fillRect(x, 0, 1.6, 23);                                              // すだれ
}
// ---- ガラスの玉と、内がわから描いた絵 ----
const leaf = (x, y, a, l, w, c) => { B.save(); B.translate(x, y); B.rotate(a); B.fillStyle = c; B.beginPath(); B.moveTo(0, 0); B.quadraticCurveTo(l * 0.5, -w, l, 0); B.quadraticCurveTo(l * 0.5, w, 0, 0); B.fill(); B.restore(); };
const PICTURE = {
  spring() { for (const [x, y, r] of [[48, 58, 12], [78, 78, 10], [92, 50, 8], [58, 90, 7]]) { for (let i = 0; i < 5; i++) leaf(x, y, i * 1.2566 - 1.57, r, r * 0.62, '#f08fa8'); B.fillStyle = '#ffe28a'; B.beginPath(); B.arc(x, y, r * 0.2, 0, 7); B.fill(); } B.strokeStyle = '#8a5a44'; B.lineWidth = 2; B.beginPath(); B.moveTo(14, 44); B.quadraticCurveTo(46, 42, 98, 44); B.stroke(); },
  summer() { for (const [x, y, k, m] of [[48, 66, 1, 1], [86, 84, 0.74, -1]]) { B.save(); B.translate(x, y); B.scale(k * m, k); B.fillStyle = '#e23a26'; B.beginPath(); B.moveTo(-15, 0); B.quadraticCurveTo(-4, -13, 13, -2); B.quadraticCurveTo(20, -14, 32, -12); B.quadraticCurveTo(24, -2, 31, 11); B.quadraticCurveTo(20, 10, 13, 2); B.quadraticCurveTo(-3, 12, -15, 0); B.fill(); leaf(-1, 5, 1.1, 11, 4, '#f26a48'); B.fillStyle = '#ffffff'; B.beginPath(); B.arc(-9, -2, 2.2, 0, 7); B.fill(); B.fillStyle = '#1c1c22'; B.beginPath(); B.arc(-9.4, -2, 1.1, 0, 7); B.fill(); B.restore(); } for (const [x, a] of [[26, -1.35], [32, -1.7], [98, -1.5], [104, -1.25]]) leaf(x, 104, a, 36, 4, '#3f9f6a'); },
  autumn() { for (const [x, y, r, c, t] of [[48, 60, 17, '#d8451f', 0.2], [84, 82, 14, '#e7842a', -0.5], [90, 48, 10, '#c2321d', 0.6]]) for (let i = 0; i < 7; i++) leaf(x, y, t - 1.57 + (i - 3) * 0.62, r * (1 - Math.abs(i - 3) * 0.13), r * 0.2, c); },
  winter() { B.strokeStyle = '#6b4a38'; B.lineWidth = 2; B.beginPath(); B.moveTo(30, 40); B.quadraticCurveTo(58, 46, 72, 74); B.stroke(); for (const [x, y, a, l] of [[40, 42, 0.5, 26], [52, 46, -0.35, 28], [60, 54, 0.1, 30], [48, 46, 1.6, 24], [66, 62, -0.5, 26], [36, 42, 2.4, 18]]) leaf(x, y, a, l, 5, '#3d8a5e'); for (const [x, y] of [[70, 78], [78, 74], [74, 86], [83, 83], [65, 86], [80, 93], [71, 95], [89, 77]]) { B.fillStyle = '#d32233'; B.beginPath(); B.arc(x, y, 5, 0, 7); B.fill(); B.fillStyle = '#ffffffcc'; B.beginPath(); B.arc(x - 1.5, y - 1.7, 1.4, 0, 7); B.fill(); } },
};
function paintBell() {
  const cx = 60, cy = 56; B.clearRect(0, 0, 120, 116); const a = Math.acos(CUT / R), shell = () => { B.beginPath(); B.arc(cx, cy, R, Math.PI / 2 + a, Math.PI / 2 - a + Math.PI * 2); B.quadraticCurveTo(cx, cy + CUT + 9, cx - R * Math.sin(a), cy + CUT); B.closePath(); };
  shell(); const g = B.createRadialGradient(cx - 14, cy - 16, 8, cx, cy, R); g.addColorStop(0, night ? 'rgba(190,215,255,0.10)' : 'rgba(255,255,255,0.35)'); g.addColorStop(0.72, night ? 'rgba(150,185,240,0.16)' : 'rgba(225,243,250,0.42)'); g.addColorStop(1, night ? 'rgba(170,205,255,0.5)' : 'rgba(120,175,205,0.72)'); B.fillStyle = g; B.fill();
  B.save(); shell(); B.clip(); B.globalAlpha = night ? 0.8 : 0.95; B.save(); B.translate(cx - 58.5, cy - 55); B.scale(0.887, 0.887); PICTURE[season](); B.restore(); B.globalAlpha = 1; B.restore(); shell(); B.strokeStyle = night ? 'rgba(200,222,255,0.75)' : 'rgba(70,125,160,0.85)'; B.lineWidth = 1.6; B.stroke();
  B.strokeStyle = night ? 'rgba(255,255,255,0.45)' : 'rgba(255,255,255,0.95)'; B.lineCap = 'round'; B.lineWidth = 6; B.beginPath(); B.arc(cx, cy, R - 9, 3.45, 4.35); B.stroke(); B.lineWidth = 3; B.beginPath(); B.arc(cx, cy, R - 7, 0.35, 0.8); B.stroke();
  B.fillStyle = STRIP[season]; B.beginPath(); B.ellipse(cx, cy - R + 1, 6, 4, 0, 0, 7); B.fill();
}

// ---- ゆれ。s: 舌と短冊、b: 玉。停まっていれば、そよ風の中の振り子。走っている間は玉を止め、短冊だけが曲がるほうと反対へ静かに傾く（目を引かないように） ----
let s = 0, sv = 0, b = 0, bv = 0, x0 = NaN, last = 0, ring = 0, pitch = 1, near = false, voices = null, quiet = localStorage.getItem('quiet') === 'yes';
const EDGE = 0.155;                                          // ここまで傾くと、舌がガラスに当たる
function swing(dt) {
  const ax = device.accel?.x, road = !(['stopped', 'charging', 'off'].includes(car.state) && car.age >= 0); if (!Number.isNaN(ax)) x0 = Number.isNaN(x0) ? ax : road ? x0 : x0 + (ax - x0) * Math.min(1, dt * 0.5);                                              // 停まっている間に、本体の傾きを覚える。停まっていると分かるまでは、走っているのと同じに静か。何も答えない車は、走っていても「off」なので、いちど読めたか（age）も見る
  const now = performance.now() / 1000, push = Number.isNaN(ax) ? 0 : ax - x0;
  if (road) { const k = Math.min(1, dt * 1.5); s += (Math.max(-0.2, Math.min(0.2, -push * 0.8)) - s) * k; b -= b * k; sv = bv = 0; const hit = Math.abs(s) > EDGE; if (hit && !near) strike(0.5 + Math.min(0.5, Math.abs(push))); near = hit || (near && Math.abs(s) > EDGE * 0.6); return; }
  const wind = push + 0.035 * Math.sin(now * 1.7) * Math.sin(now * 0.31);
  for (let i = 0; i < 4; i++) { const d = dt / 4; sv += (-34 * (s + wind * 1.15) - 1.5 * sv) * d; bv += (-70 * (b + wind * 0.4) - 3 * bv) * d; s += sv * d; b += bv * d; const gap = s - b, v = sv - bv; if (Math.abs(gap) > EDGE && gap * v > 0) { if (Math.abs(v) > 0.18) strike(Math.min(1, Math.abs(v) / 1.6)); sv = bv - v * 0.45; bv += v * 0.12; s = b + Math.sign(gap) * EDGE; } }
}
const PARTS = [[2340, 0.34, 0.85], [3905, 0.16, 0.4], [6120, 0.07, 0.18]];                    // 高さ、大きさ、消えるまで（秒）
function strike(v) { if (quiet || v < ring * 0.8) return; pitch = 0.99 + 0.03 * Math.random(); ring = v; }
function sound(dt) {
  if (ring < 0.002 || quiet) { if (voices) { voices.forEach(o => o.stop()); voices = null; } ring = 0; return; }
  voices ??= PARTS.map(([hz]) => hana.sound({ type: 'sine', hz: hz * pitch, volume: 0 })); if (sound.of !== ring) { sound.level = PARTS.map(p => p[1] * ring); voices.forEach((o, i) => { o.hz = PARTS[i][0] * pitch; }); }
  sound.level = sound.level.map((l, i) => l * Math.exp(-dt / PARTS[i][2])); voices.forEach((o, i) => { o.volume = sound.level[i]; }); ring *= Math.exp(-dt / PARTS[0][2]); sound.of = ring;
}
canvas.addEventListener('click', () => { quiet = !quiet; localStorage.setItem('quiet', quiet ? 'yes' : 'no'); draw(); });

function draw() {
  const d = new Date(), h = d.getHours(), day = (d.getMonth() + 1) * 100 + d.getDate(), term = TERMS.findLast(t => day >= t[0]) ?? TERMS[23]; night = h >= 18 || h < 6; season = day < 204 || day >= 1107 ? 'winter' : day < 505 ? 'spring' : day < 807 ? 'summer' : 'autumn';
  if (painted !== season + night) { painted = season + night; paintGarden(); paintBell(); } ctx.drawImage(garden, 0, 0);
  const cord = night ? '#c9b487' : '#7a5b3a', at = (l, t) => [X + l * Math.sin(t), l * Math.cos(t)];              // すだれから下がるひも
  const [bx, by] = at(TOP + R, b * 0.5), low = (t, l) => [bx + l * Math.sin(t), by - R + l * Math.cos(t)]; ctx.strokeStyle = cord; ctx.lineWidth = 1.8; ctx.lineCap = 'round'; ctx.beginPath(); ctx.moveTo(X, 20); ctx.lineTo(bx - 0.4 * R * Math.sin(b), by - R); ctx.stroke();
  const [cx, cy] = low(s, R + CUT - 4), [px, py] = low(s * 1.12, R + CUT + 21); ctx.beginPath(); ctx.moveTo(bx, by - R + 4); ctx.lineTo(cx, cy); ctx.lineTo(px, py); ctx.stroke();                       // 舌と短冊のひも
  ctx.save(); ctx.translate(px, py); ctx.rotate(-s * 1.35); ctx.fillStyle = 'rgba(0,0,0,0.12)'; ctx.fillRect(-15, 3, 36, 92); ctx.fillStyle = night ? '#d8cfb8' : '#fffdf4'; ctx.fillRect(-18, 0, 36, 90); ctx.fillStyle = STRIP[season]; ctx.fillRect(-18, 0, 36, 6); ctx.fillStyle = night ? '#2a2118' : '#2d2a2c'; ctx.font = '25px serif'; ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic'; [...term[1]].forEach((c, i) => ctx.fillText(c, 0, 35 + i * 29)); ctx.restore();
  ctx.save(); ctx.translate(bx, by - R); ctx.rotate(-b); ctx.drawImage(bell, -60, -9); ctx.restore(); ctx.strokeStyle = night ? 'rgba(220,235,255,0.7)' : 'rgba(80,130,165,0.8)'; ctx.lineWidth = 4.5; ctx.beginPath(); ctx.moveTo(...low(s, R + 6)); ctx.lineTo(cx, cy); ctx.stroke();        // 舌: 細いガラスの棒
  // 時計: 左に時、右に分
  const L = 55, M = 264, ink = night ? '#e8dcc0' : '#24424f', soft = night ? '#b3a680' : '#3f606c'; ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic'; ctx.fillStyle = ink; ctx.font = '300 83px Quicksand'; ctx.fontVariantNumeric = 'tabular-nums'; ctx.fillText(h, L, 116, 96); ctx.fillText(String(d.getMinutes()).padStart(2, '0'), M, 116, 96); ctx.fontVariantNumeric = 'normal';
  ctx.font = '19px serif'; ctx.fillStyle = soft; ctx.fillText(ja ? `${d.getMonth() + 1}月${d.getDate()}日` : d.toLocaleDateString('en-GB', { day: 'numeric', month: 'long' }), L, 214, 94); ctx.fillText(quiet ? ja ? '音は切ってある' : 'sound is off' : ja ? '日月火水木金土'[d.getDay()] + '曜日' : term[2], M, 214, 94);
}
requestAnimationFrame(function loop() { const now = performance.now(), dt = Math.min(0.12, (now - last) / 1000); last = now; swing(dt); sound(dt); draw(); requestAnimationFrame(loop); });
