// SPDX-License-Identifier: MIT
// Run with PLAYWRIGHT=/path/to/playwright/index.mjs SITE_DIR=/built/site node test/install-browser.mjs.
// Set INSTALL_LIVE to a Pages root to check production instead. All USB I/O is virtual.
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {join} from 'node:path';
const {chromium,webkit}=await import(process.env.PLAYWRIGHT||'playwright');
const site=process.env.INSTALL_LIVE || 'https://example.github.io/hanasumeter/';
const errors=[], requests=[];
async function open(b,width,lang,mode) {
  const p=await b.newPage({locale:lang,viewport:{width,height:844},isMobile:width<600,hasTouch:width<600});
  p.setDefaultTimeout(7500);
  p.on('pageerror',e=>errors.push(e.message));
  await p.route('**/*',r=>{
    const u=r.request().url();
    if(!u.startsWith(site)||r.request().method()!=='GET'){errors.push('unexpected request'); return r.abort()}
    requests.push(u);
    const path=new URL(u).pathname.slice(new URL(site).pathname.length)||'index.html';
    if(path.endsWith('.bin')){
      if(mode==='windows')return r.fulfill({body:Buffer.from([1,2,3])});
      errors.push('unexpected firmware download');return r.abort();
    }
    if(mode==='missing'&&path.endsWith('cores3/manifest.json'))return r.fulfill({status:404,body:'{}'});
    if(process.env.INSTALL_LIVE)return r.continue();
    return r.fulfill({path:join(process.env.SITE_DIR,path)});
  });
  // Never use a real port, even for the installer button or on a live check.
  await p.addInitScript(({mode})=>{
    if(mode==='windows'){
      Object.defineProperty(navigator,'userAgentData',{value:{platform:'Windows',mobile:false},configurable:true});
    }
    window.picks=[]; window.transfers=0;
    window.signals=[]; window.commands=[]; window.opens=0; window.closes=0;
    const serial=new EventTarget();
    Object.defineProperty(navigator,'serial',{value:mode==='phone'?undefined:serial,configurable:true});
    serial.requestPort=async (opts)=>{
      window.picks.push(opts.filters);
      if(!window.answer)throw new DOMException('Cancelled','NotFoundError');
      if(window.answer==='blocked')throw new DOMException('Blocked','SecurityError');
      if(mode==='init' && window.usb)return window.usb;
      let input;
      return window.usb={
        getInfo(){return mode==='init'?{usbVendorId:0x1a86,usbProductId:0x55d4}:{usbVendorId:0x303a,usbProductId:0x1001}},
        setSignals:async flags=>{window.signals.push([flags.dataTerminalReady??null,flags.requestToSend??null])},
        async open(){
          if(window.answer==='busy')throw new DOMException('Busy','NetworkError');
          if(this.readable)throw new Error('double open');
          window.opens++;
          this.readable=new ReadableStream({start(ctrl){input=ctrl}});
          this.writable=new WritableStream({write(chunk){
            if(mode==='init' && chunk[0]===0xc0){
              const op=chunk[2];
              window.commands.push(op);
              // First pick is silent. On retry, emulate a ROM that accepts sync
              // only after the paired transition. Stop at an unknown chip ID.
              if(window.picks.length===2 && window.signals[2]?.join()==='false,true' &&
                  window.signals[3]?.join()==='true,false' && [8,10].includes(op)){
                const reply=[0xc0,1,op,4,0,1,2,3,4,0,0,0,0,0xc0];
                input.enqueue(new Uint8Array(Array(op===8?8:1).fill(reply).flat()));
              }
              return;
            }
            const line=new TextDecoder().decode(chunk);
            if(line.includes('>sdk_token=')){
              window.transfers++;
              input.enqueue(new TextEncoder().encode('@sdk_token '+window.answer+'\n'));
            }
            if(line.includes('>version'))input.enqueue(new TextEncoder().encode('@version 0.6.1\n'));
          }});
        },
        async close(){
          if(!this.readable || this.readable.locked || this.writable.locked)throw new Error('invalid close');
          window.closes++;
          this.readable=null;this.writable=null;
        }
      };
    };
    window.reads=0;
    Object.defineProperty(navigator,'clipboard',{configurable:true,value:{readText:async()=>{
      window.reads++;
      if(window.denied)throw new Error('blocked');
      return window.copied;
    },writeText:async t=>{
      if(window.denied)throw new Error('blocked');
      window.copied=t;
    }}});
  },{mode});
  return p;
}
async function size(p) {
  assert.equal(await p.evaluate(()=>document.documentElement.scrollWidth-innerWidth),0);
}
const capture=async(p,name)=>{
  await size(p);
  if(process.env.SHOTS) await p.screenshot({path:join(process.env.SHOTS,name+'.png'),fullPage:true});
};
const token='mgst_'+'A'.repeat(43);
// Replace the physical loader *before* the SDK wraps it. This keeps its
// actual size checks, installation states, read-back and token handling.
async function mockFirmware(p){
  await p.evaluate(()=>{
    const d=Object.getOwnPropertyDescriptor(window,'esploader');
    window.writes=0;window.erases=0;
    Object.defineProperty(window,'esploader',{...d,set(loader){
      loader.main=async()=>{
        await loader.transport.connect();
        loader.chip={CHIP_NAME:window.chip||'ESP32-S3'};
      };
      loader.flashId=async()=>{};
      loader.readFlashId=async()=>window.small?0x160000:0x180000;
      loader.eraseFlash=async()=>{window.erases++};
      loader.writeFlash=async opts=>{
        if(opts.eraseAll || opts.fileArray.length!==6)throw new Error('unexpected setup');
        window.writes++;
        opts.reportProgress(0,1,2);
        await new Promise(resolve=>setTimeout(resolve,450));
      };
      d.set.call(window,loader);
    }});
  });
}
async function checkWindows(b){
  const p=await open(b,1120,'ja-JP','windows');
  p.setDefaultTimeout(15000);
  await p.goto(site+'?board=core2&lang=ja');
  await p.waitForSelector('#pasteToken');
  assert.equal(await p.evaluate(()=>window.reads),0);
  await p.evaluate(()=>window.denied=true);await p.click('#pasteToken');
  await p.waitForSelector('#pasteHelp');
  await p.evaluate(()=>{window.denied=false;window.copied='other clipboard contents'});
  await p.click('#pasteToken');assert.equal(await p.inputValue('#token'),'');
  await p.evaluate(value=>window.copied=value,token);
  await p.click('#pasteToken');await p.waitForSelector('#consent');
  assert.ok(!await p.isVisible('#token-hint'));
  await p.check('#consent');
  assert.match(await p.innerText('#why'),/COM/);
  for(const [answer,match] of [['',/キャンセル/],['busy',/開けません/],['blocked',/ブロック/]]){
    await p.evaluate(value=>window.answer=value,answer);
    await p.click('#install-activate');await p.waitForSelector('#usbResult');
    assert.match(await p.innerText('#usbResult'),match);
    assert.ok(await p.isVisible('#winDriver'));assert.ok(!await p.isVisible('#otherDriver'));
    if(!answer)await capture(p,'win-no-port');
    assert.ok(await p.isEnabled('#install-activate'));
  }
  await p.click('#write [data-go=choose]');await p.click('[data-board=cores3]');
  assert.ok(!await p.isVisible('#usbResult'));assert.ok(!await p.isChecked('#consent'));
  await p.click('[data-lang=en]');await p.check('#consent');
  await p.locator('#usbHelp > summary').click();
  assert.ok(!await p.isVisible('#winDriver'));assert.match(await p.innerText('#portReset'),/green/);
  await p.evaluate(()=>window.answer='ok');
  await mockFirmware(p);
  const start=p.getByText('Start installation',{exact:true});
  await p.click('#install-activate');await start.waitFor();
  await p.getByText('Cancel',{exact:true}).click();
  await p.waitForSelector('#install-activate:enabled');
  assert.deepEqual(await p.evaluate(()=>[window.writes,window.erases,window.transfers]),[0,0,0]);
  for(const [chip,small,text] of [['ESP32',false,'Device mismatch'],['ESP32-S3',true,'Installation did not finish']]){
    await p.evaluate(([chip,small])=>{window.chip=chip;window.small=small},[chip,small]);
    await p.click('#install-activate');await start.click();
    await p.getByText(text,{exact:true}).waitFor();
    await p.getByText('Return to setup',{exact:true}).click();
    await p.waitForSelector('#install-activate:enabled');
    assert.deepEqual(await p.evaluate(()=>[window.writes,window.erases,window.transfers]),[0,0,0]);
  }
  await p.evaluate(()=>window.small=false);
  await p.click('#install-activate');await start.click();
  await p.getByText('Installing on CoreS3',{exact:true}).waitFor();
  await p.waitForSelector('#delivered');
  assert.deepEqual(await p.evaluate(()=>[window.writes,window.erases,window.transfers]),[1,0,1]);
  assert.equal(new URL(p.url()).hash,'#pair');
  await p.close();
  console.log('Windows hints, cancel, busy, blocked, clipboard refusal, chip/size guards, mock write, read-back and pairing OK');
}
async function checkMaintenance(b){
  const p=await open(b,1000,'ja-JP','init');
  await p.goto(site+'?board=core2&lang=ja');
  await p.click('.options summary');
  assert.ok(!await p.isVisible('#maintenance'));
  await p.check('#skip-token');await p.check('#consent');
  await p.check('#maintenance');
  assert.ok(!await p.isChecked('#consent'));
  await p.evaluate(()=>window.answer='ok');
  await p.check('#consent');await p.click('#install-activate');
  await p.getByText('Install Hanasumeter',{exact:true}).click();
  await p.locator('ew-checkbox').waitFor();
  assert.equal(await p.locator('ew-checkbox').evaluate(el=>el.checked),false);
  assert.deepEqual(await p.evaluate(()=>[window.transfers,window.signals]),[0,[]]);
  await p.close();
  console.log('Full erase requires a separate no-token maintenance choice and defaults to off');
}
// A preview is tentative. Only an explicit selection may change the installer link.
// Test the phone landing URL in a separate browser context.
async function screenHandoff(b, engine) {
  const p=await open(b,390,'ja','phone');
  await p.goto(site+'?lang=ja&unrelated=discard');
  await p.locator('.meter[data-screen=dusk]').click();
  await p.click('#meterPrev');
  await p.click('#meterClose');
  assert.equal(new URL(p.url()).searchParams.has('screen'),false);
  await p.locator('.meter[data-screen=dusk]').click();
  await p.click('#useScreen');
  await p.waitForFunction(()=>Math.abs(document.querySelector('#setupModels').getBoundingClientRect().top)<40);
  assert.equal(new URL(p.url()).searchParams.get('screen'),'dusk');
  await p.click('[data-board=core2]');
  await p.click('#copyPC');
  const link=await p.evaluate(()=>window.copied);
  assert.equal(link,site+'?board=core2&lang=ja&screen=dusk');
  await p.reload();
  await p.waitForSelector('#write #chosenScreen');
  assert.equal(await p.inputValue('#pcURL'),link);
  await p.click('#changeScreen');
  await p.click('#meterPrev');
  await p.click('#meterClose');
  assert.equal(await p.inputValue('#pcURL'),link);
  await p.click('#changeScreen');
  await p.click('#clearScreen');
  assert.ok(!await p.isVisible('#chosenScreen'));
  assert.equal(await p.inputValue('#pcURL'),site+'?board=core2&lang=ja');
  await p.goto(site+'?screen=unlisted&lang=en#car');
  await p.waitForSelector('#plainTalk');
  assert.ok(!await p.isVisible('#chosenScreen'));
  await p.click('#pickAtCar');
  await p.click('#useScreen');
  assert.equal(await p.getAttribute('#chosenScreen','data-screen'),'lab');
  assert.ok(await p.isVisible('#waitForHistory'));
  await p.click('#copyChosen');
  assert.match(await p.evaluate(()=>window.copied),/T1, T2 and T4/);
  await p.click('[data-lang=ja]');
  assert.match(await p.innerText('#chosenWords'),/T1・T2・T4/);
  await p.click('#changeScreen');
  await p.click('#meterNext');
  await p.click('#useScreen');
  assert.match(await p.innerText('#chosenWords'),/外部充電/);
  assert.ok(!await p.isVisible('#waitForHistory'));
  await p.evaluate(()=>window.denied=true);
  await p.click('#copyChosen');
  await p.waitForFunction(()=>document.querySelector('#chosenStatus').textContent.includes('選択'));
  await capture(p,engine+'-choice');
  assert.deepEqual(await p.evaluate(()=>window.picks),[]);
  await p.close();

  // WebKit cannot use Web Serial. A fresh phone session can start from the QR.
  const phone=await open(b,320,'en','phone');
  await phone.goto(site+'?lang=ja&screen=dusk#pair');
  await phone.waitForSelector('#pair #chosenScreen');
  assert.ok(!await phone.isVisible('#scan'));
  await phone.click('.forward');
  await phone.waitForSelector('#car #chosenRequest');
  assert.equal(await phone.isVisible('#plainTalk'),false);
  await phone.click('#copyChosen');
  const text=await phone.evaluate(()=>window.copied);
  assert.match(text,/リーフ.*夕日.*ドット絵/);
  assert.doesNotMatch(text,/mgst_|72%|32°C|https?:/);
  await phone.reload();await phone.waitForSelector('#car #chosenRequest');
  assert.equal(await phone.innerText('#chosenWords'),text);
  await phone.click('#changeScreen');await phone.click('#clearScreen');
  assert.ok(await phone.isVisible('#plainTalk'));
  assert.equal(new URL(phone.url()).searchParams.has('screen'),false);
  assert.deepEqual(await phone.evaluate(()=>window.picks),[]);
  await phone.close();
  console.log(engine,'Display choice, safe PC link, QR landing, change, clear, language and clipboard fallback OK');
}

