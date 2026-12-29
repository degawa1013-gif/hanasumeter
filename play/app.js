// SPDX-License-Identifier: MIT
'use strict';
(async () => {
  const $ = id => document.getElementById(id);
  const params = new URLSearchParams(location.search);
  const en = params.has('lang') ? params.get('lang') === 'en' : !navigator.language.startsWith('ja');
  const tr = (ja, english) => en ? english : ja;
  const base = new URL('./', location.href);
  const lang=en?1:0;
  const response=await fetch('drives.json');
  if(!response.ok) throw new Error('Missing drive data');
  Drive.init(await response.json());
  const supplied=Design.from(params);
  let design=supplied || Design.parse(Design.firstRun);
  const link=()=>Design.url(design);
  document.documentElement.lang = tr('ja','en');
  if (en) {
    document.title = 'Leaf battery charge and temperature | Hanasumeter';
    for (const el of document.querySelectorAll('[data-en]')) el.textContent = el.dataset.en;
    $('wish').placeholder = 'Make the charge bigger and show temperature at bottom left';
  }
  const bad = tr('設定を読み取れませんでした。リンクをもう一度確認してください。','Could not read the design. Check the link and try again.');
  if (params.get('view')==='studio') {
    $('loading')?.remove();
    return openStudio(params,supplied,en);
  }
  const slug = base.pathname.split('/').filter(Boolean)[0], user = base.hostname.split('.')[0];
  $('project').href = base.hostname.endsWith('.github.io') && slug ?
    'https://github.com/' + user + '/' + slug + (en ? '/blob/main/README.en.md' : '') : '../';
  $('lang').textContent=tr('English','日本語'); $('lang').lang=tr('en','ja');
  $('lang').onclick=()=>{ location.href=link()+'&lang='+tr('en','ja'); };
  let until;
  function notice(msg) {
    clearTimeout(until); $('notice').textContent=msg;
    until=setTimeout(()=>{ $('notice').textContent=''; },4400);
  }
  const original = $('next').textContent;
  const clearSent = () => { $('next').textContent=original; $('next').classList.remove('sent'); };
  async function copy(value, success) {
    try {
      await navigator.clipboard.writeText(value);
      notice(success);
      return true;
    } catch {
      $('manualTitle').textContent=tr('長押ししてコピーしてください','Select and copy this text');
      $('content').value=value; $('manual').showModal(); $('content').focus(); $('content').select();
      return false;
    }
  }
  $('close').onclick=()=>$('manual').close();

  // Keep hardware setup separate from the demo. A tap can only open a
  // guide, follow a link or copy a request. No credentials enter this page.
  const published=base.hostname.endsWith('.github.io') && slug;
  const repo=published?'https://github.com/'+user+'/'+slug:new URL('../',base).href.slice(0,-1);
  const setupFile=tr('setup.ja.md','setup.md');
  const setupGuide=published?'https://raw.githubusercontent.com/'+user+'/'+slug+'/main/'+setupFile:repo+'/'+setupFile;
  $('fitParts').href=$('project').href+tr('#要るもの','#what-you-need');
  $('fitSafety').href=$('project').href+tr('#安全','#safety');
  $('fitSteps').href=published?repo+'/blob/main/'+setupFile:setupGuide;
  $('fitReport').href=repo+'/issues/new?template=leaf.yml';
  $('fit').onclick=()=>{
    if(soundRequested) hush();
    $('install').showModal();
    $('install').scrollTop=0;
  };
  for(const link of document.querySelectorAll('#install a, #feedback')) {
    link.target='_blank'; link.rel='noopener noreferrer';
  }
  $('fitClose').onclick=()=>$('install').close();
  $('setupCopy').onclick=async()=>{
    const ask=tr(setupGuide+' を読んで、日産リーフの残量と電池温度を停車中に確認できるところまで、手元の機材で一つずつ案内して。最初に年式と電池容量を確認して。',
      'Read '+setupGuide+' and help me see charge and battery temperature in my parked Nissan Leaf using the equipment I have. Check the model year and battery size first. Guide me one step at a time.');
    const hint=tr('コピーしました。スマホのMuseに貼り付けてください。','Copied. Paste into Muse on your phone.');
    if(await copy(ask,hint)) $('setupNote').textContent=hint;
  };
  $('sendPC').onclick=async()=>{
    const hint=tr('コピーしました。PCのChromeかEdgeで開いてください。','Copied. Open in Chrome or Edge on your computer.');
    if(await copy($('flasher').href,hint)) $('pcNote').textContent=hint;
  };
  if(!navigator.serial) {
    $('flasher').hidden=true;
    $('pcNote').textContent=tr('このブラウザでは書き込めません。リンクをPCのChromeかEdgeで開いてください。','This browser cannot install the firmware. Open the copied link in Chrome or Edge on your computer.');
  }
  async function share(url,text='') {
    if (navigator.share) {
      try { await navigator.share({title:tr('私のメーター','My dashboard'),url,text}); return; }
      catch (err) { if (err.name==='AbortError') return; }
    }
    await copy(text?text+'\n'+url:url,text?tr('結果とお題をコピーしました','Score and challenge copied'):tr('メーターのリンクをコピーしました','Dashboard link copied'));
  };
  $('share').onclick=()=>share(link());
  $('wish').oninput=clearSent;
  $('copy').onclick=async()=>{
    const ask = $('wish').value.trim() || tr('このメーターを見やすくして、試走を見せて。','Make this display easier to read and show me the drive.');
    const guide = new URL('muse.txt',base).href;
    const request = tr(
      guide+' を読んで、ハナスメーターで遊ぼう。今のメーターは '+link()+' です。'+ask+' この会話に試走GIFか完成画像を送って。車や実機の操作はしないで。',
      'Read '+guide+' to play Hanasumeter. Current design: '+link()+' — '+ask+' Send the test drive GIF or a picture here in our chat. No hardware or car access.');
    const sent = await copy(request,tr('コピーしました。Museに貼り付けてください。','Copied. Paste it into your Muse chat.'));
    if (sent) {
      $('next').textContent=tr('Museのチャットに貼り付けて送ってください。次からは「今度は夜の街で」のひと言で続けられます。','Paste and send in Muse. Next time, just say “Let’s try it at night.”');
      $('next').classList.add('sent');
    }
  };

  const ctx=$('meter').getContext('2d'), bg=$('road').getContext('2d');
  ctx.scale(3,3); bg.scale(1.5,1.5);
  const here=()=>Drive.info(design.run);
  const name=key=>Design.fields[key][lang];
  const unit=key=>Design.fields[key][2];
  const pick=list=>list[Math.floor(Math.random()*list.length)];
  const select=(attr,fn)=>document.querySelectorAll('[data-'+attr+']').forEach(b=>fn(b,b.dataset[attr]));
  const pressed=(attr,value)=>select(attr,(b,v)=>b.setAttribute('aria-pressed',String(v===value)));
  let paused=matchMedia('(prefers-reduced-motion: reduce)').matches, phase=0, last=0, frame=0, tab='build';
  let playing=false, soundRequested=false;
  const challenges={
    coast:['speed',55],climb:['temp',40],charge:['charge',60],
    sprint:['speed',80],summer:['oil',110],noise:['noise',1]
  };
  function target() {
    const [field,value]=challenges[design.run];
    return field==='noise'?tr('異音がした瞬間','Catch the rattle'):name(field)+' '+value+' '+unit(field);
  }
  // Preserve the player's design, even when the goal is not on its face.
  let score=null;
  function gameCue(values) {
    const [field,goal]=challenges[design.run];
    if(score!==null) return score+tr('点',' pts')+'  ·  '+target();
    if(field==='noise') return values.noise?tr('カラカラ！','Rattle!'):tr('異音を待とう','Wait for the rattle');
    return name(field)+'  '+values[field]+' / '+goal+' '+unit(field);
  }
  const live={coast:['speed','charge','power','temp'],climb:['charge','temp','range','speed'],
    charge:['charge','range','power','temp'],sprint:['speed','rpm','gear','oil'],
    summer:['outside','oil','water','speed'],noise:['speed','rpm','gear','noise']};
  function paint() {
    const values=Drive.at(design.run,phase), current=design;
    road(bg,current.scene,phase,Drive.distance(design.run,phase));
    drawMeter(ctx,current,values,en,phase);
    if(Motor.active) Motor.update(values,here().kind);
    $('time').value=Math.round(phase*1000);
    const cue=tab==='game'?gameCue(values):Drive.phase(design.run,phase)[lang];
    if($('cue').textContent!==cue) $('cue').textContent=cue;
    const watch=current.limit && !current.tiles.length && values[current.watch]>=current.limit;
    const warn=!watch?'':current.watch==='temp' && current.limit===41?
      tr('電池温度が40℃を超えました（模擬走行）','Battery above 40°C (simulation)'):
      name(current.watch)+tr('が設定値に達しました（見本）',' reached the set value (sample)');
    if ($('alertText').textContent!==warn) $('alertText').textContent=warn;
    live[design.run].forEach((key,i)=>{
      const v=values[key], txt=key==='noise'?(v?tr('あり','Yes'):tr('なし','No')):key==='gear'&&!v?'N':v+' '+unit(key);
      const node=$('live').children[i].lastChild;
      if(node.textContent!==txt) node.textContent=txt;
    });
  }
  function tick(time) {
    if (paused || document.hidden) return;
    if (!last || time-last>=48) {
      phase+=last ? Math.min(180,time-last)/(playing?13000:18000) : 0; last=time;
      if(phase>=1 && playing) { phase=1; finish(true); return; }
      phase%=1;
      paint();
    }
    frame=requestAnimationFrame(tick);
  }
  function soundButton() {
    $('waves').setAttribute('d',soundRequested?'M17 8q4 4 0 8M20 5q7 7 0 14':'m17 10 5 5m0-5-5 5');
    $('sound').setAttribute('aria-pressed',String(soundRequested));
    $('soundText').textContent=soundRequested?tr('音あり','Sound on'):tr('音なし','Sound off');
  }
  function hush() { soundRequested=false; Motor.stop(); soundButton(); }
  function play() {
    cancelAnimationFrame(frame); last=0;
    if(paused||document.hidden) hush();
    $('symbol').setAttribute('d',paused?'M7 5l11 7-11 7z':'M8 6v12M16 6v12');
    $('sample').textContent=paused?tr('再生','Play'):tr('一時停止','Pause');
    $('time').disabled=$('peak').disabled=playing;
    $('pause').disabled=playing;
    document.body.classList.toggle('playing',playing);
    paint(); if (!paused && !document.hidden) frame=requestAnimationFrame(tick);
  }
  document.addEventListener('visibilitychange',play);
  addEventListener('pagehide',hush);
  const freePlay=()=>{if(score!==null) cleanGame();};
  $('pause').onclick=()=>{freePlay();paused=!paused;play();};
  $('time').oninput=()=>{freePlay();phase=Number($('time').value)/1000;paused=true;play();};
  $('peak').onclick=()=>{freePlay();phase=here().peak;paused=true;play();};
  $('sound').onclick=async()=>{
    if(soundRequested) return hush();
    soundRequested=true; soundButton();
    if(paused){freePlay();paused=false;play();}
    if(!await Motor.start() && soundRequested && !Motor.active) {
      hush();notice(tr('音を再生できませんでした。','Audio unavailable.'));
    }
  };
  const high={};
  try {
    for(const id of Drive.ids) {
      const v=localStorage.getItem('hana.play.best.'+id);
      if(v!==null && /^([0-9]{1,2}|100)$/.test(v)) high[id]=Number(v);
    }
  } catch {}
  function best() {
    const perfect=Object.values(high).filter(n=>n===100).length, previous=high[design.run];
    $('best').textContent=(previous!=null?tr('ベスト '+previous+'点','Best '+previous+' pts')+'　·　':'')+tr('100点のコース ','Perfect scores ')+perfect+'/6';
  }
  function cleanGame() {
    playing=false; score=null;
    $('challenge').textContent=tr('スタート','Start'); $('challenge').classList.remove('running');
    $('target').textContent=target();
    $('result').textContent=''; $('afterGame').hidden=true;
    best();
    $('rule').textContent=tr('目標の瞬間に「ストップ」をタップ。近いほど高得点！','Tap Stop at the target. The closer you get, the higher your score.');
  }
  function finish(timeout) {
    const [key,goal]=challenges[design.run], v=Drive.at(design.run,phase)[key];
    const points=timeout?0:Math.max(0,100-Math.abs(v-goal)*(key==='noise'?100:key==='temp'?20:5));
    score=points; playing=false; paused=true; play();
    $('challenge').classList.remove('running'); $('challenge').textContent=tr('もう一度','Try again');
    const hit=timeout?tr('時間切れ','Time up'):key==='noise'?(v?tr('異音をキャッチ！','Caught it!'):tr('異音なし','No rattle')):v+' '+unit(key);
    $('result').textContent=hit+'　'+points+tr('点',' pts')+(points===100?tr('　ぴったり！',' · Perfect!'):'');
    if(points>(high[design.run]??-1)) {
      high[design.run]=points;
      try {localStorage.setItem('hana.play.best.'+design.run,String(points));} catch {}
    }
    best(); $('afterGame').hidden=false;
  }
  $('challenge').onclick=()=>{
    if(playing) return finish(false);
    cleanGame(); playing=true; phase=0; paused=false; play();
    $('challenge').classList.add('running'); $('challenge').textContent=tr('ストップ！','Stop!');
    if(innerWidth<=840) $('stage').scrollIntoView({block:'start'});
  };
  $('scoreShare').onclick=()=>{
    if(score===null) return;
    const title=here().title[lang];
    share(link()+'&game=1',tr('「'+title+'」で'+score+'点！ '+target()+'で止められる？ #ハナスメーター',
      score+'/100 on '+title+'! Can you catch '+target()+'? #Hanasumeter'));
  };
  $('nextGame').onclick=()=>{
    const id=Drive.ids[(Drive.ids.indexOf(design.run)+1)%Drive.ids.length];
    set(Design.parse(id),true);
    $('stage').scrollIntoView({block:'start'});
  };
  function show(which) {
    tab=which; pressed('tab',which);
    $('edit').setAttribute('aria-label',tab==='game'?tr('ストップ','Stop'):tr('表示する項目を変更','Change dashboard readings')); $('hint').hidden=tab==='game';
    for(const k of ['game','build','muse']) $(k+'Tab').hidden=tab!==k;
    cleanGame(); play();
  }
  select('tab',(b,v)=>b.onclick=()=>show(v));
  $('toMuse').onclick=()=>show('muse');
  const history=[];
  function set(d,start=false,remember=true) {
    if(!d) return notice(bad);
    if(remember && Design.url(d)!==link()) {
      history.push(design); if(history.length>24) history.shift();
    }
    if(d.run!==design.run || start) {phase=0; $('wish').value='';}
    design=d; clearSent(); cleanGame(); sync(); play();
  }
  function choose(key,value) {
    const ui=key==='scene'?design.ui:'';
    set(Design.parse(design.run,Design.encode({...design,[key]:value}),ui));
  }
  select('kind',(b,kind)=>b.onclick=()=>{ if(here().kind!==kind) set(Design.parse(kind==='gas'?'sprint':Design.firstRun),true); });
  $('run').onchange=()=>set(Design.reroute(design,$('run').value),true);
  for(const [tone,[,ja]] of Object.entries(Design.colors)) {
    const b=document.createElement('button'), i=document.createElement('i');
    b.dataset.tone=tone; b.setAttribute('aria-label',tr(ja,tone)); b.append(i);
    document.querySelector('.colors').append(b);
  }
  for(const [attr,key] of [['face','style'],['tone','tone'],['scene','scene']])
    select(attr,(b,v)=>b.onclick=()=>choose(key,v));
  for(const slot of ['main','left','right']) $(slot).onchange=()=>choose(slot,$(slot).value);
  $('alert').onchange=()=>choose('limit',Number($('alert').value));
  $('layout').onclick=()=>set(Design.parse(design.run,Design.encode(design),design.ui?'':Design.suggestion[here().kind]));
  $('shuffle').onclick=()=>{
    const run=pick(Drive.ids.filter(r=>Drive.info(r).kind===here().kind));
    const d=Design.parse(run), opts=Drive.info(run).fields.filter(v=>!['gear','noise'].includes(v));
    const main=pick(opts), style=pick(['dial','big','retro','dog']), tone=pick(Object.keys(Design.colors));
    const left=pick(opts.filter(k=>k!==main)),right=pick(opts.filter(k=>k!==main&&k!==left));
    set(Design.parse(run,Design.encode({...d,main,left,right,style,tone})),true);
  };
  const ideas = {
    orange: [tr('残量を大きく、数字だけオレンジにして。','Large charge reading with orange digits.'),'climb','big.charge.temp.range.orange.41.pass'],
    hot: [tr('電池温度が40℃を超えたら教えて。','Tell me when the battery goes above 40°C.'),'climb'],
    dog: [tr('助手席に柴犬を乗せて。異音に気づいたらどんな顔をする？','A Shiba as my co-pilot. How does it react to the rattle?'),'noise','dog.speed.rpm.noise.white.0.night'],
    sport: [tr('夜の街を走る、レトロな回転計にして。','A retro tachometer at night.'),'sprint'],
    oil: [tr('右上に油温を出して、110℃で色を変えて。','Oil temperature at top right. Change color at 110°C.'),'summer',null,Design.suggestion.gas],
    noise: [tr('異音がしたら、ランプを点けて。','Light a lamp when it rattles.'),'noise',null,'arc.rpm.0.0.175.160.mint~num.speed.175.0.145.160.white~lamp.noise.0.160.320.80.orange']
  };
  select('idea',(b,id)=>b.onclick=()=>{
    const [ask,run,m,ui]=ideas[id];
    set(Design.parse(run,m,ui),true);
    $('wish').value=ask;
    if(paused){phase=here().peak;paint();}
  });
  function sync() {
    $('undo').disabled=!history.length;
    const custom=!!design.ui, leaf=design.run==='climb';
    $('leafIntro').hidden=!leaf; $('otherIntro').hidden=leaf;
    $('fit').hidden=!leaf;
    $('feedback').href=leaf?$('fitReport').href:repo+'/issues/new?template=idea.yml';
    $('peak').textContent=leaf?tr('温度のピークへ','Peak temperature'):tr('見どころへ','Highlight');
    document.title=leaf?tr('日産リーフの電池残量と温度をひと目で','Leaf battery charge and temperature')+' | '+tr('ハナスメーター','Hanasumeter'):
      here().title[lang]+' | '+tr('ハナスメーター','Hanasumeter');
    pressed('face',custom?'':design.style); pressed('tone',custom?'':design.tone);
    pressed('scene',design.scene); pressed('kind',here().kind);
    $('layout').setAttribute('aria-pressed',String(custom));
    $('layout').textContent=custom?tr('標準表示に戻す','Standard display'):tr('マルチメーター','Multi-gauge');
    document.querySelector('.colors').hidden=custom;
    $('controls').hidden=custom;
    document.querySelector('.scenes').hidden=design.run==='charge';
    $('run').replaceChildren();
    for (const id of Drive.ids) if(Drive.info(id).kind===here().kind) $('run').add(new Option(Drive.info(id).title[lang],id));
    $('run').value=design.run;
    for(const key of ['main','left','right']) {
      $(key).replaceChildren();
      for(const f of here().fields) $(key).add(new Option(name(f),f));
      if(key!=='main') $(key).add(new Option(name('off'),'off'));
      $(key).value=design[key];
    }
    $('warning').textContent=name(design.watch)+tr('の通知',' alert');
    $('alert').replaceChildren(new Option(tr('なし','Off'),'0'));
    const max=Design.gas(design.run)?150:60;
    for(let t=1;t<=max;t++) $('alert').add(new Option(t+'°C',String(t)));
    if(design.limit>max) $('alert').add(new Option(design.limit+'°C',String(design.limit)));
    $('alert').value=String(design.limit);
    $('description').textContent=here().description[lang];
    $('live').replaceChildren(...live[design.run].map(key=>{
      const box=document.createElement('div'); box.textContent=name(key); box.append(document.createElement('strong')); return box;
    }));
    $('meter').setAttribute('aria-label',tr('模擬データ ','Simulated dashboard ')+Design.shown(design).map(name).join(' / '));
    $('lab').href=link()+'&view=studio&lang='+tr('ja','en');
    clearDownload();
  }
  $('reset').onclick=()=>set(Design.parse(design.run),true);
  $('apply').onclick=()=>{
    const str=$('reply').value.trim(), raw=str.match(/https?:\/\/[^\s<>()「」]+/);
    let next=null;
    if(raw) try {
      const args=new URL(raw[0]).searchParams;
      if(args.has('run')||args.has('m')||args.has('ui')) next=Design.from(args);
    } catch {}
    if(!next) next=Design.parse(design.run,str);
    if(!next) { $('error').textContent=bad; return; }
    $('error').textContent=''; $('load').open=false; set(next,true);
    $('stage').scrollIntoView({block:'center'});
  };
  let ticket=0;
  function clearDownload() {
    ticket++; const a=$('download');
    if(a.href.startsWith('blob:')) URL.revokeObjectURL(a.href);
    a.hidden=true; a.removeAttribute('href'); $('movie').disabled=false;
  }
  function save(blob,ext) {
    const a=$('download');
    a.href=URL.createObjectURL(blob); a.download='hanasumeter-'+design.run+'.'+ext;
    a.textContent=tr('保存するにはここをタップ','Tap here to save')+' ('+ext.toUpperCase()+')';
    a.hidden=false; a.click();
  }
  $('save').onclick=()=>{
    clearDownload(); const id=ticket;
    const c=$('postcard'); postcard(c.getContext('2d'),design,phase,en,tab==='game'&&score!==null ? score+tr('点',' pts')+'  ·  '+target() : null);
    c.toBlob(blob=>{if(id===ticket&&blob) save(blob,'png');});
  };
  $('movie').onclick=async()=>{
    clearDownload(); const id=ticket; $('movie').disabled=true;
    notice(tr('6秒のGIFを作っています…','Rendering a 6-second GIF…'));
    try {
      const blob=await testDrive(design,en);
      if(id===ticket) { save(blob,'gif'); notice(tr('GIFができました','GIF ready')); }
    } catch {notice(tr('GIFを作れませんでした。画像保存をお試しください。','Could not make the GIF. Try saving a picture.'));}
    finally {if(id===ticket) $('movie').disabled=false;}
  };
  $('undo').onclick=()=>{ if(history.length) set(history.pop(),false,false); };
  const stored='hana.play.pins.v1';
  function pins() {
    try {
      const rows=JSON.parse(localStorage.getItem(stored));
      return Array.isArray(rows)?rows.slice(0,12).map(r=>Design.from(new URLSearchParams(r))).filter(Boolean):[];
    } catch {return [];}
  }
  function put(rows) {
    try {
      localStorage.setItem(stored,JSON.stringify(rows.map(d=>new URL(Design.url(d)).search)));
      return true;
    } catch { notice(tr('保存できません。共有でリンクをコピーしてください。','Storage unavailable. Use Share to keep a link.')); return false; }
  }
  $('pin').onclick=()=>{
    const rows=pins().filter(d=>Design.url(d)!==link());
    if(rows.length>=12) return notice(tr('12件保存済みです。お気に入りから1件削除してください。','12 designs saved. Remove one first.'));
    if(put([design,...rows])) notice(tr('この端末に保存しました','Saved on this device'));
  };
  function shelf() {
    const saved=pins(); $('saved').replaceChildren();
    if(!saved.length) $('saved').textContent=tr('まだありません','No designs yet.');
    for(const d of saved) {
      const box=document.createElement('div'),image=document.createElement('canvas'),open=document.createElement('button'),del=document.createElement('button');
      image.width=480;image.height=360; postcard(image.getContext('2d'),d,Drive.info(d.run).peak,en);
      open.append(image,Drive.info(d.run).title[lang]);
      open.onclick=()=>{ $('shelf').close(); set(d,true); show('build'); $('stage').scrollIntoView({block:'center'}); };
      del.textContent=tr('削除','Remove');
      del.onclick=()=>{ if(put(pins().filter(v=>Design.url(v)!==Design.url(d)))) shelf(); };
      box.append(open,del);$('saved').append(box);
    }
  }
  $('collection').onclick=()=>{shelf(); $('shelf').showModal();};
  $('back').onclick=()=>$('shelf').close();
  const preview=$('mini').getContext('2d'); preview.scale(2,2);
  const places=['main','left','right'];
  let draft;
  function showPreview() {
    drawMeter(preview,draft,Drive.at(draft.run,phase),en,phase);
    const tile=draft.tiles[+$('pos').value];
    if(tile) {
      preview.strokeStyle='#99dbff'; preview.lineWidth=2;
      preview.strokeRect(tile.x+1,tile.y+1,tile.w-2,tile.h-2);
    }
  }
  function choosePlace() {
    const idx=Number($('pos').value),tile=draft.tiles[idx];
    $('signal').replaceChildren();
    for(const k of here().fields) $('signal').add(new Option(name(k),k));
    if(!tile && idx>0) $('signal').add(new Option(name('off'),'off'));
    $('signal').value=tile?tile.field:draft[places[idx]];
    for (const el of ['vizLabel','tintLabel','thresholdLabel']) $(el).hidden=!tile;
    if(tile) {
      $('viz').replaceChildren();
      for(const [type,label] of Object.entries({num:tr('数字','Number'),bar:tr('バー','Bar'),arc:tr('リング','Dial'),lamp:tr('ランプ','Lamp')}))
        if(type!=='arc'||tile.h>=80) $('viz').add(new Option(label,type));
      $('viz').value=tile.type; $('tint').value=tile.tone;
      $('threshold').value=tile.trigger??'';
    }
    $('use').disabled=false;
    showPreview();
  }
  for(const [tone,[,ja]] of Object.entries(Design.colors)) $('tint').add(new Option(tr(ja,tone),tone));
  $('pos').onchange=choosePlace;
  for(const id of ['signal','tint','viz','threshold']) $(id).oninput=()=>{
    const idx=Number($('pos').value),tile=draft.tiles[idx];
    let next;
    if(tile) {
      const tags=draft.ui.split('~');
      const parts=[$('viz').value,$('signal').value,tile.x,tile.y,tile.w,tile.h,$('tint').value];
      if($('threshold').value!=='') parts.push($('threshold').value);
      tags[idx]=parts.join('.');
      next=Design.parse(draft.run,Design.encode(draft),tags.join('~'));
    } else next=Design.parse(draft.run,Design.encode({...draft,[places[idx]]:$('signal').value}));
    $('use').disabled=!next;
    if(next) {
      draft=next;
      if(tile) $('pos').options[idx].textContent=(idx+1)+' · '+name(next.tiles[idx].field);
      showPreview();
    }
  };
  $('edit').onclick=e=>{
    if(tab==='game') return $('challenge').click();
    const r=$('meter').getBoundingClientRect();
    const x=(e.clientX-r.left)*320/r.width, y=(e.clientY-r.top)*240/r.height;
    draft=design;
    let idx=0;
    const tiles=design.tiles;
    $('pos').replaceChildren();
    if(tiles.length) {
      tiles.forEach((a,i)=>{
        $('pos').add(new Option((i+1)+' · '+name(a.field),String(i)));
        if(x>=a.x && x<a.x+a.w && y>=a.y && y<a.y+a.h) idx=i;
      });
    } else {
      [tr('中央','Main'),tr('左下','Left'),tr('右下','Right')].forEach((v,i)=>$('pos').add(new Option(v,String(i))));
      if(y>=(design.batteryPanel?169:188)) idx=design.left==='off'?2:design.right==='off'?1:x<160?1:2;
    }
    $('pos').value=String(idx); choosePlace(); $('picker').showModal();
  };
  $('cancel').onclick=()=>$('picker').close();
  $('use').onclick=()=>{$('picker').close();set(draft);};
  $('edit').setAttribute('aria-label',tr('表示する項目を変更','Change dashboard readings'));
  $('run').setAttribute('aria-label',tr('試走コース','Trip'));
  $('time').setAttribute('aria-label',tr('再生位置','Playback position'));
  if(!supplied) notice(bad);
  soundButton(); sync(); show(params.get('game')==='1'?'game':'build');
  $('loading')?.remove();
  $('human').hidden=false;
  if(params.get('setup')==='1' && design.run===Design.firstRun) $('fit').click();
})().catch(err=>{
  console.error(err);
  document.getElementById('loading')?.remove();
  document.getElementById('failure').hidden=false;
  document.getElementById('failure').textContent='試走データを読み込めませんでした。ページを再読み込みしてください。 / Reload to retry.';
});
