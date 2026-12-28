// A heart that fills with the battery, for whoever drives next. Tap anywhere = back to the other screen.
const BG='#ffe3ec', PINK='#ff6fa5', DEEP='#d6336c', PALE='#ffc2d8', INK='#7a2a4a', CREAM='#fff8fb';
const FONT='"Zen Maru Gothic", sans-serif';
const heart=(cx,cy,s)=>{const p=new Path2D();
  p.moveTo(cx,cy+s*0.9);
  p.bezierCurveTo(cx-s*1.5,cy-s*0.1,cx-s*0.9,cy-s*1.1,cx,cy-s*0.45);
  p.bezierCurveTo(cx+s*0.9,cy-s*1.1,cx+s*1.5,cy-s*0.1,cx,cy+s*0.9);p.closePath();return p;};
function spark(x,y,r,c){ctx.fillStyle=c;ctx.beginPath();ctx.moveTo(x,y-r);ctx.quadraticCurveTo(x,y,x+r,y);ctx.quadraticCurveTo(x,y,x,y+r);ctx.quadraticCurveTo(x,y,x-r,y);ctx.quadraticCurveTo(x,y,x,y-r);ctx.fill();}
function draw(){
  const now=new Date(), h=now.getHours();
  ctx.fillStyle=BG;ctx.fillRect(0,0,320,240);
  // dots
  ctx.fillStyle='#ffd1e1';
  for(let i=0;i<7;i++)for(let j=0;j<6;j++){ctx.beginPath();ctx.arc(20+i*48+(j%2)*24,16+j*46,5,0,7);ctx.fill();}
  const live=car.live&&!Number.isNaN(car.dash), soc=live?car.dash:(Number.isNaN(car.dash)?0:car.dash);
  const cx=102,cy=118,s=84, H=heart(cx,cy,s);
  // heart: shadow, empty, fill by level (waves)
  ctx.save();ctx.translate(0,5);ctx.fillStyle='#f4a6c2';ctx.fill(H);ctx.restore();
  ctx.fillStyle=CREAM;ctx.fill(H);
  ctx.save();ctx.clip(H);
  const top=cy+s*0.9-(s*1.9)*Math.min(Math.max(soc,0),100)/100, t=Date.now()/700;
  ctx.fillStyle=PINK;ctx.beginPath();ctx.moveTo(0,240);ctx.lineTo(0,top);
  for(let x=0;x<=320;x+=8)ctx.lineTo(x,top+Math.sin(x/22+t)*2.5);
  ctx.lineTo(320,240);ctx.fill();
  ctx.restore();
  ctx.lineWidth=5;ctx.strokeStyle=DEEP;ctx.lineJoin='round';ctx.stroke(H);
  // number
  ctx.textAlign='center';ctx.textBaseline='middle';
  ctx.font='900 58px '+FONT;ctx.lineWidth=7;ctx.strokeStyle=DEEP;ctx.fillStyle='#fff';
  const label=Number.isNaN(car.dash)?'--':car.dash.toFixed(0);
  ctx.strokeText(label,cx,cy-2);ctx.fillText(label,cx,cy-2);
  ctx.font='900 20px '+FONT;ctx.lineWidth=5;ctx.strokeText('%',cx+(label.length*17)+8,cy+14);ctx.fillText('%',cx+(label.length*17)+8,cy+14);
  // right side
  const greet=h<11?'おはよう':h<17?'こんにちは':'おつかれさま';
  ctx.textAlign='left';ctx.textBaseline='alphabetic';
  ctx.fillStyle=DEEP;ctx.font='700 19px '+FONT;ctx.fillText(greet+'♡',196,60);
  ctx.fillStyle=INK;ctx.font='700 16px '+FONT;ctx.fillText('あと走れるのは',196,112);
  ctx.fillStyle=DEEP;ctx.font='900 50px '+FONT;
  const r=Number.isNaN(car.range)?'--':car.range.toFixed(0);
  ctx.fillText(r,196,162);
  const rw=ctx.measureText(r).width;
  ctx.font='700 20px '+FONT;ctx.fillText('km',196+rw+4,162);
  // little status: regen hearts / charging
  ctx.fillStyle=INK;ctx.font='700 16px '+FONT;
  const msg=car.charging?'充電中だよ':car.power<-2?'電気がもどってるよ':'';
  ctx.textAlign='center'; if(msg)ctx.fillText(msg,243,196);
  spark(290,92,8,PINK);spark(34,34,7,PINK);spark(176,30,5,PINK);spark(30,208,6,PINK);spark(296,214,6,PALE);
}
canvas.addEventListener('click',()=>{hana.put({driver:'me'});hana.show('t1');});
// gentle wave only while stopped; driving stays still between readings
if(car.speed===0||!car.driving) setInterval(()=>draw(),200);
