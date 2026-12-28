// SPDX-License-Identifier: MIT
// Runs one program of the gadget in a browser. host.js starts this file as a Worker, a new one for every program and every run, in a sandboxed frame without an origin of its own: the program can draw
// and compute, has no network, no cookies and no page to touch, and can be ended from outside at any moment. One that never stops freezes neither the site nor its scrolling (on an iPhone all frames
// share one thread).
// What a program finds here (hana, car, data, timers, touch, document ...) is made by prelude(): that is components/canvas/prelude.js, the very file that makes it on the gadget; tools/build.py puts it
// in front of this one. Here is only what lies below it there, in C: the canvas and its type (canvas_js.c, fontpack.c), the numbers (canvas_sci.c), the made-up car (hana_car.c, hana_trend.c) and the
// loop that keeps a program going (hana_prog.c). Where the two differ, the gadget is right; test/player.mjs compares them.
(() => {
  'use strict';
  const W = 320, H = 240, S = 2;                       // S: every pixel of the gadget is drawn as S x S, so that text stays sharp when enlarged
  const G = globalThis, real = {
    post: G.postMessage.bind(G), load: G.importScripts.bind(G), now: performance.now.bind(performance), bitmap: G.createImageBitmap.bind(G), url: URL.createObjectURL.bind(URL), drop: URL.revokeObjectURL.bind(URL),
    fonts: G.fonts, Face: G.FontFace, Blob: G.Blob, Canvas: G.OffscreenCanvas, Dots: G.ImageData, Path: G.Path2D, Ref: G.WeakRef, Date: G.Date, parse: G.acorn.parse,
  };
  const now = () => Math.floor(real.now()), own = (o, k) => Object.hasOwn(o, k) ? o[k] : undefined;
  const put = (o, all) => { for (const k of Object.keys(all)) Object.defineProperty(o, k, { value: all[k], writable: true, configurable: true, enumerable: false }); return o; };

  // ---- orders of host.js. isTrusted: a program that finds a way to send events can't give orders to itself ----
  G.addEventListener('message', e => { if (e.isTrusted) ORDERS[e.data.do]?.(e.data); });
  // before "fail" is there, something in this file itself doesn't work in this browser: then that is said, and not the slip that follows from it
  G.addEventListener('error', e => { e.preventDefault(); try { fail(e.error || e.message); } catch { real.post({ hana: 'error', message: `the player can't run in this browser (${e.message}, line ${e.lineno})`, line: 0 }); } });
  // a promise that fails and that nobody catches: a slip in the program ends it, anything else is only told, as on the gadget
  G.addEventListener('unhandledrejection', e => {
    e.preventDefault();
    call(() => { const why = String(e.reason); if (/^(Reference|Type|Syntax|Range|Internal)Error/.test(why)) throw e.reason; N.log('warn', 'a Promise failed and nothing catches it: ' + why.slice(0, 120)); });
  });

  // ---- first the world is emptied: what the engine of the gadget has, stays; everything a browser adds goes, for good. The gadget's own names come in when a program starts ----
  const STAYS = new Set(('AggregateError Array ArrayBuffer AsyncDisposableStack BigInt BigInt64Array BigUint64Array Boolean DOMException DataView Date DisposableStack Error EvalError Float16Array Float32Array '
    + 'Float64Array Function Infinity Int16Array Int32Array Int8Array InternalError Iterator JSON Map Math NaN Number Object Promise Proxy RangeError ReferenceError Reflect RegExp Set String SuppressedError '
    + 'Symbol SyntaxError TypeError URIError Uint16Array Uint32Array Uint8Array Uint8ClampedArray WeakMap WeakSet atob btoa decodeURI decodeURIComponent encodeURI encodeURIComponent escape eval globalThis '
    + 'isFinite isNaN parseFloat parseInt undefined unescape').split(' '));
  for (let o = G; o && o !== Object.prototype; o = Object.getPrototypeOf(o)) for (const k of Reflect.ownKeys(o)) if (!STAYS.has(k)) {
    try { delete o[k]; } catch { try { Object.defineProperty(G, k, { value: undefined, writable: true, configurable: true }); } catch { /* a constant of the browser */ } }
  }
  for (const k of Object.getOwnPropertyNames(RegExp)) if (/^(\$|input|last|leftC|rightC|multiline)/.test(k)) try { delete RegExp[k]; } catch { /* Firefox keeps them */ }       // RegExp.$1 and its like
  // and what is newer here than in the gadget (names.js is made from its engine): a program that needs it must stop here, too
  for (const [n, l] of Object.entries(ENGINE_HAS)) { const [c, p] = n.split('.'), o = p ? G[c]?.prototype : G[c], has = new Set(l.split(' ')); if (o) for (const k of Object.getOwnPropertyNames(o)) if (!has.has(k)) try { delete o[k]; } catch { /* this one stays */ } }
  G.InternalError ??= class InternalError extends Error {};
  // and it says some things differently: a date as text without the name of its time zone, words sorted by their characters
  { const { toString, toTimeString } = real.Date.prototype, short = f => function () { return f.call(this).replace(/ \(.*\)$/, ''); }; put(real.Date.prototype, { toString: short(toString), toTimeString: short(toTimeString) }); }
  put(String.prototype, { localeCompare(o) { const a = this.normalize(), b = String(o).normalize(); return a < b ? -1 : +(a > b); } });

  // ---- what goes out: collected, and sent along with the answer to a turn. So a program can't flood the page, however often it calls something ----
  const tell = (m, give) => real.post(m, give || []);
  let news = Object.create(null), said = 0; const noted = new Set();      // no prototype: a program can't get hold of it with a getter on Object.prototype
  const proto = Object.setPrototypeOf, bare = Object.create, also = (kind, x, most) => { const l = news[kind] ||= proto([], null); if (l.length < most) l[l.length] = x; };       // nor of the lists, with a push or a setter of its own
  const note = (kind, what = '') => {                  // something that will be different in the car: said once
    const k = `${kind} ${what}`; if (noted.size > 39 || noted.has(k)) return; noted.add(k); also('notes', [kind, String(what).slice(0, 80)], 40);
  };

  // ---- the made-up car, as in hana_trend.c ----
  const ease = x => { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); };
  const kmhAt = t => {
    let s = t % 120; if (s < 0) s += 120; let v = 52 * ease((s - 8) / 14) + 30 * ease((s - 52) / 12) - 82 * ease((s - 96) / 18);
    if (s > 24 && s < 94) v += 2.2 * Math.sin(s * .55) + 1.1 * Math.sin(s * 1.7); return v < .4 ? 0 : v;
  };
  const KIND = { charging: 'charge', quick: 'quick', parked: 'parked', off: 'parked', low: 'low', cold: 'cold' }, STATE = { none: 'searching', charging: 'charging', quick: 'charging', parked: 'stopped', off: 'off' };
  const FIXED = { power: [84, 71, 262], regen: [-31, 42, -118], light: [.7, 0, 0] };
  const sample = (kind, t, cells) => {
    const moving = !kind || kind === 'low' || kind === 'cold', kmh = moving ? kmhAt(t) : 0, ms = kmh / 3.6, acc = moving ? (kmhAt(t + .5) - kmhAt(t - .5)) / 3.6 : 0, { sin } = Math, v = {};
    v.ac = kind === 'cold' ? 3.4 + .4 * sin(t / 47) : .75 + .25 * sin(t / 47); v.heater = kind === 'cold' ? v.ac - .3 : 0; v.aux = .3;
    const wheel = (1640 * acc * ms + .5 * 1.2 * .64 * ms ** 3 + .009 * 1640 * 9.8 * ms) / 1000, motor = wheel > 0 ? wheel / .88 : Math.max(wheel * .66, -45);
    v.power = motor + v.ac + v.aux; v.soc = 78.4 - (t % 7200) / 3600 * 9; v.plug = 0; v.chargeKw = 0;
    if (kind === 'charge') { v.soc = 52 + (t % 14400) / 3600 * 7.4; v.power = -2.8 + .03 * sin(t / 9); v.plug = 2; v.chargeKw = 2.9; }
    else if (kind === 'quick') { const m = (t % 2400) / 60; v.soc = 30 + 50 * (1 - Math.exp(-m / 22)) / (1 - Math.exp(-40 / 22)); v.power = -(m < 9 ? 44.5 : 44.5 * Math.exp(-(m - 9) / 26)) + .3 * sin(t / 7); v.plug = 2; }
    else if (kind === 'parked') v.power = v.ac + v.aux; else if (kind === 'low') v.soc = 12.4 - (t % 3600) / 3600 * 6; else if (kind === 'cold') v.soc = 61 - (t % 7200) / 3600 * 12;
    const ocv = 336 + v.soc * .66; v.amps = (ocv - Math.sqrt(ocv * ocv - 4 * .075 * v.power * 1000)) / .15; v.volts = ocv - v.amps * .075;
    v.dash = Math.round(v.soc * 1.055 - 7.6); v.hx = 84; v.ahr = 101.6; v.soh = 88;
    v.temp = kind === 'cold' ? 1.2 + (t % 7200) / 1200 : kind === 'quick' ? 27 + (t % 2400) / 190 : 24.6 + 2.2 * sin(t / 900) + (t % 7200) / 1500; v.temps = [v.temp, v.temp - 1.4, v.temp - .8];
    if (cells) {
      v.cellMv = Array.from({ length: 96 }, (_, i) => Math.round(ocv / 96 * 1000 + 3 * sin(i * .71) + 2 * sin(i * 2.9) - v.amps * .78 * (1 + .06 * sin(i * 1.93) + (i === 27 ? .55 : 0))));
      v.cellMin = Math.min(...v.cellMv); v.cellMax = Math.max(...v.cellMv);
    } else { v.cellMin = Math.round(ocv / 96 * 1000 - v.amps * 1.2); v.cellMax = v.cellMin + Math.floor(8 + Math.abs(v.amps) * .4); }
    v.cells = v.cellMax - v.cellMin; v.gear = moving ? 'D' : 'P'; v.speed = kmh; v.v12 = 13.9 + .1 * sin(t / 20); v.a12 = 4.2; v.quickCharges = 41; v.normalCharges = 873;
    v.odo = 68214 + Math.floor(t / 3600 * 42); v.range = Math.floor(v.soc * 2.55); v.rpm = Math.round(kmh * 68.6); v.torque = v.rpm > 60 ? motor * 9549 / v.rpm : 0; v.outside = kind === 'cold' ? -6 : 8.5; v.acc = acc;
    v.coolant = kind === 'cold' ? Math.min(88, Math.max(-6, -4 + (t % 7200) / 44)) : 88 + 2 * sin(t / 95); v.oil = kind === 'cold' ? Math.min(92, Math.max(-6, -5 + (t % 7200) / 66)) : 93 + 3 * sin(t / 170); v.fuel = kind === 'low' ? 8.2 : 61.6 - (t % 7200) / 3600 * 4;
    if (engine) v.soc = 54 + 7 * sin(t / 70); return v;        // the small battery of a hybrid: it is never full and never empty
  };
  // The car a program was made in. F: what its file gives (the page knows it), and with an engine it is never charged. leaf: the one whose file and sample answers lie here (GADGET.signals, GADGET.raw). Neither: nobody has said
  // which car it was, and it runs in a made-up one that has every value, those of a drive battery and those of an engine
  const AT = 1842, LEAF = 'nissan-leaf-ze1'; let F = null, leaf = false, has = null, engine = false, silent = false, scene = 'driving', from = AT, v = null, time = 0, read = 0, refresh = 0, trip = null, bright = 80;
  const reading = () => {                              // the car's values at this moment of the made-up drive
    time = from + real.now() / 1000; read = real.now(); v = sample(KIND[scene], time, true); const f = FIXED[scene]; if (!f) return;
    [v.power, v.speed, v.torque] = f; v.rpm = Math.round(f[1] * 68); v.volts -= f[0] * .22; v.amps = f[0] * 1000 / v.volts; v.acc = scene === 'power' ? 2.4 : scene === 'regen' ? -2.6 : 0;
  };
  const none = () => scene === 'none', off = () => scene === 'off', gives = k => F ? has.has(k) : !leaf || !/^(coolant|oil|fuel)$/.test(k), age = () => none() ? NaN : off() ? 25920 : (real.now() - read) / 1000;
  const state = () => silent ? 'off' : STATE[scene] || 'driving';
  const revs = v => !v.speed ? 780 : scene === 'power' ? 5200 : scene === 'regen' ? 1690 : 1100 + v.speed * 14 + Math.max(0, v.acc) * 900, last = k => engine && k === 'rpm' ? Math.round(revs(v)) : v[k];
  const HIST = ['soc', 'dash', 'power', 'speed', 'temp', 'range', 'v12', 'soh', 'odo', 'volts', 'amps', 'cells', 'rpm', 'torque', 'aux', 'ac', 'heater', 'outside', 'a12', 'coolant', 'oil', 'fuel'];
  const VALUES = [...HIST, 'cellMin', 'cellMax', 'hx', 'ahr', 'plug', 'chargeKw', 'quickCharges', 'normalCharges'], FAST = ['power', 'speed', 'rpm', 'torque', 'volts', 'amps', 'aux', 'ac', 'heater', 'a12', 'chargeKw'];
  const value = k => none() || !gives(k) || (off() && FAST.includes(k)) || (k === 'chargeKw' && state() === 'driving') ? NaN : last(k);
  const totals = () => {
    const no = gives('power') ? 0 : NaN; if (none()) return { km: 0, used: no, regen: no, charged: no, net: no, kmPerKwh: NaN, minutes: 0, movingMinutes: 0, avgSpeed: NaN, maxSpeed: 0, maxPower: no, maxRegen: no, socStart: NaN, socUsed: NaN, tempStart: NaN, tempMax: NaN, start: NaN };
    if (!trip || real.now() - trip.when > 900) {
      const t = { km: 0, used: 0, regen: 0, charged: 0, net: 0, kmPerKwh: NaN, minutes: AT / 60, movingMinutes: 0, avgSpeed: NaN, maxSpeed: 0, maxPower: 0, maxRegen: 0, socStart: NaN, socUsed: NaN, tempStart: NaN, tempMax: -99, start: wall() - AT * 1000 };
      for (let at = time - AT; at < time; at += 4) {
        const q = sample(KIND[scene], at, false), kwh = q.power * 4 / 3600; t.km += q.speed * 4 / 3600; if (q.speed) t.movingMinutes += 4 / 60; t[kwh > 0 ? 'used' : q.plug ? 'charged' : 'regen'] += Math.abs(kwh);
        t.maxSpeed = Math.max(t.maxSpeed, q.speed); t.maxPower = Math.max(t.maxPower, q.power); t.maxRegen = Math.max(t.maxRegen, -q.power); t.tempMax = Math.max(t.tempMax, q.temp);
      }
      const first = sample(KIND[scene], time - AT, false); t.net = t.used - t.regen; if (t.km >= .5 && t.net > .05) t.kmPerKwh = t.km / t.net; if (t.movingMinutes) t.avgSpeed = t.km / t.movingMinutes * 60;
      t.socStart = first.soc; t.socUsed = first.soc - v.soc; t.tempStart = first.temp; trip = { when: real.now(), t };
    }
    const t = { ...trip.t }; if (!gives('power')) for (const k of ['used', 'regen', 'charged', 'net', 'kmPerKwh', 'maxPower', 'maxRegen']) t[k] = NaN;
    if (!gives('soc')) t.socStart = t.socUsed = NaN; if (!gives('temp')) t.tempStart = t.tempMax = NaN; return t;
  };
  const history = (name, seconds, points) => {
    name = String(name); const span = +seconds > 0 ? +seconds : 600, n = points >= 2 ? Math.min(400, points | 0) : 160, log = traces.get(name);
    if (!HIST.includes(name) && log) return log.filter(p => newest - p.t <= span * 1000 && !Number.isNaN(p.v)).slice(-n).map(p => ({ t: (p.t - newest) / 1000, v: p.v, min: p.v, max: p.v }));
    if (none() || !HIST.includes(name) || !gives(name)) return []; const long = Math.min(span, AT);
    return Array.from({ length: n }, (_, i) => { const t = -long + i * long / (n - 1), q = i === n - 1 ? v : sample(KIND[scene], time + t, false), x = engine && name === 'rpm' ? revs(q) : q[name]; return { t, v: x, min: x, max: x }; });
  };
  const car = { history }, get = (k, f) => Object.defineProperty(car, k, { get: f, enumerable: true, configurable: true });
  for (const k of VALUES) get(k, () => value(k)); get('age', age); get('gear', () => none() || off() || !gives('gear') ? '' : v.gear); get('state', state); get('trip', totals);
  get('live', () => !none() && !off()); get('demo', () => true); get('driving', () => state() === 'driving'); get('charging', () => state() === 'charging'); for (const k of ['temps', 'cellMv']) get(k, () => none() || !gives(k) ? [] : [...v[k]]);
  const BASE = new Set(Object.keys(car)), plain = name => BASE.has(name) && name !== 'history';
  // can this car give that value? A name that only another file has stays empty; one that exists nowhere is a mistake
  const official = name => own(GADGET.other, name), can = name => !/^(info|refresh)$/.test(name) && (F ? has.has(name) || !!F.unknown : Object.hasOwn(GADGET.signals, name) || (plain(name) && gives(name)) || (!leaf && !!official(name)));
  // what an engine shows, a little alive; anything else stands at its typical value
  const lively = () => {
    const still = v.speed === 0, push = still ? 0 : Math.max(0, Math.min(1, .2 + v.acc * .35));
    return { engineLoad: still ? 22 : 25 + push * 65, accelerator: off() ? 0 : 15 + push * 60, acceleratorRel: push * 80, throttle: 14 + push * 70, throttleRel: push * 75, fuelRate: still ? .8 : 1 + v.speed * .035 + push * 9,
      fuelGrams: still ? .17 : .2 + v.speed * .007 + push * 1.8, airFlow: still ? 2.4 : 4 + v.speed * .09 + push * 40, intakePressure: still ? 30 : 32 + push * 62, engineSeconds: Math.round(time), coolantTemp: v.coolant, oilTemp: v.oil, fuelLevel: v.fuel };
  };
  const wave = (i, by, step) => 1 + by * Math.sin(real.now() / 700 + i * step), uneven = i => 1 + .02 * Math.sin(i * .37);
  // a value by its name -> a number, a list, or as text why there is none
  const signal = (name, old) => {
    const g = own(GADGET.signals, name), late = none() || (old > 0 && age() > old), no = `car.get('${name.slice(0, 24)}'): no such value. All names are in workspace/hana-log/CAR.md`;
    if (F) {                                           // like the gadget: the last reading, also when the car is off; a list the car lacks is empty
      const q = own(F.names || {}, name), list = q ? q[2] > 1 : g && g[4] > 1, role = Object.keys(F.roles).find(k => F.roles[k] === name);
      if (!q) { if (plain(name)) return no; if (/^(lat|lon|altitude|gpsSpeed|heading|satellites|hdop)$/.test(name) && !none()) return +g[2]; return !F.unknown && !g && !official(name) ? no : list ? [] : NaN; }
      if (late) return list ? [] : NaN; if (role === 'cells') return Array.from({ length: q[2] }, (_, i) => v.cellMv[i % 96] / 1000);
      if (role === 'gear') { const c = new RegExp(`(\\d+)${v.gear}`).exec(F.gears || ''); return c ? +c[1] : +q[0]; } if (role && !list && typeof v[role] === 'number') return last(role);
      return list ? Array.from({ length: q[2] }, (_, i) => +q[0] * uneven(i)) : own(lively(), name) ?? +q[0] * (/^(A|kW|W|rpm|Nm|N|bar|kPa|V)$/.test(q[1]) ? wave(0, .03, 0) : 1);
    }
    if (!g) { const q = !plain(name) && official(name); return !q ? no : leaf || late ? NaN : own(lively(), name) ?? q[0]; } if (late) return g[4] > 1 ? [] : NaN;
    const s = scene, still = v.speed === 0 && state() !== 'driving', brake = s === 'regen' || s === 'light' || v.acc < -.6, kwh = v.soc / 100 * 32.7, wheel = v.rpm / 8.19;
    const known = {
      gearCode: still ? 1 : 4, brakePedal: +brake, stopLamp: +brake, brakeForce: brake ? 1400 : 0, accelerator: still || brake ? 0 : s === 'power' ? 100 : Math.max(0, Math.min(100, 12 + v.acc * 25)), parkingBrake: +still, powerSwitch: +(s !== 'off'),
      ready: still && s !== 'parked' ? 0 : 2, carMode: { off: 0, charging: 60, quick: 90 }[s] ?? 30, chargeKind: { charging: 2, quick: 3 }[s] ?? 0, chargerLimitKw: s === 'quick' || s === 'charging' ? 38 : NaN, battAmps: v.amps, battAmpsFast: v.amps, battVoltsFast: v.volts,
      cellSumVolts: v.volts, inverterVolts: v.volts, socExact: v.soc, dashExact: v.dash, kwhLeft: kwh, gids: Math.floor(kwh / .08), cellHighMv: v.cellMax, cellLowMv: v.cellMin, battTemp1: v.temps[0], battTemp2: v.temps[1], battTemp4: v.temps[2], outsideMeter: v.outside,
      outsideRaw: v.outside, motorRpmInv: v.rpm, wheelRpmFL: wheel, wheelRpmFR: wheel, axleRpm: wheel, torqueWanted: v.torque, torqueCommand: v.torque, motorKw: v.torque > 0 ? v.torque * v.rpm / 9549 / .93 : 0, meterSpeed: v.speed * 1.015,
      slope: still || s === 'light' ? .3 : s === 'power' ? 5.2 : s === 'regen' ? -4.6 : 2.1 + 1.5 * Math.sin(time / 19), climb: 40 + 30 * Math.sin(time / 60), sohModel: v.soh + 9.1, capacityAh: v.ahr,
    };
    if (name === 'cellVolts') return v.cellMv.map(x => x / 1000); if (Object.hasOwn(known, name)) return known[name]; if (typeof own(v, name) === 'number') return v[name];
    const whole = g[5] === 1 && g[6] === Math.floor(g[6]), by = /^(A|kW|W|rpm|Nm|N|km\/h|bar|deg)$/.test(g[3]) ? .04 : 0, one = i => { const x = g[2] * wave(i, by, .8) * (g[4] > 1 ? uneven(i) : 1); return whole ? Math.round(x) : x; };
    return g[4] > 1 ? Array.from({ length: g[4] }, (_, i) => one(i)) : one(0);
  };
  // a request to one of the car's computers -> its bytes, as far as there is a sample
  const ECU = { BMS: '79B', VCM: '797', METER: '743', HVAC: '744', BCM: '745', CHARGER: '792', INVERTER: '784', IPDM: '74D', ABS: '740', EPS: '742', BRAKE: '70E', SHIFT: '79D' };
  const ASKED = new Set(Object.values(GADGET.signals).map(s => `${s[0]} ${s[1]}`));
  const answer = q => {
    if (none() || off()) return null; const two = x => { x = Math.round(x) & 0xffff; return [x >> 8, x & 255]; };
    if (q === '797 22121A') return two(v.speed * 10); if (q === '797 221255') return two(v.rpm); if (q === '797 221254') return two(v.torque * 2);
    if (q === '797 221305') return [scene === 'regen' || scene === 'light' || v.acc < -.6 ? 4 : 0, 0]; if (q === '79B 2102') return [...v.cellMv, v.volts * 100, v.volts * 100].flatMap(two);
    return own(GADGET.raw, q)?.match(/../g).map(x => parseInt(x, 16)) ?? null;
  };

  // ---- memory: the gadget has 8 MB for everything, and a phone gives a whole page some hundred before it throws it away. What a program piles up in canvases, pictures and number arrays is counted; far
  // beyond anything the gadget could hold it is stopped. What ordinary objects and text take, no browser tells. When the count is full, only what is still alive is counted again (a FinalizationRegistry
  // would tell it by itself, but in Safari it falls silent as soon as pictures are handed over) ----
  const MOST = 256 * 2 ** 20, LONG = 4e6; let held = 0, things = [], mark = 4000;       // b.n: what one thing takes now
  const alive = () => { things = things.filter(b => b.of.deref()); held = things.reduce((s, b) => s + b.n, 0); mark = Math.max(4000, things.length * 2); };
  const much = () => Object.assign(new RangeError(ja ? 'メモリを使いすぎているので止めました' : 'this takes far more memory than the gadget has'), { spent: 'memory' });
  const room = n => { if (held + n > MOST) alive(); if (!(held + n <= MOST)) throw much(); }, long = n => { if (n > LONG) throw much(); };
  const weigh = (o, n) => { room(n); const b = { n, of: new real.Ref(o) }; held += n; things.push(b); if (things.length > mark) alive(); return b; }, grow = (b, n) => { room(n - b.n); held += n - b.n; b.n = n; };
  for (const k of ['ArrayBuffer', 'Uint8Array', 'Int8Array', 'Uint8ClampedArray', 'Uint16Array', 'Int16Array', 'Uint32Array', 'Int32Array', 'Float16Array', 'Float32Array', 'Float64Array', 'BigInt64Array', 'BigUint64Array']) {
    const T = G[k]; if (!T) continue; const each = T.BYTES_PER_ELEMENT || 1, P = new Proxy(T, { construct(t, a, n) {
      const x = a[0], size = x && typeof x === 'object' ? (x instanceof ArrayBuffer ? 0 : (x.length >>> 0) * each) : Math.max(+x || 0, +(a[1] && a[1].maxByteLength) || 0) * each;
      if (size > 4096) room(size); const o = Reflect.construct(t, a, n); if (size > 4096) weigh(o, size); return o;
    } });
    put(T.prototype, { constructor: P }); G[k] = P;
  }
  const { repeat, padStart, padEnd } = String.prototype, { fill } = Array.prototype, { from: listOf } = Array;
  put(String.prototype, { repeat(n) { long(this.length * n); return repeat.call(this, n); }, padStart(n, s) { long(+n); return padStart.call(this, n, s); }, padEnd(n, s) { long(+n); return padEnd.call(this, n, s); } });
  put(Array.prototype, { fill(...a) { long(this.length); return fill.apply(this, a); } }); put(Array, { from(x, ...a) { if (x && typeof x === 'object' && !x[Symbol.iterator]) long(+x.length); return listOf.call(this, x, ...a); } });

  // ---- type. What a font string means is decided as on the gadget (fontpack.c): the same names, the same stand-ins, the same heights. The shapes are the web's versions of the same typefaces ----
  const NAMES = new Map(), LETTERS = new Set(), ICONS = new Set(GADGET.icons.split(' ')), TINT = new Map();
  for (const [id, l] of Object.entries(GADGET.names)) for (const n of l.split(' ')) { const [name, w] = n.split('='); NAMES.set(name, [id, (w || 0) * 100]); }
  { let c = 0; for (const x of GADGET.letters.split(',')) { const [gap, more] = x.split('-').map(n => parseInt(n, 36)); c += gap; LETTERS.add(c); for (let i = 0; i < (more || 0); i++) LETTERS.add(++c); } }
  for (const [colour, l] of Object.entries(GADGET.tints)) for (const c of l) TINT.set(c, colour);
  const norm = s => s.replace(/^[\s"']+|[\s"']+$/g, '').replace(/[ \-_.\\\u{3000}]/gu, '').toLowerCase();
  const family = name => {                             // 'futurapt' -> [face, weight]: by its name, without endings such as "bold", or the longest name it begins with
    let k = name, w = 0, a; while (!(a = NAMES.get(k))) { const t = GADGET.tails.find(([s]) => k.length - s.length >= 3 && k.endsWith(s)); if (!t) break; k = k.slice(0, -t[0].length); w = t[1] || w; }
    if (!a) a = NAMES.get([...NAMES.keys()].filter(n => n.length > 4 && n.length < k.length && k.startsWith(n)).reduce((a, b) => b.length > a.length ? b : a, '')); return a && [a[0], a[1] || w];
  };
  const UNIT = { px: 1, pt: 4 / 3, rem: 16, em: 16, '%': .16, vw: 3.2, vh: 2.4, vmin: 2.4, vmax: 3.2, pc: 16, in: 96, cm: 37.795, mm: 3.7795, q: .9449, ex: 8, ch: 8 };
  const SIZE = { 'xx-small': 9, 'x-small': 10, small: 13, medium: 16, large: 18, 'x-large': 24, 'xx-large': 32, 'xxx-large': 48, larger: 19.2, smaller: 13.3 };
  const WIDE = { 'ultra-condensed': .5, 'extra-condensed': .625, condensed: .75, 'semi-condensed': .875, 'semi-expanded': 1.125, expanded: 1.25, 'extra-expanded': 1.5, 'ultra-expanded': 2 };
  const GENERIC = /^(sansserif|serif|monospace|cursive|fantasy|systemui|uisansserif|uiserif|uimonospace|uirounded|applesystem|blinkmacsystemfont|emoji|math)$/;
  const makeFont = text => {                           // 'italic bold 40px Arial, serif' -> what the gadget makes of it, or null when it can't be read
    const f = { px: 0, weight: 400, italic: false, caps: false, wide: 1, digits: text.includes('tabular-nums') }; let s = text.replace('tabular-nums', '').trim(), ids = [], any = '', first = true;
    while (!f.px) {
      const m = /^([^\s,/]+)\s*/.exec(s); if (!m) return null; s = s.slice(m[0].length); const w = m[1].toLowerCase(), n = /^\+?(\d*\.?\d+)(.*)$/.exec(w);
      if (n && !n[2]) { if (n[1] < 1 || n[1] > 1000) return null; f.weight = +n[1]; } else if (n) { if (own(UNIT, n[2])) f.px = n[1] * UNIT[n[2]]; else if (n[2] !== 'deg') return null; if (own(UNIT, n[2]) && !f.px) return null; }
      else if (/^(caption|icon|menu|message-box|small-caption|status-bar)$/.test(w)) { f.px = 13; ids = ['ui']; s = ''; } else if (own(SIZE, w)) f.px = SIZE[w]; else if (own(WIDE, w)) f.wide = WIDE[w];
      else if (/^(italic|oblique)$/.test(w)) f.italic = true; else if (w === 'small-caps') f.caps = true; else if (/^bold(er)?$/.test(w)) f.weight = 700; else if (w === 'lighter') f.weight = 200; else if (w !== 'normal') return null;
    }
    for (const x of s.replace(/^\/\s*\S+\s*/, '').match(/\s*("[^"]*"?|'[^']*'?|[^,]+)/g) || []) {      // behind a "/" stands the height of a line, which a canvas doesn't use
      const k = norm(x); if (!k) continue; let a = family(k); if (!a && first) { const h = GADGET.hints.find(([w]) => k.includes(w)); a = h && [h[1], 0]; } first = false; if (!a) continue;
      if (!/^\s*["']/.test(x) && GENERIC.test(k)) any ||= a[0]; else if (ids.length < 4) { if (!ids.length && a[1] && f.weight === 400) f.weight = a[1]; ids.push(a[0]); }
    }
    if (!ids.length) ids = [any || 'jp-gothic']; const id = ids[0] === 'seg7' && f.weight >= 600 ? 'seg7-bold' : ids[0]; f.icons = id === 'icons'; f.type = GADGET.type[id] || GADGET.type['jp-gothic']; f.px = Math.min(400, f.px);
    if (f.type.grid) { const near = Math.max(1, Math.round(f.px / f.type.grid)) * f.type.grid; if (Math.abs(near - f.px) <= f.px * .15) f.px = near; }      // dot type is sharp only at multiples of its grid
    f.sheets = f.icons ? ['Material Icons'] : [...new Set([...ids, f.type.jp, 'jp-gothic', 'ui'].map(i => GADGET.fonts[i]).filter(Boolean))]; const slant = f.italic ? 'italic ' : '';
    f.css = `${slant}${f.weight} ${f.px}px ${[...f.sheets, 'Noto Emoji'].map(n => `"${n}"`).join(', ')}`; f.text = `${slant}${f.weight === 700 ? 'bold ' : f.weight === 400 ? '' : f.weight + ' '}${+f.px.toPrecision(6)}px "${id}"`; return f;
  };
  const fonts = new Map(), font = text => { if (!fonts.has(text)) { if (fonts.size > 300) fonts.clear(); fonts.set(text, makeFont(text)); } return fonts.get(text); };
  // The frame has no network. The page around it hands over the fonts (public/fonts.js): first a "sheet", the list of the pieces of a typeface, then the pieces themselves. Here is decided which ones a text needs
  const waiting = new Set(), sheets = new Map(), files = new Map(), used = new Map(); let loading = 0, came = false, years = 0;       // used: a font -> its letters that have been drawn so far
  const addFace = (family, weight, data, more) => {
    let x; try { x = new real.Face(family, data, { weight: String(weight), ...more }); } catch { return; /* a font this browser doesn't take */ } real.fonts.add(x); loading++;
    x.load().catch(() => {}).then(() => { loading--; years++; came = fresh = true; widths.clear(); if (!loading) begin?.(); });
  };
  const face = (p, data) => {
    addFace(p.family, p.weight, data, p.range ? { unicodeRange: p.range } : {});
    // the gadget has digits of one width in some typefaces. Only the digits: the "%" of the same set would be another one. Of two faces for one letter the one added last counts
    if (own(GADGET.digits, p.family) && p.has.some(([a, b]) => a <= 48 && b >= 57)) addFace(p.family, p.weight, data, { unicodeRange: 'U+30-39', featureSettings: GADGET.digits[p.family] });
  };
  const spans = range => !range ? [[0, 0x10ffff]] : range.split(',').map(r => { const m = /U\+([0-9a-f?]+)(?:-([0-9a-f]+))?/i.exec(r); return m ? [parseInt(m[1].replace(/\?/g, '0'), 16), parseInt(m[2] || m[1].replace(/\?/g, 'f'), 16)] : [1, 0]; });
  const seek = (f, c) => {                             // the first typeface in line that has this letter: its piece is asked for
    const u = c.codePointAt(0); if (u < 33) return;
    for (const n of u > 0x2190 && /\p{Extended_Pictographic}/u.test(c) ? [...f.sheets, 'Noto Emoji'] : f.sheets) {
      const inside = own(GADGET.embedded, n), l = sheets.get(n); if (inside && !l) { sheets.set(n, []); for (const [weight, src] of inside) addFace(n, weight, Uint8Array.from(atob(src), c => c.charCodeAt(0)).buffer); }
      if (inside) { if (u < 0xb1) return; continue; } if (!l) { if (!waiting.has(n)) { waiting.add(n); tell({ hana: 'font', q: n }); } return; }
      const fit = l.filter(p => p.has.some(([a, b]) => u >= a && u <= b)); if (!fit.length) continue;
      const want = f.weight >= 600 ? 700 : own(GADGET.heavy, n) || 400, p = fit.reduce((a, b) => Math.abs(b.weight - want) < Math.abs(a.weight - want) ? b : a); if (p.asked) return; p.asked = true;
      const q = files.get(p.url); if (q) q.push(p); else { files.set(p.url, [p]); waiting.add(p.url); tell({ hana: 'file', url: p.url }); } return;
    }
  };
  const need = (f, text) => { if (!real.fonts) return; let had = used.get(f); if (!had) used.set(f, had = new Set()); for (const c of text) if (!had.has(c)) { had.add(c); seek(f, c); } };
  const faces = m => {                                 // heavy: the gadget's ordinary letters are a little stronger than 400 in most typefaces. Where one file holds all weights, exactly that one is taken
    const l = Array.isArray(m.list) ? m.list : [], all = p => l.some(q => q.url === p.url && q.weight !== p.weight); waiting.delete(m.q);
    sheets.set(m.q, l.map(p => ({ ...p, weight: +p.weight === 400 && all(p) && own(GADGET.heavy, m.q) || +p.weight || 400, has: spans(p.range) }))); for (const [f, had] of used) for (const c of had) seek(f, c);
  };
  const file = m => { waiting.delete(m.url); for (const p of files.get(m.url) || []) if (m.data) face(p, m.data); files.set(m.url, []); };
  // Programs often measure their words once, when they start. On the gadget the fonts are there from the beginning; here a program begins anew once it has drawn and nothing is on its way any more
  const complete = () => { if (!came || waiting.size || loading || order.again || dead) return; came = false; if (real.now() - begun < 6000) { dead = true; tell({ hana: 'again' }); } };

  // ---- one line of text, as the gadget sets it: what is missing prints as "--", a letter that no font of the gadget has is a box, emoji have colours of their own ----
  const icon = word => {                               // an icon by its name, by another name for it, or without what stands in front or behind: "wb_sunny" is "sunny"
    const k = word.replace(/^fa-(?=.)/, '').replace(/-/g, '_').toLowerCase(), l = k.split('_'), hit = [k, own(GADGET.same, k), ...l.map((_, i) => l.slice(i + 1).join('_')), ...l.map((_, i) => l.slice(0, -i - 1).join('_'))].find(n => ICONS.has(n));
    if (!hit) note('icon', word); return hit;
  };
  // joiners, marks that choose a variant, skin colours: they take no room
  const INVISIBLE = /^[\u{200b}-\u{200f}\u{202a}-\u{202e}\u{2060}-\u{2064}\u{fe00}-\u{fe0f}\u{feff}\u{20e3}\u{1f3fb}-\u{1f3ff}\u{e0000}-\u{e0fff}]$/u;
  const LIKE = { 0xa0: 32, 0x2002: 32, 0x2003: 0x3000, 0x2009: 32, 0x202f: 32, 0x2010: 45, 0x2011: 45, 0x2012: 0x2013, 0x2015: 0x2014, 0x2212: 45, 0x3bc: 0xb5, 0xb5: 0x3bc, 0x2126: 0x3a9, 0x301c: 0xff5e, 0xff5e: 0x301c, 0x2016: 0x2225, 0x2022: 0xb7 };
  const letter = (c, next) => {                        // -> [what is drawn, its own colour or '']
    const u = c.codePointAt(0); if (u < 32 || u === 0x2028 || u === 0x2029) return [' ', '']; if (u >= 0x1f1e6 && u <= 0x1f1ff) return [String.fromCharCode(65 + u - 0x1f1e6), ''];       // flags are their letters
    if (!LETTERS.has(u) && !(u > 0xff00 && u < 0xff5f && LETTERS.has(u - 0xfee0))) { const other = own(LIKE, u); if (other && LETTERS.has(other)) return [String.fromCharCode(other), '']; note('letters', c); return ['\u{25a1}', '']; }
    return [c, u >= 0x1f000 || (next === '\u{fe0f}' && u > 0x9f) || (next !== '\u{fe0e}' && /\p{Emoji_Presentation}/u.test(c)) ? TINT.get(c) || '' : ''];
  };
  const ruler = new real.Canvas(1, 1).getContext('2d'), widths = new Map(); let ruled = '';     // what has been measured is kept until another font arrives
  const css = f => `${f.css}, "age${years}", sans-serif`;                                       // age: Chrome keeps what a font string meant before the font came, so the string changes with every arrival
  const measure = (f, s) => { const c = css(f), k = c + s; let m = widths.get(k); if (!m) { if (ruled !== c) ruler.font = ruled = c; if (widths.size > 4000) widths.clear(); widths.set(k, m = ruler.measureText(s)); } return m; };
  // a: how the program has set its type. -> the pieces from left to right, and how wide all of it is
  const lay = (a, text) => {
    const f = a.font, digits = (f.digits || a.digits) && f.type.digit * f.px, gap = a.em ? a.em * f.px : a.gap, pieces = []; let x = 0, run = '', s = text === 'null' ? '--' : text.replace(/-?(?:NaN|Infinity|undefined)/g, '--');
    if (f.icons) { for (const w of s.match(/[\w-]+/g) || []) { const k = icon(w); if (k) { need(f, k); pieces.push({ s: k, x, tint: '' }); } x += f.px; } return { pieces, width: x }; }
    if (f.caps || a.caps) s = s.replace(/[a-z]/g, c => c.toUpperCase()); const all = [...s], l = all.map((c, i) => INVISIBLE.test(c) ? null : letter(c, all[i + 1])).filter(Boolean); need(f, l.map(k => k[0]));
    const end = () => { if (run) { pieces.push({ s: run, x, tint: '' }); x += measure(f, run).width; run = ''; } };
    for (const [c, tint] of l) {
      const digit = digits && c >= '0' && c <= '9'; if (!tint && !gap && !digit) { run += c; continue; } end(); if (gap && pieces.length) x += gap;
      const w = measure(f, c).width, wide = digit ? Math.max(w, digits) : w; pieces.push({ s: c, x: x + (wide - w) / 2, tint }); x += wide;
    }
    end(); return { pieces, width: x };
  };
  const below = (f, base) => { const top = f.type.top * f.px, bottom = top - f.px; return { top, hanging: top * .9, middle: f.type.cap * f.px / 2, bottom, ideographic: bottom * .9 }[base] || 0; };      // from the line that was named down to the one letters stand on

  // ---- the canvas. The program gets objects of ours, which have what the gadget's have and nothing else; the browser's own lie inside, out of its reach. It thinks in 320 x 240, the picture has S times as many dots ----
  let inkOf, pathOf, sheetOf, screen = null, paper = null, touched = false;
  const lacks = what => { note('lacks', what); return null; }, rule = r => r === 'evenodd' ? 'evenodd' : 'nonzero', matrix = o => ['a', 'b', 'c', 'd', 'e', 'f'].map((k, i) => o[k] === undefined ? +(i === 0 || i === 3) : +o[k]);
  // a line or a figure goes to the browser if the gadget would draw it. Where a browser throws, the gadget draws nothing: too few numbers, a radius below 0
  const NUMBERS = { moveTo: 2, lineTo: 2, quadraticCurveTo: 4, bezierCurveTo: 6, arc: 5, arcTo: 5, ellipse: 7, rect: 4, closePath: 0 }, LINES = [...Object.keys(NUMBERS), 'roundRect'], RADII = { arc: [2], arcTo: [4], ellipse: [2, 3] };
  const corner = r => r && typeof r === 'object' ? Math.min(+(r.x ?? 0), +(r.y ?? r.x ?? 0)) : +(r ?? 0);
  const line = (c, what, a) => {
    if (what === 'roundRect') { const r = a[4]?.length >= 1 ? Array.from({ length: Math.min(4, a[4].length) }, (_, i) => corner(a[4][i])) : [corner(a[4])]; if (a.length > 3 && !r.some(x => x < 0)) c.roundRect(+a[0], +a[1], +a[2], +a[3], r); return; }
    const n = NUMBERS[what], v = a.slice(0, n).map(Number); if (v.length < n || RADII[what]?.some(i => v[i] < 0)) return; if (what === 'arc' || what === 'ellipse') v.push(!!a[n]); c[what](...v);
  };
  class Path2D {
    #p; static { pathOf = o => o && typeof o === 'object' && #p in o ? o.#p : null; for (const k of LINES) put(Path2D.prototype, { [k](...a) { line(this.#p, k, a); } }); }
    constructor(d) { const o = pathOf(d); this.#p = o ? new real.Path(o) : typeof d === 'string' ? new real.Path(d) : new real.Path(); }
    addPath(o, m) { const p = pathOf(o); if (!p || p === this.#p) return; if (!m || typeof m !== 'object') { this.#p.addPath(p); return; } const [a, b, c, d, e, f] = matrix(m); this.#p.addPath(p, { a, b, c, d, e, f }); }
  }
  // the colours the gadget can read (canvas_color.c), written so that every browser can, too
  const SYSTEM = /^(currentcolor|canvas|canvastext|field|fieldtext|highlight|highlighttext|link\w+|visitedtext|activetext|button\w+|mark|marktext|graytext|accentcolor\w*|selecteditem\w*)$/;
  const colour = v => {
    const s = String(v).trim().toLowerCase(); if (/^#([0-9a-f]{3,4}|[0-9a-f]{6}|[0-9a-f]{8})$/.test(s) || (/^[a-z]+$/.test(s) && !SYSTEM.test(s))) return s;
    const m = /^(rgb|hsl|hwb|oklab|oklch)a?\(([^)]*)/.exec(s), l = m ? m[2].split(/[\s,/]+/).filter(Boolean) : [], number = /^([+-]?(\d+\.?\d*|\.\d+)(e[+-]?\d+)?(%|deg|turn|rad)?|none)$/;
    if (l.length < 3 || !l.slice(0, 4).every(x => number.test(x))) { if (!s.includes('nan')) note('colour', v); return null; }
    const [a, b, c, d] = l.map((x, i) => (i === 1 || i === 2) && m[1][0] === 'h' && /\d$/.test(x) ? x + '%' : x); return `${m[1]}(${a} ${b} ${c}${d ? ' / ' + d : ''})`;
  };
  class CanvasGradient {
    #g; static { inkOf = o => o && typeof o === 'object' && #g in o ? o.#g : null; } constructor(g) { this.#g = g; }
    addColorStop(at, c) { const s = colour(c); if (Number.isFinite(+at) && s) try { this.#g.addColorStop(Math.min(1, Math.max(0, +at)), s); } catch { /* no colour after all: left out */ } }
  }
  const START = { fillStyle: null, strokeStyle: null, base: 'alphabetic', align: 'start', blur: 0, x: 0, y: 0, digits: false, caps: false, wide: 0, gap: 0, em: 0 }, ALIGN = { left: 0, start: 0, center: .5, right: 1, end: 1 };
  const finite = l => l.map(x => Number.isFinite(+x) ? +x : 0), scrap = new real.Canvas(1, 1), scraps = scrap.getContext('2d', { willReadFrequently: true });
  class Pen {                                          // what "ctx" is
    #c; #el; #of; #main; #a; #was = [];                // #a: what the program has set and the browser is told in other words; #was: the same at every save()
    static {
      const as = (k, get, set) => Object.defineProperty(Pen.prototype, k, { get, set, configurable: true, enumerable: true });
      for (const k of LINES) put(Pen.prototype, { [k](...a) { line(this.#c, k, a); } });
      for (const k of ['lineWidth', 'lineCap', 'lineJoin', 'miterLimit', 'lineDashOffset', 'globalAlpha', 'globalCompositeOperation', 'imageSmoothingEnabled']) as(k, function () { return this.#c[k]; }, function (v) { this.#c[k] = v; });
      for (const k of ['fillStyle', 'strokeStyle']) as(k, function () { return this.#a[k] || this.#c[k]; }, function (v) { const g = inkOf(v), s = g || colour(v); if (s) { this.#c[k] = s; this.#a[k] = g ? v : null; } });
      as('shadowColor', function () { return this.#c.shadowColor; }, function (v) { const s = colour(v); if (s) this.#c.shadowColor = s; });
      for (const [k, a] of [['shadowBlur', 'blur'], ['shadowOffsetX', 'x'], ['shadowOffsetY', 'y']]) as(k, function () { return this.#a[a]; }, function (v) { v = +v; if (Number.isFinite(v) && (v >= 0 || a !== 'blur')) { this.#a[a] = v; this.#c[k] = v * S; } });
      // what the gadget hasn't got stays as it is
      const LACKS = { filter: ['none', v => v && v !== 'none'], direction: ['ltr', v => v === 'rtl'], wordSpacing: ['0px', v => parseFloat(v)], fontKerning: ['auto'], textRendering: ['auto'], imageSmoothingQuality: ['auto'] };
      for (const [k, [is, wrong]] of Object.entries(LACKS)) as(k, () => is, v => { if (wrong?.(String(v))) lacks('ctx.' + k); });
    }
    constructor(el, of, main) { this.#el = el; this.#of = of; this.#main = main; this.#c = el.getContext('2d'); this.reset(); }
    get #ink() { if (this.#main) touched = true; return this.#c; }       // for everything that leaves something on the paper
    get canvas() { return this.#of; } set canvas(v) { /* stays */ }
    reset() {                                          // the width set anew: every browser forgets all then, also one without reset()
      this.#el.width = this.#el.width; this.#c.setTransform(S, 0, 0, S, 0, 0); this.#was = []; this.#a = { ...START, font: font('10px sans-serif') }; if (this.#main) touched = true;
    }
    save() { if (this.#was.length < 255) { this.#was.push({ ...this.#a }); this.#c.save(); } }
    restore() { const a = this.#was.pop(); if (a) { this.#a = a; this.#c.restore(); } }
    beginPath() { this.#c.beginPath(); }
    translate(x, y) { this.#c.translate(+x, +y); }
    rotate(a) { this.#c.rotate(+a); }
    scale(x, y) { this.#c.scale(+x, +(y === undefined ? x : y)); }
    transform(...m) { if (m.length > 5) this.#c.transform(...m.slice(0, 6).map(Number)); }
    setTransform(...m) { const v = m[0] && typeof m[0] === 'object' ? matrix(m[0]) : m.length > 5 ? m.slice(0, 6).map(Number) : [1, 0, 0, 1, 0, 0]; if (v.every(Number.isFinite)) this.#c.setTransform(...v.map(x => x * S)); }
    resetTransform() { this.#c.setTransform(S, 0, 0, S, 0, 0); }
    getTransform() { const { a, b, c, d, e, f } = this.#c.getTransform(); return { a: a / S, b: b / S, c: c / S, d: d / S, e: e / S, f: f / S }; }
    fillRect(x, y, w, h) { this.#ink.fillRect(+x, +y, +w, +h); }
    strokeRect(x, y, w, h) { this.#ink.strokeRect(+x, +y, +w, +h); }
    clearRect(x, y, w, h) { this.#ink.clearRect(+x, +y, +w, +h); }
    fill(p, r) { const q = pathOf(p); if (q) this.#ink.fill(q, rule(r)); else this.#ink.fill(rule(p)); }
    stroke(p) { const q = pathOf(p); if (q) this.#ink.stroke(q); else this.#ink.stroke(); }
    clip(p, r) { const q = pathOf(p); if (q) this.#c.clip(q, rule(r)); else this.#c.clip(rule(p)); }
    isPointInPath(...a) { const q = pathOf(a[0]) ? [pathOf(a.shift())] : []; return this.#c.isPointInPath(...q, a[0] * S, a[1] * S, rule(a[2])); }
    isPointInStroke(...a) { const q = pathOf(a[0]) ? [pathOf(a.shift())] : []; return this.#c.isPointInStroke(...q, a[0] * S, a[1] * S); }
    setLineDash(l) { if (l && typeof l === 'object') this.#c.setLineDash(Array.from({ length: Math.min(16, l.length | 0) }, (_, i) => +l[i])); }
    getLineDash() { return [...this.#c.getLineDash()]; }
    createLinearGradient(x, y, x2, y2) { return new CanvasGradient(this.#c.createLinearGradient(...finite([x, y, x2, y2]))); }
    createConicGradient(a, x, y) { return new CanvasGradient(this.#c.createConicGradient(...finite([a, x, y]))); }
    createRadialGradient(x, y, r, x2, y2, r2) { return new CanvasGradient(this.#c.createRadialGradient(...finite([x, y, r > 0 ? r : 0, x2, y2, r2 > 0 ? r2 : 0]))); }
    createPattern() { return lacks('ctx.createPattern'); }
    drawFocusIfNeeded() { return lacks('ctx.drawFocusIfNeeded'); }
    scrollPathIntoView() { /* nothing to scroll */ }
    // ---- text ----
    get font() { return this.#a.font.text; } set font(v) { const f = font(String(v)); if (f) this.#a.font = f; }
    get textAlign() { return this.#a.align; } set textAlign(v) { if (own(ALIGN, v) !== undefined) this.#a.align = v; }
    get textBaseline() { return this.#a.base; } set textBaseline(v) { if (/^(alphabetic|top|hanging|middle|bottom|ideographic)$/.test(v)) this.#a.base = v; }
    get letterSpacing() { return this.#a.em ? `${this.#a.em}em` : `${this.#a.gap}px`; }
    set letterSpacing(v) { const m = /^\s*([+-]?[\d.]+)\s*(em|rem|pt)?/.exec(v); if (m) { this.#a.em = m[2] === 'em' ? +m[1] : 0; this.#a.gap = m[2] === 'em' ? 0 : m[1] * ({ rem: 16, pt: 4 / 3 }[m[2]] || 1); } }
    get fontVariantNumeric() { return this.#a.digits ? 'tabular-nums' : 'normal'; } set fontVariantNumeric(v) { this.#a.digits = String(v).includes('tabular'); }
    get fontVariantCaps() { return this.#a.caps ? 'small-caps' : 'normal'; } set fontVariantCaps(v) { this.#a.caps = /small-caps|petite/.test(v); }
    get fontStretch() { return this.#a.wide ? `${this.#a.wide * 100}%` : 'normal'; }
    set fontStretch(v) { this.#a.wide = String(v).includes('%') ? parseFloat(v) / 100 || 0 : own(WIDE, v) ?? (v === 'normal' ? 0 : this.#a.wide); }
    #text(how, t, x, y, most) {
      const a = this.#a, f = a.font, { pieces, width } = lay(a, String(t)); y = +y + below(f, a.base); if (!pieces.length || !Number.isFinite(+x + y)) return;
      const wide = a.wide || f.wide, k = +most > 0 && +most < width * wide ? +most / width : wide, c = this.#ink, ink = c.fillStyle, alpha = typeof ink === 'string' && /,\s*([\d.]+)\)$/.exec(ink); x -= width * k * ALIGN[a.align]; c.font = css(f);
      if (k !== 1) { c.save(); c.translate(x, y); c.scale(k, 1); x = y = 0; }
      for (const p of pieces) if (p.tint && how === 'fillText') { c.fillStyle = p.tint + (alpha ? Math.round(alpha[1] * 255).toString(16).padStart(2, '0') : ''); c.fillText(p.s, x + p.x, y); c.fillStyle = ink; } else c[how](p.s, x + p.x, y);
      if (k !== 1) c.restore();
    }
    fillText(...a) { if (a.length) this.#text('fillText', ...a); }
    strokeText(...a) { if (a.length) this.#text('strokeText', ...a); }
    measureText(t) {
      const a = this.#a, f = a.font, { pieces, width } = lay(a, String(t)), k = a.wide || f.wide, dx = width * k * ALIGN[a.align], dy = below(f, a.base); let l = Infinity, r = -Infinity, up = -Infinity, down = -Infinity;
      for (const p of pieces) if (p.s.trim()) { const m = measure(f, p.s); l = Math.min(l, p.x - m.actualBoundingBoxLeft); r = Math.max(r, p.x + m.actualBoundingBoxRight); up = Math.max(up, m.actualBoundingBoxAscent); down = Math.max(down, m.actualBoundingBoxDescent); }
      if (r < l) l = r = up = down = 0;
      return { width: width * k, actualBoundingBoxLeft: dx - l * k, actualBoundingBoxRight: r * k - dx, actualBoundingBoxAscent: up - dy, actualBoundingBoxDescent: down + dy, fontBoundingBoxAscent: f.type.up * f.px - dy, fontBoundingBoxDescent: f.type.down * f.px + dy };
    }
    // ---- pictures ----
    drawImage(im, ...a) {
      if (a.length < 2 || !im || typeof im !== 'object') throw new TypeError('drawImage(image, x, y[, w, h]) needs an Image or an OffscreenCanvas'); const own = im === screen ? [paper, W, H] : sheetOf(im) || []; let el = own[0], w = own[1], h = own[2], k = S;      // by number, not by taking apart: a program can change the iterator of arrays and would get the browser's own canvas
      if (!el) { if (im.__id === undefined) throw new TypeError('drawImage: the first argument must be an Image or an OffscreenCanvas'); el = pictures.get(im.__id); if (!el) return; w = el.width; h = el.height; k = 1; }
      const n = a.map(Number), src = n.length > 7 ? n.slice(0, 4) : [0, 0, w, h], dst = n.length > 7 ? n.slice(4, 8) : [n[0], n[1], ...(n.length > 3 ? [n[2], n[3]] : [w, h])];
      if ([...src, ...dst].every(Number.isFinite) && src[2] && src[3] && dst[2] && dst[3]) this.#ink.drawImage(el, ...src.map(x => x * k), ...dst);
    }
    createImageData(w, h) {
      if (w && typeof w === 'object') ({ width: w, height: h } = w); if (!(w >= 1 && h >= 1 && w * h <= W * H)) throw new RangeError(`ImageData can be at most ${W}x${H}`);
      w = Math.floor(w); h = Math.floor(h); return { width: w, height: h, data: new Uint8ClampedArray(w * h * 4) };
    }
    getImageData(x, y, w, h) {
      if (!(w >= 1 && h >= 1 && w * h <= W * H && Number.isFinite(x + y))) throw new RangeError(`getImageData: the area must be 1x1 to ${W}x${H}`); w = Math.floor(w); h = Math.floor(h);
      scrap.width = w; scrap.height = h; scraps.drawImage(this.#el, Math.floor(x) * S, Math.floor(y) * S, w * S, h * S, 0, 0, w, h); return { width: w, height: h, data: new Uint8ClampedArray(scraps.getImageData(0, 0, w, h).data.buffer) };
    }
    putImageData(d, x, y, ...part) {                   // puts the dots in place of what was there, whatever the transform, the shadow and the transparency are
      const w = d?.width | 0, h = d?.height | 0, px = d?.data; if (!(w >= 1 && h >= 1 && w <= 2048 && h <= 2048 && ArrayBuffer.isView(px) && px.BYTES_PER_ELEMENT === 1 && px.length >= w * h * 4)) throw new TypeError('putImageData: not an ImageData');
      let l = 0, t = 0, r = w, b = h; if (part.length > 3 && part.every(Number.isFinite)) { const [p, q, pw, ph] = part; l = Math.max(0, Math.min(p, p + pw)); t = Math.max(0, Math.min(q, q + ph)); r = Math.min(w, Math.max(p, p + pw)); b = Math.min(h, Math.max(q, q + ph)); }
      if (!Number.isFinite(x + y) || r <= l || b <= t) return; scrap.width = w; scrap.height = h; scraps.putImageData(new real.Dots(new Uint8ClampedArray(px.buffer, px.byteOffset, w * h * 4), w), 0, 0);
      const c = this.#ink, at = [Math.floor(x) + l, Math.floor(y) + t, r - l, b - t].map(n => n * S); c.save(); c.setTransform(1, 0, 0, 1, 0, 0); c.globalAlpha = 1; c.globalCompositeOperation = 'source-over'; c.shadowColor = 'transparent';
      c.imageSmoothingEnabled = false; c.clearRect(...at); c.drawImage(scrap, l, t, r - l, b - t, ...at); c.restore();
    }
  }
  // On the gadget all of these together may be as large as two full pictures, and it knows at once when one is no longer used. Here only the garbage collector knows, some time later. So what a program makes
  // while it loads, and within one turn, is added up; beyond that it is said in the trial, not refused
  let laid = 0, cloths = 0, laidFirst = 0, clothsFirst = 0; const sheeted = (area, n) => { laid += area; cloths += n; if (laid > 2 * 640 * 480 || cloths > 64) note('sheets'); };
  class OffscreenCanvas {
    #el; #w; #h; #pen; #n; static { sheetOf = o => #el in o ? [o.#el, o.#w, o.#h] : null; }
    constructor(w, h) {
      const size = (x, or) => +x >= 1 ? Math.floor(+x) : Number.isFinite(+x) ? 1 : or; w = size(w, 300); h = size(h, 150); this.#fits(w, h); sheeted(w * h, 1);
      this.#n = weigh(this, w * h * S * S * 4); this.#el = new real.Canvas(w * S, h * S); this.#w = w; this.#h = h;
    }
    #fits(w, h) { if (w > 2048 || h > 2048 || w * h > 640 * 480) throw new RangeError(`an offscreen canvas can be at most 2048 wide or tall, and 640x480 pixels in area (asked for ${w}x${h})`); }
    #size(w, h) { this.#fits(w, h); sheeted(Math.max(0, w * h - this.#w * this.#h), 0); grow(this.#n, w * h * S * S * 4); this.#w = w; this.#h = h; this.#el.width = w * S; this.#el.height = h * S; this.#pen?.reset(); }
    get width() { return this.#w; } set width(v) { if (Number.isFinite(+v)) this.#size(Math.max(1, Math.floor(+v)), this.#h); }
    get height() { return this.#h; } set height(v) { if (Number.isFinite(+v)) this.#size(this.#w, Math.max(1, Math.floor(+v))); }
    getContext() { return this.#pen ||= new Pen(this.#el, this, false); }
    transferToImageBitmap() { return this; }
  }

  // ---- pictures inside the program: PNG or JPEG, at most 640 x 480. The size stands in their first bytes, so one that is too large is never unpacked ----
  const pictures = new Map(); let unpacking = 0;
  const sizeOf = b => {
    const two = i => b[i] << 8 | b[i + 1]; if (two(0) === 0x8950 && two(2) === 0x4e47) return [two(16) * 65536 + two(18), two(20) * 65536 + two(22)]; if (two(0) !== 0xffd8) return null;
    for (let i = 2; i + 9 < b.length && b[i] === 255;) { const k = b[i + 1]; if (k >= 0xc0 && k <= 0xc2) return [two(i + 7), two(i + 5)]; i += k === 255 ? 1 : k === 1 || (k >= 0xd0 && k <= 0xd8) ? 2 : 2 + two(i + 2); } return null;
  };
  const picture = text => {                            // -> [number, width, height], or null
    const t = text.replace(/=.*$/s, '').replace(/-/g, '+').replace(/_/g, '/').replace(/[^A-Za-z0-9+/]/g, ''), b = Uint8Array.from(atob(t.slice(0, t.length - (t.length % 4 === 1))), c => c.charCodeAt(0)), size = sizeOf(b);
    if (!size || !(size[0] >= 1 && size[1] >= 1 && size[0] <= 640 && size[1] <= 480)) { note('picture', size ? size.join('\u{d7}') : ''); return null; }
    const r = [-1 - pictures.size, ...size], done = () => { unpacking--; }; weigh(r, size[0] * size[1] * 4); pictures.set(r[0], null); unpacking++;
    real.bitmap(new real.Blob([b])).then(im => { pictures.set(r[0], im); }, () => { r.fill(0); }).then(done); return r;       // until it is unpacked the program gets no turn: on the gadget it is there at once
  };

  // ---- numbers, as in canvas_sci.c ----
  const good = Number.isFinite, arg = (x, or) => x !== undefined && good(+x) ? +x : or, add = l => l.reduce((a, x) => a + x, 0), up = (a, b) => a - b;
  const nums = a => {
    if (!a || typeof a !== 'object') throw new TypeError('sci: the argument must be an array of numbers'); const n = a.length | 0; if (n < 0 || n > 8192) throw new RangeError('sci: at most 8192 values');
    return Array.from({ length: n }, (_, i) => a[i] === null || a[i] === undefined ? NaN : +a[i]);
  };
  const pairs = (x, y) => { x = nums(x); y = nums(y); return x.map((v, i) => [v, y[i]]).filter(p => p.every(good)); };
  const quantile = (l, q) => { if (!l.length) return NaN; const p = q * (l.length - 1), i = Math.floor(p); return i + 1 < l.length ? l[i] + (l[i + 1] - l[i]) * (p - i) : l.at(-1); };
  const solve = (n, at, least) => {                    // n equations; at(r, c): what stands in them, the right side in column n
    const A = Array.from({ length: n }, (_, r) => Array.from({ length: n + 1 }, (_, c) => at(r, c)));
    for (let i = 0; i < n; i++) {
      let b = i; for (let r = i + 1; r < n; r++) if (Math.abs(A[r][i]) > Math.abs(A[b][i])) b = r; if (!(Math.abs(A[b][i]) >= least)) return null; [A[i], A[b]] = [A[b], A[i]];
      for (let r = 0; r < n; r++) if (r !== i) { const f = A[r][i] / A[i][i]; for (let c = i; c <= n; c++) A[r][c] -= f * A[i][c]; }
    }
    return A.map((r, i) => r[n] / r[i]);
  };
  const misses = (y, at) => { const mean = add(y) / y.length; return [add(y.map((v, i) => (v - at(i)) ** 2)), add(y.map(v => (v - mean) ** 2))]; };
  const sci = {
    stats(a) {
      const l = nums(a).filter(good), n = l.length, s = [...l].sort(up), sum = add(l), mean = sum / n;
      return { n, mean, std: n > 1 ? Math.sqrt(add(l.map(x => (x - mean) ** 2)) / (n - 1)) : NaN, min: s[0] ?? NaN, max: s[n - 1] ?? NaN, median: quantile(s, .5), p10: quantile(s, .1), p90: quantile(s, .9), sum, rms: Math.sqrt(add(l.map(x => x * x)) / n), first: l[0] ?? NaN, last: l[n - 1] ?? NaN };
    },
    percentile(a, p) { return quantile(nums(a).filter(good).sort(up), Math.min(1, Math.max(0, arg(p, 50) / 100))); },
    polyfit(x, y, d) {                                 // solved for x from -1 to 1, then turned back into powers of the real x
      d = Math.min(6, Math.max(0, Math.trunc(arg(d, 1)))); const q = pairs(x, y), n = q.length, lo = Math.min(...q.map(p => p[0])), hi = Math.max(...q.map(p => p[0])), mid = (lo + hi) / 2, half = (hi - lo) / 2;
      const s = n > d && half > 0 ? solve(d + 1, (r, c) => add(q.map(([v, w]) => { const t = (v - mid) / half; return c > d ? t ** r * w : t ** (r + c); })), 1e-12) : null, c = Array(d + 1).fill(s ? 0 : NaN); let p = [1];
      s?.forEach((k, j) => { for (let i = 0; i <= j; i++) c[i] += k * p[i]; p = Array.from({ length: j + 2 }, (_, i) => ((p[i - 1] || 0) - (p[i] || 0) * mid) / half); });
      const [res, tot] = misses(q.map(p => p[1]), i => c.reduceRight((v, k) => v * q[i][0] + k, 0)); return { c, intercept: c[0], slope: d >= 1 ? c[1] : 0, r2: s ? tot > 0 ? 1 - res / tot : 1 : NaN, n };
    },
    fft(a, hz) {
      let l = nums(a), n = 1, sum = 0; if (l.length < 4) return { mag: [], hz: [], n: 0 }; while (n * 2 <= l.length && n < 2048) n *= 2; l = l.slice(-n); const full = l.filter(good), mean = add(full) / (full.length || 1), im = Array(n).fill(0); let was = mean;
      const re = l.map((x, i) => { const w = .5 - .5 * Math.cos(2 * Math.PI * i / (n - 1)); if (good(x)) was = x; sum += w; return (was - mean) * w; });
      for (let i = 1, j = 0; i < n; i++) { let b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) [re[i], re[j]] = [re[j], re[i]]; }
      for (let k = 2; k <= n; k *= 2) for (let i = 0; i < n; i += k) for (let j = 0; j < k / 2; j++) {
        const w = -2 * Math.PI * j / k, c = Math.cos(w), s = Math.sin(w), p = i + j, q = p + k / 2, r = re[q] * c - im[q] * s, t = re[q] * s + im[q] * c; re[q] = re[p] - r; im[q] = im[p] - t; re[p] += r; im[p] += t;
      }
      return { mag: Array.from({ length: n / 2 }, (_, i) => 2 * Math.hypot(re[i], im[i]) / (sum || 1)), hz: Array.from({ length: n / 2 }, (_, i) => i * arg(hz, 1) / n), n };
    },
    histogram(a, bins, lo, hi) {
      const l = nums(a).filter(good); bins = Math.min(200, Math.max(1, Math.trunc(arg(bins, 10)))); lo = arg(lo, l.length ? Math.min(...l) : 0); hi = arg(hi, l.length ? Math.max(...l) : 1); if (!(hi > lo)) hi = lo + 1; const count = Array(bins).fill(0);
      for (const x of l) { const k = x === hi ? bins - 1 : Math.trunc((x - lo) / (hi - lo) * bins); if (x >= lo && k < bins) count[k]++; } return { count, edge: Array.from({ length: bins + 1 }, (_, i) => lo + (hi - lo) * i / bins) };
    },
    smooth(a, w) { const l = nums(a), h = Math.max(0, Math.trunc(Math.trunc(arg(w, 5)) / 2)); return l.map((_, i) => { const q = l.slice(Math.max(0, i - h), i + h + 1).filter(good); return q.length ? add(q) / q.length : NaN; }); },
    corr(x, y) {
      const q = pairs(x, y), n = q.length, mid = i => add(q.map(p => p[i])) / n, mx = mid(0), my = mid(1), s = f => add(q.map(f)), xx = s(p => (p[0] - mx) ** 2), yy = s(p => (p[1] - my) ** 2);
      return n > 1 && xx > 0 && yy > 0 ? s(p => (p[0] - mx) * (p[1] - my)) / Math.sqrt(xx * yy) : NaN;
    },
    linfit(cols, y) {
      if (!Array.isArray(cols)) throw new TypeError('sci.linfit([x1, x2, ...], y): the first argument is a list of columns'); const k = cols.length; if (k < 1 || k > 6) throw new RangeError('sci.linfit takes 1 to 6 columns'); y = nums(y); cols = cols.map(nums);
      const q = y.map((v, i) => [v, ...cols.map(c => c[i])]).filter(r => r.every(good)), n = q.length, mid = cols.map((_, j) => add(q.map(r => r[j + 1])) / n), far = cols.map((_, j) => Math.max(0, ...q.map(r => Math.abs(r[j + 1] - mid[j]))));
      const rows = q.map(r => [1, ...cols.map((_, j) => (r[j + 1] - mid[j]) / far[j]), r[0]]), s = far.every(f => f > 0) && n > k + 1 ? solve(k + 1, (r, c) => add(rows.map(v => v[r] * v[c])), 1e-9 * n) : null, c = Array(k + 1).fill(NaN);
      if (s) { c[0] = s[0]; for (let j = 0; j < k; j++) { c[j + 1] = s[j + 1] / far[j]; c[0] -= c[j + 1] * mid[j]; } } const [res, tot] = misses(q.map(r => r[0]), i => add(c.map((v, j) => j ? v * q[i][j] : v)));
      return { c, r2: s && tot > 0 ? 1 - res / tot : NaN, std: s ? Math.sqrt(res / (n - k - 1)) : NaN, n };
    },
    ticks(lo, hi, want) {
      lo = arg(lo, 0); hi = arg(hi, 1); if (hi < lo) [lo, hi] = [hi, lo]; if (hi === lo) hi = lo + 1; const raw = (hi - lo) / Math.max(1, arg(want, 5)), e = 10 ** Math.floor(Math.log10(raw)), f = raw / e, step = (f < 1.5 ? 1 : f < 3 ? 2 : f < 7 ? 5 : 10) * e, out = [];
      for (let k = Math.ceil(lo / step - 1e-9); k * step <= hi + step * 1e-9 && out.length < 64; k++) out.push(Math.abs(k * step) < step * 1e-9 ? 0 : +(k * step).toPrecision(10)); return out;
    },
    interp(x, y, at) {
      const q = pairs(x, y); at = arg(at, NaN); if (!q.length || !good(at)) return NaN; if (at <= q[0][0]) return q[0][1]; const i = q.findIndex(p => at <= p[0]); if (i < 0) return q.at(-1)[1];
      const [a, b] = q[i - 1], [c, d] = q[i]; return c > a ? b + (d - b) * (at - a) / (c - a) : d;
    },
  };

  // ---- a loop that never ends stops with a message instead of freezing the page ----
  let until = 0, rounds = 0;
  const guard = line => { if ((++rounds & 255) === 0 && real.now() > until) { rounds = 0; throw Object.assign(new Error(ja ? 'くり返しが終わらないので止めました' : 'this loop took too long, so it was stopped'), { at: line, spent: 'time' }); } };
  const kids = n => Object.keys(n).flatMap(k => k === 'loc' ? [] : n[k]).filter(x => x && typeof x.type === 'string');
  const names = p => !p ? [] : p.type === 'Identifier' ? [p.name] : p.type === 'ObjectPattern' ? p.properties.flatMap(q => names(q.value || q.argument)) : p.type === 'ArrayPattern' ? p.elements.flatMap(names) : names(p.left || p.argument);
  const guarded = src => {
    const tree = real.parse(src, { ecmaVersion: 'latest', sourceType: 'script', allowAwaitOutsideFunction: true, locations: true }), out = [];
    const walk = n => {
      if (/^(For|While|DoWhile|ForIn|ForOf)Statement$/.test(n.type)) { const b = n.body, g = `__g(${n.loc.start.line});`; if (b.type === 'BlockStatement') out.push([b.start + 1, g]); else out.push([b.start, '{' + g], [b.end, '}']); }
      kids(n).forEach(walk);
    };
    const waits = n => n.type === 'AwaitExpression' || (n.type === 'ForOfStatement' && n.await) || (!/Function/.test(n.type) && kids(n).some(waits)), top = waits(tree); walk(tree);
    if (top) {                                         // it waits for something at its top, so it stands in a function. What it declares there is to be found on "window" all the same, as in a script
      const all = tree.body.flatMap(n => n.type === 'FunctionDeclaration' ? [n.id.name] : n.type === 'VariableDeclaration' ? n.declarations.flatMap(d => names(d.id)).filter(k => n.kind === 'var' || /^(draw|update)$/.test(k)) : []);
      out.push([tree.body.findLast(n => n.directive)?.end ?? 0, `;__own({${[...new Set(all)].map(k => `${k}: [() => ${k}, v => { ${k} = v; }]`).join(', ')}});`]);
    }
    let s = '', at = 0; for (const [p, t] of out.sort((a, b) => a[0] - b[0])) { s += src.slice(at, p) + t; at = p; } s += src.slice(at); return top ? `__main((async () => {${s}\n})());` : s;
  };

  // ---- what prelude.js calls __n: the part of the gadget that is written in C ----
  let ja = true, skew = 0, data = {}, stored = false, asks = [], count = 0, newest = 0, shaking = 0; const shared = new Map(), traces = new Map(), budget = new Map(), sounds = new Set(), wall = () => real.Date.now() + skew;
  const share = (k, x) => {                            // a value for all programs: a number, or anything else as JSON. A number leaves a trace, which car.history() gives back
    if (x === undefined) { shared.delete(k); traces.delete(k); return true; } if (!k || k.length > 39 || (!shared.has(k) && shared.size > 47) || (typeof x === 'string' && x.length > 4096)) return false; shared.set(k, x); if (typeof x !== 'number') return true;
    const l = traces.get(k) || [], t = now(); traces.set(k, l); newest = t; if (l.length && t - l.at(-1).t < 200) l.at(-1).v = x; else l.push({ t, v: x }); if (l.length > 1024) l.shift(); return true;
  };
  const store = o => { for (const k of Object.keys(o)) if (o[k] === null) delete data[k]; else data[k] = o[k]; stored = true; };
  // the gadget takes a notice every five seconds, a question to Muse every eight, and ignores the rest. The touches of a rehearsal (taps) don't count
  const allowed = name => {
    const m = own(GADGET.limits, name); if (!m || tapping) return true; const b = budget.get(name) || { left: m[0], at: now() }; b.left = Math.min(m[0], b.left + (now() - b.at) / m[1]); b.at = now(); budget.set(name, b);
    if (b.left >= 1) { b.left--; return true; } note('often', 'hana.' + name); return false;
  };
  // what a program may do besides drawing is shown, not done
  const show = (name, words = '') => { (news.acts ||= bare(null))[name] = String(words).slice(0, 200); };
  const ACTS = {
    beep: o => { also('beeps', [+o.hz || 0, Math.min(5000, +o.ms || 0), +o.volume || 0], 40); show('beep'); },
    sound: o => { const on = o.volume > 0, was = sounds.has(o.id); if (on && !was && sounds.size > 3) return; if (on) sounds.add(o.id); else sounds.delete(o.id); if (on && !was) show('sound'); (news.tones ||= bare(null))[o.id] = [String(o.type), +o.hz, +o.volume]; },
    refresh: o => { refresh = +o.s || 0; }, brightness: o => { if (o.value > 0) news.bright = bright = Math.max(5, Math.min(100, +o.value)); }, put: (o, text) => { store(o); also('puts', text, 20); show('put'); },
    notify: o => show('notify', [o.title, o.text].filter(Boolean).join(' / ')), ask: o => show('ask', o.text), mark: o => show('mark', o.text),
  };
  // parts plugged into the gadget: here is a Core2 with nothing plugged in
  const PINS = [26, 32, 33, 13, 14], CORE2 = { board: 'M5Stack Core2', parts: {}, ports: { A: { sda: 32, scl: 33 }, B: { in: 36, out: 26 }, C: { rx: 13, tx: 14 } }, pins: PINS };
  const hardware = (op, a, b) => {
    const bytes = (...l) => Uint8Array.from(l); note('parts'); if (op === 'info') return bytes(...[...JSON.stringify(CORE2)].map(x => x.charCodeAt(0))); if (op === 'scan' || op === 'take') return bytes();
    if (op === 'read' || op === 'write') return `0x${(+b).toString(16).padStart(2, '0')} didn't answer ${a === 1 ? 'at the red socket (port A). Nothing answers there: is the sensor plugged in all the way?' : 'inside the gadget.'}`;
    if (/^(mode|set|get|analog|pwm|leds)$/.test(op) && !PINS.includes(a) && a !== 36) return `pin ${a} belongs to the gadget: hw.pins`; if (op === 'get') return bytes(0); if (op === 'analog') return bytes(0, 0);
    if (!/^(mode|open|close)$/.test(op)) show('hw.' + op); return bytes();
  };
  // what the seat feels, in g
  const push = () => { const a = v.acc / 9.81, j = () => (Math.random() - .5) * .012; return none() || off() ? [0, .97, .24] : [.02 * Math.sin(time / 3) * (v.speed > 5) + j(), .97 + j() * (v.speed / 40), .24 - a + j()]; };
  const N = {
    trial: false, background: false, sci, now, signal, picture, hw: hardware, clock: () => skew, until() {}, miss() {}, has: name => can(String(name)), page: i => i <= 0 ? 'main' : undefined, data: () => JSON.stringify(data),
    load: () => JSON.stringify(order.storage || {}), save(s) { if (s.length > 16384) note('storage'); }, log(level, text) { if (said++ < 60) also('logs', [level, String(text).slice(0, 240)], 60); },
    act(name, text) { const o = JSON.parse(text); if (allowed(name)) own(ACTS, name) ? ACTS[name](o, text) : show(name); },
    fix(x, d) {                                        // toFixed(), rounded as the gadget rounds; undefined: the engine does it
      x = Number(x); d = d === undefined ? 0 : d | 0; if (!Number.isFinite(x)) return '--'; if (d < 0 || d > 6 || Math.abs(x) >= 2e9) return undefined;
      const v = Math.floor(Math.abs(x) * 10 ** d + .5), s = String(v).padStart(d + 1, '0'); return (x < 0 && v ? '-' : '') + (d ? `${s.slice(0, -d)}.${s.slice(-d)}` : s);
    },
    info: i => [F ? F.id : leaf ? LEAF : 'made-up', F ? F.words || F.id : leaf ? 'Nissan Leaf ZE1 (2018 and later), 40 kWh' : 'a made-up car that has every value', F ? F.kind : leaf ? 'electric' : 'plugin', ja ? 'ja' : 'en', 'km', 'C'][i] || '',
    raw(ecu, req, every) {
      const q = `${own(ECU, ecu.toUpperCase()) || ecu.toUpperCase()} ${req}`; if (!/^(21[0-9A-F]{2}|22[0-9A-F]{4}|0[19][0-9A-F]{2})$/.test(req)) return 'only read requests are allowed: 21xx or 22xxxx in upper-case hex, for example 2104 or 22121A';
      if (!F && !ASKED.has(q)) return "neither the car file nor a list of the car's computers names this request, and programs can't try numbers"; if (asks.length > 23) return 'too many raw reads at the same time: 24 at most';
      asks.push({ id: ++count, at: now() + 120, every: every * 1000, q }); return count;
    },
    unraw(id) { asks = asks.filter(a => a.id !== id); },
    file(name) { note('file', name); asks.push({ id: ++count, at: 0, name }); return count; }, image(name) { note('file', name); asks.push({ id: ++count, at: 0, image: name }); return count; },
    sget(k) { const x = shared.get(k); return typeof x === 'string' ? JSON.parse(x) : x; }, skeys: () => [...shared.keys()],
    sset(k, x) { const s = x === undefined || typeof x === 'number' ? x : JSON.stringify(x) ?? null; if (s !== null && share(k, s)) also('shared', [k, s], 200); else N.log('warn', `shared.${k} wasn't stored: at most 48 names, 4 KB each`); },
    dev(k) { const [ax, ay, az] = push(); return own({ battery: 100, usb: 1, phone: 1, volume: 60, brightness: bright, uptime: Math.floor(real.now() / 1000 + AT), ax, ay, az }, k) ?? NaN; },
    motion(n) {                                        // empty at first: it fills while it is being asked for
      shaking ||= real.now(); const l = Array.from({ length: Math.min(n >= 2 ? Math.min(512, n | 0) : 256, Math.floor((real.now() - shaking) / 10)) }, push); return { hz: 100, x: Float32Array.from(l, g => g[0]), y: Float32Array.from(l, g => g[1]), z: Float32Array.from(l, g => g[2]) };
    },
  };

  // ---- one run of one program ----
  let order = {}, begin = null, begun = 0, going = false, ready = false, dead = false, fresh = false, freshAt = 0, taps = 0, tapping = false, P = {}, script = '';
  const lineOf = e => e?.at || +(script && new RegExp(script.replace(/\W/g, '\\$&') + ':(\\d+)').exec(e?.stack || '')?.[1] || 0);
  const fail = e => { if (dead) return; dead = true; tell({ hana: 'error', message: String(e?.message || e).slice(0, 300), line: lineOf(e), spent: e?.spent || '', tapping }); };
  const call = (f, ms = 1200) => { if (dead) return; until = real.now() + ms; try { return f(); } catch (e) { fail(e); } };
  // a car with an engine is parked while others are charged. And one that doesn't even tell its speed has no file yet: nothing is ever read in it, and to the programs it is off, whatever it does (hana_main.c, rest)
  const set = to => { silent = !!F && !has.has('speed') && !F.unknown; scene = silent ? 'none' : engine && /^(charging|quick)$/.test(to) ? 'parked' : String(to || 'driving'); };
  const start = m => {
    order = m; ja = m.lang !== 'en'; from = AT + (+m.offset || 0) - real.now() / 1000; data = m.data && typeof m.data === 'object' ? m.data : {}; for (const [k, x] of m.shared) share(k, x);
    leaf = m.car?.id === LEAF; if (!leaf && m.car?.roles) { F = m.car; has = new Set(F.has || []); engine = F.engine ?? !/^(electric|plugin)$/.test(F.kind); } set(m.scene);
    if (m.hour !== undefined && m.hour !== null) { const d = new real.Date(), h = +m.hour; d.setHours(Math.floor(h), Math.round(h % 1 * 60), 0, 0); skew = d - real.Date.now(); }
    begin = () => { begin = null; begun = real.now(); call(world, 2500); };
    // the fonts that the run before this one drew with are here from the beginning
    if (m.fonts) { m.fonts.sheets.forEach(faces); for (const f of m.fonts.files) { files.set(f.url, []); for (const l of sheets.values()) for (const p of l) if (p.url === f.url) { p.asked = true; if (f.data) face(p, f.data); } } }
    if (!loading) begin();
  };
  const world = () => {
    const Clock = function Date(...a) { return new.target ? Reflect.construct(real.Date, a.length ? a : [wall()], new.target) : new real.Date(wall()).toString(); };
    Clock.prototype = put(real.Date.prototype, { constructor: Clock }); put(Clock, { now: wall, parse: real.Date.parse, UTC: real.Date.UTC });
    reading(); paper = new real.Canvas(W * S, H * S); screen = {}; const ctx = new Pen(paper, screen, true); put(screen, { getContext: () => ctx });
    for (const [k, n] of [['width', W], ['height', H]]) Object.defineProperty(screen, k, { get: () => n, set: () => ctx.reset(), configurable: true }); touched = false;
    const mine = all => { for (const [k, [get, set]] of Object.entries(all)) Object.defineProperty(G, k, { get, set, configurable: true, enumerable: true }); }; N.background = !!order.back;
    put(G, { Date: Clock, canvas: screen, ctx, __ctx: ctx, car, Path2D, OffscreenCanvas, __n: N, __g: guard, __own: mine });
    prelude(); P = { ready: G.__ready, fresh: G.__fresh, tick: G.__tick, touch: G.__touch, wants: G.__wants, event: G.__event, raw: G.__raw, file: G.__file, image: G.__image };
    let code; try { code = guarded(String(order.code)); } catch (e) { throw Object.assign(new Error(e.message), { at: e.loc?.line }); }
    // a real script, as on the gadget: "var x" is window.x, "let draw" is seen from outside, and every browser names the line of a mistake
    script = real.url(new real.Blob([code], { type: 'text/javascript' })); try { until = real.now() + 2500; real.load(script); } finally { real.drop(script); } laidFirst = laid; clothsFirst = cloths; going = true;
  };
  const turn = () => {                                 // what run() of hana_prog.c does: new values, answers that have come, draw() if there is something new, then timers and frames
    laid = laidFirst; cloths = clothsFirst; const t = now(); if (!ready) { ready = fresh = true; call(P.ready); } if (t - Math.floor(read) >= (refresh > 0 ? Math.max(500, refresh * 1000) : 1000)) { reading(); fresh = true; } if (t - freshAt >= 1000) fresh = true;
    for (const a of asks.filter(a => a.at <= t)) {
      if (a.every) a.at = t + a.every; else asks = asks.filter(x => x !== a); const d = a.q && answer(a.q); fresh = true;
      call(() => a.q ? P.raw(a.id, d, d ? undefined : 'there is no sample answer for this on the web') : a.image ? P.image(a.id, 0, 0) : P.file(a.id, null, 'the web preview has no files'));
    }
    if (stored) { stored = false; fresh = true; call(() => P.event('data')); }
    if (taps) { tapping = fresh = true; for (let n = 4; n--;) { const i = 20 - taps--, x = 32 + i % 5 * 64, y = 30 + Math.floor(i / 5) * 60; for (const k of ['down', 'up', 'tap']) call(() => P.touch(k, x, y)); } }
    if (fresh) { fresh = false; freshAt = t; call(() => P.fresh(t)); } call(() => P.tick(t)); if (tapping && !taps) { tapping = false; news.tapped = true; } complete();
  };
  const frame = new real.Canvas(W * S, H * S), frames = frame.getContext('2d');
  const ORDERS = {
    run: start, faces, file,
    tick() {
      if (going && !dead && !unpacking) turn(); const m = { hana: 'frame', waiting: waiting.size + loading, picture: null, ...news }; news = Object.create(null);      // picture has its place from the beginning: or a setter on Object.prototype gets the message
      if (touched && !order.back) try { touched = false; frames.globalCompositeOperation = 'copy'; frames.drawImage(paper, 0, 0); m.picture = frame.transferToImageBitmap(); } catch { /* the next one */ } tell(m, m.picture ? [m.picture] : []);
    },
    // another situation of the made-up car while the program goes on: so one sees what happens when charging ends or somebody brakes
    scene(m) { set(m.scene); trip = null; if (going) { reading(); fresh = true; } },
    touch(m) { if (ready && call(() => P.touch(m.kind, m.x, m.y))) fresh = true; },
    // all over the screen, as the gadget does in its rehearsal if the program listens to touches: does a finger bring a mistake to light?
    taps() { if (call(() => P.wants())) taps = 20; else news.tapped = true; },
    shared(m) { for (const [k, x] of m.list) share(k, x); }, puts(m) { for (const t of m.list) store(JSON.parse(t)); },
    parts(m) { let l = null; try { l = parts(String(m.code)); } catch { /* it doesn't parse: no parts */ } tell({ hana: 'parts', list: l }); },
  };

  // ---- for the workbench: which colours and words are in a program, and where ----
  const COLOR = /^(#[0-9a-f]{3,4}|#[0-9a-f]{6}|#[0-9a-f]{8}|(rgb|hsl)a?\([\d\s.,%/deg-]+\)|white|black|red|green|blue|yellow|orange|gold|cyan|magenta|pink|purple|gray|grey|lime|navy|teal|silver|brown|beige|ivory|tomato|crimson|salmon|coral|skyblue|deepskyblue|limegreen|orangered|hotpink|khaki|violet|indigo|turquoise)$/i;
  const parts = src => {
    const found = new Map(), put1 = (kind, value, n) => { const k = kind + value; if (!found.has(k)) found.set(k, { kind, value, at: [] }); found.get(k).at.push([n.start, n.end]); };
    const walk = (n, shown) => {
      if (!n || typeof n.type !== 'string') return;
      const s = n.type === 'Literal' && typeof n.value === 'string' ? n.value : n.type === 'TemplateLiteral' && !n.expressions.length ? n.quasis[0].value.cooked : null;
      if (s !== null) { if (COLOR.test(s.trim())) put1('color', s, n); else if (s.trim() && s.length <= 60 && (shown || /[\u{3040}-\u{30ff}\u{4e00}-\u{9fff}]/u.test(s)) && !/^[\w-]*$/.test(s) | shown) put1('text', s, n); return; }
      if (n.type === 'ImportExpression' || n.type === 'Property' && !n.computed) { walk(n.value); return; }
      if (n.type === 'CallExpression') { walk(n.callee); const name = n.callee.property && n.callee.property.name; n.arguments.forEach((a, i) => walk(a, /^(fillText|strokeText)$/.test(name) && i === 0)); return; }
      for (const k in n) { const v = n[k]; if (Array.isArray(v)) v.forEach(x => walk(x)); else if (v && typeof v === 'object' && k !== 'loc') walk(v); }
    };
    walk(real.parse(src, { ecmaVersion: 'latest', sourceType: 'script', allowAwaitOutsideFunction: true }));
    return [...found.values()];
  };
})();
