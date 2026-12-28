// SPDX-License-Identifier: MIT
// Reads a car file (format 1): the table that tells the gadget which questions a car answers and what the answers mean. Used by the server, which
// refuses what is not allowed, and by the pages, which show it. The gadget (hana_pack.c), hanadata.py and this file take and refuse the same ones: test/test_carfile.py runs
// test/carfiles/ through all three. The one difference: a draft without "role speed" is for finding out, so only the gallery refuses it.
//
//   # car file 1
//   car    id  words  electric|plugin|hybrid|petrol|diesel|other     (the last may be left out)
//   bus    11|29  500                                       length of the addresses, kbit/s (may be left out: 11, 500)
//   ecu    name  address  answer address  free|parked|never  gap  lists  words
//   num    address  2101/1 2102/5 ...                        requests, each with its shortest pause in seconds
//   sig    name  address  request  byte  type  factor  offset  unit  count  step  none  typical  sure  meaning  meaning in Japanese
//   role   speed  name                                       which name is the car's speed, gear, charge ...
//   codes  address  answer address  words                    computers asked for trouble codes
//   const  mass  1580
// Columns are separated by tabs. sure: 2 checked on a car, 1 a source says so and it fits, 0 a guess.

// The answer of a chat, copied whole: some sentences, the file in its fence (```), some more. Or what one gets by marking its box: the name of the language and its button, then the file.
// cut: how many lines stood before the file. Line by line, so that it takes no longer for a text made to be difficult
const BOX = /^(?:java ?script|js|tsv|(?:plain)? ?text|copy(?: code)?|コードをコピー|コピー)$/i;
export const fromChat = text => {
  const l = String(text ?? '').split('\n'), edge = x => /^(?:```|~~~)/.test(x.trim()); for (let a = 0; a < l.length; a++) if (edge(l[a])) { let b = a + 1; while (b < l.length && !/^(?:```|~~~)$/.test(l[b].trim())) b++; const code = l.slice(a + 1, b).join('\n'); if (/\bctx\b|getContext|\t/.test(code)) return { code: code + '\n', cut: a + 1 }; a = b; }
  let cut = 0; for (let i = 0; i < Math.min(6, l.length) && (!l[i].trim() || BOX.test(l[i].trim())); i++) if (l[i].trim()) cut = i + 1; return { code: l.slice(cut).join('\n'), cut };
};

