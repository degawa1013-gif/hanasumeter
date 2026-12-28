// SPDX-License-Identifier: MIT
// A short, silent test drive. All pixels stay in this tab, including the GIF.
async function testDrive(design, en) {
  const canvas = document.createElement('canvas'), W = canvas.width = 560, H = canvas.height = 420;
  const ctx = canvas.getContext('2d', { willReadFrequently: true });
  const frames = 60;
  const pixels = i => {
    postcard(ctx, design, i / (frames-1), en);
    return ctx.getImageData(0,0,W,H).data;
  };
  const key = (r,g,b) => (r>>3)<<10 | (g>>3)<<5 | (b>>3);
  const hist = new Uint32Array(32768);
  for (let frame = 0; frame < frames; frame += 10) {
    const p = pixels(frame);
    for (let i=0; i<p.length; i+=4) hist[key(p[i],p[i+1],p[i+2])]++;
  }
  // Split the sample colors along the widest channel, near the weighted median.
  const colors = [];
  hist.forEach((count,k) => { if (count) colors.push([k>>10, (k>>5)&31, k&31, Math.sqrt(count)]); });
  function bucket(list) {
    const lo=[31,31,31], hi=[0,0,0]; let weight=0;
    for (const c of list) {
      for(let d=0;d<3;d++) { lo[d]=Math.min(lo[d],c[d]); hi[d]=Math.max(hi[d],c[d]); }
      weight+=c[3];
    }
    const spans=hi.map((v,i)=>v-lo[i]), span=Math.max(...spans);
    return { list, weight, axis:spans.indexOf(span), score:span*Math.sqrt(weight) };
  }
  const groups=[bucket(colors)];
  while(groups.length < 256) {
    groups.sort((a,b)=>b.score-a.score);
    if (!groups[0].score) break;
    const {list, weight, axis} = groups.shift();
    list.sort((a,b)=>a[axis]-b[axis]);
    let n=0,sum=0;
    while(n<list.length-1 && sum<weight/2) sum+=list[n++][3];
    groups.push(bucket(list.slice(0,n)),bucket(list.slice(n)));
  }
  const palette = groups.map(({list,weight}) => [0,1,2].map(d=>Math.round(list.reduce((s,c)=>s+c[d]*c[3],0)/weight*8+4)));
  const cache = new Int16Array(32768).fill(-1);
  function lookup(k) {
    if(cache[k]>=0) return cache[k];
    const r=(k>>10)*8+4,g=(k>>5&31)*8+4,b=(k&31)*8+4;
    let best=Infinity,id=0;
    for(let j=0;j<palette.length;j++) {
      const c=palette[j], dist=(r-c[0])**2+2*(g-c[1])**2+(b-c[2])**2;
      if(dist<best){best=dist;id=j;}
    }
    return cache[k]=id;
  }
  const bytes=[], word=x=>bytes.push(x&255,x>>8), ascii=s=>{for (const c of s) bytes.push(c.charCodeAt(0));};
  ascii('GIF89a'); word(W); word(H); bytes.push(247,0,0);
  for(let i=0;i<256;i++) bytes.push(...(palette[i] || [0,0,0]));
  bytes.push(33,255,11); ascii('NETSCAPE2.0'); bytes.push(3,1,0,0,0);
  const prev = new Int16Array(W*H).fill(-1);
  for(let frame=0;frame<frames;frame++) {
    const p=pixels(frame);
    let l=W,r=-1,t=H,b=-1;
    for(let i=0;i<prev.length;i++) {
      const v=lookup(key(p[4*i],p[4*i+1],p[4*i+2]));
      if (v===prev[i]) continue;
      prev[i]=v;
      l=Math.min(l,i%W); r=Math.max(r,i%W); t=Math.min(t,Math.floor(i/W)); b=Math.max(b,Math.floor(i/W));
    }
    if(r<0) l=r=t=b=0;
    bytes.push(33,249,4,4,10,0,0,0,44); word(l); word(t); word(r-l+1); word(b-t+1); bytes.push(0,8);
    // GIF LZW. A decoder adds its entry one code later than the encoder.
    const dict=new Map(); let prefix=-1, bits=9, next=258, buffer=0, held=0;
    const block=[];
    const flush=()=>{ if(block.length) bytes.push(block.length,...block); block.length=0; };
    const write=code=>{
      buffer|=code<<held; held+=bits;
      while(held>=8) { block.push(buffer&255); buffer>>>=8; held-=8; if(block.length===255) flush(); }
    };
    write(256);
    for(let y=t;y<=b;y++) for(let x=l;x<=r;x++) {
      const value=prev[y*W+x];
      if(prefix<0) {prefix=value;continue;}
      const k=prefix*256+value, combined=dict.get(k);
      if(combined!==undefined) {prefix=combined;continue;}
      write(prefix);
      if(next===(1<<bits) && bits<12) bits++;
      if(next<4096) dict.set(k,next++);
      else { write(256); dict.clear(); bits=9; next=258; }
      prefix=value;
    }
    write(prefix);
    if(next===(1<<bits) && bits<12) bits++;
    write(257);
    if(held) block.push(buffer&255);
    flush(); bytes.push(0);
    if(frame%5===0) await new Promise(resolve=>setTimeout(resolve,0));
  }
  bytes.push(59);
  return new Blob([new Uint8Array(bytes)],{type:'image/gif'});
}
