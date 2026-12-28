// RPG status window. The battery is the hero's HP; the bar is segmented like old RPGs.
const NAVY = '#0c1450', FRAME = '#f4f4f4', EDGE = '#5870d8', DARK = '#081028', DIM = '#8a97c8';
const HPY = '#ffd23f', WHITE = '#ffffff', ORANGE = '#ff9a3c', RED = '#ff4d4d';
const PAL = {
  G: '#48f07a', L: '#b9ffd0', D: '#1f9a48', S: '#8a5a2b',
};
const LEAF = [                                   // 10x10 pixel leaf, the hero
  '.......DDD',
  '.....DDGGL',
  '....DGGGGL',
  '...DGGGGGL',
  '..DGGGGGGD',
  '.DGGGGGGD.',
  'DGGGGGGD..',
  'DGGGGD....',
  'SGGD......',
  'SS........',
];
const PS = '"Press Start 2P", monospace';
const JP = '16px DotGothic16, sans-serif';
const known = v => typeof v === 'number' && !Number.isNaN(v);
const MSG = {                                    // state → two short lines
  driving: ['たびの とちゅう', ''],
  stopped: ['ひと休み。', ''],
  charging: ['やくそうを のんでいる…', ''],
  off: ['ねむっている…', '（さいごの ようす）'],
};

let blink = true;                                // only the low-HP warning blinks
setInterval(() => { blink = !blink; if (known(car.dash) && car.dash < 20) draw(); }, 500);

function text(s, x, y, font, color, align = 'left') {
  ctx.font = font; ctx.fillStyle = color; ctx.textAlign = align; ctx.textBaseline = 'alphabetic';
  ctx.fillText(s, x, y);
  return ctx.measureText(s).width;
}

function sprite(rows, x0, y0, px) {
  rows.forEach((row, r) => [...row].forEach((ch, c) => {
    if (PAL[ch]) { ctx.fillStyle = PAL[ch]; ctx.fillRect(x0 + c * px, y0 + r * px, px, px); }
  }));
}

function draw() {
  // window: white frame, navy field, light blue inner edge
  ctx.fillStyle = FRAME; ctx.fillRect(0, 0, 320, 240);
  ctx.fillStyle = EDGE; ctx.fillRect(6, 6, 308, 228);
  ctx.fillStyle = NAVY; ctx.fillRect(9, 9, 302, 222);

  const has = known(car.dash);
  const pct = has ? Math.max(0, Math.min(100, car.dash)) : 0;
  const low = has && pct < 20;
  const hpCol = !has ? DIM : pct > 50 ? '#48f07a' : pct > 20 ? '#ffe14d' : RED;
  const hi = !has ? DIM : pct > 50 ? '#b9ffd0' : pct > 20 ? '#fff6b0' : '#ffb0b0';
  const lo = !has ? DIM : pct > 50 ? '#1f9a48' : pct > 20 ? '#b08a10' : '#a01818';

  // name row: pixel hero, name, level
  sprite(LEAF, 20, 14, 3);
  text('リーフ', 60, 32, JP, WHITE);
  text('LV40', 302, 32, '16px ' + PS, HPY, 'right');

  // HP label and the number with %
  text('HP', 20, 66, '16px ' + PS, HPY);
  text(has ? 'のこり ' + (car.range ?? 0).toFixed(0) + 'km' : '', 302, 66, JP, WHITE, 'right');
  const numStr = has ? String(Math.round(pct)) : '--';
  const w = text(numStr, 20, 106, '40px ' + PS, has ? WHITE : DIM);
  if (has) text('%', 20 + w + 6, 106, '16px ' + PS, DIM);

  // segmented HP bar: 23 blocks, each 10 px wide with a 2 px gap
  ctx.fillStyle = WHITE; ctx.fillRect(18, 116, 284, 2); ctx.fillRect(18, 136, 284, 2);
  ctx.fillRect(18, 116, 2, 22); ctx.fillRect(300, 116, 2, 22);
  const N = 23;
  for (let i = 0; i < N; i++) {
    const x = 22 + i * 12;
    ctx.fillStyle = DARK; ctx.fillRect(x, 120, 10, 14);
    const frac = Math.max(0, Math.min(1, pct / (100 / N) - i));
    const fw = Math.round(10 * frac);
    if (fw > 0) {
      ctx.fillStyle = hpCol; ctx.fillRect(x, 120, fw, 14);
      ctx.fillStyle = hi; ctx.fillRect(x, 120, fw, 2);
      ctx.fillStyle = lo; ctx.fillRect(x, 132, fw, 2);
    }
  }

  // what the car is doing, as a battle action
  const p = car.power;
  if (known(p) && p > 0.5) text('こうげき ' + p.toFixed(0) + 'kW', 20, 158, JP, ORANGE);
  else if (known(p) && p < -0.5) text('かいふく ' + (-p).toFixed(0) + 'kW', 20, 158, JP, '#48f07a');
  if (known(car.trip.km)) text('たび ' + car.trip.km.toFixed(1) + 'km', 302, 158, JP, DIM, 'right');

  // message window
  ctx.fillStyle = FRAME; ctx.fillRect(14, 170, 292, 58);
  ctx.fillStyle = NAVY; ctx.fillRect(17, 173, 286, 52);
  let lines;
  if (!has) lines = ['ぼうけんのしょを', 'よみこみ中…'];
  else if (low) lines = [blink ? 'HPが すくない！' : ' ', 'じゅうでん しよう'];
  else lines = MSG[car.state] ?? ['ぼうけんの じゅんびを…', ''];
  text(lines[0], 28, 196, JP, low && blink ? RED : WHITE);
  if (lines[1]) text(lines[1], 28, 216, JP, DIM);
  if (!car.driving && has) {                     // blinking "next" triangle, pixel style
    ctx.fillStyle = blink ? WHITE : NAVY;
    ctx.fillRect(286, 208, 3, 3); ctx.fillRect(289, 211, 3, 3); ctx.fillRect(292, 214, 3, 3);
    ctx.fillRect(289, 217, 3, 3); ctx.fillRect(286, 220, 3, 3);
  }
}
canvas.addEventListener('click', e => { if (e.offsetY < 170) hana.next(); else hana.talk(); });
