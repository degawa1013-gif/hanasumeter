// SPDX-License-Identifier: MIT
// An original pixel-art passenger. This function also travels, on its own,
// inside a 320 × 240 screen program. The strip of numbers stays visible.
function dogMeter(ctx, design, readings, en, t = 0) {
  const {main, left, right, watch, limit} = design;
  const fields = Design.fields;
  const label = key => fields[key][en ? 1 : 0];
  const value = key => {
    const n = readings[key];
    if (!Number.isFinite(n)) return '--';
    if (key === 'gear' && n === 0) return 'N';
    if (key === 'noise') return n ? (en ? 'YES' : 'あり') : (en ? 'NO' : 'なし');
    return String(n);
  };
  const speed = readings.speed, noise = readings.noise === 1;
  const hot = limit > 0 && Number.isFinite(readings[watch]) && readings[watch] >= limit;
  const nap = !hot && !noise && speed === 0;
  const wind = !noise && !hot && speed >= 58;
  const cycle = n => Math.sin(2 * Math.PI * n * t);
  const sleepy = nap || (!noise && !hot && !wind && t > 0 && cycle(2) > .992);
  const ink = '#291829', chestnut = '#933f2f', coat = '#ed812b', light = '#ffb54b';
  const cream = '#fff5d7', shadow = '#f7c995', coral = '#ff8563', sky = '#83dfff';
  const white = '#f8fbff', muted = '#b7c8db', accent = '#' + design.color;
  const box = (x,y,w,h,c) => { ctx.fillStyle=c; ctx.fillRect(x,y,w,h); };
  function text(s,x,y,size,width,c,weight=700) {
    ctx.fillStyle=c; ctx.font=weight+' '+size+'px Arial, sans-serif';
    ctx.textAlign='center'; ctx.textBaseline='middle'; ctx.fillText(s,x,y,width);
  }
  ctx.save();
  box(0,0,320,240,'#080f20');
  // The passenger's side window, with a few stars or streaks of wind.
  const dusk = design.scene === 'pass', dark = design.scene === 'night' || design.scene === 'park';
  const glass = dusk ? ['#522b58','#8d4254','#c86b4b'] :
    dark ? ['#172148','#282d62','#55539d'] : ['#123458','#10547d','#298ca2'];
  box(162,16,152,157,glass[0]); box(170,8,136,12,glass[0]);
  box(166,12,144,8,glass[0]); box(162,58,152,69,glass[1]); box(162,116,152,40,glass[2]);
  box(162,153,152,24,'#183046'); box(162,163,152,14,'#132238');
  box(162,176,152,5,'#364d65');
  // Each square is four display pixels. The face moves independently of
  // the paws; the size of a number never changes the size of the passenger.
  let dy=0;
  const p=(x,y,w,h,c)=>box(236+4*x,8+4*(y+dy),4*w,4*h,c);
  const both=(x,y,w,h,c)=>{p(x,y,w,h,c);p(1-x-w,y,w,h,c);};
  const rows=(y,widths,c)=>widths.forEach((w,i)=>p(-w,y+i,w*2+1,1,c));
  function star(x,y,c) { p(x-1,y,3,1,c); p(x,y-1,1,3,c); }
  if (wind) {
    for (let i=0;i<4;i++) {
      const x = Math.floor((t*48+i*9)%24)-17;
      p(x,2+i*3,8+i,1,i%2 ? '#bce9fa' : '#6bb4d5');
    }
  } else {
    for (const [x,y] of [[-15,4],[10,3],[-17,17],[15,25],[-15,29]]) p(x,y,1,1,'#a0cce2');
    if (!nap && !noise && !hot) {
      star(-15,10,cream); star(15,6,sky);
    }
  }
  // Curled tail, then shoulders, bib and a bright red bandanna.
  const wag=nap || noise || hot ? 0 : Math.round(1.2*cycle(5));
  p(9,28+wag,7,11,ink); p(11,27+wag,5,1,ink); p(15,29+wag,3,8,ink);
  p(10,29+wag,6,9,coat); p(13,30+wag,4,6,light);
  p(11,28+wag,4,3,cream); p(10,29+wag,2,4,cream); p(12,32+wag,3,2,chestnut);
  p(12,31+wag,2,1,ink); p(14,34+wag,1,2,chestnut); p(10,36+wag,4,2,chestnut);
  rows(26,[7,8,9,9,10,10,11,11,11,11,11,11,11,11,11,11,11],ink);
  rows(28,[8,8,9,9,10,10,10,10,10,10,10,10,10,10,10],coat);
  rows(32,[6,6,5,5,6,7,7,7,8,8,8],cream);
  rows(30,[10,10,9,8,6,4,2,1],ink);
  rows(31,[9,8,7,5,3,1],'#e93842'); p(-8,31,15,1,'#ff6951');
  p(-1,33,3,2,'#ffd65e'); p(0,35,1,1,'#ff9c2b');
  // Head and ears. Moving faster folds their tips outwards; a rattle brings
  // them straight up. Folded ears stay within the screen, including the rim.
  dy = nap ? 4+Math.round(.6*cycle(2)) : noise ? -2 : Math.round(.58*cycle(wind?5:3));
  if (wind || nap) {
    const lift=wind ? Math.round(1.3*cycle(7)) : 2;
    both(13,5+lift,4,1,ink); both(10,6+lift,8,2,ink);
    both(8,8+lift,9,3,ink); both(7,11+lift,8,3,ink);
    both(14,6+lift,3,1,light); both(11,7+lift,6,1,light); both(9,8+lift,7,2,coat);
    both(9,10+lift,5,2,chestnut); both(12,9+lift,3,1,coral);
  } else {
    const up=noise ? 0 : 2;
    for (let i=0;i<10;i++) {
      const x=Math.max(4,11-i), w=12+(i>=4 ? 1:0)-x;
      both(x,2+i+up,w,1,ink);
      if(i>0) both(x+1,2+i+up,Math.max(1,w-2),1,coat);
      if(i>2) both(x+2,2+i+up,Math.max(1,w-4),1,chestnut);
      if(i>4) both(x+3,2+i+up,Math.max(1,w-6),1,coral);
    }
    both(10,2+up,2,1,ink);
  }
  rows(9,[6,9,11,12,13,13,14,14,14,15,15,15,15,15,14,14,13,12,11,9,7,4],ink);
  rows(10,[6,10,11,12,12,13,13,13,14,14,14,14,14,13,13,12,11,10,8,6,3],coat);
  rows(10,[6,9,10,10,11,11,11,12,12,11,9],light);
  both(11,15,2,3,coat); both(13,21,2,2,chestnut);
  // Pale eyebrows and the white blaze that joins the two cheeks.
  both(6,14,3,2,cream); both(5,15,2,1,cream);
  rows(21,[3,5,7,10,12,11,10,8,6,3],cream);
  both(10,20,4,1,cream); both(9,21,5,2,cream); both(7,23,6,2,cream);
  both(10,22,3,1,coral); both(12,25,1,1,shadow); both(8,28,1,1,shadow);
  if (noise) {
    both(5,16,5,6,cream); both(4,17,7,4,cream);
    both(6,17,3,4,ink); both(5,18,5,2,ink); both(6,18,1,1,white);
  } else if (sleepy) {
    both(5,20,5,1,ink); both(4,19,1,1,ink); both(10,19,1,1,ink);
  } else if (wind || hot) {
    both(6,hot ? 20 : 18,3,1,ink);
    both(5,19,1,1,ink); both(9,19,1,1,ink);
    both(4,hot ? 18 : 20,1,1,ink); both(10,hot ? 18 : 20,1,1,ink);
  } else {
    both(6,17,3,4,ink); both(5,18,5,2,ink);
    both(6,18,1,1,white); both(8,20,1,1,'#ab6040');
  }
  p(-2,22,5,2,ink); p(-1,24,3,1,ink); p(-1,22,2,1,'#80615a');
  if (noise) {
    p(-1,26,3,3,ink); p(0,28,1,1,'#ff6d75');
  } else {
    p(0,24,1,2,ink); both(1,26,3,1,ink); both(4,25,1,1,ink);
    if (!nap) {
      p(-2,26,5,3,ink); p(-1,29,3,1,ink);
      p(-1,27,3,2,'#fa6970'); p(0,27,1,1,'#b93956');
    }
  }
  dy=0;
  if (noise) {
    both(2,0,2,4,'#ffe261'); both(2,5,2,1,'#ffea6c');
  } else if (hot) {
    const fall=Math.floor(t*10)%4;
    p(14,9+fall,1,2,sky); p(13,11+fall,3,3,sky); p(14,14+fall,1,1,sky);
    p(13,12+fall,1,1,white);
    star(-16,13,'#ffcc73');
  } else if (nap) {
    for (const [x,y] of [[-8,6],[0,3],[9,1]]) {
      const a=y+Math.round(.7*cycle(2));
      p(x,a,5,1,sky); p(x+3,a+1,1,1,sky); p(x+2,a+2,1,1,sky);
      p(x+1,a+3,1,1,sky); p(x,a+4,5,1,sky);
    }
  }
  // Paws over the edge of the seat.
  both(4,39,7,5,ink); both(5,38,5,2,ink);
  both(5,39,5,4,cream); both(4,40,7,2,cream); both(6,42,1,1,shadow); both(8,42,1,1,shadow);

  text(label(main),80,27,17,148,muted);
  const number=value(main);
  text(number,80,85,(main==='noise' || number.length > 3) ? 65 : 94,148,accent);
  text(fields[main][2],80,139,21,135,white);
  if (hot || noise) {
    box(8,155,144,26,'#632912');
    text(noise ? (en?'Noise':'異音あり') : label(watch)+' '+value(watch)+'°C',80,168,15,134,'#ffcf8d');
  } else {
    const fraction=Math.abs(readings[main])/fields[main][3];
    for(let i=0;i<14;i++) box(11+i*10,164,8,9, (i+.5)/14<=fraction ? accent : '#263953');
  }
  box(12,188,296,1,'#344663');
  const bottom=[left,right].filter(key=>key!=='off');
  if(bottom.length===2) box(159,197,2,35,'#293854');
  bottom.forEach((key,i)=>{
    const x=bottom.length===1 ? 160 : 80+160*i;
    text(label(key),x,202,12,142,muted,600);
    text(value(key)+(fields[key][2]?' '+fields[key][2]:''),x,225,22,140,white);
  });
  ctx.restore();
}
