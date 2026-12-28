// Kalt nie über 2000: Vaters zwei Regeln für den alten Diesel, als Anzeige über der Autobahn.
//   roter Ring     höchstens so viele Umdrehungen, solange der Motor kalt ist
//   Schrägstriche  Ende aller Verbote: er ist warm
//   blaue Scheibe  mindestens so viele Sekunden laufen lassen: der Turbo kühlt nach schneller Fahrt ab
//   blaues P       ausmachen ist in Ordnung (wenn man gefahren ist: am kalten Morgen, vor der Fahrt, steht da der Ring)
const LIMIT = 2000;                     // Vaters Zahl
const WARM = 70;                        // °C im Öl. Sagt das Auto nichts über das Öl, zählt das Wasser: das wird schneller warm, also ab 80° und noch fünf Minuten länger
const FAST = 110, RUN_ON = 90;          // wer in den letzten Minuten schneller war als 110, lässt bis zu 90 s nachlaufen. Eine Faustregel, keine Messung

// ---- die Tafel: 80 x 60 Leuchtpunkte. Gemalt wird klein, dann vergrößert und durch ein Raster mit runden Löchern angesehen ----
const W = 80, H = 60, small = new OffscreenCanvas(W, H), P = small.getContext('2d');
const holes = new OffscreenCanvas(320, 240), line = new OffscreenCanvas(320, 4), M = line.getContext('2d');
M.fillStyle = '#0d0d10'; M.fillRect(0, 0, 320, 4); M.globalCompositeOperation = 'destination-out'; M.beginPath(); for (let x = 0; x < W; x++) { M.moveTo(x * 4 + 3.7, 2); M.arc(x * 4 + 2, 2, 1.7, 0, 7); } M.fill();
for (let y = 0; y < H; y++) holes.getContext('2d').drawImage(line, 0, y * 4);                                                                       // eine Zeile gelocht, 60-mal hingelegt

const RED = '#ff1c10', WHITE = '#ffffff', AMBER = '#ffae00', BLUE = '#1450ff', X = 27, Y = 30;
const big = (s, x, y, px, colour) => { P.font = `700 ${px}px "Barlow Condensed"`; P.textAlign = 'center'; P.textBaseline = 'middle'; P.fillStyle = colour; P.fillText(s, x, y); };
// die kleinen Buchstaben, Punkt für Punkt: sieben Zeilen, jede als Zahl
const DOTS = { A: [6, 9, 9, 15, 9, 9, 9], B: [14, 9, 9, 14, 9, 9, 14], E: [15, 8, 8, 14, 8, 8, 15], H: [9, 9, 9, 15, 9, 9, 9], I: [1, 1, 1, 1, 1, 1, 1], K: [9, 9, 10, 12, 10, 9, 9], L: [4, 4, 4, 4, 4, 4, 7], M: [17, 27, 21, 21, 17, 17, 17], N: [9, 13, 13, 11, 11, 9, 9],
  O: [6, 9, 9, 9, 9, 9, 6], P: [14, 9, 9, 14, 8, 8, 8], R: [14, 9, 9, 14, 10, 9, 9], T: [7, 2, 2, 2, 2, 2, 2], U: [9, 9, 9, 9, 9, 9, 6], Ü: [9, 0, 9, 9, 9, 9, 6], '/': [1, 1, 2, 2, 4, 4, 4], '?': [6, 9, 1, 2, 2, 0, 2] };
const wide = c => 32 - Math.clz32(Math.max(...DOTS[c]));
function tiny(s, x, y, colour) {                                          // x: die Mitte
  P.fillStyle = colour; x = Math.round(x - ([...s].reduce((n, c) => n + wide(c) + 1, -1)) / 2);
  for (const c of s) { const n = wide(c); DOTS[c].forEach((row, j) => { for (let i = 0; i < n; i++) if (row >> (n - 1 - i) & 1) P.fillRect(x + i, y + j, 1, 1); }); x += n + 1; }
}
const SIGNS = {
  limit() { P.strokeStyle = RED; P.lineWidth = 4.6; P.beginPath(); P.arc(X, Y, 24.3, 0, 7); P.stroke(); big(LIMIT, X, Y - 1.5, 21, WHITE); tiny('U/MIN', X + .5, Y + 9, AMBER); },
  free() {
    P.strokeStyle = WHITE; P.lineWidth = 2.4; P.beginPath(); P.arc(X, Y, 25.2, 0, 7); P.stroke();
    P.save(); P.beginPath(); P.arc(X, Y, 24, 0, 7); P.clip(); P.lineWidth = 1.7; P.beginPath();
    for (const d of [-8.8, -4.4, 0, 4.4, 8.8]) { P.moveTo(X + 24 + d, Y - 24 + d); P.lineTo(X - 24 + d, Y + 24 + d); }
    P.stroke(); P.restore();
  },
  runOn(s) { P.fillStyle = BLUE; P.beginPath(); P.arc(X, Y, 26.5, 0, 7); P.fill(); big(s, X, Y - 2, 36, WHITE); big('s', X, Y + 17, 14, WHITE); },
  park(x = X) { P.fillStyle = BLUE; P.beginPath(); P.roundRect(x - 25, 5, 50, 50, 5); P.fill(); big('P', x + 1, Y + 2, 48, WHITE); },
};

