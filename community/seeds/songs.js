// あと なんきょく？: 着くまでの時間を、歌の数で。電線の小鳥 1 羽が 1 曲（3 分）で、1 曲ぶん走るごとに 1 羽ずつ飛んでいく。
// 小鳥のとまり方は「きらきら星」（古いフランスの歌）の楽譜。車を停めて画面をさわると、残っている小鳥が歌う。
// 着く時刻は Muse が送る: hana.data {"set": {"arrival": {"time": "16:10"}}}。「あと 40 分」なら {"arrival": {"in": 40}}（言われた時から数える。同じ数をまた送るときは、"said": "15:20" のように時刻を添える）。変わったら、また送る
const ja = car.info.language === 'ja', SONG = 3, TUNE = [0, 0, 4, 4, 5, 5, 4, 3, 3, 2, 2, 1, 1, 0], HZ = [523, 587, 659, 698, 784, 880], COLOURS = ['#ff7a6b', '#ffac4d', '#ffe066', '#7fe0a8', '#7cc8ff', '#ffb3d9'];        // ド レ ミ ファ ソ ラ
const DAY = { sky: ['#6a5bc2', '#9f84dd'], hill: '#3a2f7d', road: '#2a2160', wire: '#2a2160', big: '#ffe88a', text: '#ffffff', line: '#8d7fd6', eye: '#241b52', dim: 1 };
const NIGHT = { sky: ['#0d0a26', '#1f1a4a'], hill: '#0b0820', road: '#05040f', wire: '#4b4386', big: '#e8c860', text: '#cfc6f0', line: '#3a3470', eye: '#0d0a26', dim: 0.72 };
let C = DAY; const wireAt = (n, x) => 108 - n * 12.5 + 5 * Math.sin(x / 320 * Math.PI), spot = i => 36 + i * 20;
const parked = () => ['stopped', 'charging', 'off'].includes(car.state);

// ---- あと何分か ----
function left() {                                            // 分。まだ聞いていなければ null
  const a = data.arrival; if (!a) return null; const key = JSON.stringify(a), now = Date.now(); let k = JSON.parse(localStorage.getItem('arrival') ?? 'null');
  if (k?.key !== key) { const same = k && until(JSON.parse(k.key), k.at) > 0; k = { key, at: now, from: same ? k.from : now }; localStorage.setItem('arrival', JSON.stringify(k)); }                                   // 着く前に時刻が変わったら、同じ旅のつづき
  const m = until(a, k.at), gone = (now - k.from) / 60000; return Number.isNaN(m) || m < -60 ? null : { m, part: m > 0 ? gone / (gone + m) : 1 };      // 着いて 1 時間たったら、つぎの旅を待つ
}
function until(a, at) {
  if (+a.in > 0) return +a.in - (Date.now() - at) / 60000; const t = /^(\d{1,2}):(\d\d)$/.exec(a.time ?? ''); if (!t) return NaN;
  const d = new Date(at); d.setHours(+t[1], +t[2], 0, 0); if (d - at < -12 * 3600e3) d.setDate(d.getDate() + 1); return (d - Date.now()) / 60000;                                                               // 夜中をまたぐ旅
}

// ---- 小鳥 ----
function bird(x, y, n, k = 1, flap = 0, sing = false) {      // y: 足もと
  ctx.save(); ctx.translate(x, y); ctx.scale(k, k); ctx.globalAlpha = C.dim; const c = COLOURS[n];
  if (!flap) { ctx.strokeStyle = C.eye; ctx.lineWidth = 1.4; ctx.beginPath(); ctx.moveTo(-2, 0); ctx.lineTo(-2, -4); ctx.moveTo(2, 0); ctx.lineTo(2, -4); ctx.stroke(); }
  ctx.fillStyle = c; ctx.beginPath(); ctx.moveTo(5, -8); ctx.lineTo(13.5, -5); ctx.lineTo(12.5, -9.5); ctx.closePath(); ctx.fill(); ctx.beginPath(); ctx.ellipse(0, -10.5, 8.4, 7.8, 0, 0, 7); ctx.fill();
  ctx.fillStyle = '#ffffff'; ctx.globalAlpha *= 0.85; ctx.beginPath(); ctx.ellipse(-2.5, -7.5, 4.6, 3.9, 0, 0, 7); ctx.fill(); ctx.globalAlpha = C.dim;
  ctx.fillStyle = 'rgba(40,20,80,0.28)'; ctx.beginPath(); if (flap) ctx.ellipse(3, -15, 4, 8, 0.4 + 0.9 * Math.sin(flap), 0, 7); else ctx.ellipse(3.6, -10, 4.6, 3.2, 0.25, 0, 7); ctx.fill();
  ctx.fillStyle = C.eye; ctx.beginPath(); ctx.arc(-3.4, -12.6, 1.5, 0, 7); ctx.fill(); ctx.fillStyle = '#ffb52e'; ctx.beginPath(); ctx.moveTo(-7.6, -12.5); ctx.lineTo(-11.8, sing ? -13.4 : -11.3); ctx.lineTo(-7.6, -10.4); ctx.fill(); if (sing) { ctx.beginPath(); ctx.moveTo(-7.6, -10.8); ctx.lineTo(-11, -8.2); ctx.lineTo(-7.2, -9); ctx.fill(); }
  ctx.restore();
}
let had = -1, gone = [], song = 0, sung = 0;                 // gone: いま飛んでいく小鳥、song: 歌いはじめた時
const beat = i => i * 380 + (i > 6 ? 380 : 0);
canvas.addEventListener('click', () => { const l = left(), n = l ? Math.min(14, songs(l.m)) || 14 : 14; if (!parked() || song) return; song = performance.now(); sung = n; hana.beep(TUNE.slice(0, n).map((t, i) => [HZ[t], i === 6 || i === 13 ? 700 : 330]), 0.45); });
const songs = m => Math.max(0, Math.ceil(m / SONG));

