// SPDX-License-Identifier: MIT
// プログラムより先に動く下ごしらえ。Web ページの Canvas のつもりで書かれたコードが、そのまま動くようにする。
// __n: 本体（canvas_js.c）の関数。canvas・ctx・car・data・OffscreenCanvas は本体側で作ってある。
(() => {
  // 手元に持っておく: プログラムが const canvas = … と書くと、同じ名前の外の変数が隠れるため
  const n = __n, G = globalThis, canvas = G.canvas, ctx = G.ctx, OffscreenCanvas = G.OffscreenCanvas;
  const put = (o, all) => { for (const k of Object.keys(all)) Object.defineProperty(o, k, { value: all[k], writable: true, configurable: true, enumerable: false }); };
  const none = () => {};

  // ---- 試し描きで差し替える値（hana.screen の with）。車の値・時刻・触る場所・ほかのプログラムが置く値… ----
  let W = {}, skew = 0;                // skew: 時計をずらした分（ms）
  if (n.trial && n.with) try { W = JSON.parse(n.with) || {}; } catch { n.log('warn', '"with" must be a JSON object'); }
  if (typeof W !== 'object' || Array.isArray(W)) { n.log('warn', '"with" must be a JSON object'); W = {}; }
  const point = p => Array.isArray(p) ? p.map(Number) : p && typeof p === 'object' ? [+p.x, +p.y, ...(p.at >= 0 ? [+p.at] : [])] : [];
  const shape = w => {                 // 書き方のゆれを、1 つの形にそろえる
    if (Array.isArray(w.taps)) w.taps = (typeof w.taps[0] === 'number' ? [w.taps] : w.taps).map(point);
    if (w.hold) w.hold = point(w.hold);
    if (Array.isArray(w.drag) && typeof w.drag[0] === 'object') w.drag = w.drag.map(point).flat();
    if (w.accel && !Array.isArray(w.accel)) w.accel = [w.accel.x, w.accel.y, w.accel.z];
    if (typeof w.hour === 'string' && /^\d+:\d+/.test(w.hour)) { const [h, m] = w.hour.split(':'); w.hour = +h + m / 60; }
    if (w.answers) w.answers = Object.fromEntries(Object.entries(w.answers).map(([k, v]) => [k.trim().replace(/\s+/g, ' ').toUpperCase(), v]));
  };
  shape(W);
  const set_clock = w => {
    if (w.time === undefined && w.hour === undefined) return;
    const d = w.time !== undefined ? new Date(w.time) : new Date(), h = Number(w.hour);
    if (w.hour !== undefined && !(h >= 0 && h < 24)) n.log('warn', 'with.hour must be from 0 to 24, like 21.5');
    if (w.hour !== undefined && h >= 0 && h < 24) d.setHours(Math.floor(h), Math.round(h % 1 * 60), 0, 0);
    if (isNaN(d)) n.log('warn', 'with.time should look like "2026-12-26T21:30", with.hour like 21.5'); else skew = n.clock(+d);
  };
  set_clock(W);
  for (const k of Object.keys(W.shared || {})) n.sset(k, W.shared[k]);

  // ---- 数字と日付の書式（Intl は無いので、よく使う形だけ） ----
  // the language of whoever uses this gadget: for every date and number whose program doesn't say in which
  const tongue = () => (W.language ?? n.info(3)) === 'en' ? 'en-US' : 'ja-JP';
  const fixed = Number.prototype.toFixed, precise = Number.prototype.toPrecision;
  const group = s => s.replace(/^(-?\d+)/, m => m.replace(/\B(?=(\d{3})+$)/g, ','));
  const COIN = { JPY: '¥', CNY: '¥', USD: '$', EUR: '€', GBP: '£', KRW: '₩' };
  const UNIT = { kilometer: ' km', meter: ' m', centimeter: ' cm', mile: ' mi', 'kilometer-per-hour': ' km/h', 'mile-per-hour': ' mph', celsius: '°C', fahrenheit: '°F', degree: '°', percent: '%', kilogram: ' kg', gram: ' g', liter: ' L', hour: ' 時間| hr', minute: ' 分| min', second: ' 秒| sec', millisecond: ' ms', day: ' 日| days' };
  const number = (x, o, l) => {
    o = o || {};
    x = +x;
    if (!isFinite(x)) return '--';                       // まだ読めていない値
    l = String((Array.isArray(l) ? l[0] : l) || tongue());
    const ja = /^ja/i.test(l), pct = o.style === 'percent', coin = o.style === 'currency' && String(o.currency || 'JPY').toUpperCase();
    let tail = pct ? '%' : '', least = coin && !/JPY|KRW|VND/.test(coin) ? 2 : 0;
    if (o.style === 'unit') { const u = (UNIT[o.unit] ?? ' ' + o.unit).split('|'); tail = ja ? u[0] : u[1] ?? u[0]; }
    if (pct) x *= 100;
    if (o.notation === 'compact') {                      // 1.2万・12K
      const [k, w] = (ja ? [[1e12, '兆'], [1e8, '億'], [1e4, '万']] : [[1e12, 'T'], [1e9, 'B'], [1e6, 'M'], [1e3, 'K']]).find(v => Math.abs(x) >= v[0]) || [1, ''];
      x /= k; tail = w + tail; least = 0;
      if (o.maximumFractionDigits === undefined && !o.maximumSignificantDigits) x = Math.abs(x) < 100 ? +precise.call(x, 2) : Math.round(x);
    }
    if (o.maximumSignificantDigits) x = +precise.call(x, o.maximumSignificantDigits);
    let lo = o.minimumFractionDigits ?? Math.min(least, o.maximumFractionDigits ?? 9), hi = o.maximumFractionDigits ?? Math.max(lo, pct || coin ? least : o.maximumSignificantDigits ? 12 : 3);
    let s = n.fix(x, hi) ?? fixed.call(x, hi);
    if (hi > lo) { s = s.replace(/0+$/, ''); const have = (s.split('.')[1] || '').length; if (have < lo) s += '0'.repeat(lo - have); s = s.replace(/\.$/, ''); }
    if (/^-0(\.0*)?$/.test(s)) s = s.slice(1);
    if (o.minimumIntegerDigits) { const [a, b] = s.split('.'); s = a.padStart(o.minimumIntegerDigits, '0') + (b ? '.' + b : ''); }
    if (o.useGrouping !== false) s = group(s);
    const sep = /^(de|es|it|pt|nl|id|tr|vi|da|el)/i.test(l) ? '.,' : /^(fr|ru|uk|pl|cs|sv|nb|no|fi|hu|bg)/i.test(l) ? '\u00a0,' : '';
    if (sep) s = s.replace(/[.,]/g, c => sep[c === ',' ? 0 : 1]);
    if (coin) { const c = ja && coin === 'JPY' ? '￥' : COIN[coin] || coin + '\u00a0'; if (sep) tail = '\u00a0' + c; else s = s.replace(/^-?/, m => m + c); }
    if (o.signDisplay === 'always' || (o.signDisplay === 'exceptZero' && x)) s = (x > 0 ? '+' : '') + s;
    return s + tail;
  };
  put(Number.prototype, {
    toFixed(d) { return n.fix(this, d) ?? fixed.call(+this, d); },
    toPrecision(d) { const x = +this; return isFinite(x) ? precise.call(x, d) : '--'; },
    toLocaleString(l, o) { return number(this, o, l); },
  });
  const WD = [...'日月火水木金土'], WE = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];
  const MO = ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December'];
  const two = x => String(x).padStart(2, '0');
  const dates = new Map();      // 1 秒のうちは同じ答え（組み立てに数 ms かかるので）
  const dateText = (d, l, o, kind) => {
    if (isNaN(d)) return '--';
    const key = kind + (l || '') + (o ? JSON.stringify(o) : ''), sec = Math.floor(d / 1000), had = dates.get(key);
    if (had && had.sec === sec) return had.text;
    if (dates.size > 40) dates.clear();
    const text = dateMake(d, l, o, kind);
    dates.set(key, { sec, text });
    return text;
  };
  // よその時刻。夏時間は、いまの決まりで: u 北米 / e ヨーロッパ / a オーストラリア / n ニュージーランド
  const ZONES = 'Honolulu-600 Anchorage-540u Los_Angeles-480u Vancouver-480u Denver-420u Phoenix-420 Chicago-360u New_York-300u Toronto-300u Sao_Paulo-180 London0e Lisbon0e Dublin0e Paris60e Berlin60e Rome60e Madrid60e Amsterdam60e Brussels60e Zurich60e Vienna60e Prague60e Warsaw60e Stockholm60e Oslo60e Copenhagen60e Athens120e Helsinki120e Cairo120 Johannesburg120 Istanbul180 Moscow180 Dubai240 Karachi300 Kolkata330 Calcutta330 Dhaka360 Bangkok420 Jakarta420 Ho_Chi_Minh420 Shanghai480 Hong_Kong480 Taipei480 Singapore480 Manila480 Perth480 Seoul540 Tokyo540 Brisbane600 Sydney600a Melbourne600a Auckland720n';
  const sunday = (y, m, k) => { const d = new Date(Date.UTC(y, m, 1)), f = (7 - d.getUTCDay()) % 7 + 1; return Date.UTC(y, m, k > 0 ? f + (k - 1) * 7 : f + 7 * Math.floor((new Date(Date.UTC(y, m + 1, 0)).getUTCDate() - f) / 7)); };   // k 番目の日曜（0: 最後の）
  const H = 3600000;
  const zone = (z, t) => {             // その時刻の、UTC からのずれ（分）。知らなければ undefined
    if (/^(utc|gmt|etc\/(utc|gmt))$/i.test(z)) return 0;
    const f = /^([+-])(\d\d):?(\d\d)$/.exec(z);
    if (f) return (f[1] === '-' ? -1 : 1) * (f[2] * 60 + +f[3]);
    const m = new RegExp(`(?:^| )${String(z).split('/').pop().replace(/\W/g, '')}(-?\\d+)([uean]?)`, 'i').exec(ZONES);
    if (!m) return undefined;
    const std = +m[1], y = new Date(t).getUTCFullYear(), at = std * 60000;
    const summer = m[2] === 'u' ? t >= sunday(y, 2, 2) + 2 * H - at && t < sunday(y, 10, 1) + H - at : m[2] === 'e' ? t >= sunday(y, 2, 0) + H && t < sunday(y, 9, 0) + H
      : m[2] === 'a' ? t < sunday(y, 3, 1) + 2 * H - at || t >= sunday(y, 9, 1) + 2 * H - at : m[2] === 'n' ? t < sunday(y, 3, 1) + 2 * H - at || t >= sunday(y, 8, 0) + 2 * H - at : false;
    return std + (summer ? 60 : 0);
  };
  // the gadget's own zone is the phone's; it knows only how far that is from UTC
  const here = () => { const m = -new Date().getTimezoneOffset(), a = Math.abs(m); return m === 540 ? 'Asia/Tokyo' : m ? (m < 0 ? '-' : '+') + two(Math.floor(a / 60)) + ':' + two(a % 60) : 'UTC'; };
  const dateMake = (d, l, o, kind) => {
    if (o && o.timeZone) {
      const off = zone(o.timeZone, +d);
      if (off === undefined) n.log('warn', `timeZone "${o.timeZone}" isn't known here: this shows the gadget's own time. Use a big city such as Europe/Paris, or an offset such as "+02:00"`);
      else d = new Date(+d + (off + d.getTimezoneOffset()) * 60000);
    }
    l = String((Array.isArray(l) ? l[0] : l) || tongue());
    const ja = /^(ja|zh)/i.test(l), us = /^en(-(US|CA|AU|NZ|PH|IN))?$/i.test(l), iso = /^(sv|lt|en-CA|fr-CA)/i.test(l);   // us: 12 時間制で、月が先。iso: 2026-12-24
    o = { ...o };
    const era = /ca-japanese/.test(l) || o.calendar === 'japanese';
    if (o.dateStyle || o.timeStyle) {
      if (o.dateStyle) { o.year = 'numeric'; o.month = /long|full/.test(o.dateStyle) ? 'long' : 'numeric'; o.day = 'numeric'; if (o.dateStyle === 'full') o.weekday = 'long'; }
      if (o.timeStyle) { o.hour = 'numeric'; o.minute = '2-digit'; if (o.timeStyle !== 'short') o.second = '2-digit'; }
    }
    const hasD = o.year || o.month || o.day || o.weekday, hasT = o.hour || o.minute || o.second;
    if (kind !== 'time' && !hasD && !(kind === 'any' && hasT)) o.year = o.month = o.day = 'numeric';
    if (kind !== 'date' && !hasT && !(kind === 'any' && hasD)) { o.hour = 'numeric'; o.minute = o.second = '2-digit'; }
    const z = (v, w) => w === '2-digit' ? two(v) : String(v);
    let a = '', t = '';
    let y = o.year && (o.year === '2-digit' ? two(d.getFullYear() % 100) : d.getFullYear());
    const m = d.getMonth(), wd = d.getDay();
    if (ja) {
      const word = /long|short|narrow/.test(o.month || '');
      if (era && y) {                  // 和暦
        const k = d.getFullYear() * 10000 + (m + 1) * 100 + d.getDate(), [from, name, letter] = [[20190501, '令和', 'R'], [19890108, '平成', 'H'], [19261225, '昭和', 'S'], [19120730, '大正', 'T'], [0, '明治', 'M']].find(e => k >= e[0]);
        const v = d.getFullYear() - (from ? Math.floor(from / 10000) : 1868) + 1, long = word || o.era || (!o.month && !o.day);
        y = long ? name + (v === 1 ? '元' : v) : letter + v;
      }
      if (word) a = (y ? y + '年' : '') + (m + 1) + '月' + (o.day ? d.getDate() + '日' : '');
      else if (o.year || o.month || o.day) {
        const p = [y, o.month && z(m + 1, o.month), o.day && z(d.getDate(), o.day)].filter(v => v !== undefined);
        a = p.length === 1 ? p[0] + (o.day ? '日' : o.month ? '月' : '年') : p.join('/');
      }
      if (o.weekday) a += !a ? (o.weekday === 'long' ? WD[wd] + '曜日' : WD[wd]) : o.weekday === 'long' ? WD[wd] + '曜日' : `(${WD[wd]})`;
    } else {
      const word = /long|short|narrow/.test(o.month || ''), mon = o.month === 'long' ? MO[m] : MO[m].slice(0, 3);
      if (iso && !word) a = [y, o.month && two(m + 1), o.day && two(d.getDate())].filter(v => v !== undefined).join('-');
      else if (word) a = us ? [mon + (o.day ? ' ' + d.getDate() : ''), y].filter(Boolean).join(o.day ? ', ' : ' ') : [o.day && d.getDate(), mon, y].filter(Boolean).join(' ');
      else { const md = [o.month && z(m + 1, o.month), o.day && z(d.getDate(), o.day)]; a = [...(us ? md : md.reverse()), y].filter(v => v !== undefined).join(/^(de|ru|pl|cs|fi|nb|da|tr|uk)/i.test(l) ? '.' : '/'); }
      if (o.weekday) a = (o.weekday === 'long' ? WE[wd] : WE[wd].slice(0, 3)) + (a ? ', ' + a : '');
    }
    if (o.hour || o.minute || o.second) {
      const h12 = o.hour12 ?? (o.hourCycle ? /12|11/.test(o.hourCycle) : us), hh = d.getHours(), h = h12 ? hh % 12 || 12 : hh;
      const p = [];
      if (o.hour) p.push(z(h, o.hour));
      if (o.minute) p.push(o.hour || o.minute === '2-digit' ? two(d.getMinutes()) : String(d.getMinutes()));
      if (o.second) p.push(o.minute || o.second === '2-digit' ? two(d.getSeconds()) : String(d.getSeconds()));
      t = p.join(':');
      if (o.hour && h12) t = ja ? (hh < 12 ? '午前' : '午後') + t : t + (hh < 12 ? ' AM' : ' PM');
    }
    return a && t ? a + (ja || iso ? ' ' : ', ') + t : a || t;
  };
  put(Date.prototype, {
    toLocaleTimeString(l, o) { return dateText(this, l, o, 'time'); },
    toLocaleDateString(l, o) { return dateText(this, l, o, 'date'); },
    toLocaleString(l, o) { return dateText(this, l, o, 'any'); },
  });
  put(G, {
    Intl: {
      DateTimeFormat: function (l, o) {
        const make = (d, how) => dateText(d === undefined ? new Date() : new Date(d), l, how, how && (how.hour || how.minute || how.second || how.timeStyle) ? 'any' : 'date');
        const parts = d => ['year', 'month', 'day', 'weekday', 'hour', 'minute', 'second'].filter(k => o ? o[k] : /^(y|m\w*th|day)/.test(k)).flatMap((k, i) => {      // 1 つずつ作って並べる
          const s = make(d, { [k]: o ? o[k] : 'numeric', timeZone: o && o.timeZone, hour12: false }), v = /^(weekday|month)$/.test(k) && !/^\d/.test(s) ? s : (/\d+/.exec(s) || [s])[0];
          return [...(i ? [{ type: 'literal', value: /minute|second/.test(k) ? ':' : k === 'hour' ? ' ' : '/' }] : []), { type: k, value: /minute|second/.test(k) ? two(v) : v }];
        });
        return { format: d => make(d, o), formatToParts: parts, formatRange: (a, b) => make(a, o) + '～' + make(b, o), resolvedOptions: () => ({ locale: String((Array.isArray(l) ? l[0] : l) || tongue()), timeZone: (o && o.timeZone) || here() }) };
      },
      NumberFormat: function (l, o) { return { format: x => number(x, o, l), resolvedOptions: () => ({ locale: l || tongue(), ...o }) }; },
      PluralRules: function (l) { return { select: x => x === 1 && !/^(ja|zh|ko)/i.test(l || tongue()) ? 'one' : 'other' }; },
      ListFormat: function (l, o) { return { format: v => { v = [...v]; const ja = /^ja/i.test(l || tongue()), or = o && o.type === 'disjunction'; return ja ? v.join(or ? '、または' : '、') : v.length < 3 ? v.join(or ? ' or ' : ' and ') : v.slice(0, -1).join(', ') + (or ? ', or ' : ', and ') + v[v.length - 1]; } }; },
      RelativeTimeFormat: function (l, o) {
        const ja = /^ja/i.test(l || tongue()), JA = { second: '秒', minute: '分', hour: '時間', day: '日', week: '週間', month: 'か月', quarter: '四半期', year: '年' };
        const near = { 'day-1': '昨日|yesterday', day0: '今日|today', day1: '明日|tomorrow', 'week-1': '先週|last week', week0: '今週|this week', week1: '来週|next week', 'month-1': '先月|last month', month0: '今月|this month', month1: '来月|next month', 'year-1': '昨年|last year', year0: '今年|this year', year1: '来年|next year' };
        return { format: (v, u) => { u = String(u).replace(/s$/, ''); const w = o && o.numeric === 'auto' && near[u + v]; if (w) return w.split('|')[ja ? 0 : 1]; const k = Math.abs(v), s = number(k, {}, l); return ja ? `${s} ${JA[u] || u}${v < 0 || Object.is(v, -0) ? '前' : '後'}` : v < 0 ? `${s} ${u}${k === 1 ? '' : 's'} ago` : `in ${s} ${u}${k === 1 ? '' : 's'}`; } };
      },
    },
  });

  // ---- 時計とタイマー。本体が __tick(今) を呼ぶ。返り値は次に起こしてほしいまでの ms（-1: 用なし） ----
  let seq = 0, frames = [], running = [];
  const timers = new Map();
  // 本体も draw()・update() を呼ぶ。プログラムが自分でも回していると二重になるので、次の 3 つで避ける
  //   1. 本体から呼ばれた draw が「次の draw」を予約しても、もう予約があるなら増やさない（増やすと、1 秒ごとに回る輪が 1 本ずつ増えて、どんどん速くなる）
  //   2. 次のコマに draw そのものが予約してあれば、本体からは呼ばない（すぐ描かれる）
  //   3. 自分の輪で update() を回しているなら、本体からは呼ばない（update(dt) の計算が余分に進む）
  let waits = false;
  let host = false;                    // 本体が draw()・update() を呼んでいる最中か
  const text = f => String(f);
  // Whether a function calls draw() or update(), or hands it on (requestAnimationFrame(draw), setTimeout(draw, 100)), is read in its text, but not in its remarks and not between quotes: "// update() runs often", 'last update (km)'
  const CALLS = { draw: /(?<![.\w$])draw\s*\(/, update: /(?<![.\w$])update\s*\(/ }, HANDS = /(?<![.\w$])(draw|update)\s*[(),]/;
  const UNSAID = /\/\*[^]*?\*\/|\/\/.*|'[^'\\\n]*(?:\\.[^'\\\n]*)*'|"[^"\\\n]*(?:\\.[^"\\\n]*)*"|`[^`\\]*(?:\\.[^`\\]*)*`/g, spoken = s => s.replace(UNSAID, m => m[0] === '`' ? (m.match(/\$\{[^}]*\}/g) || []).join(' ') : ' '), says = (s, how) => how.test(s) && how.test(spoken(s));
  const leads = (f, name, to) => f === to || says(text(f), CALLS[name]);      // calling it ends in that function
  const only = (f, to) => f === to || /^(async\s*)?(function\s*\w*)?\s*\(?\w*\)?\s*(=>)?\s*\{?\s*draw\([^()]*\);?\s*\}?$/.test(text(f));
  const looping = (name, to) => frames.some(x => leads(x.f, name, to)) || [...timers.values()].some(t => (t.every || /\b(setTimeout|requestAnimationFrame)\b/.test(text(t.f))) && leads(t.f, name, to));

  // The gadget calls draw() and update() again and again. If such a call begins a loop ("draw() { render(); }" and "render() { ...; setTimeout(render, 100); }"), each call would begin one more, and the screen would run faster and faster.
  // So a timer or frame is left out if a loop through the same function waits already. Whatever is left out by mistake is a notice that never goes or a warning that never comes. Therefore two things have to be true:
  //   1. the last two calls have asked for this function: the program begins its loop in every draw(), and it isn't that something has just happened
  //   2. it is a loop: the way of the one that waits, from one function to the next, goes round; or every call from the first one on has asked for it, and it sets itself again. A timer that somebody asks for in passing
  //      (() => notes.shift()) is none, however often it is asked for
  // With draw() and update() themselves nothing is lost, because the gadget calls them every second anyway: there it is enough that one waits.
  // Functions are told apart like this: a named one, also behind a small wrapper (() => requestAnimationFrame(render)) or bound to an object, by itself; one without a name that leads to draw() or update() by its text; any other by
  // itself, so that five clouds, each begun by draw(), stay five
  let link = null, round = 0, ids = 0, mine = null;    // link: the timer or frame that is running. round: how often the gadget has called. mine: the names that were there before the program
  const numbers = new WeakMap(), bound = new WeakMap(), again = new WeakMap(), asked = new Map(), commons = new Map(), main = { draw: '', update: '' }, look = G.eval;
  const thing = o => Object(o) === o, numbered = o => { if (!thing(o)) return typeof o + String(o); let i = numbers.get(o); if (!i) numbers.set(o, i = ++ids); return i; };
  const own = k => { if (mine.has(k)) return; try { return G[k] ?? look(k); } catch { return; } };       // something of the program, by its name. look: "let" and "const" at the top
  const bind = Function.prototype.bind;      // this.loop.bind(this) is a new function each time: what it stands for is kept
  put(Function.prototype, { bind(self, ...a) { const f = Reflect.apply(bind, this, [self, ...a]); if (!a.length) bound.set(f, [this, self]); return f; } });
  // Whether a text speaks only of names at the top, its arguments and its own "const": then it is the same function wherever it was made. () => { lamp.on = false; draw(); } inside light(lamp) isn't
  const LANGUAGE = /^(?:if|else|for|while|do|of|in|return|break|continue|const|let|var|function|async|await|new|typeof|true|false|null)$/, NAMES_IN = /(?<![.\w$\u0080-\uffff])[A-Za-z_$\u0080-\uffff][\w$\u0080-\uffff]*/g;
  const common = s => {
    let v = commons.get(s); if (v !== undefined) return v; if (commons.size > 40) commons.clear();
    const t = spoken(s), inside = [...(/^(?:async\s+)?(?:function\s*[\w$]*\s*)?\(?([^()=]*)\)?\s*(?:=>|\{)/.exec(t)?.[1] || '').match(NAMES_IN) || [], ...[...t.matchAll(/\b(?:const|let|var)\s[^;\n]*/g)].flatMap(m => [...m[0].matchAll(/([\w$\u0080-\uffff]+)\s*=(?![=>])/g)].map(m => m[1]))];
    v = [...new Set(t.match(NAMES_IN))].every(k => { if (LANGUAGE.test(k) || inside.includes(k) || k in G) return true; try { look(k); return true; } catch { return false; } }); commons.set(s, v); return v;
  };
  const WRAP = /^(?:function\s*)?\(?\s*([\w$]*)\s*\)?\s*(?:=>)?\s*\{?\s*(?:(?:requestAnimationFrame|setTimeout)\(\s*([A-Za-z_$][\w$.]*)\s*(?:,\s*[\d.]+\s*)?\)|([A-Za-z_$][\w$.]*)\(\s*\1\s*\))\s*;?\s*\}?$/;
  const aim = x => {                   // which function this comes to: x.to, and a word for it that is the same for the same one. With a blank in front: words that can stand for several things
    const f = x.to = x.f, w = bound.get(f); if (w) { x.to = w[0]; return thing(w[1]) ? numbered(w[0]) + '@' + numbered(w[1]) : numbered(w[0]); } if (f.name) return numbered(f);
    const s = text(f), m = s.length < 120 && WRAP.exec(s.replace(/\s+/g, ' ')), l = m ? (m[2] || m[3]).split('.') : [];
    if (/^(window|self|globalThis)$/.test(l[0])) l.shift();
    const [a, b, c] = l, o = a && a !== 'this' && !c && own(a), g = thing(o) && (b ? o[b] : o);
    if (typeof g === 'function') { x.to = g; return b ? numbered(o) + '.' + b : numbered(o); }
    return (s.includes('draw') || s.includes('update')) && says(s, HANDS) ? common(s) ? s : ' ' + s : numbered(f);
  };
  const sets = f => {                  // it sets itself again: its own name stands behind a setTimeout or requestAnimationFrame
    let v = again.get(f); if (v !== undefined) return v;
    const s = spoken(text(f)), i = s.search(/setTimeout|requestAnimationFrame/); again.set(f, v = i >= 0 && !!f.name && new RegExp('(?<![\\w$])' + String(f.name).replace(/\W/g, '\\$&') + '(?![\\w$])').test(s.slice(i))); return v;
  };
  const round_and_round = (o, k, least) => {     // the last steps of its way go round, by way of k: a a a, a b a b, a b c a b c. Two alike can be chance: function drop() { notes.shift(); draw(); }, and that draw() has something new to say
    const w = [...o.way, o.aim], n = w.length;
    for (let p = 1; 2 * p <= n; p++) { const m = Math.max(2 * p, least); if (m <= n && w.indexOf(k, n - p) >= 0 && w.slice(p - m).every((v, i) => v === w[n - m + i])) return true; }
    return false;
  };
  const usual = k => {                 // 0: no. 1: the last two calls have asked for it. 2: every call from the first or second one on, three at least, or the last eight
    let a = asked.get(k); if (host && a?.[0] !== round) asked.set(k, a = [round, a && a[0] === round - 1 ? a[1] + 1 : 1]);
    return !a || a[1] < 2 || round - a[0] > 1 ? 0 : a[1] > 2 && a[1] > Math.min(7, a[0] - 2) ? 2 : 1;
  };
  const joins = (x, ms, args) => {     // x: a new one. Gives the one that waits already and stands for it
    const up = host ? null : link, k = x.aim = aim(x) + (args.length ? `(${args.map(numbered)})` : ''), self = k === main.draw || k === main.update, much = usual(k), words = k[0] === ' ', sure = much > 1 && (words || !/^\d/.test(k) || sets(x.to)), often = sure || much && !words; let had;
    x.way = up ? [...up.way.slice(-6), up.aim] : [];
    if (often || self) for (const l of [timers.values(), frames, running]) for (const o of l) {
      const same = o.aim === k; if (o.ran || o.every !== x.every || !(x.every ? same : same && (sure || self && host || often && timers.size > 190) || (often || same) && round_and_round(o, k, self ? 2 : 3))) continue;
      if (!had) had = o; else if (same && (x.every || sure)) timers.delete(o.id);
    }
    if (had && !had.every && had.aim === k) had.at = Math.min(had.at, n.now() + ms); return had;      // it comes when the first of the two would
  };
  const anew = x => { if (timers.delete(x.id)) timers.set(++seq, x); else seq++; return x.id = seq; };      // what stands for a new one gets a new number: whoever cancels the old one afterwards doesn't end the loop
  const watches = new WeakSet();       // what car.watch gives back. clearInterval(it) ends it, too: many programs do that, and it would go on asking the car without a word
  const gone = id => { if (typeof id === 'function') { if (watches.has(id)) id(); return; } timers.delete(id); frames = frames.filter(x => x.id !== id); for (const x of running) if (x.id === id) x.f = none; };      // timers and frames are numbered together: a frame that joins a loop which waits in a timer gets a timer's number
  const go = (x, ...a) => { link = x; try { x.f(...a); } finally { link = null; } };
  const later = (f, ms, every, args) => {
    if (typeof f !== 'function') throw new TypeError('the first argument of setTimeout/setInterval must be a function');
    ms = Math.max(every ? 20 : 0, +ms || 0);
    const x = { id: 0, f, at: 0, every: every ? ms : 0, args }, had = joins(x, ms, args);
    if (had) return anew(had);
    if (timers.size > 200) throw new RangeError('too many timers: over 200 are waiting');
    x.id = ++seq; x.at = n.now() + ms; timers.set(seq, x);
    return seq;
  };
  put(G, {
    setTimeout: (f, ms, ...a) => later(f, ms, false, a),
    setInterval: (f, ms, ...a) => later(f, ms, true, a),
    clearTimeout: gone, clearInterval: gone,
    requestAnimationFrame: f => { if (typeof f !== 'function') throw new TypeError('requestAnimationFrame needs a function'); const x = { id: 0, f, at: 0, every: 0, args: [] }, had = joins(x, 0, x.args) || (host && frames.find(o => o.f === f)); if (had) return anew(had); x.id = ++seq; frames.push(x); return seq; },
    cancelAnimationFrame: gone,
    performance: { now: () => n.now() },
    queueMicrotask: f => { Promise.resolve().then(f); },
  });
  const on = new Map();   // イベント名 → {f, once} の列
  const listen = (type, f, o) => { type = String(type); const a = on.get(type) || []; if ((typeof f === 'function' || (f && f.handleEvent)) && !a.some(x => x.f === f)) on.set(type, [...a, { f, once: !!(o && o.once) }]); };
  const unlisten = (type, f) => { type = String(type); on.set(type, (on.get(type) || []).filter(x => x.f !== f)); };
  const owners = [];      // onclick などを持てるもの
  const fire = (type, e) => {
    let hit = false;
    for (const { f, once } of on.get(type) || []) { hit = true; if (once) unlisten(type, f); if (typeof f === 'function') f.call(canvas, e); else f.handleEvent(e); }
    for (const o of owners) { const f = o['on' + type]; if (typeof f === 'function') { hit = true; f.call(o, e); } }
    return hit;
  };
  const event = (type, x, y, extra) => {
    const p = { identifier: 0, clientX: x, clientY: y, pageX: x, pageY: y, screenX: x, screenY: y, target: canvas };
    return { type, x, y, offsetX: x, offsetY: y, layerX: x, layerY: y, ...p, button: 0, buttons: 1, pointerId: 1, pointerType: 'touch', isPrimary: true, touches: [p], targetTouches: [p], changedTouches: [p],
      timeStamp: n.now(), currentTarget: canvas, defaultPrevented: false, preventDefault: none, stopPropagation: none, stopImmediatePropagation: none, ...extra };
  };
  const NAMES = { down: ['pointerdown', 'mousedown', 'touchstart'], move: ['pointermove', 'mousemove', 'touchmove'], up: ['pointerup', 'mouseup', 'touchend'], tap: ['click'], hold: ['contextmenu'] };   // hold: 長押し
  // draw(t) のほか、draw(ctx, t) や draw({ctx, car}) のような書き方でも動くように、引数の名前を見て渡す。dt: 前に呼んでからの秒
  const wanted = new WeakMap(), called = new WeakMap();
  const given_to = (f, t) => {
    let names = wanted.get(f);
    if (names === undefined) {
      const m = /^(?:async\s+)?(?:([\w$]+)\s*=>|(?:function\s*\*?\s*[\w$]*)?\s*(?:[\w$]+\s*)?\(\s*(\{[^}]*\}|[^)]*)\))/.exec(text(f)), list = m ? m[1] || m[2] || '' : '';
      names = list[0] === '{' ? '{' : list.split(',').map(s => s.trim().split('=')[0].trim()).filter(Boolean);
      wanted.set(f, names);
    }
    const last = called.get(f), dt = last === undefined ? 0.05 : Math.min(5, Math.max(0.001, (t - last) / 1000));
    called.set(f, t);
    const all = k => /^(c|g|ctx|context|gfx|g2d)$/i.test(k) ? ctx : /^(cv|canvas)$/i.test(k) ? canvas : /^(car|data|shared|device|hana|leaf|sci)$/.test(k) ? G[k] : /^(w|width)$/i.test(k) ? canvas.width : /^(h|height)$/i.test(k) ? canvas.height : /^(dt|delta|deltatime|elapsed)$/i.test(k) ? dt : t;
    return names === '{' ? [{ ctx, context: ctx, canvas, car: G.car, data: G.data, shared: G.shared, device: G.device, hana: G.hana, leaf: G.hana, sci: G.sci, t, time: t, now: t, dt, w: canvas.width, h: canvas.height, width: canvas.width, height: canvas.height }] : names.length ? names.map(all) : [t];
  };
  const call_as_host = (name, f, t) => { main[name] = String(numbered(f)); host = true; try { f(...given_to(f, t)); } finally { host = false; } };
  put(G, {
    __tick(now) {
      if (timers.size) for (const [id, t] of [...timers].filter(x => x[1].at <= now).sort((a, b) => a[1].at - b[1].at)) {     // 時刻の早い順
        if (!timers.has(id)) continue;
        if (t.every) t.at = Math.max(t.at + t.every, now + 1); else timers.delete(id);
        go(t, ...t.args);
      }
      running = frames;
      frames = [];
      try { for (let i = 0; i < running.length; i++) { running[i].ran = true; go(running[i], now); } } finally { running = []; }
      present();
      if (frames.length) return 0;
      let next = -1;
      for (const t of timers.values()) { const w = Math.max(1, t.at - n.now()); if (next < 0 || w < next) next = w; }
      return next;
    },
    // 触った: 受け取る関数があれば true（無ければ本体がページ送りに使う）
    __touch(kind, x, y) {
      let hit = false;
      for (const t of NAMES[kind] || []) {
        const e = event(t, x, y);
        if (kind === 'up') { e.touches = e.targetTouches = []; e.buttons = 0; }
        if (fire(t, e)) hit = true;
      }
      return hit;
    },
    __drags() { return NAMES.move.some(t => (on.get(t) || []).length || owners.some(o => typeof o['on' + t] === 'function')); },
    __wants() { return Object.keys(NAMES).some(k => NAMES[k].some(t => (on.get(t) || []).length || owners.some(o => typeof o['on' + t] === 'function'))); },
    __event(type, detail) {
      if (type === 'data') G.__data();
      if (type === 'hide' || type === 'show') {                    // ページが見えなくなる・戻る。見えない間は止まっている
        document.hidden = type === 'hide'; document.visibilityState = document.hidden ? 'hidden' : 'visible';
        fire(document.hidden ? 'pagehide' : 'pageshow', event(type, 0, 0));
        type = 'visibilitychange';
      }
      return fire(type, { ...event(type, 0, 0), detail });
    },
    // 読み込みのあと: ページを開いたときの合図
    __ready() {
      document.readyState = 'complete'; fire('DOMContentLoaded', event('DOMContentLoaded', 0, 0)); fire('load', event('load', 0, 0));
      let at = 500;            // with の taps・hold・drag を、順に 0.4 秒おきに
      const touch = (k, x, y) => { if (raw_touch(k, x, y)) G.__fresh(n.now()); }, raw_touch = G.__touch, step = (f, ms, when) => { if (when >= 0) { later(f, when * 1000, false, []); at = Math.max(at, when * 1000 + ms); } else { later(f, at, false, []); at += ms; } };      // 本体と同じに、受け取られたらすぐ描き直す
      for (const [x, y, when] of W.taps || []) step(() => { touch('down', x, y); touch('up', x, y); touch('tap', x, y); }, 400, when);      // 3 つ目があれば、その秒に
      if (W.hold) { const [x, y] = W.hold; step(() => touch('down', x, y), 700); step(() => { touch('hold', x, y); touch('up', x, y); }, 400); }
      if (W.drag) { const [x, y, x1, y1] = W.drag; step(() => touch('down', x, y), 60); for (let i = 1; i <= 8; i++) step(() => touch('move', x + (x1 - x) * i / 8, y + (y1 - y) * i / 8), 60); step(() => touch('up', x1, y1), 400); }
      // with の then: [{at: 3, state: 'charging'}, …] その秒に、値を差し替える
      let last = 0;
      for (const s of Array.isArray(W.then) ? W.then : []) {
        const ms = Math.max(0, +s.at || 0) * 1000;
        later(() => { G.__pretend(s); G.__fresh(n.now()); }, ms, false, []);
        last = Math.max(last, ms + 1500);
      }
      if (at > 500 || last) n.until(Math.max(at + 300, last));
    },
    // いちばん外で await しているプログラム: 終わるまで待つ（draw が使う変数が、まだ無いので）
    __main(p) { waits = true; p.then(() => { waits = false; G.__fresh(n.now()); }, e => { waits = false; later(() => { throw e; }, 0, false, []); }); },
    // 新しい値が来たか、1 秒たった: 計算（update）してから描く（draw）
    __fresh(t) {
      if (waits) return;
      round++; if (asked.size > 60) for (const [k, a] of asked) if (round - a[0] > 1) asked.delete(k);
      if ((on.get('car') || []).length) fire('car', { ...event('car', 0, 0), detail: car });
      if (typeof update === 'function' && !looping('update', update)) call_as_host('update', update, t);
      if (typeof draw === 'function' && !frames.some(x => only(x.f, draw))) call_as_host('draw', draw, t);
      present();
    },
    __moves() { return typeof draw === 'function' || typeof update === 'function' ? 1 : frames.length ? 2 : timers.size ? 3 : (on.get('car') || []).length || (on.get('data') || []).length || raws.size ? 4 : 0; },
  });

  // ---- ページのふり。描けるのは canvas 1 枚だけ ----
  const target = { addEventListener: listen, removeEventListener: unlisten, dispatchEvent: e => fire(e.type, e) };
  put(canvas, { ...target, getBoundingClientRect: () => ({ x: 0, y: 0, left: 0, top: 0, right: canvas.width, bottom: canvas.height, width: canvas.width, height: canvas.height }),
    clientWidth: canvas.width, clientHeight: canvas.height, offsetWidth: canvas.width, offsetHeight: canvas.height, offsetLeft: 0, offsetTop: 0, style: {}, id: 'canvas', tagName: 'CANVAS', nodeName: 'CANVAS',
    setAttribute: none, getAttribute: () => null, focus: none, setPointerCapture: none, releasePointerCapture: none, remove: none, classList: { add: none, remove: none, toggle: none, contains: () => false } });
  // createElement('canvas') で作った紙をページに置いたら、それを画面とみなして写す（はじめからある canvas に描くほうが速い）
  let stage = null;
  const place = x => { if (x && x !== stage && x instanceof OffscreenCanvas) { stage = x; owners.push(x); n.log('warn', 'the page already has a canvas: use the global "canvas" and "ctx" instead of createElement("canvas"). It works, but every frame costs more'); } return x; };
  const present = () => { if (!stage) return; ctx.save(); ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.globalAlpha = 1; ctx.globalCompositeOperation = 'source-over'; ctx.shadowColor = 'transparent'; ctx.fillStyle = '#000'; ctx.fillRect(0, 0, canvas.width, canvas.height); ctx.drawImage(stage, 0, 0); ctx.restore(); };
  const element = () => ({ ...target, style: {}, classList: { add: none, remove: none, toggle: none, contains: () => false }, dataset: {}, children: [], appendChild: place, append: (...a) => { a.forEach(place); }, prepend: (...a) => { a.forEach(place); }, insertBefore: place, replaceChildren: (...a) => { a.forEach(place); }, removeChild: none, remove: none, setAttribute: none, getAttribute: () => null,
    getBoundingClientRect: () => canvas.getBoundingClientRect(), querySelector: s => document.querySelector(s), querySelectorAll: s => document.querySelectorAll(s) });
  const paper = () => {                // 別紙に、ページの要素らしい口を付ける
    const c = new OffscreenCanvas(300, 150);
    put(c, { ...element(), getBoundingClientRect: () => ({ x: 0, y: 0, left: 0, top: 0, right: c.width, bottom: c.height, width: c.width, height: c.height }), tagName: 'CANVAS', id: '' });
    return c;
  };
  const document = { ...target, readyState: 'loading', hidden: false, visibilityState: 'visible', title: '', fonts: { ready: Promise.resolve(), load: () => Promise.resolve([]), check: () => true, add: none },
    body: element(), documentElement: element(), head: element(),
    getElementById: () => canvas, querySelector: s => /canvas|#|\./.test(s) ? canvas : document.body, querySelectorAll: () => [canvas], getElementsByTagName: () => [canvas],
    createElement: t => /^canvas$/i.test(t) ? paper() : /^img$/i.test(t) ? new Picture() : element(), createElementNS: (a, t) => document.createElement(t) };
  owners.push(G, canvas, document, document.body);
  put(G, { document, ...target, window: G, self: G, innerWidth: canvas.width, innerHeight: canvas.height, outerWidth: canvas.width, outerHeight: canvas.height, devicePixelRatio: 1,
    screen: { width: canvas.width, height: canvas.height, orientation: { type: 'landscape-primary', angle: 0 } }, navigator: { get language() { return tongue(); }, get languages() { return [tongue(), tongue().slice(0, 2)]; }, userAgent: 'hana-screen', vibrate: () => false, onLine: true },
    location: { href: '', search: '', hash: '' }, matchMedia: () => ({ matches: false, addEventListener: none, addListener: none }), getComputedStyle: () => ({ getPropertyValue: () => '' }), alert: s => n.log('log', String(s)), confirm: () => true, prompt: () => null });

  // ---- ブラウザにある小物 ----
  class Event_ { constructor(type, o) { Object.assign(this, { type: String(type), defaultPrevented: false, timeStamp: n.now() }, o); } preventDefault() { this.defaultPrevented = true; } stopPropagation() {} stopImmediatePropagation() {} }
  class Custom extends Event_ { constructor(type, o) { super(type, o); this.detail = o && o.detail !== undefined ? o.detail : null; } }
  class Target {                       // 自分用の合図のやり取り（class Store extends EventTarget など）
    #on = new Map();
    addEventListener(type, f, o) { const a = this.#on.get(type) || []; if (f && !a.some(x => x.f === f)) this.#on.set(type, [...a, { f, once: !!(o && o.once) }]); }
    removeEventListener(type, f) { this.#on.set(type, (this.#on.get(type) || []).filter(x => x.f !== f)); }
    dispatchEvent(e) { e.target = e.currentTarget = this; for (const { f, once } of this.#on.get(e.type) || []) { if (once) this.removeEventListener(e.type, f); if (typeof f === 'function') f.call(this, e); else f.handleEvent(e); } if (typeof this['on' + e.type] === 'function') this['on' + e.type](e); return !e.defaultPrevented; }
  }
  class Signal extends Target { aborted = false; reason = undefined; throwIfAborted() { if (this.aborted) throw this.reason; } }
  class Aborter { signal = new Signal(); abort(why) { const s = this.signal; if (s.aborted) return; s.aborted = true; s.reason = why ?? new DOMException('This operation was aborted', 'AbortError'); s.dispatchEvent(new Event_('abort')); } }
  Signal.timeout = ms => { const a = new Aborter(); later(() => a.abort(), ms, false, []); return a.signal; };
  const clone = (v, seen = new Map()) => {
    if (typeof v === 'function' || typeof v === 'symbol') throw new TypeError("structuredClone: a function can't be cloned");
    if (v === null || typeof v !== 'object') return v;
    if (seen.has(v)) return seen.get(v);
    const keep = c => { seen.set(v, c); return c; };
    if (v instanceof Date) return new Date(+v);
    if (v instanceof RegExp) return new RegExp(v.source, v.flags);
    if (ArrayBuffer.isView(v) || v instanceof ArrayBuffer) return keep(v.slice());
    if (v instanceof Map) { const c = keep(new Map()); for (const [k, x] of v) c.set(clone(k, seen), clone(x, seen)); return c; }
    if (v instanceof Set) { const c = keep(new Set()); for (const x of v) c.add(clone(x, seen)); return c; }
    const c = keep(Array.isArray(v) ? new Array(v.length) : {});
    for (const k of Object.keys(v)) c[k] = clone(v[k], seen);
    return c;
  };
  put(G, {
    Event: Event_, CustomEvent: Custom, EventTarget: Target, AbortController: Aborter, AbortSignal: Signal, structuredClone: v => clone(v),
    TextEncoder: class { encoding = 'utf-8'; encode(s = '') { const e = encodeURIComponent(String(s).replace(/[\ud800-\udbff](?![\udc00-\udfff])|(?<![\ud800-\udbff])[\udc00-\udfff]/g, '\ufffd')), a = []; for (let i = 0; i < e.length; i++) a.push(e[i] === '%' ? parseInt(e.slice(i + 1, (i += 2) + 1), 16) : e.charCodeAt(i)); return new Uint8Array(a); } },
    TextDecoder: class { encoding = 'utf-8'; decode(b) { if (!b) return ''; const u = b instanceof ArrayBuffer ? new Uint8Array(b) : new Uint8Array(b.buffer, b.byteOffset, b.byteLength); let r = ''; for (let i = 0; i < u.length;) { const c = u[i++], k = c < 0x80 ? 0 : c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : -1; if (k < 0 || i + k > u.length) { r += '\ufffd'; continue; } let v = k ? c & 0x3f >> k : c; for (let j = 0; j < k; j++) v = v << 6 | u[i++] & 63; r += String.fromCodePoint(v > 0x10ffff ? 0xfffd : v); } return r; } },
    crypto: { getRandomValues: a => { for (let i = 0; i < a.length; i++) a[i] = Math.random() * 4294967296; return a; }, randomUUID: () => 'xxxxxxxx-xxxx-4xxx-8xxx-xxxxxxxxxxxx'.replace(/x/g, () => (Math.random() * 16 | 0).toString(16)) },
  });

  // ---- 変形の行列（DOMMatrix）と、ブラウザにある型の名前 ----
  class Matrix {
    constructor(v) { if (typeof v === 'string') { const m = /^matrix(3d)?\((.*)\)$/.exec(v.trim()); v = m ? m[2].split(',').map(Number) : undefined; } const l = v && v.length >= 6; [this.a, this.b, this.c, this.d, this.e, this.f] = l ? v.length === 16 ? [v[0], v[1], v[4], v[5], v[12], v[13]] : v : v && typeof v === 'object' ? [v.a ?? 1, v.b ?? 0, v.c ?? 0, v.d ?? 1, v.e ?? 0, v.f ?? 0] : [1, 0, 0, 1, 0, 0]; }
    static fromMatrix(m) { return new Matrix(m); }
    multiplySelf(o) { const { a, b, c, d, e, f } = this; o = new Matrix(o); this.a = a * o.a + c * o.b; this.b = b * o.a + d * o.b; this.c = a * o.c + c * o.d; this.d = b * o.c + d * o.d; this.e = a * o.e + c * o.f + e; this.f = b * o.e + d * o.f + f; return this; }
    preMultiplySelf(o) { return Object.assign(this, new Matrix(o).multiplySelf(this)); }
    translateSelf(x = 0, y = 0) { return this.multiplySelf([1, 0, 0, 1, x, y]); }
    scaleSelf(x = 1, y = x, z, ox = 0, oy = 0) { return this.translateSelf(ox, oy).multiplySelf([x, 0, 0, y, 0, 0]).translateSelf(-ox, -oy); }
    rotateSelf(x = 0, y, z) { const q = (y === undefined && z === undefined ? x : z || 0) * Math.PI / 180, c = Math.cos(q), s = Math.sin(q); return this.multiplySelf([c, s, -s, c, 0, 0]); }
    invertSelf() { const { a, b, c, d, e, f } = this, k = a * d - b * c; this.a = d / k; this.b = -b / k; this.c = -c / k; this.d = a / k; this.e = (c * f - d * e) / k; this.f = (b * e - a * f) / k; return this; }
    transformPoint(p = {}) { const x = p.x || 0, y = p.y || 0; return new Point(this.a * x + this.c * y + this.e, this.b * x + this.d * y + this.f); }
    get isIdentity() { return this.a === 1 && this.d === 1 && !this.b && !this.c && !this.e && !this.f; }
    get m11() { return this.a; } get m12() { return this.b; } get m21() { return this.c; } get m22() { return this.d; } get m41() { return this.e; } get m42() { return this.f; }
  }
  for (const k of ['multiply', 'translate', 'scale', 'rotate']) put(Matrix.prototype, { [k](...a) { return new Matrix(this)[k + 'Self'](...a); } });
  put(Matrix.prototype, { inverse() { return new Matrix(this).invertSelf(); } });
  class Point { constructor(x = 0, y = 0) { this.x = x; this.y = y; } static fromPoint(p) { return new Point(p.x, p.y); } matrixTransform(m) { return new Matrix(m).transformPoint(this); } }
  const pens = Object.getPrototypeOf(ctx), plain = pens.getTransform;
  put(pens, { getTransform() { return new Matrix(plain.call(this)); }, getContextAttributes: () => ({ alpha: false }), isContextLost: () => false });
  const named = (proto, is) => { const F = function () { throw new TypeError('Illegal constructor'); }; F.prototype = proto; if (is) Object.defineProperty(F, Symbol.hasInstance, { value: is }); return F; };
  put(G, { DOMMatrix: Matrix, WebKitCSSMatrix: Matrix, DOMPoint: Point, CanvasRenderingContext2D: named(pens), OffscreenCanvasRenderingContext2D: named(pens), HTMLCanvasElement: named(OffscreenCanvas.prototype, x => x === canvas || (!!x && Object.getPrototypeOf(x) === OffscreenCanvas.prototype)) });

  // ---- 記録と保存 ----
  const inner = (k, v) => typeof v === 'number' && !isFinite(v) ? String(v) : typeof v === 'bigint' || typeof v === 'function' ? String(v).slice(0, 40) : v instanceof Map ? Object.fromEntries(v) : v instanceof Set ? [...v] : ArrayBuffer.isView(v) ? [...v.slice(0, 40)] : v;
  const show = v => { if (typeof v !== 'object' || v === null) return String(v); if (v instanceof Error) return v + (v.stack ? '\n' + v.stack : ''); try { return JSON.stringify(v, inner) ?? String(v); } catch { return String(v); } };
  const say = level => (...a) => n.log(level, a.map(show).join(' '));
  put(G, { console: { log: say('log'), info: say('log'), debug: say('log'), warn: say('console.warn'), error: say('console.error'), table: say('log'), time: none, timeEnd: none, assert: (c, ...a) => { if (!c) say('console.warn')('assertion failed', ...a); } } });
  let kept = {};
  try { kept = JSON.parse(n.load() || '{}') || {}; } catch { kept = {}; }
  for (const k of Object.keys(W.storage || {})) kept[k] = typeof W.storage[k] === 'string' ? W.storage[k] : JSON.stringify(W.storage[k]);
  const keep = () => n.save(JSON.stringify(kept));
  const box = Object.create({ getItem: k => Object.hasOwn(kept, k) ? kept[k] : null, setItem: (k, v) => { v = String(v); if (kept[k] !== v) { kept[k] = v; keep(); } }, removeItem: k => { if (k in kept) { delete kept[k]; keep(); } }, clear: () => { kept = {}; keep(); }, key: i => Object.keys(kept)[i] ?? null });      // 口は型のほうに置く（Object.keys に出ないように）
  const storage = new Proxy(box, { get: (o, k) => k in o ? o[k] : k === 'length' ? Object.keys(kept).length : typeof k === 'string' && Object.hasOwn(kept, k) ? kept[k] : undefined, set: (o, k, v) => { box.setItem(k, v); return true; }, deleteProperty: (o, k) => { box.removeItem(k); return true; },
    has: (o, k) => k in o || Object.hasOwn(kept, k), ownKeys: () => Object.keys(kept), getOwnPropertyDescriptor: (o, k) => Object.hasOwn(kept, k) ? { value: kept[k], writable: true, enumerable: true, configurable: true } : undefined });
  put(G, { localStorage: storage, sessionStorage: storage });

  // ---- 届くのを待つもの: 車への生の読み取りと、Muse の作業場所のファイル ----
  const raws = new Map(), files = new Map();
  const queue = [];                    // 同時に頼むのは 8 つまで。残りは順番を待つ
  let open = 0;
  const pump = () => { while (open < 8 && queue.length) { open++; queue.shift()(); } };
  const ask_file = start => { queue.push(start); pump(); }, got_file = () => { open--; pump(); };
  const path_of = p => String(p).replace(/[?#].*$/, '');      // 「?t=123」のような、読み直しのための飾りは取る
  const bytes = r => typeof r === 'string' ? r.replace(/\s/g, '').toUpperCase() : r;
  const readRaw = (ecu, request, seconds, f) => {
    // with の answers: {"VCM 221299": [150]} 見本の無い要求の返事を決めておく。then の answers で、途中から変えられる
    const asked = `${ecu} ${bytes(String(request))}`.toUpperCase(), fake = () => W.answers && W.answers[asked];
    if (fake()) { const id = 'a' + ++seq; raws.set(id, f); const say = () => { if (raws.has(id)) f([...fake()], undefined, id); }; later(say, 120, false, []); if (seconds) raws.set(id + 't', later(say, seconds * 1000, true, [])); return id; }
    const id = n.raw(String(ecu), bytes(String(request)), seconds);
    if (typeof id !== 'number') throw new Error('car.read: ' + id);
    raws.set(id, f);
    return id;
  };
  const stopRaw = id => { raws.delete(id); if (typeof id === 'string') timers.delete(raws.get(id + 't')); else n.unraw(id); };
  put(G, {
    __raw(id, d, why) { const f = raws.get(id); if (f) f(d, why, id); },
    __file(id, text, why) { const f = files.get(id); files.delete(id); if (f) { got_file(); f(text, why); } },
    fetch(path) {
      if (/^https?:/i.test(String(path))) return Promise.reject(new Error(`fetch ${path}: this gadget has no internet. It reads files in the Muse workspace: fetch('table.json') is the file next to this program. Muse can also send values with hana.data`));
      return new Promise((ok, no) => ask_file(() => files.set(n.file(path_of(path)), (text, why) => text === null ? no(new Error(`fetch ${path}: ${why}`))
        : ok({ ok: true, status: 200, url: String(path), headers: { get: () => null }, text: async () => text, json: async () => JSON.parse(text) }))));
    },
  });

  // ---- 絵（Muse の作業場所に置いた PNG・JPEG） ----
  const waiting = new Map(), loaded = new Map();      // loaded: 読めた絵（道 → 番号と大きさ）。同じ絵を何度も取り寄せない
  const arrive = (im, id, w, h) => {
    im.complete = true;
    im.__id = id;
    if (w) { im.width = im.naturalWidth = w; im.height = im.naturalHeight = h; }
    const type = w ? 'load' : 'error', e = { type, target: im, currentTarget: im };
    if (typeof im['on' + type] === 'function') im['on' + type].call(im, e);
    for (const f of im.__on[type].splice(0)) f.call(im, e);
  };
  function Picture(w, h) {
    const im = Object.create(Picture.prototype);
    put(im, { __id: 0, __on: { load: [], error: [] } });
    let src = '';
    Object.assign(im, { width: w || 0, height: h || 0, naturalWidth: 0, naturalHeight: 0, complete: false, onload: null, onerror: null });
    Object.defineProperty(im, 'src', { get: () => src, set: v => {
      src = String(v);
      im.complete = false;
      const inside = /^data:([^,]*?)(;base64)?,/.exec(src), path = path_of(src), had = path === src && loaded.get(path);
      if (inside) {                    // 文の中に書いた絵: data:image/png;base64,…
        const r = inside[2] ? n.picture(src.slice(inside[0].length)) : null;
        if (!r) n.log('warn', `an image given as data:${inside[1]} can't be read: only base64 PNG and JPEG`);
        later(() => arrive(im, ...(r || [0, 0, 0])), 0, false, []);
      } else if (/^https?:/i.test(src)) {
        n.log('warn', `image ${src}: this gadget has no internet. Save the picture in the workspace and use its path`);
        later(() => arrive(im, 0, 0, 0), 0, false, []);
      } else if (had) later(() => arrive(im, ...had), 0, false, []);
      else if (waiting.has(path)) waiting.get(path).push(im);
      else { waiting.set(path, [im]); ask_file(() => { const id = n.image(path); files.set('i' + id, path); }); }
    }, enumerable: true });
    return im;
  }
  put(Picture.prototype, { addEventListener(t, f) { if (this.__on[t] && typeof f === 'function') this.__on[t].push(f); }, removeEventListener: none, setAttribute(k, v) { this[k] = v; }, decode() { return new Promise((ok, no) => { if (this.complete) ok(); else { this.__on.load.push(() => ok()); this.__on.error.push(() => no(new Error(`image ${this.src} couldn't be read`))); } }); } });
  put(G, { Image: Picture, HTMLImageElement: Picture, createImageBitmap: async x => x,
    __image(id, w, h) {   // w = 0: 読めなかった
      const path = files.get('i' + id), all = waiting.get(path) || [];
      files.delete('i' + id);
      waiting.delete(path);
      got_file();
      if (w) loaded.set(path, [id, w, h]);
      for (const im of all) arrive(im, id, w, h);
    } });

  // ---- 車の値と、Muse が置いたデータ ----
  const native = G.car;
  let refresh = 0;          // car.refresh = 0.5: この画面が見えている間、車をこの間隔（秒）で読む
  Object.defineProperty(native, 'refresh', { get: () => refresh, set: v => { v = +v || 0; if (v !== refresh) { refresh = v; n.act('refresh', JSON.stringify({ s: v })); } }, configurable: true });
  let faked = { ...W.values };          // with の values: {"motorTemp": 95}
  // この車で読める値か（車のファイルにある・この車が断っていない）。よその車でも動く画面は、これで見分けて、別の値や別の配置にする
  const has = name => W.has && Object.hasOwn(W.has, name) ? !!W.has[name] : Object.hasOwn(faked, name) && faked[name] !== null ? true : n.has(String(name));
  const looked = new Set();             // 試しのとき、この車に無い値は 1 度だけ知らせる
  const lacking = name => { if (n.trial && !looked.has(name)) { looked.add(name); if (!has(name)) n.log('warn', `this car has no "${name}" (car.has("${name}") is false), so it stays empty and prints as --. That is fine in a screen made for sharing; for this car choose another value`); } };
  // 使う人の言葉（ja か en）と単位は、途中で変わることがある。car.* の値そのものは、いつも km/h・km・℃
  const units = () => String(W.units ?? `${n.info(4)},${n.info(5)}`).split(/[, ]+/);
  Object.defineProperty(native, 'info', { value: Object.freeze({ id: n.info(0), words: n.info(1), kind: n.info(2), get language() { return W.language ?? n.info(3); },
    units: Object.freeze({ get distance() { return units().includes('mi') ? 'mi' : 'km'; }, get temperature() { return units().includes('F') ? 'F' : 'C'; } }) }), enumerable: true, configurable: true });
  Object.assign(native, {
    has,
    // 名前のついた値（CAR.md の一覧）。数か、数の一覧。まだ読めていなければ NaN。maxAge: これより古い（秒）値は使わない
    get: (name, maxAge) => {
      if (Object.hasOwn(faked, name)) return Array.isArray(faked[name]) ? [...faked[name]] : faked[name] !== null ? faked[name] : Array.isArray(n.signal(String(name), 0)) ? [] : NaN;      // null: まだ読めていない
      if (W.has && W.has[name] === false) return Array.isArray(n.signal(String(name), 0)) ? [] : NaN;
      const v = n.signal(String(name), +maxAge || 0);
      if (typeof v !== 'string') lacking(name);
      if (typeof v === 'string') { if (typeof name === 'string' && name in native && typeof native[name] !== 'function') return native[name]; throw new Error(v); }      // car.power・car.temp など、car.◯◯ だけにある名前
      return v;
    },
    read: (ecu, request) => new Promise((ok, no) => { try { readRaw(ecu, request, 0, (d, why, id) => { raws.delete(id); if (d) ok(d); else no(new Error('car.read: ' + why)); }); } catch (e) { no(e); } }),
    // 何度も読む。f(bytes) か、読めなければ f(null, わけ)。返り値を呼ぶと止まる
    watch: (ecu, request, seconds, f) => {
      if (typeof seconds === 'function') [seconds, f] = [5, seconds];
      if (typeof f !== 'function') throw new TypeError('car.watch(ecu, request, seconds, function) needs a function');
      const id = readRaw(ecu, request, Math.max(0.2, +seconds || 5), (d, why) => f(d, why));
      const stop = () => stopRaw(id); watches.add(stop); return stop;
    },
  });
  // 試し描きのときは、with の値を優先し、無い名前を読んだら教える。本番では、じかに読む（速い）
  const C = {}, auto = new Set(), since = new Map();      // auto: state から決めた値の名前、since: いつから替えているか（試しの中の ms）
  let page = n.trial ? W.page ?? n.page(-1) ?? 'main' : 0;      // 試しでは、hana.show() で変わったことにする
  const OPTIONS = ['has', 'language', 'units', 'time', 'hour', 'shared', 'taps', 'hold', 'drag', 'storage', 'answers', 'then', 'data', 'accel', 'at', 'page', 'i2c', 'values'];
  const unread = k => k === 'temps' || k === 'cellMv' ? [] : k === 'gear' || k === 'state' ? '' : /^(live|demo|driving|charging)$/.test(k) ? false : k === 'trip' ? Object.fromEntries(Object.keys(native.trip).map(x => [x, NaN])) : NaN;      // まだ読めていないときに、本物が返す形
  const pretend = w => {
    if (w.i2c) W.i2c = w.i2c;
    if (w.has) { W.has = { ...W.has, ...w.has }; for (const k of Object.keys(w.has)) if (!w.has[k] && k in native && typeof native[k] !== 'function') { C[k] = unread(k); since.set(k, n.now()); } }
    if (w.values) { faked = { ...faked, ...w.values }; for (const k of Object.keys(w.values)) { const v = n.signal(k, 0); if (typeof v === 'string') n.log('warn', `with.values: ${v}`); } }
    if (w.answers) W.answers = { ...W.answers, ...w.answers };
    for (const k of Object.keys(w)) if (k === 'history' || k === 'has') continue; else if (k in native && typeof native[k] !== 'function') { C[k] = w[k] === null ? unread(k) : w[k]; auto.delete(k); since.set(k, n.now()); } else if (!OPTIONS.includes(k)) n.log('warn', `with: "${k}" is neither a car value nor an option, so it does nothing`);
    const also = o => { for (const k of Object.keys(o)) if (!(k in w)) { C[k] = o[k]; auto.add(k); since.set(k, n.now()); } };       // ほかの値から決まるものも合わせる
    if (w.state) {
      const s = w.state, off = !/^(driving|stopped|charging)$/.test(s);
      for (const k of auto) delete C[k];
      auto.clear();
      also({ driving: s === 'driving', charging: s === 'charging', live: !off });
      if (off) also({ gear: '', power: NaN, speed: NaN, rpm: NaN, torque: NaN, volts: NaN, amps: NaN, aux: NaN, ac: NaN, heater: NaN, a12: NaN, chargeKw: NaN });
      else if (s === 'driving') also(native.gear === 'P' ? { gear: 'D', plug: 0, chargeKw: NaN, speed: 42, power: 9.5 } : { gear: 'D', plug: 0, chargeKw: NaN });
      else also({ gear: 'P', speed: 0, rpm: 0, torque: 0, plug: s === 'charging' ? 2 : 0, chargeKw: s === 'charging' ? 3 : NaN, ...(native.state === s ? {} : { power: s === 'charging' ? -2.8 : 0.4 }) });
    }
    if (w.trip) { const t = native.trip; C.trip = { ...t, start: t.start + skew, ...C.trip, ...w.trip }; }
    if (Array.isArray(w.cellMv) && w.cellMv.length) { const lo = Math.min(...w.cellMv), hi = Math.max(...w.cellMv); also({ cellMin: lo, cellMax: hi, cells: hi - lo }); }
  };
  pretend(W);
  // 履歴も、替えた時から先はその値に（いまの値と食い違わないように）
  const told = W.history && typeof W.history === 'object' ? W.history : {};      // with の history: {power: [3, 5, …]} か [{t, v}, …]。古い順
  for (const k of Object.keys(told)) if (!Array.isArray(told[k])) n.log('warn', `with.history.${k} must be a list, oldest first: [3, 5, 4] or [{"t": -60, "v": 3}, ...]`);
  if (n.trial) C.history = (name, seconds, points) => {
    const own = told[name];
    if (Array.isArray(own)) return own.map((p, i) => p && typeof p === 'object' ? { min: p.v, max: p.v, ...p } : { t: own.length > 1 ? (i / (own.length - 1) - 1) * seconds : 0, v: +p, min: +p, max: +p });
    const h = native.history(name, seconds, points), v = C[name];
    if (typeof v !== 'number') return h;
    const from = (since.get(name) - n.now()) / 1000 - 0.01;
    if (isNaN(v)) return h.filter(q => q.t < from);
    for (const q of h) if (q.t >= from) q.v = q.min = q.max = v;
    return h;
  };
  const car = !n.trial ? native : new Proxy(native, { set(o, k, v) { o[k] = v; return true; }, get(o, k) { if (k === 'trip' && skew && !Object.hasOwn(C, k)) { const t = o.trip; t.start += skew; return t; } if (Object.hasOwn(C, k)) return o[k], C[k]; if (typeof k === 'symbol') return o[k]; if (k in o) { if (typeof o[k] === 'number' || Array.isArray(o[k])) lacking(k); return o[k]; } if (k !== 'toJSON' && k !== 'then') n.miss(k); } });
  let given = {};
  // プログラムが自分で var data = … と書いていたら、そちらを残す
  const reload = () => { const old = given; try { given = JSON.parse(n.data() || '{}') || {}; } catch { given = {}; } Object.assign(given, W.data); try { if (G.data === old) G.data = given; } catch { /* 読み取り専用にされた */ } };
  put(G, { car, data: given, __data: reload });
  reload();
  G.ImageData = function ImageData(a, w, h) { const im = typeof a === 'number' ? ctx.createImageData(a, w) : ctx.createImageData(w, h || a.length / 4 / w); if (typeof a !== 'number') im.data.set(a); return im; };

  put(G, { __pretend(s) {
    shape(s);
    set_clock(s);
    pretend(s);
    if (s.accel) W.accel = s.accel;
    if (s.page) page = String(s.page);
    for (const k of Object.keys(s.shared || {})) n.sset(k, s.shared[k]);
    if (s.data) { W.data = { ...W.data, ...s.data }; fire('data', { ...event('data', 0, 0) }); reload(); }
  } });

  // プログラムどうしで分け合う値。画面を切り替えても残る（電源を切ると消える）。数は履歴も残り、car.history(名前, 秒) で読める
  put(G, { shared: new Proxy({}, { get: (o, k) => typeof k === 'symbol' ? undefined : n.sget(k), set: (o, k, v) => { n.sset(String(k), v); return true; }, has: (o, k) => n.sget(String(k)) !== undefined, deleteProperty: (o, k) => { n.sset(String(k)); return true; },
    ownKeys: () => n.skeys(), getOwnPropertyDescriptor: (o, k) => { const v = n.sget(String(k)); return v === undefined ? undefined : { value: v, writable: true, enumerable: true, configurable: true }; } }) });
  // この機器そのもの
  // 目盛りのきりのよい範囲: {min, max, ticks}。min・max は値を全部含む
  n.sci.range = (lo, hi, count = 5) => {
    lo = +lo; hi = +hi;
    if (!isFinite(lo) || !isFinite(hi)) [lo, hi] = [0, 1];
    if (lo > hi) [lo, hi] = [hi, lo];
    if (lo === hi) { lo -= 0.5; hi += 0.5; }
    const raw = (hi - lo) / Math.max(1, count), p = 10 ** Math.floor(Math.log10(raw)), step = [1, 2, 2.5, 5, 10].find(k => k * p >= raw * 0.999) * p, clean = v => +v.toPrecision(10);
    const min = clean(Math.floor(lo / step + 1e-9) * step), max = clean(Math.ceil(hi / step - 1e-9) * step), ticks = [];
    for (let v = min; v <= max + step * 1e-6 && ticks.length < 60; v += step) ticks.push(clean(v));
    return { min, max, step: clean(step), ticks };
  };
  put(G, { sci: Object.freeze(n.sci), device: Object.freeze({
    get battery() { return n.dev('battery'); }, get usb() { return n.dev('usb') > 0; }, get accel() { return W.accel ? { x: W.accel[0], y: W.accel[1], z: W.accel[2] ?? 0 } : { x: n.dev('ax'), y: n.dev('ay'), z: n.dev('az') }; },
    // 細かい加速度（1 秒に 100 回）の新しい count 個: {hz, x, y, z}。使い始めは空で、たまっていく
    motion: (count = 256) => { const m = n.motion(count), a = W.accel; if (a) for (let i = 0; i < m.x.length; i++) { m.x[i] += a[0]; m.y[i] += a[1] - 0.35; m.z[i] += (a[2] ?? 0) - 0.93; } return m; },
    get volume() { return n.dev('volume'); }, get brightness() { return n.dev('brightness'); }, get uptime() { return n.dev('uptime'); }, get phone() { return n.dev('phone') > 0; },
    // いま見えているページの名前（'standard': 初めから入っている画面）と、左から並べた全部
    get page() { return n.trial ? page : n.page(-1) ?? 'standard'; }, get pages() { const a = []; for (let i = 0, s; (s = n.page(i)) !== undefined; i++) a.push(s); return a; } }) });

  // ---- 端子と部品 ----
  const hw_ask = (op, a = 0, b = 0, c = 0, bytes) => { const r = n.hw(op, a, b, c, bytes); if (typeof r === 'string') throw new Error('hw: ' + r); return r; };
  const list = a => Uint8Array.from(a.map(x => typeof x === 'string' ? [...x].map(k => k.charCodeAt(0)) : ArrayBuffer.isView(x) ? [...x] : x).flat(Infinity));
  const bus_of = p => { const k = String(p ?? 'A').toUpperCase(); if (k === 'A') return 1; if (k === 'INSIDE') return 0; throw new RangeError(`hw: there is no I2C port ${p}: 'A' is the red socket, 'inside' the gadget's own parts`); };
  const hex = x => '0x' + (+x).toString(16).padStart(2, '0');
  const fake = (address, key, bus) => { // with の i2c: {"0x44": {"0xfd": [...]}}。赤い口は、そこに書いてあるものだけが挿してあるとみなす
    if (W.i2c && bus === 1 && !Object.keys(W.i2c).some(k => +k === address)) throw new Error(`hw: ${hex(address)} didn't answer at the red socket (port A): "with.i2c" pretends that ${Object.keys(W.i2c).join(', ') || 'nothing'} is plugged in`);
    if (key === undefined) return W.i2c;
    const d = W.i2c && Object.entries(W.i2c).find(([k]) => +k === address);
    if (!d) return undefined;
    const f = Object.entries(d[1]).find(([k]) => k === key || +k === +key);
    if (!f) throw new Error(`hw: "with" has no answer for register ${key} of ${hex(address)}`);
    return Uint8Array.from([f[1]].flat());
  };
  let known;
  const about = () => known ??= (() => { try { return JSON.parse(String.fromCharCode(...hw_ask('info'))); } catch { return { board: 'a stand-in on a PC', parts: {}, ports: {}, pins: [] }; } })();
  const served = new Map();             // hw.provide: 名前 → タイマー
  put(G, { hw: Object.freeze({
    get board() { return about().board; }, get parts() { return about().parts; }, get ports() { return about().ports; }, get pins() { return about().pins; },
    // 答えた番地
    scan: port => W.i2c ? Object.keys(W.i2c).map(Number) : [...hw_ask('scan', bus_of(port))],
    // I2C の部品 1 つ: read(レジスタ, 数) write(レジスタ, ...バイト) / レジスタの無い部品は send(...バイト) receive(数)
    i2c(address, port) {
      const at = +address, bus = bus_of(port);
      if (!(at >= 8 && at < 120)) throw new RangeError(`hw.i2c: ${address} isn't a 7-bit address (0x08 to 0x77)`);
      return Object.freeze({
        address: at,
        read: (register, count = 1) => fake(at, [register].flat()[0], bus) ?? hw_ask('read', bus, at, count, list([register])),
        write: (register, ...bytes) => { if (!fake(at, undefined, bus)) hw_ask('write', bus, at, 0, list([register, ...bytes])); },
        send: (...bytes) => { if (!fake(at, undefined, bus)) hw_ask('write', bus, at, 0, list(bytes)); },
        receive: (count = 1) => fake(at, 'receive', bus) ?? hw_ask('read', bus, at, count, new Uint8Array(0)),
      });
    },
    pin(p) {
      p = +p;
      return Object.freeze({
        mode: m => { const k = ['in', 'up', 'down', 'out', 'open', 'off'].indexOf(String(m)); if (k < 0) throw new RangeError("hw.pin().mode: 'in', 'up', 'down', 'out', 'open' or 'off'"); hw_ask('mode', p, k === 5 ? -1 : k); },
        read: () => hw_ask('get', p)[0], write: v => { hw_ask('set', p, v ? 1 : 0); },
        analog: () => { const b = hw_ask('analog', p); return b[0] | b[1] << 8; },      // mV
        pwm: (hz, duty) => { hw_ask('pwm', p, Math.round(+hz), Math.round(Math.min(1, Math.max(0, +duty)) * 1000)); },
      });
    },
    // 光の粒（WS2812・SK6812）: hw.leds(26, ['#f00', [0, 255, 0], …])
    leds: (p, colors) => { hw_ask('leds', +p, 0, 0, list(colors.map(c => { if (Array.isArray(c)) return c.slice(0, 3); const h = String(c).replace('#', ''), s = h.length === 3 ? [...h].map(k => k + k).join('') : h; return [0, 2, 4].map(i => parseInt(s.slice(i, i + 2), 16) || 0); }))); },
    // シリアル: hw.serial({ port: 'C', baud: 9600, line: s => {} }) か { rx, tx, baud, data: bytes => {} }
    serial(o = {}) {
      const c = about().ports[String(o.port ?? 'C').toUpperCase()] || {}, rx = o.rx ?? c.rx ?? -1, tx = o.tx ?? c.tx ?? -1;
      hw_ask('open', rx, tx, Math.round(o.baud ?? 9600));
      let rest = '';
      const id = later(() => {
        const b = hw_ask('take');
        if (!b.length) return;
        if (o.data) o.data(b);
        if (o.line) { rest += String.fromCharCode(...b); const all = rest.split('\n'); rest = all.pop().slice(-400); for (const l of all) o.line(l.replace(/\r$/, '')); }
      }, 100, true, []);
      return Object.freeze({ write: (...x) => { hw_ask('send', 0, 0, 0, list(x)); }, close: () => { timers.delete(id); hw_ask('close'); } });
    },
    // stands in for a part that the gadget doesn't know: 'battery' (%), 'accel' ([x, y, z] in g), 'touch' ([x, y] or null)
    provide(kind, f, seconds) {
      const every = { battery: 10, accel: 0.06, touch: 0.04 }[kind];
      if (!every) throw new RangeError("hw.provide: 'battery', 'accel' or 'touch'");
      timers.delete(served.get(kind));
      if (!f) return;
      const name = list([kind]);
      const say = () => { const v = f(); if (kind === 'touch') hw_ask('give', v ? v[0] : 0, v ? v[1] : 0, v ? 1 : 0, name); else if (v !== undefined && v !== null) { const [a, b = 0, c = 0] = [v].flat(); hw_ask('give', Math.round(+a * { battery: 10, accel: 1000 }[kind]), Math.round(b * 1000), Math.round(c * 1000), name); } };
      served.set(kind, later(say, Math.max(0.03, seconds ?? every) * 1000, true, []));
      say();
    },
  }) });

  // ---- この機器ならではの操作（Muse の命令と同じ名前） ----
  const act = (name, o) => n.act(name, JSON.stringify(o));
  let sounding = [];       // 試しで、鳴らし続けている音を数える
  put(G, { hana: Object.freeze({
    get data() { return given; },
    // hana.beep(880, 150) か、hana.beep([[660, 120], [880, 200]]) で続けて鳴らす
    // 並びのときは、2 つ目が全体の音量: hana.beep([[660, 120], [880, 200]], 0.3)
    beep: (hz = 880, ms, volume) => { if (!Array.isArray(hz)) return act('beep', { hz: +hz, ms: +(ms ?? 150), volume: +(volume ?? 1) }); const all = +(volume ?? ms ?? 1); hz.slice(0, 12).forEach(x => act('beep', { hz: +x[0], ms: +(x[1] ?? 150), volume: +(x[2] ?? 1) * all })); },
    // 鳴らし続ける音。高さ・大きさは、鳴っている間に変えられる: const s = hana.sound({type:'sawtooth', hz:90, volume:0.2}); s.hz = 120; s.stop();
    sound: (o = {}) => {
      const id = ++seq, v = { type: 'sine', hz: 440, volume: 0.3, ...o }, h = {};
      let on = true, sent = '';
      if (n.trial && (sounding = sounding.filter(x => x.volume > 0)).length >= 4) n.log('warn', 'hana.sound: only 4 sounds can keep on at a time; this one stays silent until another stops');
      sounding.push(h);
      const send = () => { const hz = +v.hz, now = JSON.stringify({ id, type: String(v.type), hz: hz > 0 ? Math.round(hz * 10) / 10 : 20, volume: on && hz > 0 && v.volume > 0 ? Math.round(Math.min(1, v.volume) * 1000) / 1000 : 0 }); if (now !== sent) { sent = now; n.act('sound', now); } };
      for (const k of ['type', 'hz', 'volume']) Object.defineProperty(h, k, { get: () => v[k], set: x => { v[k] = x; send(); }, enumerable: true });
      h.stop = () => { on = false; sounding = sounding.filter(x => x !== h); send(); }; h.start = () => { on = true; send(); };
      send();
      return h;
    },
    talk: () => act('talk', {}),
    ask: text => { text = String(text); if (text.length > 600) { n.log('warn', 'hana.ask: only the first 600 characters are sent'); text = text.slice(0, 600); } act('ask', { text }); },
    mark: text => act('mark', { text: String(text) }),
    record: (o = {}) => act('record', typeof o === 'string' ? { items: o } : o),
    // the gadget watches by itself: {value, above or below, say}. ask_muse belongs to the person's own command: what a program writes to Muse has to carry its name (hana_prog.c, ask_muse)
    alert: o => { if (o?.ask_muse) { n.log('warn', "hana.alert: ask_muse works only in the command hana.alert. A program writes to Muse with hana.ask(text)"); o = { ...o, ask_muse: undefined }; } act('alert', o); },
    // 今すぐ、音と全画面で知らせる。{ sound: false } なら音なし、{ vibrate: true } ならふるえも、{ seconds: 5 } なら 5 秒で消える（書かなければ 20 秒）
    notify: (title, text = '', o = {}) => act('notify', { title: String(title), text: String(text), sound: o.sound !== false, vibrate: !!o.vibrate, ...(o.seconds > 0 ? { seconds: +o.seconds } : {}) }),
    dismiss: () => act('dismiss', {}),                              // お知らせを消す
    // 自分用の記録。Muse の作業場所に CSV で届く。並びは列に開く（{mv: [1, 2]} → mv1, mv2）。書けない形なら、黙って捨てずに間違いにする
    log: (name, row) => {
      name = String(name);
      if (!/^[\w-]{1,24}$/.test(name)) throw new TypeError(`hana.log: the name becomes a folder name, so it must be 1 to 24 letters, digits, - or _ (it was ${JSON.stringify(name)})`);
      if (name === 'raw') throw new TypeError("hana.log: logs/raw is the gadget's own record of the car: take another name");
      if (!row || typeof row !== 'object') throw new TypeError('hana.log(name, {column: value, …}): the second argument must be an object');
      const flat = {};
      let wide = 0;
      const add = (k, v) => {
        if (v instanceof Date) v = v.toISOString();
        if (Array.isArray(v) || ArrayBuffer.isView(v)) return void v.forEach((x, i) => add(k + (i + 1), x));
        if (v && typeof v === 'object') return void Object.keys(v).forEach(q => add(k ? `${k}_${q}` : q, v[q]));
        flat[k] = typeof v === 'number' ? isFinite(v) ? Number.isInteger(v) ? v : +v.toPrecision(8) : null : v === undefined ? null : v;
        wide += Math.max(k.length, String(flat[k]).length) + 1;
      };
      add('', Array.isArray(row) ? { c: row } : row);
      if (wide > 1700) throw new RangeError(`hana.log: this row is too wide (${Object.keys(flat).length} columns, about ${wide} characters; 1,700 at most). Log fewer values, or split them over two names`);
      act('log', { name, row: flat });
    },
    // data.◯◯ を書き換える。ほかの画面とプログラムにも、hana.data で見た Muse にも同じものが見える。null で消す
    put: o => { if (!o || typeof o !== 'object') throw new TypeError('hana.put({name: value}) needs an object'); for (const k of Object.keys(o)) { if (o[k] === null) delete given[k]; else given[k] = o[k]; } act('put', o); },
    configure: o => act('configure', o),
    sync: () => act('sync', {}),
    vibrate: (ms = 200) => { let at = 0; [ms].flat().slice(0, 20).forEach((v, i) => { v = +v || 0; if (i % 2 === 0) { if (at) setTimeout(() => act('vibrate', { ms: v }), at); else act('vibrate', { ms: v }); } at += v; }); },   // 数か、[ふるえる, 休む, ふるえる, …]
    brightness: v => act('brightness', { value: +v }),
    show: name => {
      if (n.trial && name !== 'standard' && G.device.pages.length && !G.device.pages.includes(String(name))) n.log('warn', `hana.show('${name}'): there is no such screen now, so nothing will happen. There are: ${G.device.pages.join(', ')}`);
      if (n.trial) later(() => { page = String(name); }, 300, false, []);      // 本体でも、替わるまで少しかかる
      act('show', { name: String(name) });
    },
    next: () => act('show', { step: 1 }), previous: () => act('show', { step: -1 }),
  }) }); put(G, { leaf: G.hana });      // its name when there was only one car: the first programs have it
  mine = new Set(Object.getOwnPropertyNames(G));
  // 間違いの説明を作る途中に割り込む口は閉じる（時間切れの処理が終わらなくなる）
  Object.defineProperty(Error, 'prepareStackTrace', { value: undefined, writable: false, configurable: false });
  delete G.__n;
})();
