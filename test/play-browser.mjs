// SPDX-License-Identifier: MIT
// PLAYWRIGHT=/path/to/playwright/index.mjs node test/play-browser.mjs [chrome|webkit|firefox]
// Set PLAY_LIVE to the deployed /play/ URL to test the same flows without local routing.
import assert from 'node:assert/strict';
import {readFileSync,existsSync,writeFileSync} from 'node:fs';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
const {chromium,webkit,firefox}=await import(process.env.PLAYWRIGHT||'playwright');
const folder=fileURLToPath(new URL('../play/',import.meta.url));
const base=process.env.PLAY_LIVE || 'https://example.github.io/hanasumeter/play/';
const installer=new URL('../',base).href;
const name=process.argv[2]||'chrome';
const browser=await ({chrome:chromium,webkit,firefox})[name].launch(
  name==='chrome'?{channel:'chrome'}:name==='webkit'&&process.env.WK?{executablePath:process.env.WK}:{});
const errors=[];
const pageFor=async(width,locale)=>{
  const p=await browser.newPage({locale,viewport:{width,height:844},isMobile:name!=='firefox'&&width<800,
    hasTouch:width<800,reducedMotion:'reduce',acceptDownloads:true});
  p.setDefaultTimeout(8500);
  p.on('pageerror',e=>errors.push(e.message));
  p.on('response',r=>{if(!r.ok() && r.status()!==304) errors.push(r.url()+' '+r.status());});
  if(!process.env.PLAY_LIVE) await p.route('**/*',async r=>{
    const url=r.request().url().split('?')[0];
    if(url===base+'drives.json' && width===320) await new Promise(resolve=>setTimeout(resolve,350));
    if(url.startsWith('blob:')) return r.continue();
    if(url===installer) return r.fulfill({contentType:'text/html',body:'<main id="choose"><button data-board="core2">Core2</button></main>'});
    if(!url.startsWith(base)) {errors.push('outgoing '+url);return r.abort();}
    const path=join(folder,url.slice(base.length)||'index.html');
    if(url===base+'engine/') return r.fulfill({path:join(folder,'..','community','public','play','index.html')});
    if(!path.startsWith(folder)||!existsSync(path)) {errors.push(path);return r.abort();}
    return r.fulfill({path});
  });
  return p;
};
function size(p){return p.evaluate(()=>document.documentElement.scrollWidth-innerWidth);}
const shot=async(p,id)=>{
  if(process.env.SHOTS) await p.screenshot({path:join(process.env.SHOTS,name+'-'+id+'.png'),fullPage:true,caret:'initial'});
};
async function tap(p,q) {await p.locator(q).click();}
async function getFile(p,q) {
  const [file]=await Promise.all([p.waitForEvent('download',{timeout:25000}),tap(p,q)]);
  const path=await file.path(); assert.ok(path,await file.failure());
  return readFileSync(path);
}
const live=async(p,extras='')=>{
  await p.goto(base+extras);
  await p.waitForSelector('#live strong');
  assert.equal(await size(p),0);
  assert.equal(await p.locator('#failure').isVisible(),false);
};
async function atInstaller(p,en){
  await p.waitForSelector('#choose [data-board=core2]');
  assert.equal(p.url().split('#')[0],installer+(en?'?lang=en':''));
}
try{
  for (const [width,locale] of [[320,'ja-JP'],[390,'ja-JP'],[412,'en-US'],[1280,'en-US']]) {
    const p=await pageFor(width,locale);
    await live(p);
    const en=locale.startsWith('en');
    assert.equal(await p.getAttribute('html','lang'),en?'en':'ja');
    assert.equal(await p.getAttribute('#sound','aria-pressed'),'false');
    assert.equal(await p.inputValue('#run'),'climb');
    assert.deepEqual(await p.locator('#live strong').allTextContents(),['72 %','34 °C','186 km','42 km/h']);
    assert.equal(await p.locator('[data-face=big]').getAttribute('aria-pressed'),'true');
    assert.equal(await p.isVisible('#leafIntro'),true);
    assert.equal(await p.inputValue('#main'),'charge');
    assert.equal(await p.inputValue('#left'),'temp');
    assert.equal(await p.inputValue('#right'),'range');
    await shot(p,'start-'+width);
    await p.locator('#time').fill('500');
    assert.match(await p.innerText('#live'),/40 °C/);
    assert.equal(await p.innerText('#alertText'),'');
    await tap(p,'#peak');
    assert.match(await p.innerText('#live'),/43 °C/);
    assert.match(await p.innerText('#alertText'),/40°C|40℃/);
    await shot(p,'hot-'+width);
    assert.ok((await p.getAttribute('#feedback','href')).endsWith('/issues/new?template=leaf.yml'));
    assert.equal(await p.getAttribute('#fit','href'),en?'../?lang=en':'../');
    assert.match(await p.innerText('#fitNote'),en?/default display/:/標準画面/);
    await tap(p,'#fit');
    await atInstaller(p,en);
    await p.goBack(); await p.waitForSelector('#live strong');
    await tap(p,'[data-kind=gas]');
    assert.equal(await p.isVisible('#leafIntro'),false);
    assert.ok(await p.isVisible('#otherIntro'));
    assert.ok((await p.getAttribute('#feedback','href')).endsWith('/issues/new?template=idea.yml'));
    await p.selectOption('#run','summer'); await tap(p,'#peak');
    assert.match(await p.innerText('#live'),/116 °C/);
    assert.notEqual(await p.innerText('#alertText'),'');
    await tap(p,'#layout');
    await p.locator('#meter').click({position:{x:140,y:26}});
    await p.selectOption('#pos','1');
    assert.equal(await p.inputValue('#signal'),'oil');
    await p.selectOption('#signal','outside'); await p.fill('#threshold','36');
    await p.selectOption('#tint','pink');
    await shot(p,'pick-'+width);
    await tap(p,'#use');
    const u=await p.getAttribute('#lab','href');
    assert.ok(u.includes('bar.outside.168.0.152.79.pink.36'),u);
    await tap(p,'#pin'); await tap(p,'#undo');
    assert.ok(!(await p.getAttribute('#lab','href')).includes('pink.36'));
    await p.reload();
    // The first tap during a slow reload must wait for the saved designs to be available.
    await tap(p,'#collection'); await tap(p,'#saved button:first-child');
    assert.equal(await p.getAttribute('#lab','href'),u);
    await tap(p,'#collection');await tap(p,'#saved button:last-child'); await tap(p,'#back');
    await p.selectOption('#run','noise');
    assert.equal(await p.getAttribute('#lab','href'),u.replace('run=summer','run=noise'));
    await p.selectOption('#run','summer');
    await tap(p,'[data-face=big]');await tap(p,'[data-tone=lilac]');
    await tap(p,'#controls summary'); await p.selectOption('#main','speed');await p.selectOption('#right','rpm');
    assert.ok((await p.getAttribute('#lab','href')).includes('big.speed.water.rpm.lilac'));
    await tap(p,'#toMuse');
    await tap(p,'[data-idea=noise]');
    await p.evaluate(()=>{
      Object.defineProperty(navigator,'clipboard',{configurable:true,value:{writeText:async t=>{window.promptCopy=t;}}});
    });
    await tap(p,'#copy');
    const prompt=await p.evaluate(()=>window.promptCopy);
    assert.ok(prompt.includes(base+'muse.txt')&&prompt.includes('run=noise')&&prompt.includes('lamp.noise.'));
    assert.equal(await size(p),0);
    await tap(p,'#load summary');
    await p.fill('#reply','https://example.org/?run=summer&ui=bad');
    await tap(p,'#apply'); assert.ok(await p.innerText('#error'));
    await p.fill('#reply',u); await tap(p,'#apply');
    assert.equal(await p.getAttribute('#lab','href'),u);
    await tap(p,'[data-tab=game]'); await tap(p,'#challenge');
    assert.ok(await p.isDisabled('#time')); assert.ok(await p.isDisabled('#peak'));
    await tap(p,'#challenge'); assert.ok(await p.innerText('#result'));
    await p.evaluate(()=>Object.defineProperty(navigator,'share',{configurable:true,value:undefined}));
    await tap(p,'#scoreShare');
    assert.match(await p.evaluate(()=>window.promptCopy),/#(Hanasumeter|ハナスメーター)\nhttps:.*game=1$/);
    await tap(p,'#nextGame'); assert.equal(await p.inputValue('#run'),'noise');
    await tap(p,'[data-tab=build]');await tap(p,'#peak');
    assert.match(await p.innerText('#live'),en?/Yes/:/あり/);
    await tap(p,'#sound'); await p.waitForFunction(()=>Motor.active);
    await tap(p,'#pause'); assert.equal(await p.evaluate(()=>Motor.active),false);
    await tap(p,'[data-kind=ev]');assert.equal(await p.inputValue('#run'),'climb');
    await p.selectOption('#run','charge');
    assert.equal(await p.isVisible('.scenes'),false);
    await tap(p,'#peak'); assert.match(await p.innerText('#live'),/66 %/);
    assert.equal(await size(p),0);
    if(width===390) {
      await tap(p,'[data-tab=muse]');
      await p.evaluate(()=>Object.defineProperty(navigator,'clipboard',{value:undefined}));
      await tap(p,'#copy'); assert.match(await p.inputValue('#content'),/muse\.txt/);await tap(p,'#close');
      await tap(p,'#lang');await p.waitForFunction(()=>document.documentElement.lang==='en');
      assert.equal(await p.inputValue('#run'),'charge');
      const file=await getFile(p,'#save');assert.equal(file.toString('ascii',1,4),'PNG');
      const movie=await getFile(p,'#movie');assert.equal(movie.toString('ascii',0,6),'GIF89a');
    }
    await p.close();
    console.log(name,width,locale,'edit, undo, favorites, Muse, challenge, sound, charge OK');
  }
  const p=await pageFor(390,'ja-JP');
  await live(p,'?run=coast');
  for(const query of ['?setup=1','?setup=1&lang=en','?lang=ja&setup=1&run=noise']){
    await p.goto(base+query,{waitUntil:'commit'});
    await atInstaller(p,query.includes('lang=en'));
    // A legacy link must replace its history entry, so Back returns to the drive.
    await p.goBack(); await p.waitForSelector('#live strong');
    assert.equal(await p.inputValue('#run'),'coast');
  }
  assert.equal(await p.inputValue('#main'),'speed');
  assert.equal(await p.locator('[data-face=dog]').getAttribute('aria-pressed'),'true');
  const guide=readFileSync(join(folder,'muse.txt'),'utf8');
  const examples=guide.match(/\?view=studio[\w.=&?~]+/g);
  assert.ok(examples.length>=6);
  let i=0;
  for(const q of examples) {
    const label='muse-'+i++;
    await p.goto(base+q); await p.waitForSelector('#png[href]');
    const obj=JSON.parse(await p.innerText('#readings'));
    assert.equal(obj.run,new URL(base+q).searchParams.get('run'));
    assert.equal(await p.getAttribute('#ride','href'),obj.url);
    assert.equal(await size(p),0);
    await p.waitForSelector('#gif[href]',{timeout:30000});
    const png=await getFile(p,'#png');
    assert.equal(png.readUInt32BE(16),960);
    assert.equal((await getFile(p,'#program')).includes('function draw()'),true);
    const gif=await getFile(p,'#gif');
    assert.equal(gif.toString('ascii',0,6),'GIF89a');
    assert.equal(gif[gif.length-1],59);
    if(process.env.SHOTS) for(const [end,data] of [['.gif',gif],['.png',png]])
      writeFileSync(join(process.env.SHOTS,name+'-'+label+end),data);
    await live(p,obj.url.slice(base.length));
    assert.equal((await p.getAttribute('#lab','href')).split('&view=')[0],obj.url);
    console.log(name,label,obj.run,obj.fields,gif.length);
  }
  await p.goto(base+'?run=summer&view=studio');
  await p.waitForSelector('#png[href]');
  await tap(p,'#custom summary');
  for(const example of ['blank','starter','free']) {
    if(example==='free') await p.fill('#sketch',`function draw(){
      ctx.fillStyle='#263345';ctx.fillRect(0,0,320,240);
      ctx.fillStyle='#ffe4aa';ctx.font='32px sans-serif';
      ctx.fillText('Oil '+car.oil+' C / '+data.sample.speed,12,100);
    }`);
    else await tap(p,'#'+example);
    assert.equal(await p.isVisible('#screenPNG'),false);
    await tap(p,'#runJS');
    await p.waitForSelector('#shotJS:enabled',{timeout:12000});
    assert.equal(await p.locator('#player iframe').getAttribute('sandbox'),'allow-scripts');
    await tap(p,'#shotJS');
    await p.waitForSelector('#screenPNG[href]');
    const picture=await getFile(p,'#screenPNG');
    assert.equal(picture.readUInt32BE(16),640);
    assert.ok(picture.length>1200);
    await tap(p,'#stopJS'); assert.equal(await p.locator('#player iframe').count(),0);
  }
  await p.fill('#sketch','function draw( {');
  await tap(p,'#runJS');
  await p.waitForSelector('#player iframe',{state:'detached',timeout:11000});
  assert.ok(await p.innerText('#log'));
  assert.equal(await p.isDisabled('#shotJS'),true);
  console.log(name,'sandbox, 3 captures, stop, syntax error OK');
  await p.goto(base+'?run=noise&view=studio&ui=num.noise.280.200.110.80.white');
  await p.waitForSelector('#status:not(:empty)');
  assert.match(await p.innerText('#status'),/Invalid/);
  assert.equal(await p.getAttribute('#png','href'),null);
  await p.close();
  assert.deepEqual(errors,[]);
} finally { await browser.close(); }
