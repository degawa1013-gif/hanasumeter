// SPDX-License-Identifier: MIT
// The same view through the windscreen for the interactive drive and the GIF.
// Coordinates are 640 × 480. The instrument covers most of (120,105)–(520,435).
function road(ctx, scene, t, travel = t) {
  ctx.save();
  const night = scene === 'night', pass = scene === 'pass', park = scene === 'park';
  const tau = Math.PI * 2, horizon = 158;
  const rect = (x, y, w, h, fill) => { ctx.fillStyle = fill; ctx.fillRect(x, y, w, h); };
  const disc = (x, y, r, fill) => {
    ctx.beginPath(); ctx.arc(x, y, r, 0, tau); ctx.fillStyle = fill; ctx.fill();
  };
  function shape(fill, ...p) {
    ctx.beginPath(); ctx.moveTo(p[0], p[1]);
    for (let i = 2; i < p.length; i += 2) ctx.lineTo(p[i], p[i+1]);
    ctx.closePath(); ctx.fillStyle = fill; ctx.fill();
  }
  function line(ink, w, x, y, x2, y2) {
    ctx.strokeStyle = ink; ctx.lineWidth = w;
    ctx.beginPath(); ctx.moveTo(x,y); ctx.lineTo(x2,y2); ctx.stroke();
  }
  function wash(y, bottom, ...colors) {
    const fill = ctx.createLinearGradient(0, y, 0, bottom);
    colors.forEach((c,i) => fill.addColorStop(i / (colors.length - 1), c));
    return fill;
  }
  function halo(x, y, r, color) {
    const fill = ctx.createRadialGradient(x, y, 0, x, y, r);
    fill.addColorStop(0, color); fill.addColorStop(1, color.slice(0,7) + '00');
    rect(x-r, y-r, 2*r, 2*r, fill);
  }
  // Use repeatable scenery even when a viewer scrubs backwards through the trip.
  let seed = 93;
  const rnd = () => (seed = seed * 16807 % 2147483647) / 2147483647;
  function ridge(base, height, ink) {
    const phase = rnd()*tau, points = [-10, horizon+20];
    for (let x=-10; x<=650; x+=6) {
      const y = .44 + .24*Math.sin(phase + x*.022) + .16*Math.cos(2*phase - x*.048)
        + .1*Math.cos(x*.083 + phase) + rnd()*.1;
      points.push(x, base-height*y);
    }
    shape(ink, ...points, 650, horizon+20);
  }
  function clouds(y, color) {
    for (let i=0; i<12; i++) {
      const x = rnd()*700-80, top = rnd()*y, w = 24+rnd()*108;
      shape(color, x,top, x+w*.52,top-2, x+w*.73,top-1, x+w,top-3, x+w*.74,top+1);
    }
  }
  function birds(x, y, s, color) {
    for (const [u,v,k] of [[0,0,1],[24,-9,.66],[39,4,.47]]) {
      const a = x+u*s, b = y+v*s, r = k*s;
      ctx.beginPath(); ctx.moveTo(a-9*r,b-4*r);
      ctx.quadraticCurveTo(a-3*r,b-4*r,a,b);
      ctx.quadraticCurveTo(a+3*r,b-5*r,a+9*r,b-5*r);
      ctx.lineWidth = 1.6*r; ctx.strokeStyle=color; ctx.stroke();
    }
  }
  function coast() {
    rect(0,0,640,175,wash(0,155,'#105da3','#41b7e0','#d5f7ee'));
    halo(102,53,118,'#fffeca76');
    disc(102,53,21,'#fffcdc');
    clouds(87,'#ecfdf85e');
    // The snow and the blue shadow of the eastern slope share one ridgeline.
    shape(wash(31,137,'#5077ac','#94bfce'), 197,141, 303,99, 355,71, 387,48,
      401,33, 416,32, 422,35, 431,34, 449,54, 470,71, 502,92, 603,142);
    shape('#effaff', 328,86, 355,71, 387,48, 401,33, 416,32, 422,35, 431,34,
      449,54, 470,71, 489,84, 456,66, 449,67, 430,55, 438,67,
      423,62, 417,71, 412,58, 401,67, 402,56, 378,79, 384,65, 361,75);
    shape('#8eb3deaa', 419,34, 431,34, 449,54, 470,71, 501,92, 471,80, 438,57, 458,78, 426,54);
    shape('#c2d5ea', 401,38, 385,58, 405,42, 402,51, 412,38, 414,43, 416,37);
    for (const [x,y,s] of [[-10,117,1.3],[170,88,.81],[480,106,1.15],[581,82,.74]]) {
      ctx.save(); ctx.beginPath(); ctx.rect(-5,0,650,y+7*s); ctx.clip();
      for (let i=0; i<13; i++) {
        const h = (2+Math.sin(i/12*Math.PI)*13+rnd()*9)*s;
        disc(x+i*11*s,y,h,'#f1faff');
      }
      ctx.restore();
      shape('#dfedf7',x-5,y+3*s,x+78*s,y+1*s,x+144*s,y+4*s,x+126*s,y+8*s,x+18*s,y+8*s);
    }
    ridge(149,35,'#79a9bc'); ridge(153,22,'#4b869b');
    // Distant cliffs leave the water and a single sail visible on the left.
    rect(0,149,640,240,wash(149,275,'#1978a4','#25a7b5','#08687f'));
    for (let i=0; i<95; i++) {
      const x = rnd()*183, y=151+rnd()*91;
      rect(x,y,4+rnd()*21,.8+rnd()*1.3, Math.abs(x-92) < rnd()*39 ? '#fff8b79e':'#a9f3ff51');
    }
    shape('#164863',0,149, 0,133, 23,137, 39,144, 54,149);
    shape('#ffffff',65,158, 65,186, 51,186);
    shape('#cceefa',68,163, 77,186, 68,186);
    shape('#263b58',49,188, 80,188, 75,193, 54,193);
    shape('#23657a',388,156, 466,135, 513,116, 543,123, 579,95, 640,66, 640,213);
    shape('#104b56',477,165, 551,136, 579,120, 617,112, 640,100, 640,235);
    shape('#256455',506,163, 531,155, 570,141, 592,143, 640,116, 640,203, 580,174);
    for (let i=0;i<13;i++) {
      const x=522+rnd()*110, y=152-(x-522)*.27+rnd()*14, w=8+10*rnd();
      rect(x,y,w,7,'#abc6bc'); rect(x,y,w*.7,7,'#e7e2c4');
      shape('#2c5365',x-2,y,x+w*.4,y-5,x+w+1,y);
      rect(x+2,y+1,3,4,'#438092');
    }
    shape('#b9cfcb',477,165,538,171,577,195,640,211,640,216,575,198,534,174);
    birds(210,51,.94,'#185979');
  }
  function mountains() {
    const colors = park ? ['#14234e','#396695','#db84a3','#fbb996']
      : ['#82386c','#ea6e54','#ffb656','#ffdf9e'];
    rect(0,0,640,175,wash(0,150,...colors));
    const x = park ? 415 : 207;
    halo(x,63,125,park?'#ffe7c634':'#ffd161c7');
    if (park) {
      for (let i=0;i<54;i++) disc(rnd()*640,rnd()*76,.4+rnd()*.6,'#dceffeae');
      disc(x,48,14,'#faeee2'); disc(x-6,44,14,'#305680');
    } else {
      disc(x,63,29,'#fff9cf');
      birds(271,49,.76,'#784752');
    }
    clouds(92,park?'#d7b6d552':'#ffd48187');
    ridge(124,69,park?'#98638a':'#cd6853');
    ridge(137,70,park?'#664e7d':'#a84751');
    ridge(158,66,park?'#3b3b5f':'#6b314c');
    shape(park?'#1e3049':'#3c263e',0,74,97,139,189,160,405,155,568,108,640,53,640,180,0,180);
    if (park) return;
    for (const side of [-1,1]) {
      for(let i=0;i<22;i++) {
        const a=i*5.8, h=(3+rnd()*54)*(1-i/26), y=88+a*.56;
        const x=side===1?640-a:a;
        shape('#302038',x-h*.3,y+10,x-h*.13,y-h*.3,x-h*.21,y-h*.24,x,y-h,x+h*.21,y-h*.24,x+h*.13,y-h*.3,x+h*.3,y+10);
      }
    }
    // Crossarms beyond the guardrail, with a little sag in the wires.
    for(const [x,y,k] of [[557,22,1],[476,99,.56]]) {
      rect(x-2*k,y,4*k,183-y,'#282239');
      for(const y0 of [y+8*k,y+20*k]) {
        rect(x-15*k,y0,30*k,2.6*k,'#282239');
        for(const s of [-1,1]) rect(x+s*12*k,y0-4*k,2*k,6*k,'#282239');
      }
    }
    ctx.strokeStyle='#34253e'; ctx.lineWidth=1.2;
    for(const d of [-11,12]) {
      ctx.beginPath(); ctx.moveTo(429,144); ctx.quadraticCurveTo(458,128,476+d*.56,102);
      ctx.quadraticCurveTo(521+d,76,557+d,26); ctx.quadraticCurveTo(605+d,40,669,-14);ctx.stroke();
    }
    rect(0,158,640,230,wash(158,310,'#492338','#191a2a'));
    // Irregular autumn foliage on the cut slope. A few exposed branches
    // give the near trees a finer silhouette than the distant conifers.
    for (let i=0;i<4;i++) {
      const x=i*35, y=76+i*14, s=1-.11*i;
      shape('#24172d',x-9*s,y+103*s,x+2*s,y+20*s,x+6*s,y+25*s,x+6*s,y+103*s);
      for (const side of [-1,1]) {
        line('#291a32',4*s,x,y+66*s,x+side*23*s,y+34*s);
      }
      for (const [a,b,r] of [[-21,40,24],[18,39,23],[0,18,26]]) {
        const px=x+a*s, py=y+b*s, points=[];
        for (let j=0;j<27;j++) {
          const angle=tau*j/27, radius=(.72+.39*rnd())*s*r;
          points.push(px+Math.cos(angle)*radius,py+.88*Math.sin(angle)*radius);
        }
        const crown=wash(py-22*s,py+18*s,i%2?'#e05528':'#e9792a','#95283a','#4b203c');
        shape(crown,...points);
        for (let j=0;j<4;j++) {
          const u=px+(rnd()-.5)*r*s*1.3, v=py+(rnd()-.64)*r*s*.96;
          shape('#ffb33666',u,v,u+6*s,v-4*s,u+3*s,v+2*s,u-4*s,v+3*s);
        }
      }
    }
    shape('#1d1b2e',0,169,27,177,63,189,100,188,152,206,0,229);
  }
  function city() {
    rect(0,0,640,220,wash(0,168,'#101339','#2e2b75','#a74991','#fbaa86'));
    for (let i=0;i<78;i++) disc(rnd()*640,rnd()*101,.28+rnd()*.7,'#d0e6ffb0');
    halo(413,49,72,'#87d4ff82'); disc(413,49,15,'#d2ecfe');
    // Distinctive lit observation decks and an open lattice at the bottom.
    const x=177;
    halo(x,92,78,'#ff762c77');
    for (const sign of [-1,1]) {
      const sx = i => x + sign*(2+i*i*.0021);
      for (let i=0;i<98;i+=10) {
        line('#ff893e',3,sx(i),48+i,sx(i+10),58+i);
        line('#ffb157',1.3,sx(i),48+i,2*x-sx(i+10),58+i);
        line('#ff8e4d',1.3,sx(i),48+i,2*x-sx(i),48+i);
      }
    }
    rect(x-1.2,10,2.4,40,'#ff7d5e'); rect(x-1.2,19,2.4,6,'#ffe8c9');
    for (const [y,w] of [[46,11],[79,24]]) {
      rect(x-w/2,y,w,8,'#fb6f54'); rect(x-w/2,y+1,w,3,'#fff5d5');
    }
    halo(x,10,9,'#ff675a'); disc(x,10,1.9,'#ffe4d6');
    for(let layer=0;layer<2;layer++) {
      for(let start=-6;start<640;) {
        const w = 17 + Math.floor(rnd()*33);
        const y = Math.floor(142 - (layer ? 97 : 117) * (.4+rnd()*.65) * (.22+Math.abs(start-300)/371));
        const c=layer?'#121934':'#323265';
        rect(start,y,w,175-y,c); rect(start+w*.77,y,w*.23,175-y,'#07162a80');
        if(rnd()>.55) {
          rect(start+w*.38,y-9,w*.32,9,c); rect(start+w*.6,y-16,1.3,13,c);
          disc(start+w*.6,y-16,1.3,'#ff6c96');
        }
        const light = ['#48deec','#e987d3','#ffa363','#9aaaff'][Math.floor(rnd()*4)];
        if (layer) {
          rect(start+1,y+1,w-2,2,light);
          if (rnd()>.5) rect(start+1,y+1,1.8,159-y,light);
        }
        for(let j=4;j<w-3;j+=6) for(let k=y+7;k<165;k+=7)
          if (rnd()>.47) rect(start+j,k,3.6,2.3,rnd()>.4?light+'b0':'#ffe0a99c');
        start += w + 1;
      }
    }
    for(const [a,b,c] of [[21,60,'#52effa'],[574,79,'#ff579e'],[81,99,'#ffc985']]) {
      halo(a,b+27,39,c+'76'); rect(a,b,13,55,c); rect(a+2,b+2,9,51,'#141637');
      for(let i=0;i<4;i++) {
        rect(a+4,b+6+i*11,5,2,c); rect(a+4+i%2*3,b+9+i*11,2,4,c);
      }
    }
    rect(0,160,640,200,wash(160,300,'#312269','#090b20'));
    for(let i=0; i<110;i++) {
      const x=rnd()*640;
      if(x<130 || x>510) rect(x,160,rnd()*10+1,rnd()*90,['#4ba9ee4a','#fc5f984d','#faca4a51'][i%3]);
    }
  }
  function parking() {
    rect(0,158,640,322,wash(158,450,'#455266','#17283d','#0e1422'));
    for (let i=0;i<18;i++) {
      const x=i*39;
      rect(x,154,5,36,'#243548');
      rect(x,155,5,3,'#fbb884');
    }
    rect(0,163,640,5,'#151d30'); rect(0,178,640,3,'#8a8191');
    for (const side of [-1,1]) {
      const x=320+side*173;
      shape('#a7c4ca',x,205,x+side*9,205,x+side*235,480,x+side*215,480);
    }
    // A sheltered charging bay, entirely stationary even while the battery fills.
    shape('#0c1930',0,26,156,37,180,56,0,48);
    shape('#445777',0,25,157,34,168,43,0,35);
    line('#dffffb',4,4,46,166,53);
    rect(34,49,10,176,'#142439'); rect(38,49,4,173,'#37556d');
    shape('#071728',5,299,90,290,125,306,103,326,58,335);
    rect(19,124,75,167,'#1a3349'); rect(19,124,66,169,'#9eaebb');
    rect(24,129,56,89,'#183348'); rect(27,132,50,82,'#0e2130');
    rect(33,140,38,4,'#65f8bc');
    shape('#79ffcc',55,152,37,180,50,180,45,202,67,171,54,171);
    halo(51,177,50,'#7fffce4b');
    rect(30,230,43,7,'#1a3b52');
    for(let i=0;i<6;i++) rect(30,250+4*i,43,2,'#476477');
    ctx.beginPath(); ctx.moveTo(89,163); ctx.bezierCurveTo(110,156,91,293,127,306);
    ctx.strokeStyle='#080e19'; ctx.lineWidth=7; ctx.stroke();
    for (const x of [547,614]) {
      rect(x,176,10,78,'#b77c41'); rect(x,176,10,13,'#ffe8a0');
      rect(x,198,10,10,'#24243a'); rect(x-6,252,22,5,'#162237');
    }
    rect(581,61,5,129,'#14213b'); line('#20304c',4,583,62,547,54);
    rect(541,53,23,6,'#ffedb4'); halo(549,57,59,'#ffe19783');
  }
  function motorway() {
    // Project onto the ground plane from a common vanishing point. Every
    // moving part uses distance, so a stopped car also stops the scenery.
    const y0=152, h=480-y0;
    const cx=320 + Math.sin(travel*tau) * (pass?65:15);
    const point=(offset,d)=>[cx+(320-cx+offset)*d,y0+h*d];
    function stripe(a,b,from,to,color) {
      shape(color,...point(a,from),...point(b,from),...point(b,to),...point(a,to));
    }
    stripe(-683,683,0,1,night?wash(145,454,'#524277','#1e2449','#0b0e20')
      :pass?wash(145,455,'#a3656d','#524355','#1b202e'):wash(145,455,'#7a93a2','#4a5c72','#1b2e47'));
    for(const s of [-1,1]) {
      stripe(s*552,s*684,0,1,'#050c2542');
      stripe(s*547,s*562,0,1,night?'#b2cdf3':pass?'#f7d0ad':'#f0f6fa');
      if(night) stripe(s*478,s*546,0,1,s>0?'#9087fb35':'#ff6b982c');
    }
    // Reflectors, posts and lane dividers are attached to the same ground.
    const phase=travel*6%1, at=n=>1/(.4+.8*(n-phase));
    for(let i=10;i>=1;i--) {
      const d=at(i), back=at(i+.48);
      for(const s of [-1,1]) {
        stripe(s*305,s*324,back,d,night?'#e0dcff':pass?'#ffd295':'#effbff');
        stripe(s*570,s*587,d*.975,d,night?'#ffe9cc':'#ffd174');
        const [x,y]=point(642*s,d);
        const w=17*d, top=y-118*d;
        if(x < -w || x>640+w) continue;
        rect(x-w/2,top,w,y-top,night?'#313450':pass?'#573843':'#536780');
        rect(x-w/2,top,w,13*d,night?'#ffd89a':'#ff8a38');
        if (night) halo(x,top,33*d,'#ff8e3299');
      }
    }
    for(const s of [-1,1]) {
      // Roadside steel guardrail and its lit lip.
      const x=320+642*s;
      shape(night?'#131c39':pass?'#633d43':'#657c8d', cx,y0,x,375,x,406);
      shape(night?(s===1?'#45d1ff':'#ec74b5'):pass?'#f5ae7b':'#dfeafa', cx,y0,x,375,x,384);
      shape('#08102588',cx,y0,x,401,x,407);
    }
  }
  if (night) city(); else if (pass || park) mountains(); else coast();
  if (park) parking(); else motorway();
  // The low edge of the dashboard gives the postcard its caption area.
  rect(0,310,640,170,wash(310,480,'#070d1800','#050b1688','#050a15eb'));
  rect(0,416,640,64,wash(416,448,'#070c1500','#070d18ea'));
  ctx.restore();
}
