// SPDX-License-Identifier: MIT

// Gallery illustrations use local, synthetic data only.

const byId = id => document.getElementById(id);
const meters = [...document.querySelectorAll('.shelfScene .meter')];
const draw = [drawLab, drawDial, drawDusk];
const detail = byId('meterDetail');
const movie = byId('tourDialog');
const prompt = byId('meterPrompt');
const chosen = byId('chosenScreen');
const pause = byId('motion');
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const local = (ja,en) => document.documentElement.lang === 'ja' ? ja : en;
let selected = 0;
let playing = !reduced.matches;
let visible = false;
let elapsed = 0;
let previous = 0;
let timer, frame;

function paint(canvas, index) {
  const c = canvas.getContext('2d', {alpha:false});
  if (!c) return;
  c.setTransform(canvas.width/320,0,0,canvas.height/240,0,0);
  draw[index](c, elapsed);
}
function tick(now) {
  if (previous) elapsed += Math.min(200, now - previous)/1000;
  previous = now;
  if (detail.open) paint(byId('meterLarge'),selected);
  else meters.forEach((m,i) => paint(m.querySelector('canvas'),i));
  if (playing) timer = setTimeout(() => { frame = requestAnimationFrame(tick); }, 94);
}
function refresh() {
  clearTimeout(timer);
  cancelAnimationFrame(frame);
  previous = 0;
  pause.textContent = playing ? local('動きを止める','Pause') : local('動かす','Play');
  if (document.hidden || movie.open || (!visible && !detail.open)) return;
  tick(performance.now());
}
new IntersectionObserver(([entry]) => {
  visible = entry.isIntersecting;
  refresh();
}).observe(document.querySelector('.shelfScene'));
new MutationObserver(refresh).observe(movie, {attributes:true,attributeFilter:['open']});
new MutationObserver(() => {
  if (byId('choose').hidden && detail.open) detail.close();
}).observe(byId('choose'), {attributes:true,attributeFilter:['hidden']});
document.addEventListener('visibilitychange',refresh);
reduced.addEventListener('change',() => { playing = !reduced.matches; refresh(); });
pause.onclick = () => { playing = !playing; refresh(); };

function selectMeter(index) {
  selected = (index + meters.length) % meters.length;
  const [name,words] = meters[selected].querySelectorAll('span');
  byId('meterTitle').textContent = name.textContent;
  prompt.textContent = words.textContent;
  byId('meterCount').textContent = (selected+1) + ' / ' + meters.length;
  byId('meterCopied').textContent = '';
  refresh();
}
function chosenIndex() {
  return meters.findIndex(m=>m.dataset.screen === chosen.dataset.screen);
}
function paintChoice() {
  const i = chosenIndex();
  if (i >= 0) paint(byId('chosenPreview'),i);
}
new MutationObserver(paintChoice).observe(chosen,{attributes:true,attributeFilter:['data-screen']});
paintChoice();

function openMeter(index) {
  byId('film').pause();
  selectMeter(index);
  byId('clearScreen').hidden = chosenIndex() < 0;
  byId('useScreen').textContent = byId('choose').hidden ?
    local('この画面を選ぶ','Use this example') :
    local('この画面でセットアップ →','Use this design →');
  detail.showModal();
  detail.scrollTop = 0;
  refresh();
}
meters.forEach((meter,i) => { meter.onclick = () => openMeter(i); });
byId('changeScreen').onclick = () => openMeter(chosenIndex());
byId('pickAtCar').onclick = () => openMeter(0);
byId('meterPrev').onclick = () => selectMeter(selected-1);
byId('meterNext').onclick = () => selectMeter(selected+1);
byId('meterClose').onclick = () => detail.close();
detail.addEventListener('close', refresh);
detail.addEventListener('keydown',e => {
  if (e.key === 'ArrowRight') selectMeter(selected+1);
  if (e.key === 'ArrowLeft') selectMeter(selected-1);
});
function copyRequest(button, text, status) {
  byId(button).onclick = async () => {
    const message = text.textContent;
    const unchanged = () => text.getClientRects().length && message === text.textContent;
    try {
      await navigator.clipboard.writeText(message);
      if (unchanged()) status.textContent = local('コピーしました。Museに貼り付けてください。','Copied. Paste it into Muse.');
    } catch {
      if (!unchanged()) return;
      window.getSelection()?.selectAllChildren(text);
      status.textContent = local('上の文を選択してコピーしてください。','Select and copy the text above.');
    }
  };
}
copyRequest('meterCopy',prompt,byId('meterCopied'));
copyRequest('copyChosen',byId('chosenWords'),byId('chosenStatus'));