const browser=await chromium.launch({channel:'chrome'});
try{
  const p=await open(browser,1280,'ja-JP','computer');
  await p.goto(site);await p.waitForSelector('#choose [data-board=core2]');
  const example = p.locator('#exampleScreen');
  const loaded = async file => {
    await p.waitForFunction(f => {
      const img = document.querySelector('#exampleScreen');
      return img.src.includes(f) && img.complete && img.naturalWidth > 0;
    }, file);
  };
  await loaded('demo.ja.gif');
  assert.ok(await p.isVisible('#watch'));
  assert.match(await p.getAttribute('#film','poster'), /setup\.ja\.jpg/);
  assert.equal(await p.getAttribute('#film','src'),null);
  assert.ok(!requests.some(url=>url.includes('.mp4')), 'No movie download until playback');
  await capture(p,'pc-first');
  await p.emulateMedia({reducedMotion:'reduce'});
  await loaded('demo.ja.png');
  await p.waitForFunction(()=>document.querySelector('#motion').textContent==='動かす');
  await p.click('#motion');
  assert.equal(await p.innerText('#motion'),'動きを止める');
  await p.click('#motion');
  await p.locator('.meter').first().click();
  await p.keyboard.press('ArrowRight');
  assert.match(await p.innerText('#meterTitle'),/回生/);
  await p.keyboard.press('Escape');
  assert.ok(!await p.isVisible('#meterDetail'));
  await p.click('[data-lang=en]');
  await loaded('demo.en.png');
  assert.match(await p.getAttribute('#film','poster'), /setup\.en\.jpg/);
  assert.match(await example.getAttribute('alt'), /temperature/);
  await p.click('#toggleExample'); await loaded('demo.en.gif');
  await p.click('[data-lang=ja]'); await loaded('demo.ja.gif');
  assert.deepEqual(await p.evaluate(()=>window.picks),[]);
  await p.locator('.meter[data-screen=dial]').click();
  await p.click('#useScreen');
  await p.waitForFunction(()=>Math.abs(document.querySelector('#setupModels').getBoundingClientRect().top)<40);
  await p.click('[data-board=core2]');
  await p.waitForSelector('#token');
  assert.equal(await p.getAttribute('#chosenScreen','data-screen'),'dial');
  await capture(p,'pc-install');
  assert.equal(await p.getAttribute('#install','manifest'),'firmware/core2/manifest.json');
  assert.equal(await p.isVisible('#step-install'),false);
  await p.fill('#token','not-a-token');assert.ok(await p.isVisible('#token-check.error'));
  await p.fill('#token',token);
  assert.equal(await p.inputValue('#token'),'');
  assert.equal(await p.isDisabled('#install-activate'),true);
  await p.check('#consent');await p.waitForSelector('#install-activate:enabled');
  await capture(p,'pc-confirm');
  await p.click('#install-activate');
  await p.waitForFunction(()=>window.picks.length===1);
  assert.deepEqual(await p.evaluate(()=>window.picks[0].map(x=>x.usbVendorId)),[0x10c4,0x1a86]);
  assert.ok(await p.isVisible('#write'));assert.ok(!await p.isVisible('#delivered'));
  assert.equal(await p.evaluate(()=>window.transfers),0);
  await p.reload(); await p.waitForSelector('#token');
  assert.equal(await p.isChecked('#consent'),false);
  await p.click('.options summary'); await p.check('#skip-token');
  await p.check('#consent'); await p.waitForSelector('#install-activate:enabled');
  await p.fill('#token',token);
  assert.ok(!await p.isChecked('#skip-token'));
  assert.ok(!await p.isVisible('#skip-token'));
  assert.ok(!await p.isChecked('#consent'));
  await p.check('#consent');await p.click('#change-token');
  await p.fill('#token','invalid');
  assert.ok(await p.isDisabled('#install-activate'));
  assert.ok(await p.isDisabled('#send-token'));
  await p.fill('#token',token);
  await p.click('#clear-token');
  assert.ok(await p.isVisible('#skip-token'));
  assert.ok(await p.isDisabled('#send-token'));
  assert.ok(await p.isDisabled('#install-activate'));
  await p.click('#write [data-go=choose]');await p.click('[data-board=cores3]');
  await p.waitForSelector('#install[manifest="firmware/cores3/manifest.json"]',{state:'attached'});
  await p.fill('#token',token);
  assert.equal(await p.isChecked('#consent'),false);
  await p.click('[data-lang=en]');
  assert.match(await p.innerText('#installTitle'),/computer/);
  assert.equal(await p.isVisible('#token-saved'),true);
  await p.click('#already summary');
  await p.evaluate(()=>window.answer='ok');
  await p.click('#check-version');
  await p.waitForFunction(()=>document.getElementById('token-status').textContent.includes('0.6.1'));
  assert.equal(await p.evaluate(()=>window.transfers),0);
  assert.ok(!await p.isVisible('#pair'));
  await p.evaluate(()=>window.answer='error invalid');
  await p.click('#send-token');await p.waitForSelector('#token-status.error');
  assert.ok(!await p.isVisible('#pair'));
  assert.equal(await p.evaluate(()=>window.picks[0][0].usbVendorId),0x303a);
  await p.evaluate(()=>window.answer='ok');
  await p.click('#send-token');
  await p.waitForSelector('#delivered');
  assert.equal(new URL(p.url()).hash,'#pair');
  assert.ok(!await p.evaluate(()=>JSON.stringify(localStorage).includes('mgst_')));
  assert.ok(!p.url().includes('mgst_'));
  if(site==='https://degawa1013-gif.github.io/hanasumeter/') {
    assert.ok(await p.isVisible('#scan'));
    await p.locator('#scan img').evaluate(img=>img.decode());
    assert.ok(await p.locator('#scan img').evaluate(img=>img.naturalWidth>100));
  }
  assert.equal(new URL(p.url()).searchParams.get('screen'),'dial');
  assert.equal(await p.getAttribute('#chosenScreen','data-screen'),'dial');
  if(site==='https://degawa1013-gif.github.io/hanasumeter/') {
    await p.waitForSelector('#guideQR:visible');
    assert.match(await p.getAttribute('#guideQR','src'),/pair-dial\.en\.png/);
  }
  await capture(p,'pc-pair');
  await p.click('.forward');
  for(const name of ['search','connect','check','ready']) {
    const button = p.locator('[data-step='+name+']');
    await button.click();
    assert.equal(await button.getAttribute('aria-pressed'),'true');
    await p.locator('#progressScreen').evaluate(i=>i.decode());
    assert.ok((await p.getAttribute('#progressScreen','src')).includes(name+'.en.png'));
    assert.ok((await p.innerText('#nextStep')).length > 25);
  }
  await p.click('#helpCar');await p.click('#ask');
  assert.match(await p.evaluate(()=>window.copied),/setup.md/);
  await p.click('#seen');assert.ok(await p.isVisible('#done'));
  await p.goBack(); await p.waitForSelector('#pair');
  await p.goBack(); await p.waitForSelector('#write');
  assert.ok(!await p.isChecked('#consent'));
  await p.close();
  console.log('Desktop: both firmware manifests, no automatic access, USB cancel, rejection, resend and pairing OK');
  const fail=await open(browser,1060,'ja-JP','missing');
  await fail.goto(site+'?board=cores3'); await fail.waitForSelector('#install-status.error');
  assert.equal(await fail.getAttribute('#exampleScreen','src'),null,'A direct installation link skips the demo download');
  await fail.fill('#token',token);await fail.check('#consent');
  assert.ok(await fail.isDisabled('#install-activate'));
  await fail.click('#write [data-go=choose]');await fail.click('[data-board=core2]');
  await fail.waitForSelector('#install[manifest="firmware/core2/manifest.json"]',{state:'attached'});
  assert.ok(!await fail.isChecked('#consent'));await fail.close();
  console.log('Missing firmware cannot start installation; changing model resets approval');
  const init=await open(browser,1060,'ja-JP','init');
  init.setDefaultTimeout(15000);
  await init.goto(site+'?board=core2&lang=ja');
  await init.evaluate(()=>window.answer='ok');
  await init.fill('#token',token);await init.check('#consent');
  for(const attempt of [1,2]){
    await init.evaluate(()=>{window.signals=[]; window.commands=[]});
    await init.click('#install-activate');
    await init.getByText('Core2 に書き込みますか？',{exact:true}).waitFor();
    assert.ok(!await init.getByText('Erase device',{exact:true}).isVisible());
    assert.deepEqual(await init.evaluate(()=>window.signals),[]);
    if(attempt===1){
      await init.waitForFunction(()=>document.querySelector('ewt-install-dialog').shadowRoot.querySelector('ew-text-button')?.getBoundingClientRect().height>0);
      await init.waitForTimeout(350);
      await capture(init,'core2-confirm');
    }
    await init.getByText('書き込みを開始',{exact:true}).click();
    await init.getByText('Core2と通信できませんでした',{exact:true}).waitFor();
    await init.waitForFunction(()=>!window.usb.readable);
    const [signals,commands,opens,closes,transfers]=await init.evaluate(()=>[window.signals,window.commands,window.opens,window.closes,window.transfers]);
    assert.deepEqual(signals.slice(0,5),[[false,false],[true,true],[false,true],[true,false],[false,false]]);
    assert.equal(opens,attempt*2);assert.equal(closes,opens);assert.equal(transfers,0);
    if(attempt===1){
      assert.ok(signals.some(([d,r])=>d===null&&r===true));
      assert.ok(commands.length>1&&commands.every(c=>c===8));
      await capture(init,'core2-init-failure');
      const [saved]=await Promise.all([
        init.waitForEvent('download'),
        init.locator('ewt-install-dialog').getByText('ログを保存',{exact:true}).click()
      ]);
      const contents=await readFile(await saved.path(),'utf8');
      assert.match(contents,/failed_initialize/);assert.match(contents,/paired reset/);
      assert.ok(!contents.includes(token));
    }else assert.deepEqual(commands,[8,10]);
    await init.getByText('設定に戻る',{exact:true}).click();
    await init.waitForSelector('#install-activate:enabled');
    assert.ok(!await init.isVisible('#pair'));
  }
  await init.close();
  console.log('Core2: paired reset, fallback, masked error log, retry and ROM sync OK');
  await checkWindows(browser);
  await checkMaintenance(browser);
} finally {await browser.close()}
for (const engine of [chromium,webkit]) {
  const b=await engine.launch(engine===webkit?{executablePath:process.env.WK}:{channel:'chrome'});
  try{
    await screenHandoff(b,engine.name());
    for(const [width,lang] of [[320,'ja'],[390,'ja'],[412,'en'],[1024,'en']]){
      const p=await open(b,width,lang,'phone');
      await p.goto(site+'?board=bogus&lang='+lang);
      await p.waitForSelector('#choose [data-board=core2]');
      assert.match(await p.innerText('#choose h1'),lang==='ja'?/どれから、つくる/:/Which one/);
      assert.match(await p.innerText('#setupModels h2'),lang==='ja'?/Muse.*自分好み/:/Customize.*Muse/);
      await p.locator('.shelfScene img').evaluate(img=>img.decode());
      await p.waitForFunction(()=>[...document.querySelectorAll('.meter canvas')].every(c=>
        c.getContext('2d').getImageData(0,0,c.width,c.height).data.some((v,i)=>i%4!==3 && v>180)));
      assert.equal(await p.locator('.meter').count(),3);
      await p.locator('.meter').last().click();
      assert.match(await p.innerText('#meterPrompt'),lang==='ja'?/夕日.*ドット絵/:/pixel art sunset/);
      await capture(p,engine.name()+'-'+width+'-sunset');
      await p.click('#meterCopy');
      assert.equal(await p.evaluate(()=>window.copied), await p.innerText('#meterPrompt'));
      await p.click('#meterNext');
      assert.match(await p.innerText('#meterPrompt'),lang==='ja'?/30分/:/30 minutes/);
      await p.evaluate(()=>window.denied=true);
      await p.click('#meterCopy');
      assert.match(await p.innerText('#meterCopied'),lang==='ja'?/選択/:/Select/);
      await p.evaluate(()=>window.denied=false);
      await p.click('#meterPrev');
      assert.equal(await p.innerText('#meterCount'),'3 / 3');
      await p.click('#meterClose');
      assert.ok(!await p.isVisible('#meterDetail'));
      await p.locator('#exampleScreen').evaluate(img=>img.decode());
      assert.ok(await p.locator('#exampleScreen').evaluate(img=>img.src.includes('demo.'+document.documentElement.lang+'.gif')));
      const name=engine.name()+'-'+width;
      await capture(p,name+'-first');
      await p.click('.shelfHero .shelfStart');
      assert.equal(await p.evaluate(()=>document.activeElement.id),'setupModels');
      assert.deepEqual(await p.evaluate(()=>window.picks),[]);
      await p.click('[data-board=cores3]');await capture(p,name+'-share');
      assert.ok(!await p.isVisible('#token'));
      await p.click('#copyPC');
      assert.equal(await p.evaluate(()=>window.copied),site+'?board=cores3&lang='+lang);
      await p.evaluate(()=>window.denied=true);
      await p.click('#copyPC');assert.equal(await p.evaluate(()=>document.activeElement.id),'pcURL');
      await p.goto(site+'#pair');await p.waitForSelector('#pair');
      assert.ok(!await p.isVisible('#scan'));
      assert.ok(!await p.isVisible('#delivered'));
      await capture(p,name+'-pair');await p.click('.forward');
      await p.click('[data-step=ready]');
      assert.match(await p.innerText('#nextStep'),lang==='ja'?/車につながりました/:/Connected/);
      await p.locator('#progressScreen').evaluate(i=>i.decode());
      await capture(p,name+'-car');await p.click('#helpCar');await p.evaluate(()=>window.denied=true);
      await p.click('#ask');assert.ok(await p.isVisible('#manual'));
      await p.click('#seen');assert.ok(await p.isVisible('#done'));
      await p.reload();await p.waitForSelector('#car');
      assert.ok(!await p.isVisible('#done'));
      assert.deepEqual(await p.evaluate(()=>window.picks),[]);
      await p.close();
    }
    console.log(engine.name(),'No Web Serial: 4 layouts, handoff, manual copying, phone pairing, troubleshooting and resume OK');
  }finally{await b.close()}
}
assert.deepEqual(errors,[]);
assert.equal(requests.some(u=>u.includes('mgst_')),false);
console.log('No token in URLs; no external or write requests');
