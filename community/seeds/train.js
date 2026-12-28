// 電車の運転席: 速度計・ノッチ・「つぎは〜」
const ST = data.stations ?? [['さくらがおか',0.8],['みどりちょう',2.1],['ひがしだい',3.5],['かわぐち',4.9],['おおはし',6.4],['ふなつ',7.6]];
const BG='#0a0d10', AMB='#ffb000', GRN='#4ee08a', RED='#ff5a4a', DIM='#7d8a8f';
const T=(s,x,y,f,c,a='left',b='alphabetic')=>{ctx.font=f;ctx.fillStyle=c;ctx.textAlign=a;ctx.textBaseline=b;ctx.fillText(s,x,y);};
let sm = 0;
function draw(){
  ctx.fillStyle=BG; ctx.fillRect(0,0,320,240);
  const km = car.trip?.km || 0, loop = ST[ST.length-1][1]+1.2, p = km % loop;
  let i = ST.findIndex(s=>s[1]>p); if(i<0) i=0;
  const d = ST[i][1]>p ? ST[i][1]-p : loop-p+ST[i][1];
  // 行先表示器
  ctx.fillStyle='#16110a'; ctx.beginPath(); ctx.roundRect(8,8,304,76,8); ctx.fill();
  ctx.strokeStyle='#5a4310'; ctx.lineWidth=2; ctx.stroke();
  T('つぎは',18,30,'16px "Zen Maru Gothic"',AMB);
  const arriving = d<0.3;
  T(arriving?'まもなく':'あと '+(d<1?Math.round(d*10)*100+'m':d.toFixed(1)+'km'),302,30,'16px "Zen Maru Gothic"',arriving?RED:AMB,'right');
  const name=ST[i][0]; let fs=38; ctx.font=`bold ${fs}px "Zen Maru Gothic"`;
  while(ctx.measureText(name).width>284 && fs>24){fs-=2;ctx.font=`bold ${fs}px "Zen Maru Gothic"`;}
  T(name,160,74,`bold ${fs}px "Zen Maru Gothic"`,AMB,'center');
  // 速度計
  const v = car.speed; const cx=110, cy=190, R=70;
  if(!isNaN(v)) sm += (v-sm)*0.4;
  ctx.lineWidth=10; ctx.strokeStyle='#202a2e'; ctx.beginPath(); ctx.arc(cx,cy,R,Math.PI,2*Math.PI); ctx.stroke();
  const a=Math.PI+Math.min(sm,100)/100*Math.PI;
  ctx.strokeStyle=sm>80?RED:GRN; ctx.beginPath(); ctx.arc(cx,cy,R,Math.PI,a); ctx.stroke();
  ctx.lineWidth=2; ctx.strokeStyle=DIM;
  for(let k=0;k<=10;k++){const t=Math.PI+k/10*Math.PI,c=Math.cos(t),s=Math.sin(t);ctx.beginPath();ctx.moveTo(cx+c*(R-10),cy+s*(R-10));ctx.lineTo(cx+c*(R-18),cy+s*(R-18));ctx.stroke();}
  [0,100].forEach(k=>{const t=Math.PI+k/100*Math.PI;T(String(k),cx+Math.cos(t)*(R-30),cy+Math.sin(t)*(R-30)+4,'13px sans-serif',DIM,'center','middle');});
  T(isNaN(v)?'--':v.toFixed(0),cx,cy-2,'bold 52px "Barlow Condensed"','#f2f5f4','center');
  T('km/h',cx,cy+20,'16px sans-serif',DIM,'center');
  // ノッチ
  const pw=car.power||0; let n=0, lab='惰行';
  if(car.speed>0.5||pw>1){ if(pw>2){n=Math.min(8,Math.ceil(pw/12));lab='力行 '+n;} else if(pw<-2){n=Math.min(7,Math.ceil(-pw/6));lab='ブレーキ '+n;} }
  T('ノッチ',270,118,'14px sans-serif',DIM,'center');
  for(let k=0;k<8;k++){ const on=pw>2&&k<n, bk=pw<-2&&k<Math.min(7,Math.ceil(-pw/6)); ctx.fillStyle=on?AMB:bk?GRN:'#1d2529'; ctx.fillRect(230+k*10,128,8,34); }
  T(lab,266,188,'bold 20px "Zen Maru Gothic"',pw<-2?GRN:pw>2?AMB:'#f2f5f4','center');
  T(new Date().toLocaleTimeString('ja-JP',{hour:'2-digit',minute:'2-digit'}),270,222,'20px "DSEG7 Classic"',DIM,'center');
}
