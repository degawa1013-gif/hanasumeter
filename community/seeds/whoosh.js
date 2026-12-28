// an engine for a car that has none. The gadget hums with the speed, and the sound is written
// across the screen the way a manga would: the faster, the longer and the more slanted the ブーン, and the more speed lines.
// As in a manga nothing moves: it is only on while driving, and then something that runs about would draw the eye.
// Tap anywhere: sound off and on again. It sounds only while this page is showing and the car rolls.
car.refresh = 0.5;
let on = localStorage.getItem('sound') !== 'off';
let v = 0, kw = 0, nextAt = 0;                   // eased speed and power, so pitch glides between readings
canvas.addEventListener('click', () => {
  on = !on; localStorage.setItem('sound', on ? 'on' : 'off'); nextAt = 0;
});
const rolling = () => car.driving && car.speed > 2;

// The small speaker has no real bass: two close tones in turn, 25 ms each, make it growl instead.
setInterval(() => {
  const now = Date.now();
  if (!on || !rolling() || now < nextAt) return;
  const n = 10, from = v, to = v + (car.speed - v) * 0.4, seq = [];
  for (let i = 0; i < n; i++) {
    const f = 170 + (from + (to - from) * i / n) * 4.2;      // 170 Hz at walking pace, 590 Hz at 100 km/h
    seq.push([Math.round(i % 2 ? f * 0.75 : f), 25]);
  }
  hana.beep(seq, undefined, 0.22 + 0.3 * Math.min(1, Math.max(0, kw) / 50));
  nextAt = now + n * 25 - 15;
}, 40);

const LINES = Array.from({ length: 26 }, (_, i) => {  // speed lines, one fixed drawing
  const r = k => { const s = Math.sin(i * 127.1 + k * 311.7) * 43758.5; return s - Math.floor(s); };
  return { y: 6 + r(1) * 228, len: 60 + r(2) * 200, x: r(3) * 320, w: 1 + r(4) * 3.5, at: 5 + r(5) * 70 };
});
let last = 0;
function word(a, b, C, stretch, lean, size) {        // a ーーー b
  ctx.save(); ctx.translate(160, 122); ctx.transform(1, 0, -lean, 1, 0, 0);
  ctx.font = `900 ${size}px sans-serif`; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
  const half = stretch / 2 + size / 2, wa = size * [...a].length;
  const shape = color => {
    ctx.fillStyle = color;
    ctx.fillText(a, -half - (wa - size) / 2, 0); ctx.fillText(b, half, 0);
    ctx.beginPath(); ctx.moveTo(-stretch / 2 + 2, -11); ctx.lineTo(stretch / 2 - 2, -6); ctx.lineTo(stretch / 2 - 2, 6); ctx.lineTo(-stretch / 2 + 2, 11); ctx.closePath(); ctx.fill();
  };
  ctx.save(); ctx.translate(6, 6); shape(C.pop); ctx.restore();
  shape(C.ink); ctx.restore();
}
function draw(t) {
  const dt = Math.min(0.3, (t - last) / 1000 || 0); last = t;
  v += ((car.speed || 0) - v) * (1 - Math.exp(-dt * 2)); kw += ((car.power || 0) - kw) * (1 - Math.exp(-dt * 2));
  const h = new Date().getHours(), night = h >= 18 || h < 6;
  const C = night ? { bg: '#000', ink: '#f1d9ae', pop: '#a13d12', line: '#4a3d2a', soft: '#a18a66' }
                  : { bg: '#fbf7ea', ink: '#141210', pop: '#ffc21a', line: '#23201c', soft: '#5c564b' };
  ctx.fillStyle = C.bg; ctx.fillRect(0, 0, 320, 240);
  const go = rolling(), k = Math.min(1, v / 100);

  if (go) {
    ctx.fillStyle = C.line;
    for (const l of LINES) {
      if (v < l.at || (l.y > 60 && l.y < 188)) continue;           // more lines as it gets faster, none behind the word
      const x = l.x - 60;
      ctx.beginPath(); ctx.moveTo(x, l.y); ctx.lineTo(x + l.len * (0.5 + k), l.y - l.w / 2); ctx.lineTo(x + l.len * (0.5 + k), l.y + l.w / 2); ctx.closePath(); ctx.fill();
    }
    if (on) {
      if (kw < -3) word('ヒュ', 'ン', C, 20 + 34 * k, 0.05, 78);
      else word('ブ', 'ン', C, 24 + 78 * k, 0.05 + 0.2 * k, 88 + Math.min(10, Math.max(0, kw) / 6));
    }
  }
  if (!go || !on) {
    ctx.textAlign = 'center'; ctx.textBaseline = 'middle'; ctx.fillStyle = C.soft; ctx.font = '300 58px sans-serif';
    ctx.fillText(on ? 'シーン…' : 'しーっ', 160, 118);
  }
  ctx.textAlign = 'center'; ctx.textBaseline = 'alphabetic'; ctx.fillStyle = C.soft; ctx.font = '17px sans-serif';
  const hint = !on ? '音は切ってあります ・ タップで鳴らす' : go ? 'タップで静かに' : car.live ? '走り出すと鳴ります' : '車はおやすみ中';
  const w = ctx.measureText(hint).width;
  ctx.fillStyle = C.bg; ctx.fillRect(160 - w / 2 - 8, 206, w + 16, 26);
  ctx.fillStyle = C.soft; ctx.fillText(hint, 160, 225);
  requestAnimationFrame(draw);
}
