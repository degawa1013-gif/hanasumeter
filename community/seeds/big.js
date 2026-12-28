// 老眼向け: 残り(%)と あと何キロ だけ。極太・高コントラスト
const night = (()=>{const h=new Date().getHours();return h>=18||h<6;})();
const FG = night ? '#ffd9a0' : '#ffffff', UNIT = night ? '#d9a35a' : '#ffe27a';
const low = car.dash < 20 || car.range < 40;
function row(label, val, unit, y0, col){
  ctx.fillStyle=UNIT; ctx.font='bold 30px sans-serif'; ctx.textAlign='left'; ctx.textBaseline='middle';
  ctx.fillText(label, 12, y0+24);
  ctx.fillStyle=col; ctx.font='bold 100px "Barlow Condensed", Impact, sans-serif'; ctx.textAlign='right';
  ctx.fillText(val, 232, y0+66, 200);
  ctx.fillStyle=UNIT; ctx.font='bold 44px sans-serif'; ctx.textAlign='left';
  ctx.fillText(unit, 240, y0+82);
}
function draw(){
  ctx.fillStyle='#000'; ctx.fillRect(0,0,320,240);
  const warn = low ? '#ff7b6b' : FG;
  row('残り', isNaN(car.dash)?'--':car.dash.toFixed(0), '%', 0, warn);
  ctx.fillStyle='#444'; ctx.fillRect(12,118,296,3);
  row('あと', isNaN(car.range)?'--':car.range.toFixed(0), 'km', 122, warn);
  if(low){ ctx.fillStyle='#ff7b6b'; ctx.font='bold 26px sans-serif'; ctx.textAlign='right'; ctx.fillText('充電を', 308, 24); }
  if(!car.live && !car.demo){ ctx.globalAlpha=.6; }
}
