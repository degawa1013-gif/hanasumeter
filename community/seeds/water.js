// "How long till 80%?": the screen is a glass jug, the battery is the water, 80 is the mark to fill to.
// 80 means what the car's own meter shows; the battery's real % runs about 5 higher.
const MARK = 80, load = () => { try { return JSON.parse(localStorage.getItem('last')); } catch { return null; } };
let last = load(), saved = 0, level = NaN, eta = NaN, etaAt = 0, before = 0;
const yOf = p => 240 - p * 2.3;                                     // 100 % is just below the top edge

const mean = a => a.length ? sci.stats(a).mean : NaN;
function offset() {                                                 // battery % minus meter %
  const a = car.history('soc', 3600, 60), b = car.history('dash', 3600, 60);
  const d = mean(a.map(p => p.v).filter(isFinite)) - mean(b.map(p => p.v).filter(isFinite));
  return d > 0 && d < 12 ? d : (car.soc - car.dash > 0 ? car.soc - car.dash : 5);
}
// minutes from -> to, at kw now; a fast charger slows down as the battery fills
function minutes(from, to, kw, fade) {
  const perPct = (car.ahr > 40 ? car.ahr : 100) * 0.355 / 100;      // kWh for one %
  let m = 0;
  for (let p = from; p < to; p += 0.5) {
    const k = Math.max(kw + fade * (p - from), Math.min(kw, 9));
    m += Math.min(0.5, to - p) * perPct / k * 60;
  }
  return m;
}
function fadeNow(kw) {
  if (kw < 9) return 0;
  const s = car.history('soc', 600, 60), w = car.history('power', 600, 60), x = [], y = [];
  s.forEach((p, i) => { if (w[i] && isFinite(p.v) && w[i].v < -5) { x.push(p.v); y.push(-w[i].v); } });
  if (x.length > 5 && x[x.length - 1] - x[0] > 1.5) return Math.max(-1.6, Math.min(0, sci.polyfit(x, y, 1).slope));
  return -0.5;
}

function look() {                                                   // what is true right now
  const off = offset();
  if (car.charging && car.live) {
    const h = car.history('power', 120, 20).map(p => -p.v).filter(v => v > 0.5);
    const kw = h.length ? sci.stats(h).median : -car.power, pct = car.soc - off;
    if (!(etaAt > Date.now() - 10000)) { eta = minutes(pct, MARK, kw, fadeNow(kw)); etaAt = Date.now(); }
    if (Date.now() - saved > 20000 && kw > 0.5) {
      saved = Date.now(); last = { at: saved, pct, kw, fade: fadeNow(kw), eta };
      localStorage.setItem('last', JSON.stringify(last));
    }
    return { mode: 'fill', pct, eta, kw };
  }
  if (car.live) {
    if (last) { last = null; localStorage.removeItem('last'); }
    return { mode: 'calm', pct: car.soc - off };
  }
  if (last && Date.now() - last.at < 20 * 3600e3) {                 // car asleep on the charger: work it out from the last reading
    const gone = (Date.now() - last.at) / 60000;
    let pct = last.pct;
    while (pct < 95 && minutes(last.pct, pct + 0.5, last.kw, last.fade) < gone) pct += 0.5;
    return { mode: 'guess', pct, eta: last.eta - gone, kw: last.kw };
  }
  return { mode: 'calm', pct: car.soc - off };
}

const bub = Array.from({ length: 16 }, (_, i) => ({ x: (i * 73 + 20) % 300 + 8, s: 0.5 + (i * 37 % 10) / 10, r: 1.5 + i % 4, o: i * 41 }));
const clock = m => new Date(Date.now() + m * 60000).toLocaleTimeString('en-GB', { hour: '2-digit', minute: '2-digit' });
const dur = m => m < 60 ? [String(Math.max(1, Math.round(m))), 'min'] : [Math.floor(m / 60) + ':' + String(Math.round(m % 60)).padStart(2, '0'), 'hours'];

