// Quiet luxury: one number, the remaining range. Muted champagne, dimmer after dark.
function draw(t) {
  ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240);
  const h = new Date().getHours() + new Date().getMinutes() / 60;
  const night = h >= 17 || h < 6.5;
  const k = night ? 0.5 : 0.8;                       // overall brightness
  const low = !isNaN(car.range) && car.range < 30;
  const rgb = low ? [176, 120, 84] : [186, 170, 134];  // muted bronze / muted champagne
  const c = a => `rgb(${rgb.map(v => Math.round(v * k * a)).join(',')})`;
  const s = isNaN(car.range) ? '--' : String(Math.round(car.range));
  ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
  ctx.fillStyle = c(1); ctx.font = '400 140px "Playfair Display"';
  ctx.fillText(s, 160, 112, 290);
  ctx.fillStyle = c(0.6); ctx.font = '400 18px "Playfair Display"'; ctx.letterSpacing = '6px';
  ctx.fillText('km', 163, 192);
}
