// SPDX-License-Identifier: MIT
// Free drawing in the existing offline gadget simulator. The visitor must start
// each script in person. Never take program text from an address or a message.
function prepareBench($,getDesign,en) {
  const tr=(ja,english)=>en?english:ja;
  const editor=$('sketch');
  let close=null;
  function stop() {
    close?.(); close=null; $('shotJS').disabled=true;
    $('shotJS').onclick=null;
    $('screenPNG').hidden=true; $('screenPNG').removeAttribute('href');
    $('player').replaceChildren();
  }
  function update() {
    stop(); $('log').textContent='';
    const a=$('saveJS');
    if(a.href.startsWith('blob:')) URL.revokeObjectURL(a.href);
    a.href=URL.createObjectURL(new Blob([editor.value],{type:'text/javascript'}));
  }
  editor.oninput=update;
  $('starter').onclick=()=>{
    if(!getDesign()) return;
    editor.value=deviceProgram(getDesign(),en,true); update();
  };
  $('blank').onclick=()=>{
    editor.value=[
      'function draw() {',
      "  ctx.fillStyle = '#08152b'; ctx.fillRect(0, 0, 320, 240);",
      "  ctx.textAlign = 'center';",
      "  ctx.fillStyle = car.speed > 50 ? '#ffad51' : '#79eeca';",
      "  ctx.font = 'bold 112px sans-serif';",
      "  ctx.fillText(car.speed.toFixed(0), 160, 146, 298);",
      "  ctx.font = '24px sans-serif'; ctx.fillText('km/h', 160, 191);",
      '}'
    ].join('\n');
    update();
  };
  $('custom').ontoggle=()=>{
    if(!$('custom').open) stop();
    else if(!editor.value) $('blank').click();
  };
  $('stopJS').onclick=()=>{stop(); $('log').textContent='';};
  window.addEventListener('pagehide',stop);
  $('runJS').onclick=()=>{
    stop();
    const d=getDesign(), code=editor.value;
    if(!d||!code.trim()||code.length>48000||/^\/\/ ={3,} hana\.program:/m.test(code)){
      $('log').textContent=tr('有効な画面プログラムを1つ入力してください。','Enter one screen program and a valid design.'); return;
    }
    const rows=Array.from({length:181},(_,i)=>Drive.at(d.run,i/180));
    const aliases=Object.fromEntries(Drive.info(d.run).fields.map(key=>[Design.fields[key][4],key]).filter(([name])=>name));
    // The wrapper is passed to the sandbox as plain text. It is never parsed
    // in the parent. The six drives use car.* role names for hardware values,
    // and data.sample for simulation-only signals such as a noise event.
    const program=[
      'const __samples=data.frames, __aliases=data.aliases, __clock=Date.now();',
      'const __sample=()=>__samples[Math.floor(((Date.now()-__clock)%18000)/100)];',
      'Object.defineProperty(data,"sample",{get:__sample});',
      'const __demo={demo:true,live:true,has:k=>Object.hasOwn(__aliases,k),get:k=>__demo[k]??NaN};',
      'for(const [name,key] of Object.entries(__aliases)) Object.defineProperty(__demo,name,{get:()=>__sample()[key]});',
      'const __render=(function(car){',code,
      'return typeof draw==="function"?draw:null;})(__demo);',
      'function draw(t){if(__render)__render(t);}',
      'if(__render) setInterval(()=>draw(Date.now()-__clock),100);'
    ].join('\n');
    const frame=document.createElement('iframe');
    frame.title='320 × 240'; frame.setAttribute('sandbox','allow-scripts');
    frame.setAttribute('referrerpolicy','no-referrer'); frame.src='./engine/';
    const post=m=>frame.contentWindow?.postMessage(m,'*');
    const fail=reason=>{ stop();$('log').textContent=reason; };
    let capture;
    const timeout=setTimeout(()=>fail(tr('描画を開始できませんでした。','No picture received.')),9000);
    function onMessage(e) {
      if(e.source!==frame.contentWindow||e.origin!=='null') return;
      const m=e.data||{};
      if(m.hana==='here') post({do:'run',code:program,lang:en?'en':'ja',scene:'driving',sound:false,data:{frames:rows,aliases}});
      else if(m.hana==='font') post({do:'faces',q:m.q,list:[]});
      else if(m.hana==='file') post({do:'file',url:m.url,data:null});
      else if(m.hana==='cannot') fail(tr('このブラウザではプログラムの試走ができません。','This browser cannot run screen programs.'));
      else if(m.hana==='error') fail((m.line?'L'+Math.max(1,m.line-6)+' · ':'')+String(m.message).slice(0,220));
      else if(m.hana==='drawn') {
        clearTimeout(timeout); $('shotJS').disabled=false;
        $('log').textContent=Drive.info(d.run).title[en?1:0]+tr('・模擬データで試走中',' · Simulation running');
      } else if(m.hana==='shot') {
        clearTimeout(capture); $('shotJS').disabled=false;
        if(typeof m.url==='string' && m.url.startsWith('data:image/png;base64,') && m.url.length<2500000) {
          $('screenPNG').href=m.url; $('screenPNG').hidden=false;
          $('log').textContent=tr('画像ができました。','Picture ready.');
        } else $('log').textContent=tr('もう一度撮影してください。','Please capture another frame.');
      }
    }
    addEventListener('message',onMessage);
    close=()=>{clearTimeout(capture);clearTimeout(timeout);removeEventListener('message',onMessage);post({do:'stop'});};
    $('shotJS').onclick=()=>{
      $('screenPNG').hidden=true; $('shotJS').disabled=true;
      capture=setTimeout(()=>{
        $('shotJS').disabled=false;
        $('log').textContent=tr('もう一度撮影してください。','Please capture another frame.');
      },4000);
      post({do:'shot'});
    };
    $('log').textContent=tr('メーターを準備しています…','Preparing the display…');
    $('player').append(frame);
  };
}
