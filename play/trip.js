// SPDX-License-Identifier: MIT
// One synthetic test drive for both the phone and the pictures Muse brings back.
function postcard(ctx, design, t, en, result=null) {
  ctx.save(); ctx.scale(ctx.canvas.width/640, ctx.canvas.height/480);
  road(ctx, design.scene, t, Drive.distance(design.run,t));
  device(ctx,design,t,en);
  ctx.textBaseline='middle'; ctx.font='bold 15px sans-serif'; ctx.fillStyle='#eef6ff';
  ctx.textAlign='left'; ctx.fillText(en?'Hanasumeter':'ハナスメーター',23,457);
  ctx.textAlign='right'; ctx.fillStyle='#cbdbef'; ctx.font='14px sans-serif';
  ctx.fillText((result||Drive.phase(design.run,t)[en?1:0])+'   /   '+(en?'SIMULATION':'模擬走行'),616,457,355);
  ctx.restore();
}

function device(ctx,design,t,en) {
  ctx.save();
  function rect(x,y,w,h,r,color) {
    ctx.fillStyle=color; ctx.beginPath(); ctx.roundRect(x,y,w,h,r); ctx.fill();
  }
  ctx.shadowColor='#02070fba'; ctx.shadowBlur=26; ctx.shadowOffsetY=15;
  rect(120,105,400,330,26,'#536178'); ctx.shadowBlur=0; ctx.shadowOffsetY=0;
  rect(122,107,396,326,24,'#0b101b');
  rect(138,122,364,274,9,'#010307');
  ctx.save(); ctx.translate(140,124); ctx.scale(1.125,1.125);
  drawMeter(ctx,design,Drive.at(design.run,t),en,t); ctx.restore();
  ctx.strokeStyle='#995f47'; ctx.lineWidth=1.6;
  for (const x of [212,320,428]) { ctx.beginPath(); ctx.arc(x,414,5,0,2*Math.PI); ctx.stroke(); }
  ctx.restore();
}
