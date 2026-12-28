// 4歳向け: ふうせんをタッチしてポン！ ドレミで鳴る。遊べるのは車が停まっている間だけで、走っている間は止まった絵になる
const COL=['#ff5d73','#ffc43d','#4cd6a0','#4aa8ff','#c487ff','#ff914d'];
const NOTE=[523,587,659,784,880,1047];
const parked=()=>['stopped','charging','off'].includes(car.state);      // 信号待ちや、まだ車が読めていないときは、入らない
let B=[], P=[], score=0, last=Date.now(), seed=7;
const rnd=()=>{seed=(seed*16807)%2147483647;return seed/2147483647;};
function spawn(y){const r=26+rnd()*8;B.push({x:r+8+rnd()*(304-2*r-0),y:y??250+r,r,c:Math.floor(rnd()*6),v:0.5+rnd()*0.8,ph:rnd()*6});}
for(let i=0;i<6;i++) spawn(60+i*30+rnd()*80);
canvas.addEventListener('pointerdown',e=>{
  if(!parked()) return;
  const x=e.offsetX,y=e.offsetY;
  for(let i=B.length-1;i>=0;i--){const b=B[i]; if(Math.hypot(x-b.x,y-b.y)<b.r+14){
    pop(b); B.splice(i,1); spawn(); return; }}
  hana.beep(200,40,0.2); // 外れ
});
function pop(b){ score++; hana.beep(NOTE[b.c],140,0.6); hana.vibrate(30);
  for(let k=0;k<14;k++){const a=k/14*6.283+rnd();P.push({x:b.x,y:b.y,vx:Math.cos(a)*(2+rnd()*3),vy:Math.sin(a)*(2+rnd()*3),c:COL[(b.c+k)%6],l:1});}
  P.push({x:b.x,y:b.y,star:1,c:'#fff',l:1});
}
function step(){ const now=Date.now(),dt=Math.min((now-last)/50,2);last=now;
  B.forEach(b=>{b.y-=b.v*dt*1.6;b.x+=Math.sin(now/600+b.ph)*0.4*dt;});
  B=B.filter(b=>b.y>-b.r-20); while(B.length<6) spawn();
  P.forEach(p=>{if(!p.star){p.x+=p.vx*dt;p.y+=p.vy*dt;p.vy+=0.25*dt;}p.l-=0.04*dt;}); P=P.filter(p=>p.l>0);}
function balloon(b){
  ctx.strokeStyle='#ffffff88';ctx.lineWidth=1.5;ctx.beginPath();ctx.moveTo(b.x,b.y+b.r*1.15);ctx.quadraticCurveTo(b.x+6,b.y+b.r*1.6,b.x-2,b.y+b.r*2);ctx.stroke();
  ctx.fillStyle=COL[b.c];ctx.beginPath();ctx.ellipse(b.x,b.y,b.r,b.r*1.15,0,0,6.283);ctx.fill();
  ctx.beginPath();ctx.moveTo(b.x,b.y+b.r*1.1);ctx.lineTo(b.x-5,b.y+b.r*1.3);ctx.lineTo(b.x+5,b.y+b.r*1.3);ctx.fill();
  ctx.fillStyle='#ffffff55';ctx.beginPath();ctx.ellipse(b.x-b.r*.35,b.y-b.r*.4,b.r*.16,b.r*.28,0.5,0,6.283);ctx.fill();
  ctx.fillStyle='#2a1f3d';ctx.beginPath();ctx.arc(b.x-b.r*.3,b.y+2,3,0,6.283);ctx.arc(b.x+b.r*.3,b.y+2,3,0,6.283);ctx.fill();
  ctx.strokeStyle='#2a1f3d';ctx.lineWidth=2;ctx.beginPath();ctx.arc(b.x,b.y+6,7,0.2,2.9);ctx.stroke();
}
function draw(){
  const g=ctx.createLinearGradient(0,0,0,240);g.addColorStop(0,'#bfe6ff');g.addColorStop(1,'#fff4d6');
  ctx.fillStyle=g;ctx.fillRect(0,0,320,240);
  if(!parked()){ still(); return; }                                     // 次の読み値で、また draw() が呼ばれる
  step(); B.forEach(balloon);
  P.forEach(p=>{ctx.globalAlpha=Math.max(p.l,0);ctx.fillStyle=p.c;
    if(p.star){ctx.font='bold 40px "Zen Maru Gothic"';ctx.textAlign='center';ctx.textBaseline='middle';ctx.fillStyle='#d3263f';ctx.fillText('ポン！',Math.min(250,Math.max(70,p.x)),Math.max(64,p.y-(1-p.l)*30));}
    else{ctx.beginPath();ctx.arc(p.x,p.y,4,0,6.283);ctx.fill();}});
  ctx.globalAlpha=1;
  ctx.fillStyle='#ffffff';ctx.beginPath();ctx.roundRect(8,6,74,30,15);ctx.fill();
  ctx.fillStyle='#b5410b';ctx.font='bold 22px "Zen Maru Gothic"';ctx.textAlign='center';ctx.textBaseline='middle';
  ctx.fillText('★ '+score,45,22);
  requestAnimationFrame(draw);
}
function still(){
  [[58,82,30,0],[160,64,34,3],[262,82,30,4]].forEach(([x,y,r,c])=>balloon({x,y,r,c}));
  ctx.fillStyle='#2a1f3d';ctx.font='bold 24px "Zen Maru Gothic"';ctx.textAlign='center';ctx.textBaseline='middle';
  ctx.fillText('くるまが とまったら',160,178);ctx.fillText('あそぼうね',160,210);
}
