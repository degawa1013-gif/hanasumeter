// SPDX-License-Identifier: MIT
// A design link is data. There is no path from a link to an executable script.
// Only an explicit download exports this trusted renderer with validated constants.
function deviceProgram(design,en,simulate=false) {
  const keys=[...new Set([...Design.shown(design),design.watch])];
  if(design.style==='dog') keys.push('speed','noise');
  const source=Object.fromEntries(keys.map(k=>[k,Design.fields[k][4]]));
  return [
    '// Hanasumeter · 320 × 240 · MIT. Missing readings (including simulated events) show --.',
    'const Design = { fields: '+JSON.stringify(Design.fields)+' };',
    'const design = '+JSON.stringify(design)+';',
    'const source = '+JSON.stringify(source)+';',
    design.style==='dog' ? dogMeter.toString() : '',
    drawMeter.toString(),
    simulate ? 'function draw(t=0) {' : 'function draw() {',
    '  const readings = {};',
    '  for(const [key,name] of Object.entries(source)) {',
    simulate ? '    const v = data.sample?.[key] ?? NaN;' :
      '    const v = name && car.has(name) ? car[name] : NaN;',
    '    readings[key] = Number.isFinite(v) ? Math.round(v) : NaN;',
    '  }',
    '  drawMeter(ctx, design, readings, '+en+(simulate?', (t%18000)/18000':'')+');',
    '}',''
  ].join('\n');
}

function openStudio(params, initial, en) {
  const $ = id => document.getElementById(id), ctx=$('postcard').getContext('2d');
  $('human').hidden=true; $('studio').hidden=false;
  for(const run of Drive.ids) $('runInput').add(new Option(Drive.info(run).title[en?1:0]+' ('+run+')',run));
  const run = initial?.run ?? (Drive.ids.includes(params.get('run')) ? params.get('run') : Design.firstRun);
  $('runInput').value=run;
  $('designInput').value=params.get('m')??Design.defaults[run];
  $('layoutInput').value=params.get('ui')??'';
  let frame = params.has('at') ? Number(params.get('at')) : Drive.info(run).peak;
  if (!(frame>=0 && frame<=1)) frame=Drive.info(run).peak;
  $('position').value=Math.round(frame*100);
  let design, version=0;
  const drop = id => {
    const a=$(id);
    if (a.href.startsWith('blob:')) URL.revokeObjectURL(a.href);
    a.removeAttribute('href');
  };
  function paint() {
    if(!design) return;
    postcard(ctx,design,frame,en);
    const data={run:design.run,t:frame,phase:Drive.phase(design.run,frame),values:Drive.at(design.run,frame),fields:Design.shown(design),url:Design.url(design)};
    $('readings').textContent=JSON.stringify(data,null,2);
    $('png').href=ctx.canvas.toDataURL('image/png');
    $('ride').href=data.url;
  }
  function render(candidate) {
    version++; design=candidate;
    $('stopJS').click();
    for(const key of ['gif','program','png','ride']) drop(key);
    $('postcard').hidden=!design; $('readings').textContent='';
    $('exportGif').disabled=!design;
    if (!design) {
      $('status').textContent=en?'Invalid design. Check signal names, size, overlaps and the seven fields in muse.txt.':
        'Invalid design · 項目名、枠の大きさや重なり、設定の7項目を確認してください。';
      return;
    }
    paint();
    $('status').textContent=(en?'PNG ready · ':'PNGを保存できます · ')+Design.encode(design);
    $('program').href=URL.createObjectURL(new Blob([deviceProgram(design,en)],{type:'text/javascript'}));
  }
  async function movie() {
    if(!design) return;
    const request=++version;
    drop('gif'); $('exportGif').disabled=true;
    $('status').textContent=en?'Making GIF…':'GIFを作成中…';
    try {
      const blob=await testDrive(design,en);
      if (request!==version) return;
      $('gif').href=URL.createObjectURL(blob);
      $('status').textContent='GIF and PNG ready · '+(en?Design.encode(design):'GIFとPNGを保存できます');
    } catch { if(request===version) $('status').textContent=en?'GIF unavailable. PNG ready.':'GIFを作れませんでした。PNGを保存できます。'; }
    finally { if(request===version) $('exportGif').disabled=false; }
  }
  $('position').oninput=()=>{ frame=Number($('position').value)/100; paint(); };
  $('runInput').onchange=()=>{
    const id=$('runInput').value;
    const next=Design.reroute(design,id);
    $('designInput').value=Design.encode(next); $('layoutInput').value=next.ui;
    frame=Drive.info(id).peak; $('position').value=Math.round(frame*100);
    render(next);
  };
  $('preview').onclick=()=>render(Design.parse($('runInput').value,$('designInput').value.trim(),$('layoutInput').value.trim()));
  $('exportGif').onclick=movie;
  prepareBench($,()=>design,en);
  render(initial);
  if(params.get('gif')==='1') movie();
}
