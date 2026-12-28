// SPDX-License-Identifier: MIT
// A parked Leaf, one screen and three edits. The four resting states are
// rendered by hanasim. Only the conversation and transitions are staged.
import { execFileSync } from 'node:child_process';
import { mkdirSync, readFileSync, writeFileSync, statSync } from 'node:fs';
import { join } from 'node:path';

const lines = {
  ja: [
    ['電池の残量を', 'もっと大きくして', 'はい、大きく', 'しますね。'],
    ['その下に', '電池温度も出して', '追加しました。', '今は34℃です。'],
    ['残量の数字だけ', 'オレンジにして', '数字だけ', '変えました。'],
  ],
  en: [
    ['Make the battery', 'percentage bigger.', 'Sure, I’ll make', 'it bigger.'],
    ['Add the battery', 'temp below it.', 'There it is,', 'below the bar.'],
    ['Just the digits', 'in orange, please.', 'Only the digits', 'are orange now.'],
  ],
};
const done = { ja: ['表示を大きく', 'しました。'], en: ['There you go.', 'How’s that?'] };
export const dialogue = JSON.stringify({ lines, done }) + 'あなたMuseYou';

function animate({ lang, script, done, font }) {
  const W = 760, H = 420, S = 1.6, X = 337.5, Y = 37.5;
  const canvas = () => new OffscreenCanvas(W * S, H * S);
  const bed = canvas(), frame = canvas(), bg = bed.getContext('2d'), c = frame.getContext('2d');
  bg.scale(S,S);
  function rect(ctx, x, y, w, h, r, fill) {
    ctx.fillStyle = fill; ctx.beginPath(); ctx.roundRect(x,y,w,h,r); ctx.fill();
  }
  const gradient = (x,y,a,b,colors) => {
    const g = bg.createLinearGradient(x,y,a,b);
    colors.forEach((color,i) => g.addColorStop(i/(colors.length-1), color)); return g;
  };
  // The same dark dashboard for both GitHub themes. Brushed edge and inset glass.
  const sky = bg.createRadialGradient(555,216,20,504,132,540);
  sky.addColorStop(0,'#2d4d73'); sky.addColorStop(.56,'#152944'); sky.addColorStop(1,'#0b1424');
  rect(bg,0,0,W,H,0,sky);
  bg.save();
  bg.beginPath(); bg.moveTo(0,375); bg.bezierCurveTo(212,336,549,342,760,345);
  bg.lineTo(W,H); bg.lineTo(0,H); bg.closePath();
  bg.fillStyle = gradient(0,345,0,428,['#41536a','#212f44','#0e1829']); bg.fill();
  bg.clip(); bg.beginPath(); bg.moveTo(0,389); bg.bezierCurveTo(212,350,549,356,760,359);
  bg.strokeStyle = '#617189'; bg.lineWidth = 1.4; bg.setLineDash([7,5]); bg.stroke(); bg.restore();
  bg.save(); bg.shadowColor='#010710'; bg.shadowBlur=30; bg.shadowOffsetY=13;
  rect(bg,321,21,434,372,25,'#050a12'); bg.restore();
  rect(bg,320,18,435,376,25,gradient(332,18,396,394,['#b5cbe3','#5e7690','#1d2634','#37404d','#070c16']));
  rect(bg,321,19,433,372,24,gradient(321,21,751,387,['#445468','#101720','#070a0e','#182230']));
  rect(bg,323,21,429,367,22,gradient(351,10,600,350,['#212c38','#0b1017','#090e14']));
  rect(bg,X-2,Y-2,404,304,6,'#050708');
  for (const px of [419,537.5,656]) {
    bg.beginPath(); bg.arc(px,362,5.4,0,2*Math.PI); bg.strokeStyle='#986050'; bg.lineWidth=1.6; bg.stroke();
  }
  const unit = v => Math.min(1,Math.max(0,v));
  const ease = v => (v=unit(v), v*v*(3-2*v));
  const out = v => 1 - (1-unit(v))**3;
  function label(text,x,y,size,color,span) {
    c.fillStyle=color; c.textAlign='left'; c.textBaseline='middle';
    c.font='700 '+size+'px "' + font + '"';
    const width=c.measureText(text).width;
    if(width>span) c.font='700 '+Math.floor(size*span/width)+'px "'+font+'"';
    c.fillText(text,x,y);
  }
  function message(muse,words,alpha,rise,typing,time) {
    if(alpha<=0) return;
    const x=muse?40:16, y=muse?196:31, w=muse?264:280, h=137;
    const fill=muse?'#235cdb':'#e1f6f3', ink=muse?'#ffffff':'#102631';
    c.save(); c.translate(0,rise); c.globalAlpha=alpha;
    rect(c,x,y,w,h,22,fill);
    c.beginPath();
    if(muse) {
      c.moveTo(x+w-56,y+h-2); c.quadraticCurveTo(x+w-41,y+h+14,x+w-12,y+h+16);
      c.quadraticCurveTo(x+w-25,y+h+6,x+w-24,y+h-9);
    } else {
      c.moveTo(x+56,y+h-2); c.quadraticCurveTo(x+41,y+h+14,x+12,y+h+16);
      c.quadraticCurveTo(x+25,y+h+6,x+24,y+h-9);
    }
    c.closePath(); c.fillStyle=fill; c.fill();
    const title=muse?'#dceaff':'#216362';
    if(muse) {
      c.save(); c.translate(x+31,y+26); c.fillStyle=title;
      c.beginPath(); c.moveTo(-11,0);
      for(let i=0;i<4;i++) { c.quadraticCurveTo(-2,-2,0,-11); c.rotate(Math.PI/2); }
      c.fill(); c.restore();
    } else {
      [7,14,21,13,7].forEach((v,i)=>{
        const h=v*(1+.22*Math.sin(14*time-1.6*i)*unit((1.1-time)*3));
        rect(c,x+19+i*5,y+26-h/2,3,h,1.5,title);
      });
    }
    label(muse?'Muse':lang==='ja'?'あなた':'You',x+50,y+26,19,title,120);
    if(typing) {
      for(let j=0;j<3;j++) {
        c.fillStyle=ink; c.beginPath();
        c.arc(x+32+j*24,y+86-8*Math.max(0,Math.sin(time*13-j*1.3)),5,0,7); c.fill();
      }
    } else {
      const sz=lang==='ja'?29:27;
      label(words[0],x+19,y+66,sz,ink,w-36);
      label(words[1],x+19,y+104,sz,ink,w-36);
    }
    c.restore();
  }
  // Each screen pixel maps to exactly 2x2 GIF pixels.
  function meter(step,t) {
    const imgs=SCREEN.meter, u=ease((t-(step===0?2.32:1.85))/.53);
    c.save(); c.translate(X,Y); c.scale(1.25,1.25);
    c.beginPath(); c.roundRect(0,0,320,240,3); c.clip(); c.fillStyle='#000'; c.fillRect(0,0,320,240);
    const draw=(i,opacity=1)=>{c.globalAlpha=opacity; c.drawImage(imgs[i],0,0); c.globalAlpha=1;};
    if(u===1) draw(step+1);
    else if(step===0) {
      draw(0,1-ease(u*1.8));
      // Double tap, then pick out the same value as it moves out of the top corner.
      for(const tap of [.13,.42]) {
        const z=(t-tap)/.4; if(z<=0||z>=1) continue;
        c.globalAlpha=1-z; c.strokeStyle='#a3fff3'; c.lineWidth=2;
        c.beginPath(); c.arc(161,208,5+z*32,0,7); c.stroke(); c.globalAlpha=1;
      }
      if(t>1.1&&u===0) {
        c.globalAlpha=ease((t-1.1)/.26);
        c.strokeStyle='#67efcd'; c.lineWidth=1.8; c.beginPath(); c.roundRect(226,7,87,35,8); c.stroke(); c.globalAlpha=1;
      }
      if(u>0) {
        c.save(); c.globalCompositeOperation='screen'; c.globalAlpha=ease(u*3); c.translate(284-124*u,25+95*u);
        const k=.15+.85*u; c.scale(k,k); c.drawImage(imgs[1],0,58,320,124,-160,-62,320,124); c.restore();
        c.globalAlpha=ease((u-.5)*2);
        c.drawImage(imgs[1],0,0,320,58,0,0,320,58);
        c.drawImage(imgs[1],0,182,320,58,0,182,320,58);
      }
    } else if(step===1) {
      c.drawImage(imgs[1],0,-Math.round(17*u));
      c.globalAlpha=u;
      c.drawImage(imgs[2],0,187,320,53,0,187+Math.round(32*(1-u)),320,53);
    } else {
      draw(2);
      if(u>0) {
        c.beginPath(); c.rect(0,0,Math.round(44+210*u),240); c.clip(); draw(3);
      }
    }
    c.restore();
  }
  globalThis.paintChat = frameNo => {
    const tick=frameNo/20;
    const step=tick<4.9?0:tick<9.5?1:2, t=tick-[0,4.9,9.5][step], end=[4.9,4.6,5.1][step];
    const line=script[step], v=1-ease((t-end+(step===2 ? .55 : .25))/.25), enter=step?out(t/.28):1;
    c.setTransform(1,0,0,1,0,0); c.drawImage(bed,0,0); c.scale(S,S); c.imageSmoothingEnabled=false;
    meter(step,t);
    message(false,line,enter*v,16*(1-enter)-8*(1-v),false,t);
    const pop=out((t-.81)/.27), speaking=step===0?1.32:2.25;
    const reply=step===0 && t>=2.9 ? done : line.slice(2);
    message(true,reply,pop*v,16*(1-pop)-8*(1-v),t<speaking,t);
    if(step===2 && t>end-.40) {
      // Dip the display to black so the speed and charge never overlap on reset.
      const reset=(t-end+.4)/.35;
      c.globalAlpha=ease(2*reset); c.fillStyle='#05080e'; c.fillRect(X,Y,400,300);
      c.globalAlpha=ease(2*reset-1); c.drawImage(SCREEN.meter[0],X,Y,400,300); c.globalAlpha=1;
      const next=out((t-end+.29)/.24);
      message(false,script[0],next,16*(1-next),false,0);
    }
    return png(frame);
  };
}

