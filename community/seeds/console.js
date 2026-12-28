// Lab control panel: real values only. Meters, lamps, toggles that REFLECT car state.
let lampTest=0, cur={}, raf=0;
canvas.addEventListener('click',e=>{ if(e.offsetY>205&&e.offsetX>260){lampTest=Date.now()+1500; draw(); setTimeout(draw,1600);} });
const FONT='"Barlow Condensed", sans-serif';
function rr(x,y,w,h,r,f,s){ctx.beginPath();ctx.roundRect(x,y,w,h,r);if(f){ctx.fillStyle=f;ctx.fill();}if(s){ctx.strokeStyle=s;ctx.lineWidth=1;ctx.stroke();}}
function screw(x,y){ctx.fillStyle='#555';ctx.beginPath();ctx.arc(x,y,2.5,0,7);ctx.fill();ctx.strokeStyle='#222';ctx.beginPath();ctx.moveTo(x-1.6,y+1.6);ctx.lineTo(x+1.6,y-1.6);ctx.stroke();}
function meter(cx,cy,r,key,val,mn,mx,label,unit,major,red){
  // face
  ctx.fillStyle='#14161a';ctx.beginPath();ctx.arc(cx,cy,r+3,0,7);ctx.fill();
  ctx.fillStyle='#e8e4d4';ctx.beginPath();ctx.arc(cx,cy,r,0,7);ctx.fill();
  const a0=Math.PI*0.8,a1=Math.PI*2.2, A=v=>a0+(Math.min(mx,Math.max(mn,v))-mn)/(mx-mn)*(a1-a0);
  if(red){ctx.strokeStyle='#c0392b';ctx.lineWidth=4;ctx.beginPath();ctx.arc(cx,cy,r-5,A(red),a1);ctx.stroke();}
  ctx.strokeStyle='#111';ctx.fillStyle='#111';ctx.lineWidth=1;
  ctx.font=`bold 11px ${FONT}`;ctx.textAlign='center';ctx.textBaseline='middle';
  for(let v=mn;v<=mx+1e-6;v+=major/2){
    const big=Math.abs((v-mn)/major-Math.round((v-mn)/major))<1e-6, a=A(v), c=Math.cos(a), s=Math.sin(a);
    ctx.lineWidth=big?1.5:.8;ctx.beginPath();ctx.moveTo(cx+c*(r-2),cy+s*(r-2));ctx.lineTo(cx+c*(r-(big?10:6)),cy+s*(r-(big?10:6)));ctx.stroke();
    if(big)ctx.fillText(v,cx+c*(r-18),cy+s*(r-18));
  }
  ctx.font=`bold 12px ${FONT}`;ctx.fillText(label,cx,cy+r*0.42);
  ctx.font=`11px ${FONT}`;ctx.fillStyle='#444';ctx.fillText(unit,cx,cy+r*0.42+12);
  // needle (eased)
  const tgt=isNaN(val)?mn:val; if(cur[key]===undefined)cur[key]=tgt; const a=A(cur[key]);
  ctx.strokeStyle=isNaN(val)?'#999':'#b3261e';ctx.lineWidth=2;ctx.beginPath();ctx.moveTo(cx-Math.cos(a)*8,cy-Math.sin(a)*8);ctx.lineTo(cx+Math.cos(a)*(r-6),cy+Math.sin(a)*(r-6));ctx.stroke();
  ctx.fillStyle='#222';ctx.beginPath();ctx.arc(cx,cy,4,0,7);ctx.fill();
  // digital value under the dial
  ctx.fillStyle='#222';
}
function seg(x,y,w,label,val,dec,unit,col){
  rr(x,y,w,34,3,'#0b0b0b','#555');
  ctx.font=`11px ${FONT}`;ctx.fillStyle='#9aa';ctx.textAlign='left';ctx.textBaseline='top';ctx.fillText(label,x+4,y+2);
  ctx.textAlign='right';ctx.textBaseline='middle';
  ctx.font='20px "DSEG7 Classic"';ctx.fillStyle=col;
  ctx.fillText(isNaN(val)?'--':val.toFixed(dec),x+w-24,y+23);
  ctx.font=`11px ${FONT}`;ctx.fillStyle='#9aa';ctx.textAlign='left';ctx.fillText(unit,x+w-22,y+24);
}
function lamp(x,y,label,on,col,known=true){
  const t=Date.now()<lampTest; const lit=on||t;
  if(lit){ctx.shadowColor=col;ctx.shadowBlur=8;}
  ctx.fillStyle=lit?col:'#2a2d33';ctx.beginPath();ctx.arc(x,y,6,0,7);ctx.fill();ctx.shadowBlur=0;
  ctx.strokeStyle='#777';ctx.lineWidth=1.5;ctx.stroke();
  if(lit){ctx.fillStyle='rgba(255,255,255,.55)';ctx.beginPath();ctx.arc(x-2,y-2,2,0,7);ctx.fill();}
  ctx.fillStyle=lit?'#eee':'#8a909a';ctx.font=`bold 11px ${FONT}`;ctx.textAlign='center';ctx.textBaseline='top';ctx.fillText(label,x,y+8);
}
function toggle(x,y,label,on,known){
  rr(x-9,y-8,18,16,3,'#111','#666');
  // lever
  ctx.strokeStyle='#ccc';ctx.lineWidth=4;ctx.lineCap='round';ctx.beginPath();ctx.moveTo(x,y);ctx.lineTo(x,y+(on?-12:12));ctx.stroke();ctx.lineCap='butt';
  ctx.fillStyle=on?'#ffb000':'#888';ctx.beginPath();ctx.arc(x,y+(on?-12:12),3.5,0,7);ctx.fill();
  ctx.fillStyle='#cfd3d8';ctx.font=`bold 11px ${FONT}`;ctx.textAlign='center';ctx.textBaseline='top';ctx.fillText(label,x,y+17);
  ctx.fillStyle=known?(on?'#ffb000':'#777'):'#555';ctx.font=`10px ${FONT}`;ctx.textBaseline='bottom';ctx.fillText(known?(on?'ON':'OFF'):'--',x,y-14);
}
function draw(t){
  ctx.fillStyle='#3b4047';ctx.fillRect(0,0,320,240);
  // brushed texture
  ctx.fillStyle='rgba(255,255,255,.03)';for(let y=0;y<240;y+=3)ctx.fillRect(0,y,320,1);
  screw(6,6);screw(314,6);screw(6,234);screw(314,234);
  ctx.fillStyle='#d8d8d0';ctx.font=`bold 12px ${FONT}`;ctx.textAlign='left';ctx.textBaseline='middle';ctx.letterSpacing='2px';
  ctx.fillText('BATTERY BENCH  No.40',14,8);ctx.letterSpacing='0px';
  ctx.textAlign='right';ctx.fillStyle=car.live?'#7bd88f':'#caa24a';ctx.fillText(car.live?'LIVE':(car.demo?'SAMPLE':'LAST READ'),308,8);
  // meters
  meter(54,66,46,'v',car.volts,300,400,'PACK','V',50,null);
  meter(160,66,46,'p',car.power,-40,120,'POWER','kW',40,100);
  meter(266,66,46,'s',car.speed,0,160,'SPEED','km/h',40,null);
  // targets for easing
  const tg={v:car.volts,p:car.power,s:car.speed};
  let moving=false;for(const k in tg){if(isNaN(tg[k]))continue;const d=tg[k]-cur[k];if(Math.abs(d)>0.3){cur[k]+=d*0.25;moving=true;}else cur[k]=tg[k];}
  if(moving&&!raf){raf=requestAnimationFrame(()=>{raf=0;draw();});}
  // digital readouts
  const y0=118;
  seg(8,y0,74,'SOC',car.dash,0,'%','#7dff9a');
  seg(86,y0,74,'BATT T',car.temp,1,'°C',car.temp>=35?'#ff5a4a':'#ffc04a');
  seg(164,y0,74,'CURRENT',car.amps,1,'A','#ffc04a');
  seg(242,y0,70,'RANGE',car.range,0,'km','#7dd7ff');
  // lamps
  const ly=168, xs=i=>20+i*40;
  lamp(xs(0),ly,'READY',car.state==='driving'||car.state==='stopped','#3ddc6a');
  lamp(xs(1),ly,'DRIVE',car.gear==='D'||car.gear==='B','#3ddc6a');
  lamp(xs(2),ly,'REGEN',car.driving&&car.power<-0.5,'#4aa8ff');
  lamp(xs(3),ly,'PLUG',car.plug===2,'#4aa8ff');
  lamp(xs(4),ly,'CHARGE',car.state==='charging',"#3ddc6a");
  lamp(xs(5),ly,'LOW SOC',car.dash<20,'#ff3b30');
  lamp(xs(6),ly,'CELL Δ',car.cells>=30,'#ffb000');
  lamp(xs(7),ly,'12V',car.v12<12.3,'#ff3b30');
  // switch panel
  rr(6,190,250,46,4,'#2b2f34','#555');
  const sy=212;
  toggle(34,sy,'A/C',car.ac>0.2,!isNaN(car.ac));
  toggle(92,sy,'HEATER',car.heater>0.2,!isNaN(car.heater));
  toggle(150,sy,'DRIVE',car.driving,true);
  toggle(208,sy,'CHARGER',car.state==='charging',true);
  // lamp test button
  const bx=266,by=198;
  rr(bx,by,46,30,6,Date.now()<lampTest?'#a02820':'#7a1e18','#d9d9d9');
  ctx.fillStyle='#fff';ctx.font=`bold 11px ${FONT}`;ctx.textAlign='center';ctx.textBaseline='middle';ctx.fillText('LAMP',bx+23,by+10);ctx.fillText('TEST',bx+23,by+21);
}