function surface(y, t, amp) {
  ctx.beginPath(); ctx.moveTo(0, 240);
  for (let x = 0; x <= 320; x += 8) ctx.lineTo(x, y + Math.sin(x / 34 + t / 700) * amp + Math.sin(x / 15 - t / 430) * amp * 0.4);
  ctx.lineTo(320, 240); ctx.closePath();
}
function draw(now) {
  const t = performance.now(), s = look(), h = new Date().getHours(), night = h >= 17 || h < 6;
  if (isFinite(s.pct)) level = isFinite(level) ? level + (s.pct - level) * 0.1 : s.pct;
  const c = night ? { air: '#0a0f14', ink: '#a9c4cf', deep: '#04283d', top: '#0f5f80', on: '#e2f4fa', mark: '#f0a04b' }
                  : { air: '#f3efe4', ink: '#12384a', deep: '#07456a', top: '#1583ab', on: '#ffffff', mark: '#d1491f' };
  const y = isFinite(level) ? yOf(level) : 236, moving = s.mode === 'fill', amp = moving ? 3 : 1.2;

  const words = color => {                                          // drawn twice: dark in the air, light in the water
    ctx.fillStyle = color; ctx.textBaseline = 'alphabetic';
    for (let p = 10; p <= 90; p += 10) if (p !== MARK) ctx.fillRect(p % 50 ? 306 : 298, yOf(p) - 1, 22, 2);
    const big = (n, unit, base) => {
      ctx.font = '700 104px "Barlow Condensed"'; const w = ctx.measureText(n).width;
      ctx.font = '600 40px "Barlow Condensed"'; const u = ctx.measureText(unit).width, x = 144 - (w + 10 + u) / 2;
      ctx.textAlign = 'left'; ctx.fillText(unit, x + w + 10, base);
      ctx.font = '700 104px "Barlow Condensed"'; ctx.fillText(n, x, base);
    };
    const line = (txt, yy, size = 28, w = 500) => { ctx.textAlign = 'center'; ctx.font = `${w} ${size}px "Barlow Condensed"`; ctx.fillText(txt, 144, yy); };
    if (!isFinite(s.pct)) { line('No reading yet', 118, 38, 600); line('Switch the car on to see the level', 152, 24); return; }
    if (s.pct >= MARK) { big(Math.round(s.pct), '%', 172); line(moving ? 'past the mark, time to unplug' : 'above the 80 mark', 210); return; }
    if (s.mode === 'calm') {
      const m = minutes(s.pct, MARK, 38, -0.7);
      big(Math.round(s.pct), '%', 160);
      line('not charging', 192, 26);
      if (!car.driving) line(`fast charger to 80: roughly ${dur(m).join(' ')}`, 222, 24);
      else line(`${Math.round(MARK - s.pct)}% short of the mark`, 222, 26);
      return;
    }
    if (s.eta <= 0) { line('should be at 80 by now', 140, 34, 600); line('estimated, the car is asleep', 172, 24); return; }
    big(...dur(s.eta), 160);
    line(`80% at about ${clock(s.eta)}`, 196, 30, 600);
    line(s.mode === 'guess' ? 'estimated, the car is asleep' : `now ${Math.round(s.pct)}%, filling at ${s.kw.toFixed(s.kw < 10 ? 1 : 0)} kW`, 226, 24);
  };

  ctx.fillStyle = c.air; ctx.fillRect(0, 0, 320, 240);
  words(c.ink);
  ctx.save();
  surface(y, moving ? t : 0, amp); ctx.clip();
  const g = ctx.createLinearGradient(0, y, 0, 240); g.addColorStop(0, c.top); g.addColorStop(1, c.deep);
  ctx.fillStyle = g; ctx.fillRect(0, y - 6, 320, 250 - y);
  if (moving) {
    ctx.strokeStyle = c.on; ctx.lineWidth = 1.2; ctx.globalAlpha = 0.35;
    bub.forEach(b => {
      const span = 250 - y, yy = 246 - ((t / 28 * b.s + b.o) % span);
      ctx.beginPath(); ctx.arc(b.x + Math.sin(yy / 14) * 3, yy, b.r, 0, 7); ctx.stroke();
    });
    ctx.globalAlpha = 1;
  }
  words(c.on);
  ctx.restore();
  // the mark, always on top
  const my = yOf(MARK);
  ctx.fillStyle = c.mark;
  ctx.fillRect(0, my - 1.5, 262, 3);
  ctx.font = '700 32px "Barlow Condensed"'; ctx.textAlign = 'right'; ctx.textBaseline = 'middle'; ctx.fillText('80%', 314, my);
}
(function loop() { if (car.charging && car.live) draw(); requestAnimationFrame(loop); })();