function goToModels() {
  const setup = byId('setupModels');
  setup.focus({preventScroll:true});
  setup.scrollIntoView({block:'start',behavior:reduced.matches ? 'instant' : 'smooth'});
}
document.querySelector('.shelfHero .shelfStart').onclick = goToModels;
function applyChoice(id) {
  detail.close();
  document.dispatchEvent(new CustomEvent('hana-screen',{detail:id}));
  if (!byId('choose').hidden) goToModels();
  else if (!chosen.hidden) byId('changeScreen').focus({preventScroll:true});
  else if (!byId('car').hidden) byId('pickAtCar').focus({preventScroll:true});
  else document.querySelector('.pane:not([hidden]) h1').focus({preventScroll:true});
}
byId('useScreen').onclick = () => applyChoice(meters[selected].dataset.screen);
byId('clearScreen').onclick = () => applyChoice('');
document.addEventListener('hana-language',() => selectMeter(selected));
refresh();

function drawLab(c,t) {
    // A 30-minute thermal trace. Each channel is pinned to its current reading.
    c.save();
    const mint="#56ffd0", lime="#cfff61", cyan="#4ad9ff";
    const wave=[
        [mint, "31.8", [29.9,30.07,30.34,30.45,30.38,30.29,30.56,31.18,31.6,31.74,31.68,31.34,30.99,30.96,31.22,31.69,32.19,32.46,32.48,32.21,31.96,31.71,31.55,31.65,31.8]],
        [lime, "32.6", [30.34,30.69,30.98,31.11,31.09,31.04,31.43,32.22,32.63,32.74,32.58,32.13,31.83,31.92,32.46,33.06,33.44,33.69,33.57,33.24,32.83,32.51,32.34,32.42,32.6]],
        [cyan, "30.7", [29.41,29.43,29.53,29.74,29.81,29.72,29.78,30.05,30.53,30.79,30.83,30.64,30.31,30.17,30.2,30.46,30.86,31.12,31.32,31.35,31.16,30.88,30.6,30.56,30.7]]
    ];
    const line=(x,y,X,Y,color,w=1)=>{
        c.strokeStyle=color; c.lineWidth=w; c.beginPath(); c.moveTo(x,y); c.lineTo(X,Y); c.stroke();
    };
    const rect=(x,y,w,h,color)=>{ c.fillStyle=color; c.fillRect(x,y,w,h); };
    const dot=(x,y,r,color)=>{ c.fillStyle=color; c.beginPath(); c.arc(x,y,r,0,Math.PI*2); c.fill(); };
    const label=(s,x,y,size,color,align="left",weight=600,family='"SFMono-Regular", Consolas, "Liberation Mono", monospace')=>{
        c.textAlign=align; c.textBaseline="middle"; c.fillStyle=color;
        c.font=weight+" "+size+"px "+family; c.fillText(s,x,y);
    };
    const bg=c.createLinearGradient(0,0,0,240);
    bg.addColorStop(0,"#061c19"); bg.addColorStop(.53,"#041411"); bg.addColorStop(1,"#020e0d");
    rect(0,0,320,240,bg);
    // A segmented pack symbol and the spread between the hottest and coldest probes.
    c.lineJoin="round"; c.lineCap="round";
    c.strokeStyle=mint; c.lineWidth=1.3; c.strokeRect(12.5,10.5,20,10);
    rect(34,13,2,5,mint);
    for(let i=0;i<3;i++)rect(15+i*5.3,13,4,5,mint);
    label("72%",43,16.5,16,mint,"left",700);
    label("PACK TEMP",94,16.5,15,"#e0f7ed","left",700,'Arial, Helvetica, sans-serif');
    label("ΔT",238,16.6,13,"#98bdac","right");
    label("1.9",275,16.3,17,"#e1f7e9","right",700);
    label("°C",304,16.4,14,"#cfeade","right");
    line(11,30.5,309,30.5,"#285049");
    // Major divisions: 1 degree vertically, 5 minutes horizontally.
    const left=30.5,right=303.5,top=40.5,bottom=150.5;
    const X=u=>left+u*(right-left), Y=v=>bottom-(v-29)*22;
    for(let i=0;i<=30;i++){
        const x=X(i/30);
        if(i%5===0)line(x,top,x,bottom,"#21483d",.9);
        else {
            for(let j=0;j<=10;j++)rect(x-.55,top+11*j-.55,1.1,1.1,"#285247");
            line(x,bottom,x,bottom-2.5,"#406957",.75);
        }
    }
    for(let v=29;v<=34;v++) {
        const y=Y(v);
        line(left,y,right,y,"#20493e",.85);
        label(String(v),24,y+1,11.5,"#9bbeb1","right",500);
        for(let i=0;i<=6;i++) {
            const x=X(i/6); line(x-1.7,y,x+1.7,y,"#537f6e",.9); line(x,y-1.7,x,y+1.7,"#537f6e",.9);
        }
    }
    for(let i=0;i<=3;i++)label(["-30m","-20m","-10m","NOW"][i],X(i/3)+(i===3?5:0),162,11,i===3?"#c8e5da":"#93b6a8",["left","center","center","right"][i],500);
    // Hermite interpolation through the samples keeps the three traces distinct.
    for(let ch=0;ch<3;ch++){
        const [color,,samples]=wave[ch];
        const at=i=>samples[Math.max(0,Math.min(samples.length-1,i))];
        c.beginPath();
        for(let i=0;i<=220;i++){
            const u=i/220, f=u*(samples.length-1), k=Math.floor(f), z=f-k, a=at(k), b=at(k+1);
            const m=(b-at(k-1))*.5,n=(at(k+2)-a)*.5;
            const base=a+z*(m+z*(3*(b-a)-2*m-n+z*(2*(a-b)+m+n)));
            const jitter=.029*Math.sin(209*u+ch*7-1.3*t)+.016*Math.cos(402*u+ch*2+.8*t)+.014*Math.sin(691*u+ch*5-.9*t);
            const motion=.065*Math.sin(27*u+2.4*ch-.77*t)+.04*Math.sin(46*u+ch+.46*t);
            const val=base+Math.min(1,(1-u)*15)*(jitter+motion);
            if(i)c.lineTo(X(u),Y(val)); else c.moveTo(X(u),Y(val));
        }
        c.strokeStyle=color;
        for(const [w,a] of [[6,.055],[3.4,.13],[1.63,1]]){
            c.lineWidth=w; c.globalAlpha=a; c.stroke();
        }
        const y=Y(samples[samples.length-1]);
        c.globalAlpha=.15+.045*Math.sin(2.4*t); dot(right,y,6.5,color);
        c.globalAlpha=1; dot(right,y,3.05,color); dot(right,y,1.1,"#f5fff5");
    }
    line(11,172.5,309,172.5,"#27534a");
    // Custom narrow seven-segment readouts with cut corners and dark unlit bars.
    function digit(n,x,y,col){
        const seg=[0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f][n];
        const bar=(bit,bx,by,len,vertical)=>{
            c.save(); c.translate(x+bx,y+by); if(vertical)c.rotate(Math.PI/2);
            c.beginPath(); c.moveTo(0,0); c.lineTo(1.85,-1.85); c.lineTo(len-1.85,-1.85);
            c.lineTo(len,0); c.lineTo(len-1.85,1.85); c.lineTo(1.85,1.85); c.closePath();
            c.fillStyle=col; c.globalAlpha=(seg>>bit)&1?1:.062; c.fill(); c.restore();
        };
        bar(0,.6,0,15.8,false); bar(1,17,.7,13.6,true); bar(2,17,15.7,13.6,true);
        bar(3,.6,30,15.8,false); bar(4,0,15.7,13.6,true); bar(5,0,.7,13.6,true); bar(6,.6,15,15.8,false);
    }
    wave.forEach(([col,value],i)=>{
        const x=17+101*i;
        if(i)line(x-8,181,x-8,230,"#21443c");
        line(x+1,185,x+14,185,col,1.5); dot(x+8,185,2.6,col);
        label(["T1","T2","T4"][i],x+21,186,14,col);
        label("°C",x+81,186,12,"#a3c0b7","right",500);
        c.save(); c.translate(x+5,198); c.transform(1,0,-.05,1,0,0);
        digit(+value[0],0,0,col); digit(+value[1],25,0,col);
        dot(49,29.6,2.24,col); digit(+value[3],56,0,col);
        c.restore();
    });
    c.restore();
}

