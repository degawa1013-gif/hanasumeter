// can I reach the parents' house (42 km, with a pass) on what is left?
const BG='#0d1318', FG='#f2f5f4', DIM='#8a979c', OK='#5bd6a2', WARN='#ffb454', BAD='#ff6b6b', LINE='#26323a';
const T=(s,x,y,f,c,a='left')=>{ctx.font=f;ctx.fillStyle=c;ctx.textAlign=a;ctx.textBaseline='alphabetic';ctx.fillText(s,x,y);};
// Muse が hana.data で渡す: 行き先 home = {km, climbM, passFrom, passTo}。前回の残量 last = {soc, dash, soh} もあれば、車が切れていても答えられる
const H=()=>data.home, or=(v,last)=>Number.isNaN(v)?last??NaN:v;
function model(){                                // null: 残量がまだ分からない。その間は何も答えない
  const h=H(), soc=or(car.soc,data.last?.soc), soh=or(car.soh,data.last?.soh), off=soc-or(car.dash,data.last?.dash);
  if(![soc,soh,off].every(Number.isFinite)) return null;
  const cap=soh/100*40;                        // usable kWh at 100%
  const climb=(h.climbM*1650*9.81/3.6e6)/0.8;  // kWh up the pass, net of some regen
  const sc=(kmkwh,k)=>({flat:h.km/kmkwh,climb:climb*k});
  const S={best:sc(4.2,0.7),mid:sc(3.6,1),worst:sc(3.0,1.4)};
  for(const k in S){S[k].need=S[k].flat+S[k].climb;S[k].arrive=soc-S[k].need/cap*100-off;}
  return {soc,dash:soc-off,cap,S,h,live:car.live&&!Number.isNaN(car.soc)};
}
function curve(m,k,x){ // dash% at distance x
  const h=m.h,s=m.S[k];
  const ramp=Math.min(Math.max((x-h.passFrom)/(h.passTo-h.passFrom),0),1);
  const e=x*(s.flat/h.km)+s.climb*(ramp*ramp*(3-2*ramp));
  return m.dash-e/m.cap*100;
}
function say(big,small){ctx.fillStyle=BG;ctx.fillRect(0,0,320,240);T(big,160,108,'bold 26px sans-serif',FG,'center');T(small,160,146,'18px sans-serif',DIM,'center');}
function draw(){
  if(!H()) return say('どこまで行きますか','Muse に行き先を伝えてください');
  const m=model(),h=H(); if(!m) return say('残量はまだ読めていません',`車につながったら、${h.km}km 先まで行けるか出します`);
  const a=m.S.mid.arrive,w=m.S.worst.arrive,best=m.S.best.arrive;
  const verdict=w>=15?['行ける',OK]:a>=10?['ぎりぎり',WARN]:['足りない',BAD];
  ctx.fillStyle=BG;ctx.fillRect(0,0,320,240);
  T('実家まで '+h.km+'km',12,24,'18px sans-serif',DIM);
  T('いま '+Math.round(m.dash)+'%'+(m.live?'':'(前回)'),308,24,'18px sans-serif',DIM,'right');
  T(verdict[0],12,84,`bold ${verdict[0].length>3?42:56}px sans-serif`,verdict[1]);
  T(a<0?'あと':'着いて',308,48,'16px sans-serif',DIM,'right');
  T((a<0?'':'約')+Math.abs(Math.round(a))+'%',308,86,'bold 38px sans-serif',FG,'right');
  // chart: dash % vs distance, band best..worst, mid line; terrain below
  const X0=14,X1=306,Y0=104,Y1=190,top=Math.min(100,Math.max(20,Math.ceil((m.dash+3)/10)*10)),bot=0;
  const px=x=>X0+(X1-X0)*x/h.km, py=v=>Y1-(Y1-Y0)*(Math.max(v,0)-bot)/(top-bot);
  // reserve zone under 10%
  ctx.fillStyle='rgba(255,107,107,0.15)';ctx.fillRect(X0,py(10),X1-X0,Y1-py(10));
  ctx.strokeStyle=LINE;ctx.lineWidth=1;ctx.beginPath();ctx.moveTo(X0,Y1);ctx.lineTo(X1,Y1);ctx.stroke();
  // pass terrain
  ctx.fillStyle='#1c2830';ctx.beginPath();ctx.moveTo(X0,Y1);
  for(let x=0;x<=h.km;x+=1){const c=(h.passFrom+h.passTo)/2,u=(x-c)/((h.passTo-h.passFrom)/1.6);const el=Math.exp(-u*u);ctx.lineTo(px(x),Y1-4-el*26);}
  ctx.lineTo(X1,Y1);ctx.fill();
  T('峠',px((h.passFrom+h.passTo)/2),Y1-6,'16px sans-serif',DIM,'center');
  // band
  ctx.fillStyle='rgba(91,214,162,0.22)';ctx.beginPath();
  for(let x=0;x<=h.km;x+=1)ctx[x?'lineTo':'moveTo'](px(x),py(curve(m,'best',x)));
  for(let x=h.km;x>=0;x-=1)ctx.lineTo(px(x),py(curve(m,'worst',x)));ctx.fill();
  ctx.strokeStyle=verdict[1];ctx.lineWidth=4;ctx.lineJoin='round';ctx.beginPath();
  for(let x=0;x<=h.km;x+=1)ctx[x?'lineTo':'moveTo'](px(x),py(curve(m,'mid',x)));ctx.stroke();
  ctx.fillStyle=FG;ctx.beginPath();ctx.arc(px(h.km),py(a),5,0,7);ctx.fill();
  T('10%',X0+2,py(10)-3,'12px sans-serif',DIM);
  T('0',X0,Y1+16,'14px sans-serif',DIM);T(h.km+'km',X1,Y1+16,'14px sans-serif',DIM,'right');
  if(best>0)T('幅 '+Math.max(0,Math.round(w))+'〜'+Math.round(best)+'%',160,Y1+16,'14px sans-serif',DIM,'center');
  const [hint,ink]=a<10?['出る前か途中で充電を',BAD]:2*m.S.mid.need>(m.soc/100-0.1)*m.cap?['帰りは実家で充電を',WARN]:['往復もいけそう',OK];
  T(hint,12,232,'bold 20px sans-serif',ink);
}
