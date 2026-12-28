// SPDX-License-Identifier: MIT
// My Charge / ハナスメーター 0.6.0 ・ 日産リーフ ZE1
// Set data.showTemperature to false for the first edit, or data.digitColor
// to 'white' to see the second. The final screen works with no settings.
const ja = car.info.language === 'ja';
const white = '#ffffff', secondary = '#c0ced7', dim = '#32404a';
const canTalk = () => car.live && car.gear === 'P' && car.speed === 0 &&
  (car.state === 'stopped' || car.state === 'charging');
let lastTap = null;
canvas.addEventListener('click', e => {
  if (!canTalk()) { lastTap = null; return; }
  const {offsetX:x, offsetY:y, timeStamp:t} = e;
  if (lastTap && t-lastTap.t >= 60 && t-lastTap.t <= 390 &&
      Math.hypot(x-lastTap.x, y-lastTap.y) <= 38) {
    lastTap = null;
    hana.talk();
  } else lastTap = {x, y, t};
});
document.addEventListener('visibilitychange', () => { lastTap = null; });

function text(s, x, y, font, color, align='center') {
  ctx.font = font;
  ctx.fillStyle = color;
  ctx.textAlign = align;
  ctx.textBaseline = 'middle';
  ctx.fillText(s, x, y);
}
function draw() {
  if (!canTalk()) lastTap = null;
  const pct = car.live && Number.isFinite(car.dash) && car.dash >= 0 && car.dash <= 100
    ? Math.round(car.dash) : null;
  const temp = car.live && Number.isFinite(car.temp) ? Math.round(car.temp) : null;
  const accent = data.digitColor === 'white' ? white : '#ff912f';
  const showTemp = data.showTemperature !== false;
  ctx.fillStyle = '#000000';
  ctx.fillRect(0, 0, 320, 240);
  ctx.fontVariantNumeric = 'tabular-nums';

  const header = !car.live ? (ja ? '車の応答待ち' : 'Waiting for the car')
    : car.state === 'charging' ? (ja ? '充電中' : 'Charging') : (ja ? '電池残量' : 'Battery');
  ctx.save();
  if (!showTemp) ctx.translate(0, 17);
  if (car.live && car.state === 'charging') {
    ctx.fillStyle = white;
    ctx.fill(new Path2D('M130 12L119 27H126L123 37L136 21H129Z'));
    text(header, 172, 25, '600 19px sans-serif', secondary);
  } else text(header, 160, 25, '600 19px sans-serif', secondary);

  const digits = pct === null ? '--' : String(pct);
  const numeral = pct === 100 ? 'bold 121px Inter' : 'bold 146px Inter';
  ctx.font = numeral;
  const width = ctx.measureText(digits).width;
  text(digits, 147, 102, numeral, pct === null ? secondary : accent);
  text('%', 151 + width/2, 137, '600 37px Inter', white, 'left');

  // Each segment spans two percentage points. The last can be half filled.
  for (let i=0; i<50; i++) {
    const x=36+i*5, w=Math.min(2, Math.max(0, (pct ?? 0)-2*i));
    ctx.fillStyle = dim;
    ctx.fillRect(x, 173, 3, 8);
    if (w > 0) {
      ctx.fillStyle = white;
      ctx.fillRect(x, 173, 1.5*w, 8);
    }
  }
  ctx.restore();
  if (!showTemp) return;
  const degrees = (temp === null ? '--' : String(temp)) + '°C';
  ctx.font = '600 31px Inter';
  const split = 160 + ((ja ? 80 : 121) - ctx.measureText(degrees).width)/2;
  text(ja ? '電池温度' : 'Battery temp', split-7, 210, '500 20px sans-serif', secondary, 'right');
  text(degrees, split+7, 210, '600 31px Inter', white, 'left');
}
