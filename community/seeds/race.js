// Race-car shift lights: power fills the LED bar on top
const N = 16, MAXKW = 100;
let shown = 0;
function ledColor(i) { return i < 8 ? '#27e05a' : i < 12 ? '#ffc400' : '#ff2a2a'; }
function draw(t) {
  ctx.fillStyle = '#050505'; ctx.fillRect(0, 0, 320, 240);
  const p = isNaN(car.power) ? 0 : car.power;
  const target = Math.max(0, Math.min(1, p / MAXKW)) * N;
  shown += (target - shown) * 0.5;
  const lit = shown;
  // LED bar
  const w = 17, gap = 2.6, x0 = (320 - (N * w + (N - 1) * gap)) / 2;
  for (let i = 0; i < N; i++) {
    const x = x0 + i * (w + gap), y = 10, h = 30;
    const on = Math.max(0, Math.min(1, lit - i));
    ctx.fillStyle = '#1a1a1a'; ctx.beginPath(); ctx.roundRect(x, y, w, h, 4); ctx.fill();
    if (on > 0.05) {
      ctx.save(); ctx.globalAlpha = 0.35 + 0.65 * on;
      ctx.shadowColor = ledColor(i); ctx.shadowBlur = 12;
      ctx.fillStyle = ledColor(i); ctx.beginPath(); ctx.roundRect(x, y, w, h, 4); ctx.fill();
      ctx.restore();
    }
  }
  // regen: blue strip under the bar
  if (p < -1) {
    const r = Math.min(1, -p / 40);
    ctx.fillStyle = '#2f8cff'; ctx.fillRect(160 - 150 * r, 46, 300 * r, 4);
  }
  // speed
  ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
  ctx.fillStyle = '#fff'; ctx.font = '700 118px "Orbitron"';
  ctx.fillText(isNaN(car.speed) ? '--' : Math.round(car.speed), 160, 125);
  ctx.fillStyle = '#8a8a8a'; ctx.font = '700 18px "Orbitron"';
  ctx.fillText('km/h', 160, 190);
  // bottom: power & soc
  ctx.textAlign = 'left'; ctx.fillStyle = p > 0 ? '#ffc400' : '#2f8cff';
  ctx.font = '700 26px "Orbitron"';
  ctx.fillText((isNaN(car.power) ? '--' : Math.round(p)) + ' kW', 10, 220);
  ctx.textAlign = 'right'; ctx.fillStyle = '#ddd';
  ctx.fillText((isNaN(car.soc) ? '--' : Math.round(car.soc)) + ' %', 310, 220);
}
