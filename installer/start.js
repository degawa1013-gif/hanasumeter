// SPDX-License-Identifier: MIT
// The SDK owns the token and serial port. Only the choice of hardware,
// language and instructions travel between devices.
(() => {
  'use strict';
  const $ = id => document.getElementById(id);
  const all = q => [...document.querySelectorAll(q)];
  const query = new URLSearchParams(location.search);
  const names = { core2: 'Core2', cores3: 'CoreS3' };
  const root = new URL('./', location.href);
  const repo = $('commit').href.replace(/\/commit\/[0-9a-f]{7,40}$/i,'');
  const canWrite = !!(isSecureContext && navigator.serial?.requestPort && window.SerialPort) &&
    !(/Android|iPhone|iPad|iPod/i.test(navigator.userAgent) ||
      navigator.userAgentData?.mobile || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1));
  const texts = all('[data-en]').map(el => [el,el.textContent,el.dataset.en]);
  let lang = ['ja','en'].includes(query.get('lang')) ? query.get('lang') : (navigator.language.startsWith('ja') ? 'ja' : 'en');
  const tr = (ja,en) => lang === 'ja' ? ja : en;
  let board = '', stage = '', finishing = false, sdk = false;
  const exampleVersion = new URL(import.meta.url).search;
  const reducedMotion = matchMedia('(prefers-reduced-motion: reduce)');
  let animateExample = !reducedMotion.matches;
  function showExample() {
    if (stage !== 'choose') return;
    const image = $('exampleScreen');
    image.alt = tr('Museへのリクエストで、残量を大きくし、その下に電池温度を加え、数字だけオレンジにした画面例。',
      'Muse enlarges the charge percentage, adds battery temperature below and turns just the digits orange.');
    const url = new URL('demo.' + lang + (animateExample ? '.gif' : '.png'), root);
    url.search = exampleVersion;
    if (image.src !== url.href) image.src = url.href;
    $('toggleExample').textContent = animateExample ? tr('静止画にする', 'Show still image') : tr('会話を再生', 'Play example');
  }
  $('toggleExample').onclick = () => { animateExample = !animateExample; showExample(); };
  reducedMotion.addEventListener('change', e => { animateExample = !e.matches; showExample(); });
  const choice = value => Object.hasOwn(names,value) ? value : '';
  const busy = () => sdk && $('board').disabled;
  const pcLink = () => {
    const url = new URL(root);
    url.searchParams.set('board',board);
    url.searchParams.set('lang',lang);
    return url.href;
  };
  function hint() {
    const have = !$('token-saved').hidden;
    const canSkip = $('skip-token').checked && !$('token').value && !$('token-hint').textContent;
    $('why').textContent = !have && !canSkip ?
      tr('上の欄に有効なSDKトークンを入力してください。','Enter a valid SDK token above.') :
      !$('consent').checked ? tr('機種と上書きの確認にチェックを入れてください。','Confirm the model and overwrite above.') :
      tr('本体のUSBポートを選び、Install Hanasumeter → Next → Install。Erase device はオフのままにします。',
         'Pick the USB port, then Install Hanasumeter → Next → Install. Leave Erase device unchecked.');
  }
  function describe() {
    if (!board) return;
    const label = names[board], minutes = board === 'core2' ? 8 : 2;
    $('modelName').textContent = 'M5Stack '+label;
    $('pcURL').value = pcLink();
    $('plug').textContent = tr('通信用USBケーブルで本体をつないでください。書き込みの目安は約'+minutes+'分です。',
      'Connect your device with a USB data cable. Allow about '+minutes+' minutes for installation.');
    $('tested').textContent = board==='core2' ?
      tr('Core2 v1.1で実機確認したのは開発版です。ほかの型はエミュレーターのみで確認しています。',
         'A development build ran on Core2 v1.1. Other variants were tested in an emulator only.') :
      tr('CoreS3シリーズはエミュレーターのみで確認しています。','The CoreS3 family has been tested in an emulator only.');
    const group = board==='core2' ? 'Core2 / Tough' : 'CoreS3 / SE / Lite / StackChan';
    $('accept').textContent = tr(group+' 用で本体を上書きします。','I checked that my device uses the '+group+' build and agree to overwrite it.');
    hint();
  }
  function translate() {
    lang = document.documentElement.lang;
    showExample();
    $('manual').hidden=true;
    $('asked').textContent='';
    for(const [el,ja,en] of texts) el.textContent=tr(ja,en);
    const readme = repo + tr('','/blob/main/README.en.md');
    const links = {
      repo:readme, safety:readme+tr('#安全','#safety'), privacy:readme+tr('#プライバシー','#privacy'),
      parts:readme+tr('#要るもの','#what-you-need'), boards:repo+'/blob/main/docs/BOARDS.md',
      report:repo+'/issues/new?template=leaf.yml'
    };
    for(const a of all('[data-doc]')) a.href=links[a.dataset.doc];
    $('demo').href='play/?run=climb&lang='+lang;
    $('delivered').textContent=tr('トークンを本体に送信しました。再起動後に登録してください。','Token delivered. Pair after the device restarts.');
    describe();
  }
  function syncBoard() {
    if(!sdk || !board || !canWrite || busy()) return;
    const el=$('board');
    $('write').dataset.selected=board;
    const found=[...el.options].some(opt=>opt.value===board);
    if (found && el.value!==board) {
      el.value=board;
      el.dispatchEvent(new Event('change',{bubbles:true}));
    }
    $('consent').dispatchEvent(new Event('change'));
    $('sdkLoading').hidden=true;
    $('sdk').hidden=false;
  }
  function resetApproval() {
    for(const id of ['consent','skip-token','all-ports']) $(id).checked=false;
    $('consent').dispatchEvent(new Event('change'));
    $('pcHint').textContent=tr('このブラウザではUSB書き込みができません。トークンはPCで入力します。','This browser cannot write to the device. You won’t need a token here.');
  }
  function address(replace) {
    const next = new URL(root);
    if (board) next.searchParams.set('board',board);
    if(query.has('lang') || lang!==(navigator.language.startsWith('ja')?'ja':'en')) next.searchParams.set('lang',lang);
    if(stage!=='choose' && stage!=='write') next.hash=stage;
    if(next.href!==location.href) history[replace?'replaceState':'pushState'](null,'',next);
  }
  function show(target,model,fromHistory=false,initial=false) {
    if(busy()) { address(true); return; }
    const next=choice(model);
    $('chooseFirst').hidden=target!=='write'||!!next;
    if(target==='write'&&!next) target='choose';
    if(target==='choose') model='';
    if(model!==board || target!=='write') resetApproval();
    if(model!==board || target==='write') $('delivered').hidden=true;
    board=choice(model);
    stage=target;
    showExample();
    for(const el of all('.pane')) el.hidden=el.id!==stage;
    for(const b of all('.steps button')) {
      if(b.dataset.go===stage) b.setAttribute('aria-current','step');
      else b.removeAttribute('aria-current');
    }
    $('desktop').hidden=!canWrite;
    $('handoff').hidden=canWrite;
    $('scan').hidden=!canWrite || root.href!==$('scan').dataset.base;
    if(stage==='write') { syncBoard(); describe(); }
    if(!fromHistory) address(false);
    if (!initial) {
      $(stage).querySelector('h1').focus({preventScroll:true});
      window.scrollTo(0,0);
    }
  }
  function route(initial=false) {
    const name=choice(new URL(location.href).searchParams.get('board'));
    const part=location.hash.slice(1);
    show(['car','pair'].includes(part)?part:name?'write':'choose',name,true,initial);
  }
  for(const el of all('[data-go]')) el.addEventListener('click',e=>{
    e.preventDefault(); show(el.dataset.go,board);
  });
  for(const el of all('button[data-board]')) el.onclick=()=>show('write',el.dataset.board);
  for(const a of all('a:not([data-go])')) {
    a.target='_blank'; a.rel='noopener noreferrer';
  }
  window.addEventListener('popstate',()=>route());
  $('board').addEventListener('change',()=>{
    if (board!==$('board').value) resetApproval();
  });
  $('token').addEventListener('input',hint);
  function ready() {
    if(sdk) return;
    sdk=true;
    translate();
    if(stage==='write') syncBoard();
    hint();
  }
  // Never infer a successful write from a click, a version check, or a dialog closing.
  function state() {
    for(const el of all('button[data-go],button[data-board]')) el.disabled=busy();
    if(finishing && !busy()) {
      finishing=false;
      $('delivered').hidden=false;
      show('pair',board);
    }
    hint();
  }
  document.addEventListener('hana-ready',ready);
  document.addEventListener('hana-delivered',()=>{finishing=true; state();});
  const observe=new MutationObserver(state);
  observe.observe($('board'),{attributes:true,attributeFilter:['disabled']});
  observe.observe($('token-saved'),{attributes:true,attributeFilter:['hidden']});
  $('consent').addEventListener('change',hint);
  $('skip-token').addEventListener('change',hint);
  document.addEventListener('hana-language',()=>{ translate(); address(true); });
  window.addEventListener('pageshow',e=>{ if(e.persisted && !busy()) { resetApproval(); route(true); } });
  $('copyPC').onclick=async()=>{
    try {
      await navigator.clipboard.writeText(pcLink());
      $('pcHint').textContent=tr('コピーしました。PCのChromeかEdgeで開いてください。','Copied. Open in Chrome or Edge on a computer.');
    } catch {
      $('pcURL').focus(); $('pcURL').select();
      $('pcHint').textContent=tr('上のリンクを長押ししてコピーしてください。','Select the link above and copy it.');
    }
  };
  $('sharePC').hidden=!navigator.share;
  $('sharePC').onclick=async()=>{
    try { await navigator.share({url:pcLink(),title:'Hanasumeter · '+names[board]}); }
    catch(e) { if(e.name!=='AbortError') $('copyPC').click(); }
  };
  for(const button of ['seen','helpCar']) $(button).onclick=()=>{
    const success=button==='seen';
    $('done').hidden=!success; $('fix').hidden=success;
    $(success?'done':'fix').focus();
  };
  $('ask').onclick=async()=>{
    const guide=repo.replace('https://github.com/','https://raw.githubusercontent.com/')+'/main/'+tr('setup.ja.md','setup.md');
    const request=tr(guide+' の手順7を読んで。リーフZE1をPに入れて停車中です。残量と電池温度が両方表示されません。接続状態と最新の値を読み、次に確認することを一つだけ教えて。設定は変更しないで。',
      'Read step 7 of '+guide+'. My Leaf ZE1 is parked in P. Some battery readings are missing. Check the connection and latest readings and tell me one next step. Do not change settings.');
    try {
      await navigator.clipboard.writeText(request);
      $('asked').textContent=tr('コピーしました。スマホのMuseに貼り付けてください。','Copied. Paste into Muse on your phone.');
    } catch {
      $('manual').hidden=false; $('manual').value=request; $('manual').focus(); $('manual').select();
      $('asked').textContent=tr('この文をコピーしてMuseに貼り付けてください。','Copy this text into Muse.');
    }
  };
  if(document.documentElement.dataset.sdkReady) ready();
  else {
    document.documentElement.lang=lang;
    translate();
  }
  route(true);
  $('loading').hidden=true;
  setTimeout(()=>{
    if(!sdk) $('sdkLoading').textContent=tr('書き込みの準備ができません。通信を確認し、ページを再読み込みしてください。','Could not load the installer. Check the connection and reload.');
  },22000);
})();
