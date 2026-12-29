// SPDX-License-Identifier: MIT
// Run with PLAYWRIGHT=/path/to/playwright/index.mjs SITE_DIR=/built/site node test/install-browser.mjs.
// Set INSTALL_LIVE to a Pages root to check production instead. All USB I/O is virtual.
import assert from 'node:assert/strict';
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
    if(mode==='missing'&&path.endsWith('cores3/manifest.json'))return r.fulfill({status:404,body:'{}'});
    if(process.env.INSTALL_LIVE)return r.continue();
    return r.fulfill({path:join(process.env.SITE_DIR,path)});
  });
  // Never use a real port, even for the installer button or on a live check.
  await p.addInitScript(({mode})=>{
    window.picks=[]; window.transfers=0;
    const serial=new EventTarget();
    Object.defineProperty(navigator,'serial',{value:mode==='phone'?undefined:serial,configurable:true});
    serial.requestPort=async (opts)=>{
      window.picks.push(opts.filters);
      if(!window.answer)throw new DOMException('Cancelled','NotFoundError');
      let input;
      return {
        getInfo(){return {usbVendorId:0x303a,usbProductId:0x1001}},
        setSignals:async()=>{},
        async open(){
          this.readable=new ReadableStream({start(ctrl){input=ctrl}});
          this.writable=new WritableStream({write(chunk){
            const line=new TextDecoder().decode(chunk);
            if(line.includes('>sdk_token=')){
              window.transfers++;
              input.enqueue(new TextEncoder().encode('@sdk_token '+window.answer+'\n'));
            }
            if(line.includes('>version'))input.enqueue(new TextEncoder().encode('@version 0.6.0\n'));
          }});
        },
        async close(){this.readable=null;this.writable=null}
      };
    };
    Object.defineProperty(navigator,'clipboard',{configurable:true,value:{writeText:async t=>{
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
  await capture(p,'pc-first');
  await p.emulateMedia({reducedMotion:'reduce'});
  await loaded('demo.ja.png');
  await p.click('[data-lang=en]');
  await loaded('demo.en.png');
  assert.match(await example.getAttribute('alt'), /temperature/);
  await p.click('#toggleExample'); await loaded('demo.en.gif');
  await p.click('[data-lang=ja]'); await loaded('demo.ja.gif');
  assert.deepEqual(await p.evaluate(()=>window.picks),[]);
  await p.click('[data-board=core2]');
  await p.waitForSelector('#token');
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
  await p.waitForFunction(()=>document.getElementById('token-status').textContent.includes('0.6.0'));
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
    assert.ok(await p.locator('#scan img').evaluate(img=>img.naturalWidth>100));
  }
  await capture(p,'pc-pair');
  await p.click('.forward');await p.click('#helpCar');await p.click('#ask');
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
} finally {await browser.close()}
for (const engine of [chromium,webkit]) {
  const b=await engine.launch(engine===webkit?{executablePath:process.env.WK}:{channel:'chrome'});
  try{
    for(const [width,lang] of [[320,'ja'],[390,'ja'],[412,'en'],[1024,'en']]){
      const p=await open(b,width,lang,'phone');
      await p.goto(site+'?board=bogus&lang='+lang);
      await p.waitForSelector('#choose [data-board=core2]');
      assert.match(await p.innerText('#choose h1'),lang==='ja'?/Muse.*自分好み/:/Customize.*Muse/);
      await p.locator('#exampleScreen').evaluate(img=>img.decode());
      assert.ok(await p.locator('#exampleScreen').evaluate(img=>img.src.includes('demo.'+document.documentElement.lang+'.gif')));
      const name=engine.name()+'-'+width;
      await capture(p,name+'-first');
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
