// SPDX-License-Identifier: MIT
// Rebuild the link preview from the same art and dashboard the visitor sees.
// Run with Chrome, Playwright and Noto Sans CJK JP installed.
import {readFileSync,writeFileSync} from 'node:fs';
import {fileURLToPath} from 'node:url';
const {chromium}=await import(process.env.PLAYWRIGHT||'playwright');
const file=name=>fileURLToPath(new URL('../play/'+name,import.meta.url));
const browser=await chromium.launch({channel:'chrome'});
try {
  const p=await browser.newPage({locale:'ja-JP'});
  await p.setContent('<canvas width="1200" height="630"></canvas>');
  for(const name of ['data','design','road','dog','face','trip']) await p.addScriptTag({path:file(name+'.js')});
  const png=await p.evaluate(raw=>{
    Drive.init(raw);
    const c=document.querySelector('canvas'), ctx=c.getContext('2d');
    const t=0, meter=Design.parse(Design.firstRun);
    ctx.save(); ctx.scale(1.875,1.5); road(ctx,meter.scene,t); ctx.restore();
    const fade=ctx.createLinearGradient(0,0,830,0);
    fade.addColorStop(0,'#060f20');fade.addColorStop(.4,'#09162af7');
    fade.addColorStop(.66,'#0a162add');fade.addColorStop(.92,'#0a162a11');fade.addColorStop(1,'#0a162a00');
    ctx.fillStyle=fade;ctx.fillRect(0,0,1200,630);
    ctx.save();ctx.translate(899,365);ctx.scale(1.24,1.24);ctx.translate(-320,-270);
    device(ctx,meter,t,false);ctx.restore();
    function label(s,x,y,n,color,width) {
      ctx.fillStyle=color;ctx.font='bold '+n+'px "Noto Sans CJK JP", sans-serif';ctx.fillText(s,x,y,width);
    }
    ctx.lineWidth=4;ctx.lineCap='round';ctx.strokeStyle='#74caff';
    ctx.beginPath();ctx.arc(92,142,25,Math.PI,Math.PI*2);ctx.stroke();
    ctx.beginPath();ctx.moveTo(75,142);ctx.lineTo(109,142);ctx.stroke();
    ctx.fillStyle='#77e9e6';ctx.beginPath();ctx.moveTo(86,142);ctx.lineTo(109,119);ctx.lineTo(96,142);ctx.fill();
    label('ハナスメーター',136,146,32,'#f5f8ff',360);
    label('リーフの残量と温度を、',59,291,55,'#ffffff',580);
    label('ひと目で。',57,406,91,'#83cbff',552);
    label('日産リーフ ZE1  /  模擬走行',65,507,31,'#e0edff',524);
    return c.toDataURL();
  },JSON.parse(readFileSync(file('drives.json'))));
  writeFileSync(file('share.png'),Buffer.from(png.split(',')[1],'base64'));
} finally { await browser.close(); }