function drawDial(c,t) {
  c.save();
  if(!Number.isFinite(t)) t=0;
  const value=14.6+.86*Math.sin(t*.89)+.33*Math.sin(t*1.69);
  const rad=Math.PI/180, O=160, Y=116, white='#f5fbff', ice='#8fddff';
  const p=(x,y,r,a)=>[x+r*Math.sin(a*rad),y-r*Math.cos(a*rad)];
  const line=(a,b,col,w=1)=>{c.beginPath();c.moveTo(...a);c.lineTo(...b);c.lineWidth=w;c.strokeStyle=col;c.stroke()};
  const arc=(x,y,r,a,b,col,w=1)=>{c.beginPath();c.arc(x,y,r,(a-90)*rad,(b-90)*rad);c.lineWidth=w;c.strokeStyle=col;c.stroke()};
  const tick=(x,y,r,R,a,col,w)=>line(p(x,y,r,a),p(x,y,R,a),col,w);
  const disk=(x,y,r,col)=>{c.beginPath();c.arc(x,y,r,0,2*Math.PI);c.fillStyle=col;c.fill()};
  const path=(v,col,stroke,w=.7)=>{c.beginPath();for(const [x,y] of v)c.lineTo(x,y);c.closePath();if(col){c.fillStyle=col;c.fill()}if(stroke){c.lineWidth=w;c.strokeStyle=stroke;c.stroke()}};
  const paint=(g,stops)=>{stops.forEach((s,i)=>g.addColorStop(i/(stops.length-1),s));return g};
  const shade=(x,y,r,stops)=>paint(c.createRadialGradient(x,y,0,x,y,r),stops);
  const lin=(x,y,X,Z,stops)=>paint(c.createLinearGradient(x,y,X,Z),stops);
  const text=(s,x,y,n,col=white,b=700,k=1,spacing=0)=>{
    c.save();c.translate(x,y);c.scale(k,1);c.fillStyle=col;c.font=b+' '+n+'px Arial, Helvetica, sans-serif';c.textAlign='center';c.textBaseline='middle';
    if(!spacing)c.fillText(s,0,.45);else{let w=-spacing;for(const ch of s)w+=c.measureText(ch).width+spacing;
      let at=-w/2;for(const ch of s){let cw=c.measureText(ch).width;c.fillText(ch,at+cw/2,.45);at+=cw+spacing}}
    c.restore();
  };
  const ring=(x,y,r)=>{
    const steel=lin(x-.41*r,y-r,x+.23*r,y+r,['#b2c8d7','#3a4c59','#162939','#728d9e','#142232','#7796a9']);
    disk(x,y,r+1.3,'#020507');disk(x,y,r,steel);disk(x,y,r-1.3,'#0c151e');
    arc(x,y,r-2.6,0,360,'#344d5d',.62);
    arc(x,y,r-1,-54,5,'#c0e1f1',.6);
    arc(x,y,r-1,110,153,'#6a8999',.65);
  };
  c.lineJoin='round';c.lineCap='butt';
  c.fillStyle=lin(0,0,0,240,['#0c1720','#010408','#010407','#0b131a']);c.fillRect(0,0,320,240);
  // Dark anodized surround with recessed ribs.
  for(let y=1;y<240;y+=3.2)line([0,y],[320,y],'#8ac7e20a',.55);
  for(const s of [-1,1]){
    const x=u=>O+s*u;
    path([[x(160),59],[x(119),59],[x(99),77],[x(82),167],[x(160),148]],lin(0,60,0,155,['#0b1b27','#040b10','#03070a']),'#223846',.8);
    text(s<0?'CHG':'PWR',x(134),71,8.5,s>0?ice:'#7c9dab',700,1,.9);
    for(let i=0;i<12;i++){
      const active=s>0&&i<Math.round(value/10);
      const u=136-i*5.1, d=150-i*.45, e=119+i*.4;
      path([[x(d),u],[x(e),u],[x(e+1.2),u-2.25],[x(d+1.2),u-2.25]],active?'#8bdeff':'#203747');
    }
    line([x(159),58],[x(121),58],'#80c5e6',1.1);
  }
  // Turned steel outer lip, inset cobalt chapter ring, black concentric grooves.
  ring(O,Y,113.5);
  disk(O,Y,109.6,shade(O,Y,110,['#101e2a','#050d15','#0b1822','#020406','#121e29']));
  arc(O,Y,109,-121,121,'#354d60',.7);
  arc(O,Y,106.9,-120,120,'#203d53',2.4);
  arc(O,Y,106.9,-120,-60,'#4cb9ed',2.5);
  arc(O,Y,106.9,-60,90,'#53708a',1.8);
  arc(O,Y,106.9,90,120,'#cc4b39',2.8);
  arc(O,Y,104.4,-120,120,'#090f17',1.4);
  for(let i=0;i<=80;i++){
    const a=-120+3*i,heavy=i%10===0,mid=i%5===0;
    const color=i<20?(heavy?'#c5f2ff':'#67caff'):i>=71?(heavy?'#ffe2d8':'#fa856d'):heavy?white:mid?'#eaf7ff':'#a3bdd1';
    tick(O,Y,heavy?(Math.abs(a)===90?90.6:89.3):mid?93.7:98.1,104,a,color,heavy?2.75:mid?1.75:1.0);
    if(i<80)tick(O,Y,101.1,103.8,a+1.5,i<20?'#3f87ae':'#607e91',.55);
    if(heavy) {
      const v=i*2-40;
      const [x,y]=p(O,Y,v===20?78.7:78.1,v===20?a+1.3:a);
      text(v<0?'−'+(-v):String(v),x,y,v<0||v>=100?13.8:v===20?14.4:15.9,v<0?ice:v>=120?'#ff957c':white,700,v<0 ? .82 : v>=100 ? .87 : .92);
    }
  }
  disk(O,Y,65.4,shade(O,Y,66,['#102638','#091723','#02060b','#0d1b27']));
  for(let r=15;r<65;r+=2.25)arc(O,Y,r,0,360,'#7fc1ef0b',.46);
  arc(O,Y,66,-122,122,'#345069',.85);
  arc(O,Y,63.8,-119,-60,'#47c6ff',1.65);
  arc(O,Y,63.8,-60,120,'#47687e',.75);
  arc(O,Y,63.8,-60,-60+value*1.5,'#c9efff',1.6);
  for(let a=-120;a<=120;a+=3)tick(O,Y,60.4,a%15?61.8:63.3,a,a< -60?'#559bb3':'#365569',.64);

  const angle=-60+value*1.5;
  arc(O,Y,106.9,-60,angle,'#b4ecff',2.55);
  tick(O,Y,106,110,-60,'#d7f5ff',1.6);
  // Drive indicator and live traction power.
  text('D',27.5,27,31,white,700,.95);
  text('DRIVE',27.5,47.7,7.9,ice,700,1,1.15);
  text(value.toFixed(1),290,28,21.8,white,700,.93);
  text('kW',290.5,47,11.8,ice,700,1,.2);
  text('POWER',O,Y-39,10.2,'#d2e2ef',700,1,1.05);
  text('kW',O,Y-25.5,10.9,ice,700,1,.2);
  // Small, individually indexed auxiliary instruments.
  function aux(x,y,charge) {
    const r=40, a=charge?72.4:32.6, end=-121+242*(charge?a/100:a/60);
    ring(x,y,r);
    disk(x,y,r-3,shade(x,y,37,['#0b1f2a','#060f17','#02080e','#112433']));
    arc(x,y,34.3,-121,121,'#1f374a',3.3);
    arc(x,y,34.3,-121,end,charge?'#7addff':'#7ac4fc',3.3);
    if(!charge)arc(x,y,34.3,81,121,'#c85341',3.3);
    for(let i=0;i<=30;i++){
      const a=-121+242*i/30;
      tick(x,y,i%5?29.8:27.3,32.1,a,i%5?'#648da6':white,i%5 ? .75 : 1.25);
    }
    const q=(r,u)=>p(x,y,r,u);
    path([q(26,end),q(36.7,end-4.7),q(36.7,end+4.7)],'#ff5637');
    if(charge){
      c.strokeStyle=ice;c.lineWidth=1.28;c.strokeRect(x-7,y-19.1,12.5,6.8);
      c.fillStyle=ice;c.fillRect(x+6.2,y-17.6,1.6,3.8);
      for(let i=0;i<3;i++)c.fillRect(x-5+i*3,y-17.5,2,3.6);
    } else {
      c.lineCap='round';line([x-1.4,y-20],[x-1.4,y-13.6],ice,2.1);disk(x-1.4,y-12.8,2.4,ice);
      for(let i=0;i<3;i++)line([x+1.5,y-19.8+i*2.4],[x+3.7,y-19.8+i*2.4],ice,.8);
      c.lineCap='butt';
    }
    text(a.toFixed(1),x,y+3.1,21.6,white,700,.91);
    text(charge?'%':'°C',x,y+20.1,12.4,ice,700);
  }
  aux(42.5,195,true);aux(277.5,195,false);
  // The lower digital repeater uses purpose-drawn oblique numerals.
  path([[100,174],[117,132],[203,132],[220,174],[202,213],[118,213]],lin(0,132,0,213,['#09151f','#020608','#07121b']),'#22394b',.8);
  for(const side of [-1,1]){
    const x=d=>O+d*side;
    line([x(57),184],[x(45),207],'#57829b',.88);
    for(let i=0;i<5;i++)line([x(61-i*1.85),177+i*3.6],[x(65-i*1.85),177+i*3.6],i>1?'#52728a':'#85ccec',1.2);
  }
  const digit=(x,eight)=>{
    c.save();c.translate(x,138.8);c.transform(1,0,-.105,1,0,0);
    c.beginPath();
    const contour=pts=>{for(let i=0;i<pts.length;i++){const [u,v]=pts[i];if(i)c.lineTo(u,v);else c.moveTo(u,v)}c.closePath()};
    if(eight){
      contour([[5.5,0],[28,0],[33.5,5.5],[33.5,18],[29.8,21.6],[33.5,25.5],[33.5,39.8],[28,45.5],[5.5,45.5],[0,40],[0,25.5],[3.8,21.6],[0,18],[0,5.5]]);
      contour([[10,7.1],[23.8,7.1],[25.4,8.7],[25.4,16.4],[23.7,18.1],[10,18.1],[8.2,16.4],[8.2,8.7]]);
    } else {
      contour([[7.5,0],[28.7,0],[33.3,4.6],[33.3,10.1],[25.1,10.1],[25.1,8.4],[23.6,7],[11.4,7],[8.35,10],[8.35,19.3],[11.2,17.2],[28.4,17.2],[33.5,22.2],[33.5,39.8],[28,45.5],[5.5,45.5],[0,40],[0,7.5]]);
    }
    contour([[10.1,24.7],[23.7,24.7],[25.3,26.3],[25.3,36.6],[23.5,38.5],[10,38.5],[8.1,36.6],[8.1,26.6]]);
    c.fillStyle=lin(0,0,0,46,['#dbf3ff','#ffffff','#ecf9ff']);c.fill('evenodd');c.restore();
  };
  digit(126.5,false);digit(165,true);
  text('km/h',160,199.4,13.5,'#b9eaff',700,1,.55);
  // Red lacquered needle, shadow and turned hub.
  c.save();c.translate(O,Y);c.rotate(angle*rad);
  path([[-3.2,10],[-1.45,-98],[.5,-102],[3.2,10],[2,15],[-2,15]],'#020203b0');
  path([[-2.85,11],[-1.2,-100],[.1,-104],[1.25,-100],[2.85,11],[1.8,14],[-1.8,14]],'#ff310f');
  path([[-2.65,10],[-.9,-100],[.05,-103],[0,11]],'#ff7556');
  line([-.36,-97],[-.95,-12],'#ffe8d2',.62);c.restore();
  disk(O,Y,12.1,'#020406');disk(O,Y,10.7,lin(O-6,Y-10,O+3,Y+10,['#f4fdff','#537286','#1a3343','#788b97']));
  disk(O,Y,9.1,'#07121d');disk(O,Y,7.4,shade(O-2,Y-3,10,['#597080','#273947','#09131c']));
  arc(O,Y,7.4,125,247,'#728c9b',.6);disk(O,Y,2.45,'#03070c');disk(O,Y,1.1,'#aaccdc');
  c.restore();
}