export const ROLES = ['soc', 'hx', 'ahr', 'amps', 'volts', 'gear', 'speed', 'temp1', 'temp2', 'temp3', 'temp4', 'cells', 'v12', 'a12', 'odo', 'range', 'dash', 'soh', 'quickCharges', 'normalCharges', 'plug', 'chargeKind', 'chargeKw', 'aux', 'ac', 'heater', 'outside', 'torque', 'rpm', 'on', 'brake', 'wheelLeft', 'wheelRight', 'coolant', 'oil', 'fuel'];
// what every screen has in every car, also in one that answers nothing
export const ALWAYS = ['state', 'driving', 'charging', 'live', 'demo', 'age', 'refresh'];
const MAX = { bytes: 96 * 1024, ecus: 48, sigs: 700, codes: 48, nums: 640 };
const KINDS = ['electric', 'plugin', 'hybrid', 'petrol', 'diesel', 'other'];
const READ = /^(01[0-9A-F]{2}|21[0-9A-F]{2}|22[0-9A-F]{4})$/;
const closed = (tx, req) => {
  if (/^(2181|2183|2184|2190|22F802|22F80[C-F]|22F1[0-9A-F]{2}|22F[23][0-9A-F]{2})$/.test(req)) return "serial numbers, also the car's own (VIN), are private: this gadget doesn't read them";
  if (/^22F[5-7][0-9A-F]{2}$|^22F[9A-F][0-9A-F]{2}$/.test(req)) return "this range belongs to the makers and to airbags: this gadget doesn't read it";
  if (tx === '792' && /^219/.test(req)) return "this range leaves the charger's diagnosis busy until the car has slept: never ask for it";
  if ((tx === '745' && /^21(21|03|04|0B)$/.test(req)) || (tx === '797' && req === '22125C')) return "keys, theft protection and the log of doors and starts are private: this gadget doesn't read them";
  return null;
};
// Who may be asked: makes, rule, addresses, words. tools/cars.py writes these lines from components/hana/cars/who.tsv, the gadget's own table
// <who>
export const WHO = [
  "*\tfree\t7E0 7E1 7E2 7E3 18DA10F1\twhere the standard puts engine, transmission control and hybrid control",
  "*\tparked\t18DA1DF1\tshifter or gearbox",
  "*\tnever\t788 7A8\tairbag and other safety units",
  "nissan infiniti\tfree\t79B 797 743 744 745 792 784 74D\tbattery, vehicle control, meter, climate, body, charger, inverter, underhood relays",
  "nissan infiniti\tparked\t740 742 70E 79D\tbrakes, steering, brake booster, shifter",
  "nissan infiniti\tnever\t752 707 70C 746 18DAD0F1\tairbag, driver assistance, telematics, gateway",
  "renault dacia\tparked\t740 742\tbrakes, steering",
  "renault dacia\tnever\t752\tairbag",
  "toyota lexus daihatsu\tfree\t700 701 7D2 7C0 7C4 713 747 716 724\tengine, transmission control, hybrid control, meter, climate, battery, motor generator",
  "toyota lexus daihatsu\tparked\t7B0 7D1 730 7A0 7A1 7A2 7B3\tbrakes, steering, the assistant that parks by itself, steering angle",
  "toyota lexus daihatsu\tnever\t780 784 790 791 750\tairbags, radar, driver assistance, gateway with cameras, keys and telematics behind it",
  "toyota lexus daihatsu\there\t781\tbelt tensioners",
  "honda acura\tfree\t18DA1EF1 18DA60F1 18DA01F1\ttransmission control, meter, battery",
  "honda acura\tparked\t18DA28F1 18DA2BF1 18DA30F1 18DA0BF1\tbrakes, brake booster, steering, shifter",
  "honda acura\tnever\t18DA53F1 18DAB0F1 18DAB3F1 18DAB5F1 18DAEFF1\tairbag, radar, cameras, gateway",
  "mazda\tparked\t730 760\tsteering, brakes",
  "mazda\tnever\t737 706 764\tairbag, camera, radar",
  "subaru\tfree\t7A2 7A3\tengine, transmission control",
  "subaru\tparked\t746 7B0 717\tsteering, brakes, brake booster",
  "subaru\tnever\t780 787 776 7B4 7C1\tairbag, camera, telematics, keys",
  "subaru\there\t742 743\tradars",
  "hyundai kia genesis\tfree\t7E4 7E5 7C6 7B3 7A0\tbattery, charger, meter, climate, body",
  "hyundai kia genesis\tparked\t7D1 7D4 770\tbrakes, steering, power distribution",
  "hyundai kia genesis\tnever\t7D2 7D0 7C4 7B7 7B1 730 7A5\tairbag, radars, cameras, driver assistance, keys",
  "ford lincoln\tparked\t730 797 7C5 760 721 791 732\tsteering, steering angle, brakes, stability, trailer brakes, shifter",
  "ford lincoln\tnever\t737 706 764 716 754\tairbag, camera, radar, gateway, telematics",
  "ford lincoln\there\t765 7B1 7C1 7C4 7C6 731\tseat sensors of the airbag, cameras, radars, keys",
  "volkswagen vw audi skoda seat cupra\tparked\t712 716 751 713 752 762 71F 720 753 70F 71D 71E\tsteering, steering angle, brakes, shifter, drive to the axles",
  "volkswagen vw audi skoda seat cupra\tparked\t746\tclimate",
  "volkswagen vw audi skoda seat cupra\tnever\t715 75E 75F 74F 757 710 767 76B\tairbag, belt tensioners, camera, radar, gateway, telematics",
  "volkswagen vw audi skoda seat cupra\there\t726 727 748 758 769 756 74E 711 732\tcameras, radars, keys",
  "chrysler jeep dodge ram fiat alfa\tfree\t742 18DA18F1 18DA60F1\tmeter, transmission control",
  "chrysler jeep dodge ram fiat alfa\tparked\t747 75A 761 7E4 749 18DA28F1 18DA30F1\tbrakes, steering, shifter",
  "chrysler jeep dodge ram fiat alfa\tnever\t744 753 18DAC0F1\tairbag, radar",
  "suzuki\tnever\t793 778 799\tairbag, brake assistant, emergency call",
  "suzuki\there\t751\tgateway",
];
// </who>
// the names of the gadget's own values, part of every car, from cars/gadget.tsv
// <own>
const OWN = new Set(["slope", "climb", "climbError", "lat", "lon", "altitude", "gpsSpeed", "heading", "satellites", "hdop"]);
// </own>
const RULES = ['free', 'parked', 'never'];
// what the gadget knows about an address in a car of this make: [0 free, 1 only while parked, 2 never, words]. Nobody knows it: only while parked
export const who = (id, tx) => {
  const make = id.split('-')[0]; let mine, every, other;       // here: never, but only in these makes
  for (const l of WHO) { const [makes, rule, addresses, words] = l.split('\t'); if (!addresses.split(' ').includes(tx)) continue; const r = [rule === 'here' ? 2 : RULES.indexOf(rule), words]; if (makes === '*') every = r; else if (makes.split(' ').includes(make)) mine = r; else if (rule !== 'here' && (!other || r[0] > other[0])) other = r; }
  return mine || every || (other && other[0] ? other : [1, '']);
};
// the words of a file name another make than its id does, one with other rules ("VW Golf" in toyota-golf-2019). "7 seat" is no make: Seat and Ram are looked for with a capital
const either = m => [...m].map(c => `[${c}${c.toUpperCase()}]`).join('');
export const otherMake = (id, words) => { for (const makes of new Set(WHO.map(l => l.split('\t')[0]))) if (makes !== '*' && !makes.split(' ').includes(id.split('-')[0])) for (const m of makes.split(' ')) if (new RegExp(`(?<![A-Za-z0-9])${/^(seat|ram)$/.test(m) ? m[0].toUpperCase() + either(m.slice(1)) : either(m)}(?![A-Za-z0-9])`).test(words)) return m; return null; };
const address = (tx, rx) => /^7[0-9A-F]{2}$/.test(tx) && /^7[0-9A-F]{2}$/.test(rx) ? tx !== '7DF' && rx !== '7DF' && tx !== rx && !(tx >= '7E8' && tx <= '7EF') : /^18DA[0-9A-F]{2}F1$/.test(tx) && rx === '18DAF1' + tx.slice(4, 6);
const lists = text => { // why the lists column can't be right, or null
  for (const x of text === '-' ? [] : text.split(' ').filter(Boolean)) {
    const m = /^([0-9A-F]{4}|[0-9A-F]{6})-([0-9A-F]{4}|[0-9A-F]{6})$/.exec(x); if (!m || m[1].length !== m[2].length) return 'ecu: lists look like 2100-2160 221100-2213E0, or - for none';
    const a = parseInt(m[1], 16), b = parseInt(m[2], 16); if (!READ.test(m[1]) || !READ.test(m[2]) || a % 32 || b % 32 || b < a) return 'ecu: a list stands every 20 (hex) numbers: 2100, 2120 ... 2160';
    if ((a >> 8 === 0x21 && b > 0x2160) || (m[1].length === 6 && (b > 0x22EFE0 || b - a > 0x3E0))) return 'ecu: lists only from 2100 to 2160 (01: to 01E0), and at most 32 of them in service 22';
  }
  return null;
};
const whole = (s, lo, hi) => /^\d{1,9}$/.test(s) && +s >= lo && +s <= hi, number = s => /^[-+]?(\d+(\.\d*)?|\.\d+)([eE][-+]?\d+)?$/.test(s) && Number.isFinite(+s);
const NEVER_WORDS = /air ?bag|srs|camera|radar|immobili|key|gateway|telemat|ecall|restraint|occupant|rcm|エアバッグ|乗員|カメラ|レーダー|キー|イモビ/i, GUARDED = /air ?bag|srs|brake|abs|steer|eps|shift|gear ?box|camera|radar|immobili|key|gateway|telemat|ecall|restraint|occupant|rcm|エアバッグ|乗員|ブレーキ|ステアリング|操舵|変速|シフト|カメラ|レーダー|キー|イモビ/i;
const BLANK = /^[ \u00a0\u3000\ufeff]+|(?<![ \u00a0\u3000\ufeff])[ \u00a0\u3000\ufeff]+$/g;        // (?<!...): a row of blanks is looked at once, not again from each of them

