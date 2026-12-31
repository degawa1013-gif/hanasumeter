// SPDX-License-Identifier: MIT
// The SDK owns the token and serial port. Only the choice of hardware,
// language and a public display example travel between devices.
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
  const windows = /Win/i.test(navigator.userAgentData?.platform || navigator.platform || navigator.userAgent);
  let portIssue = '';
  let board = '', stage = '', finishing = false, sdk = false;
  const exampleVersion = new URL(import.meta.url).search;
  // The QR links to instructions only. The video never uses Web Serial,
  // auto-plays, or downloads a movie until someone asks to watch it.
  const tour = $('tour'), film = $('film'), modal = $('tourDialog');
  const asset = name => new URL(name + exampleVersion, root).href;
  const steps = {
    search: ['アダプタを挿し、電源ランプを確認します。ほかのOBDアプリは閉じてください。',
             'Plug in the adapter, check its power light and close other OBD apps.'],
    connect: ['緑の文字が接続先の名前です。スマホのBluetooth設定ではペアリングせず、そのまま待ちます。',
              'The name in green is the adapter. Wait for the M5Stack to connect automatically. No phone pairing is needed for the adapter.'],
    check: ['アダプタに接続できました。PとREADYを確認し、車の応答を待ちます。初回は本体が再起動することがあります。',
            'Adapter connected. Stay in P with READY on and wait for the car to respond. The first connection can restart the M5Stack.'],
    ready: ['車につながりました。「スマホを接続」と出たら、スマホでMuseを開いて本体を選びます。作成済みの画面はそのまま使えます。',
            'Connected. If asked to connect your phone, open Muse and select your device. An existing custom screen will keep working.']
  };
  let checkpoint = 'search';
  function updateStep() {
    if (stage !== 'car') return;
    $('progressScreen').src = asset(checkpoint + '.' + lang + '.png');
    $('nextStep').textContent = tr(...steps[checkpoint]);
    for (const el of all('[data-step]')) {
      const on = el.dataset.step === checkpoint;
      el.setAttribute('aria-pressed', String(on));
      if (on) $('progressScreen').alt = el.textContent;
    }
  }
  for (const el of all('[data-step]')) el.onclick = () => { checkpoint = el.dataset.step; updateStep(); };
  function prepareFilm() {
    if (stage !== 'choose' && !modal.open) return;
    if (film.dataset.lang === lang) return;
    film.pause();
    film.removeAttribute('src');
    film.replaceChildren();
    film.dataset.lang = lang;
    film.setAttribute('aria-label',tr('ハナスメーターの取り付けと画面作成','Install Hanasumeter and create your screen'));
    film.poster = asset('setup.' + lang + '.jpg');
    film.controls = false;
    $('watch').hidden = false;
    film.load();
  }
  function stopFilm() {
    film.pause();
    if (modal.open) modal.close();
    if (!tour.parentElement.isSameNode($('filmHome'))) $('filmHome').append(tour);
  }
  $('closeTour').onclick = stopFilm;
  modal.addEventListener('cancel', e => { e.preventDefault(); stopFilm(); });
  for (const b of all('[data-jump]')) b.onclick = () => {
    if (busy()) return;
    if ((stage !== 'choose' || b.id === 'shelfWatch') && !modal.open) {
      modal.append(tour);
      modal.showModal();
    }
    prepareFilm();
    if (!film.hasAttribute('src')) {
      const track = document.createElement('track');
      track.kind = 'captions';
      track.srclang = lang;
      track.label = tr('日本語','English');
      track.src = asset('setup.' + lang + '.vtt');
      film.append(track);
      film.src = asset('setup.' + lang + '.mp4');
    }
    $('watch').hidden = true;
    film.controls = true;
    film.currentTime = Number(b.dataset.jump);
    film.play().catch(() => { film.controls = true; });
  };
  film.addEventListener('ended', () => { film.controls = false; $('watch').hidden = false; });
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
  // Pass a known example ID only. Never forward arbitrary query strings,
  // clipboard contents, vehicle data or SDK credentials to another device.
  const examples = new Map(all('.meter[data-screen]').map(el=>[el.dataset.screen,el]));
  let example = '', qrVersion = 0;
  const pcLink = () => {
    const url = new URL(root);
    url.searchParams.set('board',board);
    url.searchParams.set('lang',lang);
    if (example) url.searchParams.set('screen',example);
    return url.href;
  };
  function displayChoice() {
    if (!stage) return;
    const item = examples.get(example);
    const card = $('chosenScreen');
    const slot = $(stage).querySelector('.designSlot');
    if (card.parentElement !== slot) slot.append(card);
    card.hidden = !item;
    card.dataset.screen = example;
    $('plainTalk').hidden = !!item;
    $('chosenTalk').hidden = !item;
    $('pickAtCar').hidden = !!item;
    $('chosenRequest').hidden = stage !== 'car';
    $('chosenStatus').textContent = '';
    $('waitForHistory').hidden = example !== 'lab';
    if (item) {
      const [name, words] = item.querySelectorAll('span');
      $('chosenName').textContent = name.textContent;
      $('chosenWords').textContent = tr(
        'ハナスメーターでリーフのデータを確認して、新しい画面を作って。'+words.textContent+'読めない値は「--」にして。',
        'Check my Leaf’s data and create a new Hanasumeter screen. '+words.textContent+' Use “--” for missing readings.');
    }
    if (stage === 'write') $('pcURL').value = pcLink();
    if (stage === 'pair' && canWrite && root.href === $('scan').dataset.base) {
      const file = item ? 'pair-'+example+'.'+lang+'.png' : 'pair.png';
      const qr = $('guideQR');
      const src = asset(file);
      if (qr.src !== src || (qr.complete && !qr.naturalWidth)) {
        // Never leave the previous selection scannable during a slow load.
        const version = ++qrVersion;
        $('scan').hidden = false;
        qr.style.visibility = 'hidden';
        qr.src = src;
        qr.decode().then(()=>{
          if (version === qrVersion) qr.style.visibility = '';
        }).catch(()=>{
          if (version === qrVersion) $('scan').hidden = true;
        });
      }
    }
  }
  document.addEventListener('hana-screen',e=>{
    if (busy()) return;
    example = examples.has(e.detail) ? e.detail : '';
    displayChoice();
    address(true);
    resetLinkHint();
  });
  function hint() {
    const have = !$('token-saved').hidden;
    const canSkip = $('skip-token').checked && !$('token').value && !$('token-hint').textContent;
    $('why').textContent = !have && !canSkip ?
      tr('上の欄に有効なSDKトークンを入力してください。','Enter a valid SDK token above.') :
      !$('consent').checked ? tr('機種と上書きの確認にチェックを入れてください。','Confirm the model and overwrite above.') :
      $('maintenance').checked && canSkip ?
      tr('保守用の英語メニューが開きます。全消去は、本体のデータをすべて消す場合だけ選んでください。',
         'The English maintenance menu will open. Only select Erase device to remove all device data.') :
      windows ? tr('本体をつないだときに増えた行（例：COM3）を選び、「接続」を押します。番号はPCによって変わります。',
                   'Select the new COM port, such as COM3, then select Connect. Your number may differ.') :
      tr('本体をつないだときに増えたUSBポートを選び、「接続」を押します。迷ったらキャンセルすると手順が開きます。',
         'Select the USB port that appeared when you plugged in your device, then select Connect. Cancel to see help.');
  }
  function usbHelp() {
    const core2 = board === 'core2';
    $('winDriver').hidden = !(windows && core2);
    $('otherDriver').hidden = !core2 || windows;
    $('portCompare').textContent = windows ?
      tr('書き込み前にUSBを一度抜き、つなぎ直してポート一覧を開きます。新しく出た「COM3」などの行が本体です。番号はPCによって変わります。',
         'Before writing, reconnect the cable and reopen the list. Look for the new port, such as COM3. Your number may differ.') :
      tr('書き込み前に本体を抜いた状態と、つないだ状態で一覧を比べます。つないだときに増えた行を選んでください。',
         'Before writing, compare the list with the device unplugged and plugged in. Select the new entry.');
    $('portReset').textContent = core2 ?
      tr('Core2底面のリセットボタン（RST）を一度押し、「USBポートを選ぶ」を押します。',
         'Press RST on the bottom of the Core2 once, then choose “Choose USB port”.') :
      tr('CoreS3は底面のリセットボタンを緑のランプが点くまで押して離し、もう一度接続します。',
         'On CoreS3, hold the bottom reset button until the green light comes on, release it and reconnect.');
    const messages = {
      cancel:tr('接続をキャンセルしました。まだ書き込んでいません。','USB selection canceled. Nothing was written.'),
      busy:tr('ポートを開けませんでした。本体を使っているアプリやタブを閉じて、もう一度お試しください。',
              'Could not open the port. Close other tabs or apps using your device, then try again.'),
      blocked:tr('ブラウザがUSB接続をブロックしています。ChromeまたはEdgeでシリアルポートへのアクセスを許可してください。',
                 'Serial access is blocked. Allow serial ports for this site in Chrome or Edge.')
    };
    $('usbResult').textContent = messages[portIssue] || '';
    $('usbResult').hidden = !portIssue;
  }
  document.addEventListener('hana-usb',e=>{
    portIssue=e.detail;
    usbHelp();
    $('usbHelp').open=!!portIssue;
    if(portIssue) $('usbResult').focus();
  });
  function describe() {
    if (!board) return;
    const label = names[board], minutes = board === 'core2' ? 8 : 2;
    $('modelName').textContent = 'M5Stack '+label;
    $('plug').textContent = tr('通信用USBケーブルで'+label+'とPCをつなぎます。書き込みは約'+minutes+'分です。',
      'Connect your '+label+' with a USB data cable. Allow about '+minutes+' minutes to install.');
    if (windows && !canWrite) $('handoffText').textContent = tr(
      'このリンクをコピーし、WindowsのMicrosoft EdgeまたはChromeのアドレス欄に貼り付けてください。',
      'Copy this link and paste it into the address bar of Microsoft Edge or Chrome on Windows.');
    usbHelp();
    $('tested').textContent = board==='core2' ?
      tr('Core2 v1.1で実機確認したのは開発版です。ほかの型はエミュレーターのみで確認しています。',
         'A development build ran on Core2 v1.1. Other variants were tested in an emulator only.') :
      tr('CoreS3シリーズはエミュレーターのみで確認しています。','The CoreS3 family has been tested in an emulator only.');
    $('accept').textContent = tr(label+' 用のアプリで本体を上書きします。','I agree to overwrite my device with the '+label+' app.');
    hint();
  }
  function translate() {
    lang = document.documentElement.lang;
    showExample();
    $('manual').hidden=true;
    $('asked').textContent='';
    for(const [el,ja,en] of texts) el.textContent=tr(ja,en);
    prepareFilm(); updateStep(); displayChoice();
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
    for(const id of ['consent','skip-token','all-ports','maintenance']) $(id).checked=false;
    portIssue='';
    $('usbHelp').open=false;
    $('pasteHelp').hidden=true;
    $('consent').dispatchEvent(new Event('change'));
    resetLinkHint();
  }
  function resetLinkHint() {
    $('pcHint').textContent=tr('このブラウザではUSB書き込みができません。トークンはPCで入力します。','This browser cannot write to the device. You won’t need a token here.');
  }
  function address(replace) {
    const next = new URL(root);
    if (board) next.searchParams.set('board',board);
    if(query.has('lang') || lang!==(navigator.language.startsWith('ja')?'ja':'en')) next.searchParams.set('lang',lang);
    if (example) next.searchParams.set('screen',example);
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
    stopFilm();
    stage=target;
    document.body.classList.toggle('onShelf', stage==='choose');
    prepareFilm(); updateStep();
    showExample();
    for(const el of all('.pane')) el.hidden=el.id!==stage;
    for(const b of all('.steps button')) {
      if(b.dataset.go===stage) b.setAttribute('aria-current','step');
      else b.removeAttribute('aria-current');
    }
    $('desktop').hidden=!canWrite;
    $('handoff').hidden=canWrite;
    $('scan').hidden=!canWrite || root.href!==$('scan').dataset.base;
    displayChoice();
    if(stage==='write') { syncBoard(); describe(); }
    if(!fromHistory) address(false);
    if (!initial) {
      $(stage).querySelector('h1').focus({preventScroll:true});
      window.scrollTo(0,0);
    }
  }
  function route(initial=false) {
    const params = new URLSearchParams(location.search);
    const name=choice(params.get('board'));
    const requested=params.get('screen');
    if (!busy()) example=examples.has(requested) ? requested : '';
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
    for(const el of all('button[data-go],button[data-board],#changeScreen')) el.disabled=busy();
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
  $('maintenance').addEventListener('change',hint);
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
  if (location.hash && ['pair','car'].includes(stage)) requestAnimationFrame(() => window.scrollTo(0,0));
  $('loading').hidden=true;
  setTimeout(()=>{
    if(!sdk) $('sdkLoading').textContent=tr('書き込みの準備ができません。通信を確認し、ページを再読み込みしてください。','Could not load the installer. Check the connection and reload.');
  },22000);
})();
