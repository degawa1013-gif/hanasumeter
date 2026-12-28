// SPDX-License-Identifier: MIT
// Pulse · Hanasumeter 0.6 / EV. The dial reads km/h, the battery follows
// the car's dashboard. A double tap starts one conversation while parked.
const ja = car.info.language === 'ja';
const ink = '#f7fbff', mint = '#61f2c3';
const dial = new OffscreenCanvas(320, 240), bg = dial.getContext('2d');
const x0 = 160, y0 = 146, start = Math.PI * 0.90, sweep = Math.PI * 1.20;
const point = (a, r) => [x0 + r * Math.cos(a), y0 + r * Math.sin(a)];
const parked = () => car.live && car.gear === 'P' && car.speed === 0 &&
    (car.state === 'stopped' || car.state === 'charging');
let prev = null;
canvas.addEventListener('click', e => {
  if (!parked()) { prev = null; return; }
  if (prev && e.timeStamp - prev.t >= 60 && e.timeStamp - prev.t <= 390 &&
      Math.hypot(e.offsetX - prev.x, e.offsetY - prev.y) <= 38) {
    prev = null;
    hana.talk();
    return;
  }
  prev = {x:e.offsetX, y:e.offsetY, t:e.timeStamp};
});
document.addEventListener('visibilitychange', () => { prev = null; });
function arc(c, r, pen, w, a = start, b = start + sweep) {
  c.strokeStyle = pen; c.lineWidth = w; c.lineCap = 'round';
  c.beginPath(); c.arc(x0, y0, r, a, b); c.stroke();
}
function drawFace() {
  bg.fillStyle = '#05080e'; bg.fillRect(0, 0, 320, 240);
  // A reflected wash inside the dial, darkest behind the readout.
  const g = bg.createRadialGradient(160, 136, 35, 160, 146, 120);
  g.addColorStop(0, '#060a11'); g.addColorStop(.65, '#0b1924');
  g.addColorStop(.92, '#133442'); g.addColorStop(1, '#070c14');
  bg.fillStyle = g; bg.beginPath(); bg.arc(x0, y0, 120, start, start+sweep); bg.fill();
  const a = bg.createLinearGradient(37, 0, 283, 0);
  a.addColorStop(0, '#168eff'); a.addColorStop(.28,'#4de6ed');
  a.addColorStop(.60, mint); a.addColorStop(1, '#33b7c2');
  arc(bg, 118, '#0e2939', 7);
  arc(bg, 118, a, 3.4);
  const fade = bg.createLinearGradient(0, 138, 0, 185);
  fade.addColorStop(0, 'rgba(5,8,14,0)'); fade.addColorStop(1, '#05080e');
  bg.fillStyle = fade; bg.fillRect(0, 138, 320, 48);
  for (let i = 0; i <= 60; ++i) {
    const r = start + sweep * i / 60, major = i % 5 === 0;
    bg.strokeStyle = major ? '#b3e7eb' : '#497084'; bg.lineWidth = major ? 2 : 1;
    bg.beginPath(); bg.moveTo(...point(r, 109)); bg.lineTo(...point(r, major ? 100 : 105)); bg.stroke();
  }
}
drawFace();
function label(s, x, y, font, col, align='center') {
  ctx.font = font; ctx.fillStyle = col; ctx.textAlign = align;
  ctx.textBaseline = 'middle'; ctx.fillText(s, x, y);
}
function pill(x, y, w, h, r, col) {
  ctx.fillStyle = col; ctx.beginPath(); ctx.roundRect(x, y, w, h, r); ctx.fill();
}
function draw() {
  const v = car.speed, ok = Number.isFinite(v), pct = car.dash, hasPct = Number.isFinite(pct);
  ctx.drawImage(dial,0,0);
  if (ok) {
    const edge = start + sweep * Math.max(0,Math.min(1,v/180));
    if (v > 0) arc(ctx,118,'#c1ffec',4,start,edge);
    ctx.fillStyle = ink; ctx.beginPath(); ctx.arc(...point(edge,118),4.5,0,2*Math.PI); ctx.fill();
  }
  const gear = car.live ? car.gear : '';
  if (gear) {
    pill(14,12,29,25,7,gear==='P' ? mint : '#eef5ff');
    label(gear,28.5,24.5,'bold 19px Inter','#071613');
  }
  const fill = hasPct && pct < 15 ? '#ffb554' : mint;
  const charge = (hasPct ? Math.round(pct) : '--')+'%';
  label(charge,306,24.5,'600 18px Inter',ink,'right');
  const bx = Math.round(274-ctx.measureText(charge).width);
  pill(bx,18,23,13,3,fill); pill(bx+2,20,19,9,1,'#05080e');
  pill(bx+24,22,2,5,1,fill);
  if (hasPct && pct>0) pill(bx+3,21,Math.min(17,17*pct/100),7,1.2,fill);
  const text = ok ? String(Math.round(v)) : '–';
  label(text,160,105,text.length>2 ? '600 82px Inter' : '600 105px Inter',ink);
  label('km/h',160,164,'500 17px Inter','#a9bfcb');
  if (parked()) {
    const now = performance.now();
    const bars = [6,14,22,12,7];
    for (let i=0;i<5;i++) {
      const h = bars[i]*(.88+.12*Math.sin(now*.0038+i*1.37));
      pill(61 + i*5,210-h/2,3,h,1.5,mint);
    }
    label(ja ? 'ダブルタップで話す' : 'Double-tap to talk',95,209,'600 18px sans-serif',ink,'left');
  } else if (!car.live) {
    label(car.state === 'off' ? (ja ? '車はオフです' : 'Car off') : (ja ? '車の応答を待っています' : 'Waiting for the car'),160,209,'500 15px sans-serif','#a9bfcb');
  } else if (Number.isFinite(car.range)) {
    label(ja ? '航続可能距離' : 'Range',152,209,'500 15px sans-serif','#a9bfcb','right');
    label(Math.round(car.range)+' km',164,209,'600 19px Inter',mint,'left');
  }
}
function pulseFrame() {
  if (parked()) draw();
  setTimeout(pulseFrame,100);
}
pulseFrame();