// ---- was weiß das Auto? ----
const val = n => car.has(n) ? car.get(n) : NaN;
let warmAt = 0, warm = false, stoodAt = 0, lamps = false, over = -9e9;
function engine(now) {
  const oil = val('oilTemp'), water = val('coolantTemp'), t = Number.isNaN(oil) ? water : oil;
  if (Number.isNaN(t)) return { t };
  if (!Number.isNaN(oil)) { if (oil >= WARM) warm = true; else if (oil < WARM - 15) warm = false; }
  else if (water >= 80) { warmAt ||= val('engineSeconds') > 900 ? 1 : now; warm = now - warmAt > 300e3; } else if (water < 65) { warmAt = 0; warm = false; }
  return { t, name: Number.isNaN(oil) ? 'H2O' : 'ÖL' };
}
// Sekunden, die der Turbo noch braucht: jede schnelle gibt eine halbe dazu, jede langsame zählt schon als Abkühlen
function runOn(now) {
  if (car.demo) return 45 - (now - stoodAt) / 1000;                    // das Auto der Vorschau war auf keiner Autobahn
  const h = car.history('speed', 900, 300); let s = 0;
  for (let i = 1; i < h.length; i++) { const dt = h[i].t - h[i - 1].t; s = h[i].v > FAST ? Math.min(RUN_ON, s + dt / 2) : Math.max(0, s - dt); }
  return s;
}

function draw() {
  const now = Date.now(), hour = new Date(now).getHours(), night = hour >= 18 || hour < 6, on = car.rpm > 300, still = car.speed < 1;
  const m = engine(now); let dim = night ? 0.62 : 1; lamps = false;
  if (still && on) stoodAt ||= now; else stoodAt = 0;
  P.globalCompositeOperation = 'source-over'; P.fillStyle = '#000'; P.fillRect(0, 0, W, H);

  const left = still && on ? Math.ceil(runOn(now)) : 0, R = 67.5, degrees = () => {
    big(m.name || '', R, 17, m.name === 'ÖL' ? 19 : 14, AMBER); if (Number.isNaN(m.t)) return big('--', R, 41, 19, WHITE);
    const s = (car.info.units.temperature === 'F' ? m.t * 1.8 + 32 : m.t).toFixed(0); if (s.length > 2) return big(s, R - 0.5, 41, 16, WHITE); big(s, R - 2.5, 41, 19, WHITE); const x = Math.min(75, Math.round(R - 1.5 + P.measureText(s).width / 2));        // der Gradkreis: vier mal vier Punkte
    P.fillRect(x + 1, 34, 2, 1); P.fillRect(x + 1, 37, 2, 1); P.fillRect(x, 35, 1, 2); P.fillRect(x + 3, 35, 1, 2);
  };
  if (car.state === 'off') { SIGNS.park(40); dim *= 0.45; }
  else if (!car.live) { big('NOCH KEIN', 40, 21, 17, AMBER); big('KONTAKT', 40, 40, 17, AMBER); }
  else if (left > 0) { SIGNS.runOn(left); tiny('TURBO', R, 15, AMBER); tiny('KÜHLT', R, 27, AMBER); tiny('AB', R, 39, AMBER); }
  else if (car.state === 'stopped' && on && car.trip.km > 0.3) { SIGNS.park(); big('AUS', R, 21, 15, AMBER); big('OK', R, 39, 15, AMBER); }
  else if (Number.isNaN(m.t)) { SIGNS.limit(); tiny('TEMP', R, 20, AMBER); big('?', R, 41, 19, AMBER); }        // ein Auto, das keine Temperatur sagt: dann lieber vorsichtig
  else if (warm) { SIGNS.free(); degrees(); }
  else {
    SIGNS.limit(); if (car.rpm > LIMIT + 50) over = now; lamps = now - over < 3000;                        // drei Sekunden halten, damit es an der Grenze nicht flackert
    if (lamps) { P.fillStyle = AMBER; P.beginPath(); P.moveTo(R, 14); P.lineTo(R + 11, 27); P.lineTo(R + 4, 27); P.lineTo(R + 4, 45); P.lineTo(R - 4, 45); P.lineTo(R - 4, 27); P.lineTo(R - 11, 27); P.closePath(); P.fill(); }     // hochschalten
    else degrees();
  }
  if (lamps) { P.fillStyle = AMBER; const flip = Math.floor(now / 500) % 2; for (const [x, y] of flip ? [[4, 4], [75, 55]] : [[75, 4], [4, 55]]) { P.beginPath(); P.arc(x, y, 3.6, 0, 7); P.fill(); } }

  ctx.globalAlpha = 1; ctx.globalCompositeOperation = 'source-over'; ctx.imageSmoothingEnabled = false; ctx.drawImage(small, 0, 0, 320, 240); ctx.drawImage(holes, 0, 0);
  ctx.imageSmoothingEnabled = true; ctx.globalCompositeOperation = 'lighter'; ctx.globalAlpha = 0.25; ctx.drawImage(small, 0, 0, 320, 240);        // der Schein um die Punkte
  ctx.globalCompositeOperation = 'source-over'; ctx.globalAlpha = 1;
  if (dim < 1) { ctx.fillStyle = `rgba(0,0,0,${1 - dim})`; ctx.fillRect(0, 0, 320, 240); }
}
setInterval(() => { if (lamps) draw(); }, 500);                            // nur die Warnlichter brauchen einen Takt
