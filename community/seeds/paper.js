// MATLAB figure style: power (left axis) + speed (right axis) over last 10 min
const BL='#0072BD', OR='#D95319';
function lim(vals, lo, hi){ // nice limits
  let mn=Math.min(lo,...vals), mx=Math.max(hi,...vals);
  const t=sci.ticks(mn,mx,5); return {mn:t[0], mx:t[t.length-1], t};
}
function draw(t){
  ctx.fillStyle='#f0f0f0'; ctx.fillRect(0,0,320,240);
  // title bar
  ctx.fillStyle='#e4e4e4'; ctx.fillRect(0,0,320,14);
  ctx.fillStyle='#222'; ctx.font='10px Arial'; ctx.textAlign='left'; ctx.textBaseline='middle';
  ctx.fillText('Figure 1',6,7);
  ctx.textAlign='right'; ctx.fillText('–  □  ×',314,7);
  const hp=car.history('power',600,160), hs=car.history('speed',600,160);
  const L=34,R=288,T=30,B=198; // axes box
  ctx.fillStyle='#000'; ctx.font='bold 11px Arial'; ctx.textAlign='center';
  ctx.fillText('Power and Speed',(L+R)/2,22);
  ctx.fillStyle='#fff'; ctx.fillRect(L,T,R-L,B-T);
  const pv=hp.map(p=>p.v).filter(v=>!isNaN(v)), sv=hs.map(p=>p.v).filter(v=>!isNaN(v));
  const yl=lim(pv,-20,60), yr=lim(sv,0,60);
  const X=s=>L+(600+s)/600*(R-L);
  const YL=v=>B-(v-yl.mn)/(yl.mx-yl.mn)*(B-T), YR=v=>B-(v-yr.mn)/(yr.mx-yr.mn)*(B-T);
  // grid
  ctx.strokeStyle='#d8d8d8'; ctx.lineWidth=1; ctx.setLineDash([1,2]);
  const xt=[-600,-500,-400,-300,-200,-100,0];
  xt.forEach(s=>{ctx.beginPath();ctx.moveTo(Math.round(X(s))+.5,T);ctx.lineTo(Math.round(X(s))+.5,B);ctx.stroke();});
  yl.t.forEach(v=>{const y=Math.round(YL(v))+.5;ctx.beginPath();ctx.moveTo(L,y);ctx.lineTo(R,y);ctx.stroke();});
  ctx.setLineDash([]);
  // zero line
  if(yl.mn<0){ctx.strokeStyle='#999';ctx.beginPath();ctx.moveTo(L,YL(0));ctx.lineTo(R,YL(0));ctx.stroke();}
  // data
  ctx.save(); ctx.beginPath(); ctx.rect(L,T,R-L,B-T); ctx.clip();
  const line=(h,Y,c)=>{ctx.strokeStyle=c;ctx.lineWidth=1.5;ctx.lineJoin='round';ctx.beginPath();let st=false;
    h.forEach(p=>{if(isNaN(p.v)){st=false;return;}const x=X(p.t),y=Y(p.v);if(!st){ctx.moveTo(x,y);st=true;}else ctx.lineTo(x,y);});ctx.stroke();};
  line(hp,YL,BL); line(hs,YR,OR);
  ctx.restore();
  if(!pv.length){ctx.fillStyle='#888';ctx.font='11px Arial';ctx.textAlign='center';ctx.fillText('(no data)',(L+R)/2,(T+B)/2);}
  // box
  ctx.strokeStyle='#262626';ctx.lineWidth=1;ctx.strokeRect(L+.5,T+.5,R-L,B-T);
  // ticks + labels
  ctx.font='9px Arial'; ctx.fillStyle='#262626';
  ctx.textAlign='right';
  yl.t.forEach(v=>{const y=YL(v);ctx.beginPath();ctx.moveTo(L,y);ctx.lineTo(L+3,y);ctx.stroke();ctx.fillStyle=BL;ctx.fillText(v,L-4,y);});
  ctx.textAlign='left';
  yr.t.forEach(v=>{const y=YR(v);ctx.strokeStyle='#262626';ctx.beginPath();ctx.moveTo(R,y);ctx.lineTo(R-3,y);ctx.stroke();ctx.fillStyle=OR;ctx.fillText(v,R+4,y);});
  ctx.textAlign='center';ctx.fillStyle='#262626';
  xt.forEach(s=>{ctx.fillText(s,X(s),B+9);});
  ctx.font='10px Arial';
  ctx.fillText('Time (s)',(L+R)/2,B+21);
  ctx.save();ctx.translate(9,(T+B)/2);ctx.rotate(-Math.PI/2);ctx.fillStyle=BL;ctx.fillText('Power (kW)',0,0);ctx.restore();
  ctx.save();ctx.translate(312,(T+B)/2);ctx.rotate(Math.PI/2);ctx.fillStyle=OR;ctx.fillText('Speed (km/h)',0,0);ctx.restore();
  // legend (top-left, away from where data usually sits? upper-left)
  const lx=L+6,ly=T+5,lw=82,lh=28;
  ctx.fillStyle='rgba(255,255,255,.92)';ctx.fillRect(lx,ly,lw,lh);ctx.strokeStyle='#262626';ctx.lineWidth=.8;ctx.strokeRect(lx+.5,ly+.5,lw,lh);
  ctx.lineWidth=1.5;
  ctx.strokeStyle=BL;ctx.beginPath();ctx.moveTo(lx+5,ly+8);ctx.lineTo(lx+22,ly+8);ctx.stroke();
  ctx.strokeStyle=OR;ctx.beginPath();ctx.moveTo(lx+5,ly+21);ctx.lineTo(lx+22,ly+21);ctx.stroke();
  ctx.fillStyle='#000';ctx.font='9px Arial';ctx.textAlign='left';
  ctx.fillText('Power (kW)',lx+27,ly+8);ctx.fillText('Speed (km/h)',lx+27,ly+21);
  // status line
  ctx.fillStyle='#000';ctx.font='10px Arial';ctx.textAlign='left';
  const now=`>> power = ${car.power.toFixed(1)} kW;  speed = ${car.speed.toFixed(0)} km/h`;
  ctx.fillText(now,6,228);
}