function drawDusk(c,t) {
  // Hand-placed pixels on an 80 × 60 grid. No bitmap fonts or external assets.
  c.save();
  c.scale(4,4);
  function rect(x,y,w,h,col) { c.fillStyle=col; c.fillRect(x,y,w,h) }
  const sky=['#211975','#28208b','#35299e','#4633ad','#563db8','#6c41bb','#854bc0','#9a4dba','#b955ad','#d75ca0','#ee668d','#fc7583','#ff897c','#ff9c79','#ffb57a','#ffcd80'];
  for(let y=0;y<40;y++) rect(0,y,80,1,sky[Math.min(sky.length-1,Math.floor(y*.4))]);
  for(const [x,y] of [[4,16],[11,21],[30,16],[45,18],[59,15],[74,21],[17,16],[62,19]])rect(x,y,1,1,'#f9d9fb');
  const cloud=(x,y,k,light,dark)=>{
    rect(x,y,k,1,light);rect(x+3,y-1,k-6,1,light);rect(x+5,y-2,Math.floor(k*.3),1,light);
    rect(x-2,y+1,k+1,1,dark);rect(x+3,y+2,Math.max(2,k-7),1,dark);
  };
  cloud(-6,20,17,'#b67be0','#7856bc');cloud(56,25,25,'#ffb8b3','#cf689f');
  cloud(8,26,15,'#ff9fa9','#df679d');cloud(64,19,10,'#e38fcc','#a15ab6');
  rect(0,30,14,1,'#ffbf9b');rect(24,28,5,1,'#ffaaa2');rect(59,32,10,1,'#ffd49a');
  for(let j=-9;j<6;j++){
    const a=Math.floor(Math.sqrt(92-j*j));
    rect(42-a,34+j,a*2+1,1,j<-6?'#fff6ae':j<0?'#ffe676':'#ffcc65');
  }
  rect(29,33,11,1,'#ffa27c');rect(45,35,12,1,'#ff9875');
  const ridge=(pts,col,ymax)=>{
    for(let i=1;i<pts.length;i++){
      const [x,y]=pts[i-1],[u,v]=pts[i];
      for(let p=x;p<u;p++){const top=Math.round(y+(v-y)*(p-x)/(u-x));rect(p,top,1,ymax-top,col)}
    }
  };
  ridge([[0,27],[8,31],[14,29],[25,35],[29,34],[35,37],[43,40],[55,35],[61,34],[67,30],[73,31],[80,25]],'#985596',40);
  ridge([[0,32],[6,31],[12,34],[18,33],[28,38],[38,40],[50,40],[66,36],[71,34],[80,33]],'#653a8c',40);
  const sea=['#ef9e98','#bb70b6','#995dae','#9557ab','#6048ac','#5641a5','#43379c','#332683','#251b6e','#191752'];
  for(let j=0;j<20;j++){
    const y=40+j, base=sea[Math.floor(j/2)];
    rect(0,y,80,1,base);
    for(let i=0;i<4;i++){
      const offset=Math.round(Math.sin(t*.64+i*2+j*.9)*1.32);
      rect((j*23+31*i+offset)%80,y,1+(i*7+j)%6,1,sea[Math.max(0,Math.floor(j/2)-1)]);
    }
    if(j<16) {
      const x=43+Math.round(Math.cos(t*.84+2.38*j)*3.5),w=2+Math.round((16-j)/3);
      rect(x-w,y,w*2-(j%3),1,j<4?'#ffdb79':j<9?'#ff9b85':'#eb7399');
      rect(x+w+2,y,2,1,'#ffada6');
    }
  }
  ridge([[0,31],[5,34],[9,39],[15,42],[18,43],[25,45],[31,50],[40,60],[80,60]],'#271968',60);
  ridge([[0,42],[7,43],[16,49],[21,52],[27,53],[32,57],[36,58],[41,60],[80,60]],'#100d43',60);
  ridge([[0,60],[44,60],[51,57],[61,54],[67,50],[71,50],[77,47],[80,47]],'#120f46',60);
  ridge([[0,45],[52,45],[57,43],[65,42],[71,39],[78,33],[80,32]],'#342478',45);
  for(const [x,y] of [[6,40],[9,41],[12,42],[14,44],[17,45],[5,42],[63,43],[69,40],[72,40],[76,38],[78,40]])rect(x,y,1,1,'#ffcb88');
  const glyphs={
    '7':['11111','11111','00011','00110','01100','01100','01100'],
    '2':['11110','11011','00011','00110','01100','11000','11111'],
    '3':['11110','00011','00011','01110','00011','00011','11110'],
    '%':['1100011','1100110','0001100','0011000','0110000','1100011','1000011'],
    '°':['111','101','111'],
    C:['011111','110011','110000','110000','110000','110011','011111']
  };
  function label(s,x,y,z) {
    for(const letter of s) {
      const glyph=glyphs[letter];
      for(const offset of [1,0])glyph.forEach((row,j)=>[...row].forEach((bit,i)=>{
        if(bit==='1')rect(x+i*z,y+j*z+offset,z,z,offset?'#301d7e':'#fff9f3');
      }));
      x+=(glyph[0].length+1)*z;
    }
  }
  label('72',4,3,2);label('%',28,10,1);
  label('32',41,3,2);label('°',65,8,1);label('C',69,10,1);
  c.restore();
}