export const readCarFile = text => {
  text = String(text ?? '').replace(/^\ufeff/, '').replace(/\r\n?/g, '\n');
  const out = { ok: false, id: '', words: '', ecus: [], requests: 0, sigs: [], roles: {}, gears: '', codes: [], consts: {}, notes: [], provides: [], checked: 0, fits: 0, guessed: 0, standard: false, kind: 'other' };
  const stop = (line, what) => Object.assign(out, { error: { line, what } });
  if (new TextEncoder().encode(text).length > MAX.bytes) return stop(0, 'a car file has at most 96 KB');
  const names = new Set(), asked = new Set(), ecu = tx => out.ecus.find(e => e.tx === tx); let line = 0, nums = 0;
  for (const raw of text.split('\n')) {
    line++; if (/[\x00-\x08\x0b-\x1f\x7f]/.test(raw)) return stop(line, 'a control character'); if (raw.includes('\ufffd')) return stop(line, 'this is not text (UTF-8)');
    if (/^[ \t]*$/.test(raw) || raw.startsWith('#')) { if (raw.length > 400) return stop(line, 'a line of remarks is too long'); const v = raw.startsWith('# car file ') ? raw.slice(11).replace(BLANK, '') : ''; if (whole(v, 0, 999999) && +v !== 1) return stop(line, `this is car file format ${+v}; this gadget knows format 1`); continue; }
    const f = raw.split('\t').map(s => s.replace(BLANK, '')), k = f[0];
    for (let i = 0; i < f.length; i++) {
      if (/https?:|www\.|<\w|&#|javascript:/i.test(f[i])) return stop(line, 'no links and no markup in a car file');
      if (!(i === 6 && k === 'ecu') && (/(?<![A-Z0-9])(?=[0-9]*[A-Z])[A-HJ-NPR-Z0-9]{17}(?![A-Z0-9])/.test(f[i]) || /(?<![A-Z0-9])[A-Z0-9]{2,6}-\d{6,7}(?!\d)/.test(f[i]))) return stop(line, 'this looks like a chassis number: take it out');
    }
    if (k === 'car') {
      if (f.length < 3 || !/^[a-z0-9][a-z0-9-]{1,38}[a-z0-9]$/.test(f[1])) return stop(line, 'car: an id of small letters, digits and hyphens, a tab, then words');
      if (out.id) return stop(line, 'car: only once'); out.id = f[1]; out.words = f[2].slice(0, 120); if (KINDS.includes(f[3])) out.kind = f[3];
      const m = otherMake(out.id, out.words); if (m) return stop(line, `car: the words name "${m}", the id begins with "${out.id.split('-')[0]}". Who may be asked goes by the make: make them agree`);
    } else if (k === 'ecu') {
      if (f.length < 8) return stop(line, 'ecu: name, address, answer address, free/parked/never, gap, lists, words');
      if (!/^[A-Z][A-Z0-9]{1,11}$/.test(f[1])) return stop(line, 'ecu: a name of capital letters and digits'); if (!address(f[2], f[3])) return stop(line, 'ecu: addresses like 79B and 7BB (700 to 7FF, never 7DF, which is all computers at once) or 18DA10F1 and 18DAF110');
      if (!/^(free|parked|never)$/.test(f[4])) return stop(line, 'ecu: free, parked or never'); if (ecu(f[2])) return stop(line, 'ecu: this address is there twice'); if (out.ecus.length >= MAX.ecus) return stop(line, 'too many computers');
      const guarded = GUARDED.test(f[1] + ' ' + f[7]); if (guarded && f[4] === 'free') return stop(line, 'brakes, steering, shifter, airbags, cameras and keys may be "parked" or "never", not "free"');
      const bad = lists(f[6]); if (bad) return stop(line, bad);
      out.ecus.push({ name: f[1], tx: f[2], rx: f[3], ask: f[4], words: f[7].slice(0, 80), guarded, line });
    } else if (k === 'bus') { if (!/^(11|29)$/.test(f[1]) || !/^(250|500)$/.test(f[2] || '500')) return stop(line, 'bus: 11 or 29, then 500 or 250');
    } else if (k === 'num') {
      if (f.length < 3 || !f[2] || !ecu(f[1])) return stop(line, 'num: an address that has an ecu line above, then requests');
      if (ecu(f[1]).ask === 'never') return stop(line, 'num: this computer is marked "never"');
      for (const w of f[2].split(' ').filter(Boolean)) { const m = /^([0-9A-F]+)(?:\/(\d{1,5}))?[!~]*$/.exec(w); if (!m || !READ.test(m[1])) return stop(line, `num: "${w.slice(0, 20)}" is not a read request (01xx, 21xx or 22xxxx)`); const why = closed(f[1], m[1]); if (why) return stop(line, `${m[1]}: ${why}`); if (++nums > MAX.nums) return stop(line, 'too many requests: at most 640'); if (!asked.has(f[1] + m[1])) { asked.add(f[1] + m[1]); out.requests++; } if (m[1].startsWith('01')) out.standard = true; }
    } else if (k === 'sig') {
      if (f.length < 15) return stop(line, 'sig: 15 columns after the word sig (the last is the meaning in Japanese)');
      const [, name, tx, req, at, type, mul, add, unit, count, step, none, typ, sure, about, ja = ''] = f;
      if (!/^[a-z][A-Za-z0-9]{1,23}$/.test(name)) return stop(line, 'sig: a name of 2 to 24 letters and digits that begins with a small letter'); if (names.has(name)) return stop(line, `sig: the name ${name} is there twice`);
      if (tx === 'GADGET' || OWN.has(name)) return stop(line, `sig: ${name} is one of the gadget's own values, which every car has: leave it out`);
      if (!ecu(tx) || !READ.test(req)) return stop(line, 'sig: no such computer, or not a read request'); if (ecu(tx).ask === 'never') return stop(line, 'sig: this computer is marked "never"'); const why = closed(tx, req); if (why) return stop(line, `${req}: ${why}`);
      if (!/^([us](8|(16|24|32)l?)|u7|bit[0-7]|not[0-7]|turns|therm)$/.test(type) || !whole(at, 0, 1200) || !whole(count, 1, 160) || !whole(step, 0, 400)) return stop(line, "sig: byte, type, count or step can't be right");
      const nones = none === '' ? [] : none.split(','); if (!number(mul) || +mul === 0 || !(add === '' || number(add)) || nones.length > 4 || !nones.every(x => /^\d{1,10}$/.test(x) && +x < 2 ** 32)) return stop(line, 'sig: factor, offset or "none" can\'t be right'); if (!/^[012]$/.test(sure)) return stop(line, 'sig: sure is 2, 1 or 0'); if (names.size >= MAX.sigs) return stop(line, 'too many names');
      names.add(name); out.sigs.push({ name, tx, req, at: +at, type, mul: +mul, add: +add || 0, unit: unit.slice(0, 12), count: +count, none, typ: number(typ) ? +typ : null, sure: +sure, about: about.slice(0, 160), ja: ja.slice(0, 80) }); out[['guessed', 'fits', 'checked'][+sure]]++;
    } else if (k === 'role') {
      if (!ROLES.includes(f[1])) return stop(line, `role: there is no role "${(f[1] || '').slice(0, 24)}"`); if (!names.has(f[2])) return stop(line, `role: no name "${(f[2] || '').slice(0, 24)}" above this line`); out.roles[f[1]] = f[2]; if (f[1] === 'gear') out.gears = f[3] || '';
    } else if (k === 'codes') { if (f.length < 4 || !address(f[1], f[2]) || out.codes.length >= MAX.codes) return stop(line, 'codes: address, answer address, words'); out.codes.push([f[1], f[2], f[3].slice(0, 60)]); }
    else if (k === 'const') { if (!/^(mass|air|tyres|motor|rpm_kmh|full_volts|ohms|idle|road|odo)$/.test(f[1]) || !number(f[2] ?? '')) return stop(line, 'const: mass, air, tyres, motor, rpm_kmh, full_volts, ohms, idle, road or odo, and a number'); out.consts[f[1]] = +f[2]; }
    else return stop(line, `"${k.slice(0, 20)}": a line begins with car, bus, ecu, num, sig, role, codes or const, and columns are separated by tabs`);
  }
  if (!out.id) return stop(0, 'the line "car" is missing'); if (!out.ecus.length) return stop(0, 'no computer (ecu) in it');
  for (const e of out.ecus) { const [rule, words] = who(out.id, e.tx); if (rule === 2 && e.ask !== 'never') return stop(e.line, `ecu: ${e.tx} is the address of ${words}: "never"`); if (rule === 1 && words && e.ask === 'free') return stop(e.line, `ecu: ${e.tx} is the address of ${words}: "parked" or "never"`); if (NEVER_WORDS.test(e.name + ' ' + e.words)) e.ask = 'never'; else if (rule === 1 && e.ask === 'free') e.ask = 'parked'; }
  if (!out.roles.speed) return stop(0, 'the line "role speed ..." is missing: without the speed nobody knows whether the car stands');
  const r = out.roles, p = new Set([...names, ...ALWAYS, ...[...OWN].filter(n => !/^(slope|climb)/.test(n))]), give = (...l) => l.forEach(x => p.add(x));
  for (const k of Object.keys(r)) if (!/^(temp\d|cells|wheel|on|brake|chargeKind)/.test(k)) give(k);
  if (r.speed) give('trip'); if (r.volts && r.amps) give('power'); if (r.temp1 || r.temp2 || r.temp3 || r.temp4) give('temp', 'temps'); if (r.cells) give('cells', 'cellMv', 'cellMin', 'cellMax'); if (r.speed && r.torque && ['mass', 'air', 'tyres', 'motor'].every(k => out.consts[k] > 0)) give('slope', 'climb', 'climbError');
  if (!r.gear) out.notes.push('gear'); if (!r.on) out.notes.push('on'); if (out.guessed) out.notes.push('guesses'); if (out.ecus.some(e => e.tx.length > 3)) out.notes.push('long');
  out.provides = [...p]; out.ok = true; return out;
};

// What a screen misses in a car. s: the values it uses (needs), those of them it looks for first with car.has() and can do without (asks), lists of which it takes whichever is there (one), values it comes to only in some cars (when: for each the
// ways, [names the car has, names it hasn't]), whether it asks a car's computers directly (raw, among acts), and the car it was made in. car: has, the names that car gives (a Set), and id, that of its file. Where a value is missing the gadget
// draws "--". A screen that comes to none of its values in a car needs one of those it looks for; one that asks the computers needs that very car. only: it is made for cars with an engine, or for electric ones (car.electric), and leaves the others alone
export const ELECTRIC = '@electric';
// (for some hours there was only one such list, by itself)
export const listsOf = one => typeof one[0] === 'string' ? [one] : one;
export const lacks = (s, car) => {
  const has = n => n === ELECTRIC ? !!car.electric : car.has.has(n) || ALWAYS.includes(n), needs = s.needs || [], comes = n => !Object.hasOwn(s.when || {}, n) || s.when[n].some(([yes, no]) => yes.every(has) && !no.some(has)), must = needs.filter(n => !s.asks?.includes(n) && comes(n)), one = s.one?.length ? listsOf(s.one) : must.length ? [] : [s.asks?.length ? s.asks : needs];
  return [...new Set([...must.filter(n => !has(n)), ...one.filter(l => !l.some(has)).flat()]), ...(s.acts?.includes('raw') && !(s.car && s.car === car.id) ? ['raw'] : []), ...(s.only && (s.only === 'electric') !== !!car.electric ? [s.only] : [])];
};
