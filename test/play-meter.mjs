// SPDX-License-Identifier: MIT
// Build components/canvas/sim/build.sh first. Then node --test test/play-meter.mjs
// Set HANASIM for another simulator or METER_SHOTS to keep the 320x240 pictures.
import { test, after } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { homedir, tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { runInNewContext } from 'node:vm';

const root = fileURLToPath(new URL('../',import.meta.url));
const sim = process.env.HANASIM || join(homedir(),'.cache/hanasumeter/sim/hanasim');
const fonts = process.env.HANASIM_FONTS || join(root,'components/canvas/fonts/fonts.bin');
const out = mkdtempSync(join(tmpdir(),'hana-meter-'));
after(()=>rmSync(out,{recursive:true,force:true}));
const shots = process.env.METER_SHOTS ? resolve(process.env.METER_SHOTS) : out;
mkdirSync(shots,{recursive:true});

const source = file => readFileSync(join(root,'play',file),'utf8');
const dog = existsSync(join(root,'play/dog.js'));
const scripts = ['data.js','design.js',...(dog?['dog.js']:[]),'face.js','studio.js'];
const { Drive, Design, deviceProgram } = runInNewContext(
  scripts.map(source).join('\n') + '\nDrive.init(raw); ({Drive, Design, deviceProgram});',
  {raw:JSON.parse(source('drives.json'))}
);

// Independent from Design.fields. The device exposes roles, not the names of OBD signals.
// Gear numbers and noise events exist only in the animations.
const roles = {charge:'dash',temp:'temp',range:'range',power:'power',speed:'speed',
  outside:'outside',rpm:'rpm',oil:'oil',fuel:'fuel',water:'coolant',gear:null,noise:null};
const carFile = d => join(root,'components/hana/cars',
  Drive.info(d.run).kind === 'gas' ? 'standard-obd.car.tsv' : 'nissan-leaf-ze1.car.tsv');

function run(d, js, options=[]) {
  const file = join(out,'screen.js');
  writeFileSync(file,js);
  const r=spawnSync(sim,['--fonts',fonts,'--car',carFile(d),...options,file],{encoding:'utf8',timeout:15000});
  assert.ifError(r.error);
  assert.equal(r.status,0,r.stderr+'\n'+r.stdout);
  const report=JSON.parse(r.stdout);
  assert.equal(report.ok,true,report.error);
  assert.ok(report.shapes>0,'nothing was painted');
  assert.deepEqual(report.actions_in_the_trial,[],'a display must not trigger gadget commands');
  return report;
}

// The simulator renders real pixels. Observe text in a separate run so we can distinguish
// a missing reading (“--”) from a zero without OCR or font-dependent image snapshots.
const textProbe = `
const print = ctx.fillText.bind(ctx);
ctx.fillText = function(s,...args) { console.log('text=' + s); print(s,...args); };
`;
function picture(name, d, withValues, scene='driving', en=false, probe='') {
  const png=join(shots,name+'.png');
  const r=run(d,textProbe + probe + deviceProgram(d,en),[
    '--taste',en?'en':'ja','--scene',scene,'--seconds','0.05','--with',JSON.stringify(withValues),'--picture',png
  ]);
  const file=readFileSync(png);
  assert.equal(file.toString('ascii',1,4),'PNG');
  assert.deepEqual([file.readUInt32BE(16),file.readUInt32BE(20)],[320,240]);
  const text=r.console.filter(s=>s.startsWith('text=')).map(s=>s.slice(5).trim());
  assert.doesNotMatch(text.join(' '),/NaN|undefined|Infinity|null/);
  return {text, log:r.console};
}

const cases=Drive.ids.map(id=>[id,Design.parse(id)]);
cases.push(['free-ev',Design.parse('climb',null,Design.suggestion.ev)],
           ['free-gas',Design.parse('summer',null,Design.suggestion.gas)]);
if(dog) cases.push(['dog',Design.parse('coast','dog.charge.temp.range.white.0.coast')]);

for(const [name,d] of cases) test(name+' exports a working display in hanasim',()=>{
  assert.ok(d,'invalid design: '+name);
  // Unmodified browser export, across every standard situation of the gadget.
  const report=run(d,deviceProgram(d,false));
  for(const key of Design.shown(d)) {
    if (roles[key]) assert.ok(report.uses.includes(roles[key]),'no reading for '+key);
    else assert.ok(!report.uses.includes(key),'read a simulated event from the car');
  }
  const values=Drive.at(d.run,Drive.info(d.run).peak), inputs={};
  for(const [key,v] of Object.entries(values)) if (roles[key]) inputs[roles[key]]=v;
  if (d.run==='charge') inputs.power=-Math.abs(inputs.power);
  const {text}=picture(name,d,inputs,d.run==='charge'?'quick':'driving');
  if (Design.shown(d).some(key=>!roles[key])) assert.ok(text.includes('--'),text.join(' '));
  if (d.tiles.length) for(const {field} of d.tiles) {
    const value=roles[field] ? values[field] : '--';
    assert.ok(text.some(s=>s.split(' ')[0]===String(value)),field+' missing from '+text.join(' '));
  }
  const missing=picture(name+'-empty',d,{},'none').text;
  assert.ok(missing.some(s=>s.startsWith('--')),'waiting for data should not show fake values');
});

test('A mock gear or noise flag never becomes an actual reading',()=>{
  for(const key of ['gear','noise']) {
    const d=Design.parse('noise','big.'+key+'.speed.oil.white.0.night');
    const {text}=picture('missing-'+key,d,{speed:42,oil:89,gear:'D'});
    assert.ok(text.includes('--'));
    assert.ok(text.includes('42 km/h'));
    assert.ok(text.includes('89 °C'));
  }
});

test('Unsupported fields stay blank even when the other fields have valid values',()=>{
  const d=Design.parse('summer','dial.fuel.water.outside.orange.0.pass');
  const {text}=picture('no-coolant',d,{fuel:68,outside:0,has:{coolant:false}},'driving',true);
  assert.ok(text.includes('68') && text.includes('-- °C') && text.includes('0 °C'),text.join(' '));
  const missing=picture('no-fuel',d,{has:{fuel:false},coolant:93,outside:19}).text;
  assert.ok(missing.includes('--') && missing.includes('93 °C') && missing.includes('19 °C'));
});

test('Charging power keeps its sign, but the bar shows the magnitude',()=>{
  const d=Design.parse('charge','big.power.temp.range.white.0.park');
  const probe=`
    const rect=ctx.fillRect.bind(ctx);
    ctx.fillRect=function(x,y,w,h){ if(w<10) console.log('bar='+ctx.fillStyle); rect(x,y,w,h); };
  `;
  const sample=power=>picture('power-'+power,d,{power},'quick',false,probe);
  const colors=p=>p.log.filter(s=>s.startsWith('bar='));
  const charge=sample(-34), motor=sample(34), idle=sample(0);
  assert.ok(charge.text.includes('-34') && motor.text.includes('34'));
  assert.notDeepEqual(colors(motor),colors(idle));
  assert.deepEqual(colors(charge),colors(motor));
});

test('Leaf shows charge, temperature and range together, including during an alert',()=>{
  const d=Design.parse(Design.firstRun);
  assert.equal(d.run,'climb');
  assert.deepEqual([...Design.shown(d)],['charge','temp','range']);
  const probe=`
    const fill=ctx.fillRect.bind(ctx);
    ctx.fillRect=function(x,y,w,h){ if(w===160 && h===71) console.log('temperature highlight'); fill(x,y,w,h); };
  `;
  for(const temp of [34,40,41,43]) {
    const {text,log}=picture('leaf-'+temp,d,{dash:72,temp,range:186},'driving',false,probe);
    assert.ok(text.includes('72') && text.includes(temp+' °C') && text.includes('186 km'),text.join(' '));
    assert.equal(log.includes('temperature highlight'),temp>40);
  }
});
