// SPDX-License-Identifier: MIT
// 320 × 240, the same drawing surface as the meter. Only numeric sample data
// and a validated design reach the canvas. Links never contain programs.
function drawMeter(ctx, design, readings, en, t=0) {
  if (design.style==='dog' && !design.tiles.length) return dogMeter(ctx,design,readings,en,t);
  const { style, main, left, right, color, limit, watch } = design;
  const names = {};
  for(const [key, attrs] of Object.entries(Design.fields)) names[key]=[attrs[en?1:0],attrs[2],attrs[3]];
  const value = key => {
    const v=readings[key];
    if (!Number.isFinite(v)) return '--';
    if (key==='gear' && v===0) return 'N';
    if (key==='noise') return v ? (en?'YES':'あり') : (en?'NO':'なし');
    return String(v);
  };
  const primary = readings[main], n = value(main);
  const [label, unit, max] = names[main], ink = '#f1f6ff', soft = '#b2c2d4';
  const bright = '#' + color, accent = style === 'retro' ? '#7cf6d4' : '#61dcff';
  const progress = Math.min(1, Math.max(0, Math.abs(primary || 0) / max));
  function text(s, x, y, px, fill, width, weight = 600, align = 'center') {
    ctx.font = weight + ' ' + px + 'px Arial, sans-serif';
    ctx.textAlign = align; ctx.textBaseline = 'middle'; ctx.fillStyle = fill;
    ctx.fillText(String(s), x, y, width);
  }
  function line(x, y, x2, y2, width, stroke) {
    ctx.beginPath(); ctx.moveTo(x, y); ctx.lineTo(x2, y2);
    ctx.lineWidth = width; ctx.strokeStyle = stroke; ctx.stroke();
  }
  const bg = ctx.createLinearGradient(0, 0, 0, 240);
  bg.addColorStop(0, style === 'retro' ? '#071d19' : '#0b1c34');
  bg.addColorStop(1, '#020509');
  ctx.fillStyle = bg; ctx.fillRect(0, 0, 320, 240);
  if (design.tiles.length) {
    // A bounded, declarative UI. The same tile geometry is used on the device.
    for (const tile of design.tiles) {
      const {x,y,w,h,field,type,trigger}=tile;
      const [caption,suffix,full]=names[field], v=readings[field];
      const lit=Number.isFinite(v) && (trigger!==null ? v>=trigger : field==='noise' && v);
      const c=lit?'#ffbd73':'#'+tile.color, mid=x+w/2;
      const fraction=Math.max(0,Math.min(1,Math.abs(v||0)/full));
      ctx.fillStyle=lit?'#542716':type==='lamp'?'#122c32':'#0c192a';
      ctx.fillRect(x+1,y+1,w-2,h-2);
      const px=Math.min(14,Math.max(9,h*.15));
      const digits=value(field)+(suffix?' '+suffix:'');
      if(type==='arc' && h>=80) {
        const radius=Math.min(h*.43,w*.43), bottom=y+h*.49;
        for(const [p,stroke] of [[1,'#213754'],[fraction,c]]) {
          ctx.beginPath(); ctx.arc(mid,bottom,radius,Math.PI,Math.PI*(1+p));
          ctx.strokeStyle=stroke; ctx.lineWidth=Math.max(3,radius*.105); ctx.stroke();
        }
        text(caption,mid,y+h*.45,px,soft,w*.76);
        text(digits,mid,y+h*.735,h*.265,c,w-16,700);
      } else {
        text(caption,mid,y+h*.22,px,soft,w-10);
        text(digits,mid,y+h*(type==='bar' ? .556 : .643),Math.min(64,h*.4),c,w-12,700);
        if(type==='bar') {
          for(let z=0; z<20; z++) {
            ctx.fillStyle=(z+.5)/20<=fraction?c:'#243957';
            ctx.fillRect(x+6+z*(w-12)/20,y+h*.825,Math.max(1,(w-12)/20-1),Math.max(2,h*.08));
          }
        }
        if(type==='lamp') {ctx.fillStyle=c; ctx.fillRect(x+2,y+2,3,h-4);}
      }
    }
    return;
  }
  if (design.batteryPanel) {
    // Keep both secondary readings visible during a temperature alert.
    const hot=limit>0 && readings.temp>=limit;
    text(label,160,20,17,soft,268);
    text(n,137,91,124,bright,218,750);
    text('%',258,119,32,ink,51,700);
    for(let i=0;i<32;i++) {
      ctx.fillStyle=i<Math.round(progress*32)?bright:'#24374e';
      ctx.fillRect(16+9*i,150,7,8);
    }
    line(16,168,304,168,1,'#324358');
    if(hot) { ctx.fillStyle='#603008'; ctx.fillRect(0,169,160,71); }
    line(160,169,160,240,1,'#324358');
    for (const [k,cx] of [['temp',80],['range',240]]) {
      const warning=hot && k==='temp';
      text(names[k][0],cx,185,15,warning?'#ffdb9c':soft,148);
      text(value(k)+' '+names[k][1],cx,217,32,warning?'#ffca72':ink,144,700);
    }
    return;
  }
  if (style === 'dial') {
    const a = -Math.PI * 1.113, sweep = Math.PI * 1.226;
    const x = (i, r) => 160 + Math.cos(a + sweep * i) * r;
    const y = (i, r) => 143 + Math.sin(a + sweep * i) * r;
    const gradient = ctx.createLinearGradient(18, 0, 302, 0);
    gradient.addColorStop(0, '#3151ef'); gradient.addColorStop(.52, '#40beff'); gradient.addColorStop(1, '#81ffe0');
    function arc(r, fraction, width, stroke) {
      ctx.beginPath(); ctx.arc(160, 143, r, a, a + sweep * fraction);
      ctx.lineWidth = width; ctx.strokeStyle = stroke; ctx.stroke();
    }
    arc(124, 1, 9, '#1a324a');
    arc(124, progress, 9, gradient);
    for (let i = 0; i <= 60; i++) {
      const f = i / 60, big = i % 5 === 0, l = big ? 103 : 110;
      line(x(f, l), y(f, l), x(f, 116), y(f, 116), big ? 1.8 : 1, f <= progress ? '#c2edff' : '#4c657b');
    }
    line(x(progress, 109), y(progress, 109), x(progress, 134), y(progress, 134), 3, '#fff');
    text(0, 65, 169, 11, soft, 28);
    text(max, 255, 169, 11, soft, 37);
    text(label, 160, 68, 16, soft, 127);
    text(n, 160, 119, 84, bright, 166, 700);
    text(unit, 160, 168, 17, ink, 75);
  } else if (style === 'big') {
    text(label, 160, 22, 16, soft, 224);
    const wide = unit.length > 2;
    text(n, wide ? 126 : 139, 99, 144, bright, wide ? 219 : 231, 750);
    text(unit, wide ? 273 : 278, 137, wide ? 24 : 31, ink, wide ? 61 : 47, 700);
    for (let i = 0; i < 50; i++) {
      ctx.fillStyle = i < Math.round(progress * 50) ? accent : '#263747';
      ctx.fillRect(21 + 5.6 * i, 167, 4, 12);
    }
  } else if (!/^[0-9]+$/.test(n)) {
    text(label,160,43,18,soft,260); text(n,160,118,74,bright,240);
  } else {
    // A seven-segment display and a bank of rising bars.
    for (let i = 0; i < 40; i++) {
      const h = 6 + i * i / 35, pos = 19 + 7.08 * i;
      line(pos, 66, pos + h * .23, 66 - h, 5, i < Math.round(progress * 40) ?
        (i < 32 ? accent : '#ffb453') : '#173832');
    }
    text(label, 18, 23, 15, accent, 146, 600, 'left');
    const segs = [[5,0,38,0],[42,5,42,37],[42,47,42,79],[4,84,37,84],[0,47,0,79],[0,5,0,37],[5,42,37,42]];
    const masks = [63,6,91,79,102,109,125,7,127,111];
    const chars = n.padStart(3, ' ');
    const scale = Math.min(1.17, 203 / (chars.length * 55));
    const start = 237 - (chars.length * 55 - 9) * scale;
    for (let i = 0; i < chars.length; i++) {
      const mask = chars[i] === ' ' ? 0 : masks[chars[i]];
      segs.forEach(([x, y, u, v], j) => {
        const X = (a, b) => start + (55 * i + a + (84 - b) * .085) * scale;
        line(X(x,y), 86+y, X(u,v), 86+v, 8, mask & (1 << j) ? bright : '#122f2a');
      });
    }
    text(unit, 275, 159, 21, accent, 53);
  }
  const hot = limit > 0 && readings[watch] >= limit;
  line(16, 190, 304, 190, 1, style === 'retro' ? '#20453d' : '#25364a');
  if (hot) {
    ctx.fillStyle = '#451e0a'; ctx.fillRect(0, 191, 320, 49);
    text(names[watch][0]+'  '+value(watch)+'°C', 160, 216, 20, '#ffb875', 292, 700);
  } else {
    const bottom = [left, right].filter(key => key !== 'off');
    if (bottom.length === 2) line(160, 200, 160, 230, 1, '#314152');
    bottom.forEach((key, i) => {
      const cx = bottom.length === 1 ? 160 : 80 + 160 * i;
      const [caption, suffix] = names[key];
      text(caption, cx, 203, 13, soft, 133);
      text(value(key) + ' ' + suffix, cx, 225, 22, key==='noise' && readings.noise ? '#ffac71' : style === 'retro' ? accent : ink, 138, 700);
    });
  }
}
