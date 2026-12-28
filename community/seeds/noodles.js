// カップ麺 3分タイマー(終わりの時刻は data.timer.end)
const T=(s,x,y,f,c,a='left')=>{ctx.font=f;ctx.fillStyle=c;ctx.textAlign=a;ctx.textBaseline='alphabetic';ctx.fillText(s,x,y);};
let rings=0, muted=false, last=0;
const tm=()=>data.timer||{end:Date.now()+180000,total:180000};
function cup(x,y,col,t){
  // 湯気
  const run=!col;
  if(run){ctx.strokeStyle='rgba(255,255,255,0.55)';ctx.lineWidth=4;ctx.lineCap='round';
    for(let i=0;i<3;i++){const px=x+22+i*24, ph=t/500+i*1.7;ctx.beginPath();ctx.moveTo(px,y-4);
      ctx.bezierCurveTo(px+8*Math.sin(ph),y-18,px-8*Math.sin(ph+1),y-26,px+4*Math.sin(ph+2),y-42);ctx.stroke();}}
  // 本体
  ctx.fillStyle='#e8412f';ctx.beginPath();ctx.moveTo(x,y+8);ctx.lineTo(x+96,y+8);ctx.lineTo(x+80,y+100);ctx.lineTo(x+16,y+100);ctx.closePath();ctx.fill();
  ctx.fillStyle='#fff4d6';ctx.beginPath();ctx.moveTo(x+4,y+34);ctx.lineTo(x+92,y+34);ctx.lineTo(x+86,y+62);ctx.lineTo(x+10,y+62);ctx.closePath();ctx.fill();
  T('3',x+48,y+57,'bold 24px sans-serif','#e8412f','center');
  // ふた
  ctx.fillStyle='#f6f6f0';ctx.beginPath();ctx.roundRect(x-4,y,104,10,5);ctx.fill();
  ctx.fillStyle='#d9d4c4';ctx.beginPath();ctx.moveTo(x+60,y);ctx.lineTo(x+96,y-14);ctx.lineTo(x+102,y);ctx.closePath();ctx.fill();
}
function draw(t=Date.now()){
  const k=tm(), now=Date.now(), left=Math.max(0,k.end-now), done=left<=0;
  ctx.fillStyle=done?'#3a1d08':'#14181c';ctx.fillRect(0,0,320,240);
  T('カップ麺',16,34,'bold 24px "Zen Maru Gothic"',done?'#ffd36b':'#9fb0b8');
  cup(16,78,done,now);
  const s=Math.ceil(left/1000);
  if(!done){
    T(`${Math.floor(s/60)}:${String(s%60).padStart(2,'0')}`,314,138,'bold 92px "Barlow Condensed", sans-serif','#fff','right');
    T('のこり',314,34,'22px "Zen Maru Gothic"','#9fb0b8','right');
    // 進み具合
    const p=1-left/k.total;
    ctx.fillStyle='#2a323a';ctx.beginPath();ctx.roundRect(126,168,184,16,8);ctx.fill();
    ctx.fillStyle=s<=30?'#ffb454':'#5bd6a2';ctx.beginPath();ctx.roundRect(126,168,Math.max(16,184*p),16,8);ctx.fill();
    T(s<=30?'もうすぐ':'ふたを して まつ',314,212,'22px "Zen Maru Gothic"','#c7d2d8','right');
  }else{
    const on=Math.floor(now/500)%2===0||muted;
    T('できあがり!',314,128,'bold 46px "Zen Maru Gothic"',on?'#ffd36b':'#fff','right');
    T('よく まぜて どうぞ',314,176,'24px "Zen Maru Gothic"','#ffe9b0','right');
    T(muted?'':'タップで 止める',314,218,'20px "Zen Maru Gothic"','#c9a070','right');
  }
}
setInterval(()=>{
  const left=tm().end-Date.now();
  if(left<=0&&!muted&&rings<6&&Date.now()-last>2500){last=Date.now();rings++;hana.beep([[880,180],[1175,180],[880,180],[1175,260]],0.9);hana.vibrate(300);}
  if(left>0){rings=0;muted=false;}
  if(!car.driving||left<=0)draw();
},500);
canvas.addEventListener('click',()=>{ if(tm().end-Date.now()<=0)muted=true; draw(); });