export async function conversation(page, lang, { sim, root, dir, save }) {
  const frames = join(process.env.FRAMES || dir, 'chat-'+lang);
  mkdirSync(frames, { recursive: true });
  const states = [undefined, { digitColor:'white', showTemperature:false }, { digitColor:'white' }, {}];
  const shots = states.map((data,i) => {
    const program=join(root,'docs/examples',i?'charge.js':'pulse.js');
    const name=join(dir,'screen-'+lang+i+'.png');
    const values={ time:'2026-12-28T09:38', dash:72, temp:34, gear:'P', speed:0, data };
    const result=JSON.parse(execFileSync(sim,['--fonts',join(root,'components/canvas/fonts/fonts.bin'),
      '--taste',lang,'--scene','parked','--with',JSON.stringify(values),'--seconds','0.05','--picture',name,program]));
    if(!result.ok) throw new Error(result.error);
    return readFileSync(name).toString('base64');
  });
  await page.evaluate(a => load('meter',a),shots);
  await page.evaluate(animate,{script:lines[lang],done:done[lang],lang,font:'Zen Maru Gothic'});
  const count=292; // 14.6 seconds at 20 fps, including the loop back to the parked screen.
  for(let f=0;f<count;f++) {
    const b=await page.evaluate(i=>paintChat(i),f);
    writeFileSync(join(frames,String(f).padStart(4,'0')+'.png'),Buffer.from(b,'base64'));
    if(f===264) await save('demo.'+lang+'.png',b);
  }
  const file=join(root,'docs','demo.'+lang+'.gif');
  execFileSync('ffmpeg',['-loglevel','error','-y','-framerate','20','-i',join(frames,'%04d.png'),
    '-filter_complex','split[a][b];[a]palettegen=stats_mode=full[p];[b][p]paletteuse=dither=none:diff_mode=rectangle',
    '-frames:v',String(count),'-loop','0','-gifflags','+offsetting+transdiff',file]);
  if(statSync(file).size>4000000) throw new Error('GIF exceeds the README size budget');
  console.log(file,statSync(file).size);
}