function draw() {
  const h = new Date().getHours(), now = performance.now(), l = left(), n = l ? songs(l.m) : 0, seat = l && (n || !parked()) ? Math.min(14, n) : 14; C = h >= 18 || h < 6 ? NIGHT : DAY;
  if (had >= 0 && seat < had) for (let i = seat; i < had; i++) gone.push({ i, t: now + (i - seat) * 250 }); had = l ? seat : -1; gone = gone.filter(g => now - g.t < 2600); if (song && now - song > beat(sung) + 500) song = 0;
  const g = ctx.createLinearGradient(0, 0, 0, 210); g.addColorStop(0, C.sky[0]); g.addColorStop(1, C.sky[1]); ctx.fillStyle = g; ctx.fillRect(0, 0, 320, 240);
  // 丘と道
  ctx.fillStyle = C.hill; ctx.beginPath(); ctx.moveTo(0, 240); ctx.lineTo(0, 214); ctx.quadraticCurveTo(70, 196, 150, 212); ctx.quadraticCurveTo(240, 226, 320, 204); ctx.lineTo(320, 240); ctx.fill(); ctx.fillStyle = C.road; ctx.fillRect(0, 226, 320, 14);
  // 電柱と電線
  ctx.fillStyle = C.wire; ctx.fillRect(10, 22, 7, 204); for (const y of [44, 69, 94]) { ctx.fillRect(3, y, 21, 4); } ctx.strokeStyle = C.wire; ctx.lineWidth = 1.7; for (let k = 0; k < 6; k++) { ctx.beginPath(); for (let x = 13; x <= 322; x += 14) ctx.lineTo(x, wireAt(k, x)); ctx.stroke(); }
  for (let i = 0; i < seat; i++) { const t = song ? (now - song - beat(i)) / 330 : 9, up = t > 0 && t < 1 ? 11 * Math.sin(t * Math.PI) : 0, nod = !song && parked() && Math.sin(now / 700 + i * 2.3) > 0.985 ? 2 : 0; bird(spot(i), wireAt(TUNE[i], spot(i)) - up - nod, TUNE[i], 1, 0, up > 0); }
  for (const { i, t } of gone) { const k = Math.max(0, (now - t) / 2600); bird(spot(i) - k * 150, wireAt(TUNE[i], spot(i)) - k * k * 130 - 10 * k, TUNE[i], 1, k ? now / 45 : 0); }
  // ことばと数
  ctx.textBaseline = 'alphabetic'; ctx.fillStyle = C.text;
  if (!l) { ctx.textAlign = 'center'; ctx.font = '600 31px Fredoka'; ctx.fillText(ja ? 'なんじに つくの？' : 'When do we get there?', 160, 162, 296); ctx.font = '500 21px Fredoka'; ctx.fillText(ja ? '着く時刻を Muse に言ってね' : 'Tell Muse the time', 160, 194, 296); }
  else if (!n) { ctx.textAlign = 'center'; ctx.fillStyle = C.big; ctx.font = `600 ${ja ? parked() ? 62 : 50 : 45}px Fredoka`; ctx.fillText(ja ? parked() ? 'ついた！' : 'もう つくよ！' : parked() ? 'We’re here!' : 'Nearly there!', 168, 186); }
  else {
    const px = n > 99 ? 78 : 104, small = n > 99 ? 26 : 33, a = ja ? 'あと' : '', b = ja ? 'きょく' : n > 1 ? 'songs to go' : 'last song', wide = (s, p) => { ctx.font = `600 ${p}px Fredoka`; return ctx.measureText(s).width; };
    const wa = a ? wide(a, small) + 12 : 0, w = wide(String(n), px); let x = 168 - (wa + w + 12 + wide(b, small)) / 2; ctx.textAlign = 'left'; ctx.font = `600 ${small}px Fredoka`; if (a) ctx.fillText(a, x, 201); ctx.fillText(b, x + wa + w + 12, 201); ctx.fillStyle = C.big; ctx.font = `600 ${px}px Fredoka`; ctx.fillText(n, x + wa, 203);
  }
  // 道: いまどのあたり
  ctx.strokeStyle = C.line; ctx.lineWidth = 2; ctx.setLineDash([9, 8]); ctx.beginPath(); ctx.moveTo(0, 233); ctx.lineTo(320, 233); ctx.stroke(); ctx.setLineDash([]); ctx.globalAlpha = C.dim; ctx.fillStyle = '#ff7a6b'; ctx.beginPath(); ctx.moveTo(288, 216); ctx.lineTo(301, 205); ctx.lineTo(314, 216); ctx.fill(); ctx.fillStyle = '#fff3d6'; ctx.fillRect(291, 216, 20, 13); ctx.fillStyle = '#ffd34d'; ctx.fillRect(298, 219, 6, 6);
  const x = 24 + (l ? l.part : 0) * 240; ctx.fillStyle = '#ffffff'; ctx.beginPath(); ctx.roundRect(x - 12, 224, 24, 8, 3); ctx.roundRect(x - 7, 217, 14, 9, 3); ctx.fill(); ctx.fillStyle = C.eye; for (const d of [-6.5, 6.5]) { ctx.beginPath(); ctx.arc(x + d, 232.5, 3.2, 0, 7); ctx.fill(); } ctx.fillRect(x - 4.5, 219, 4, 4); ctx.fillRect(x + 0.8, 219, 4, 4); ctx.globalAlpha = 1;
}
requestAnimationFrame(function loop() { if (gone.length || song || parked()) draw(); requestAnimationFrame(loop); });
