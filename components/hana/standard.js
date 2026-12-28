// The built-in screen, written as a program: a starting point for "like now, but ...".
// (The gadget doesn't run this file. Copy it to screens/main.js, change it and call hana.screen.)
const FG = '#f2f5f4', DIM = '#8a979c', LINE = '#263036', USE = '#ffb454', GAIN = '#5bd6a2', BG = '#0b0f12';
const ja = car.info.language === 'ja', miles = car.info.units.distance === 'mi', hot = car.info.units.temperature === 'F';      // car.* are always km/h, km and °C
const degrees = c => (hot ? c * 1.8 + 32 : c).toFixed(0), D = hot ? '℉' : '℃';
const VALUE = {                                 // name, number, unit
  soc: [ja ? '残量' : 'Charge', () => car.soc.toFixed(1), '%'],
  power: [ja ? '出力' : 'Power', () => car.power.toFixed(1), 'kW'],
  speed: [ja ? '車速' : 'Speed', () => (miles ? car.speed / 1.609344 : car.speed).toFixed(0), miles ? 'mph' : 'km/h'],
  temp: [ja ? '電池温度' : 'Battery', () => degrees(car.temp), D],
  rpm: [ja ? '回転数' : 'Revs', () => car.rpm.toFixed(0), 'rpm'],
  coolant: [ja ? '水温' : 'Coolant', () => degrees(car.coolant), D],
  fuel: [ja ? '燃料' : 'Fuel', () => car.fuel.toFixed(0), '%'],
  outside: [ja ? '外気温' : 'Outside', () => degrees(car.outside), D],
  v12: ['12V', () => car.v12.toFixed(1), 'V'],
};
// the first four that this car has, the first of them large. A car with an engine begins with its speed
const PLUG = ['soc', 'power', 'speed', 'temp', 'outside', 'v12'], ENGINE = ['speed', 'rpm', 'coolant', 'fuel', 'outside', 'v12'];
const order = () => /electric|plugin/.test(car.info.kind) || (car.soc >= 0 && !car.has('rpm')) ? PLUG : ENGINE;
const STATE = ja ? { driving: '走行中', stopped: '停車中', charging: '充電中', off: '車は OFF', searching: 'アダプタを探している', waiting: '車を確かめている' }
  : { driving: 'Driving', stopped: 'Parked', charging: 'Charging', off: 'The car is off', searching: 'Looking for the adapter', waiting: 'Checking the car' };
let most = 6000;                                // the most revs so far: the full width of the bar

const text = (s, x, y, font, color, align = 'left') => {
  ctx.font = font; ctx.fillStyle = color; ctx.textAlign = align; ctx.textBaseline = 'alphabetic';
  ctx.fillText(s, x, y);
};
const bar = (from, to, color) => { ctx.fillStyle = color; ctx.fillRect(Math.min(from, to), 138, Math.abs(to - from) || 0, 8); };

function draw() {
  ctx.fillStyle = BG; ctx.fillRect(0, 0, 320, 240);
  text(STATE[car.state] ?? '', 10, 22, '16px sans-serif', car.charging ? GAIN : FG);
  text(new Date().toLocaleTimeString(ja ? 'ja-JP' : 'en-GB', { hour: 'numeric', minute: '2-digit' }), 310, 22, '16px sans-serif', FG, 'right');
  ctx.fillStyle = LINE; ctx.fillRect(10, 30, 300, 1);

  const ink = car.live ? FG : DIM;              // old values are dimmer
  const [first, ...others] = order().filter(name => car.has(name)).slice(0, 4);
  if (first) {
    const [name, number, unit] = VALUE[first];
    text(name, 10, 56, '16px sans-serif', DIM);
    text(number(), 242, 122, 'bold 72px sans-serif', ink, 'right');
    text(unit, 250, 120, unit.length > 3 ? '16px sans-serif' : 'bold 28px sans-serif', DIM);
  }
  bar(10, 310, LINE);
  if (car.has('power')) {                       // using to the right, regenerating or charging to the left; square root so small values show
    const kw = car.live ? car.power : 0;
    bar(160, 160 + Math.sign(kw) * 150 * Math.sqrt(Math.min(Math.abs(kw) / (kw > 0 ? 110 : 60), 1)), kw > 0 ? USE : GAIN);
    ctx.fillStyle = DIM; ctx.fillRect(159, 134, 2, 16);
  } else if (car.live && car.rpm > 0) {
    most = Math.max(most, car.rpm);
    bar(10, 10 + 300 * car.rpm / most, USE);
  }
  others.forEach((k, i) => {
    text(VALUE[k][0], 10 + i * 78, 178, '16px sans-serif', DIM);
    text(VALUE[k][1](), 10 + i * 78, 210, 'bold 28px sans-serif', ink);
  });
  ctx.fillStyle = GAIN; ctx.beginPath(); ctx.roundRect(244, 158, 68, 74, 12); ctx.fill();
  text(ja ? '話す' : 'Talk', 278, 204, '26px sans-serif', BG, 'center');
}
canvas.addEventListener('click', e => {
  if (e.offsetX >= 236 && e.offsetY >= 150) hana.talk(); else hana.next();
});
