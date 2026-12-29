// SPDX-License-Identifier: MIT
// These identifiers form the portable link format. No HTML or executable text.
const Design = (() => {
  const colors = {
    white: ['f4f8ff','白'], sky: ['69d7ff','水色'], mint: ['70f3c2','ミント'],
    orange: ['ff973e','オレンジ'], pink: ['ff82b9','ピンク'], lilac: ['be9bff','紫']
  };
  // Japanese, English, unit, end of the scale, reading on the device (when present).
  const fields = {
    charge: ['電池残量','Charge','%',100,'dash'], temp: ['電池温度','Battery temp','°C',60,'temp'],
    range: ['走行可能距離','Range','km',300,'range'], speed: ['車速','Speed','km/h',140,'speed'],
    power: ['出力','Power','kW',100,'power'], rpm: ['回転数','Engine speed','rpm',8000,'rpm'],
    fuel: ['燃料残量','Fuel','%',100,'fuel'], water: ['水温','Coolant','°C',120,'coolant'],
    oil: ['油温','Oil temp','°C',150,'oil'], outside: ['外気温','Outside','°C',50,'outside'],
    gear: ['ギア','Gear','',6,null], noise: ['異音','Noise','',1,null], off: ['非表示','Hide','',1,null]
  };
  const firstRun = 'climb';
  // The demo uses integer readings. "Above 40°C" first matches at 41.
  const defaults = {
    coast: 'dog.speed.charge.temp.white.0.coast',
    climb: 'big.charge.temp.range.sky.41.pass',
    charge: 'dial.charge.power.temp.mint.0.park',
    sprint: 'retro.rpm.speed.gear.mint.0.night',
    summer: 'dial.oil.water.outside.orange.110.pass',
    noise: 'dog.speed.rpm.noise.sky.0.night'
  };
  const suggestion = {
    gas:'arc.speed.0.0.168.158.sky~bar.oil.168.0.152.79.orange.110~num.water.168.79.152.79.white~bar.rpm.0.158.206.82.mint~num.gear.206.158.114.82.lilac',
    ev:'arc.charge.0.0.180.160.mint~num.temp.180.0.140.85.orange.40~num.outside.180.85.140.75.white~bar.speed.0.160.180.80.sky~num.range.180.160.140.80.white'
  };
  const gas = run => Drive.info(run).kind === 'gas';
  const encode = d => [d.style,d.main,d.left,d.right,d.tone,d.limit,d.scene].join('.');
  const url = d => {
    const u=new URL('./',location.href);
    u.searchParams.set('run',d.run); u.searchParams.set('m',encode(d));
    if (d.ui) u.searchParams.set('ui',d.ui);
    return u.href.replaceAll('%7E','~');
  };
  function layout(run, ui) {
    if (!ui) return [];
    const parts = ui.split('~'), placed=[];
    if (parts.length>9 || ui.length>540) return null;
    for (const part of parts) {
      const [type,field,x,y,w,h,tone,trigger,...extra] = part.split('.');
      if (extra.length || !['num','bar','arc','lamp'].includes(type) ||
          !Drive.info(run).fields.includes(field) || !Object.hasOwn(colors,tone) ||
          ![x,y,w,h].every(v=>/^\d{1,3}$/.test(v)) ||
          (trigger!==undefined && !/^-?\d{1,4}$/.test(trigger))) return null;
      const a={type,field,tone,x:+x,y:+y,w:+w,h:+h,color:colors[tone][0],trigger:trigger===undefined?null:+trigger};
      if(a.w<54 || a.h<40 || type==='arc' && a.h<80 || a.x+a.w>320 || a.y+a.h>240 ||
         placed.some(b=>a.x<b.x+b.w && b.x<a.x+a.w && a.y<b.y+b.h && b.y<a.y+a.h)) return null;
      placed.push(a);
    }
    return placed;
  }
  function parse(run, text, ui='') {
    if (!Drive.ids.includes(run)) return null;
    if (text==null) text=defaults[run];
    if (typeof text!=='string' || text.length>100) return null;
    const [style,main,left,right,tone,limit,scene,...extra]=text.trim().toLowerCase().split('.');
    if(extra.length || !['dial','big','retro','dog'].includes(style) || main==='off' ||
       ![main,left,right].every(k=>k==='off'||Drive.info(run).fields.includes(k)) ||
       !Object.hasOwn(colors,tone) || !/^(0|[1-9]\d{0,2})$/.test(limit) ||
       !['coast','night','pass','park'].includes(scene) || (scene==='park')!==(run==='charge')) return null;
    const tiles=layout(run,ui);
    if(!tiles) return null;
    const watch=gas(run)?'oil':'temp';
    const batteryPanel=style==='big' && !ui && main==='charge' && left==='temp' && right==='range';
    return {run,style,main,left,right,tone,color:colors[tone][0],watch,limit:+limit,scene,ui,tiles,batteryPanel};
  }
  // Keep a custom face for comparison on another run. Unchanged presets
  // switch to the new route's own demonstration. EV and petrol signals differ.
  function reroute(d,run) {
    if(!d || gas(d.run)!==gas(run) || !d.ui && encode(d)===defaults[d.run]) return parse(run);
    const scene=run==='charge'?'park':d.scene==='park'?defaults[run].split('.').at(-1):d.scene;
    return parse(run,encode({...d,scene}),d.ui);
  }
  const from = p => parse(p.get('run')??firstRun,p.get('m'),p.get('ui')??'');
  const shown = d => d.tiles.length ? d.tiles.map(a=>a.field) : [d.main,d.left,d.right].filter(k=>k!=='off');
  return {colors,fields,firstRun,defaults,suggestion,gas,encode,url,parse,from,shown,reroute};
})();
