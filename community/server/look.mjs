// SPDX-License-Identifier: MIT
// What a program does and what it might give away, read from its text. Hints for people, not a guard: the guards are the frame on the web and the gadget itself.
import { acorn, split } from './code.mjs';
import { NAMES } from './cars.mjs';
import { obj } from './kit.mjs';
import { ELECTRIC } from '../public/carfile.js';

// ---- what it does, read from its syntax tree and not from its spelling: hana.ask, hana['ask'], hana?.ask, const { ask } = hana and window.hana.ask are one and the same. (leaf: its name in the first programs) ----
const ACTS = ['any', 'sound', 'vibrate', 'notify', 'ask', 'record', 'settings', 'pages', 'put', 'raw', 'place', 'hardware', 'data', 'touch'];
const HANA = { __proto__: null, beep: 'sound', sound: 'sound', vibrate: 'vibrate', notify: 'notify', alert: 'notify', ask: 'ask', talk: 'ask', record: 'record', log: 'record', mark: 'record', sync: 'record', dismiss: '', configure: 'settings', brightness: 'settings', show: 'pages', next: 'pages', previous: 'pages', put: 'put' };
// the gadget's own objects; all: whatever holds them all; code: what makes a program out of a text. Those in GIVEN are handed to draw() and update() when they ask for them by name
const OURS = { __proto__: null, hana: 'hana', leaf: 'hana', hw: 'hw', car: 'car', data: 'data', shared: 'shared', window: 'all', globalThis: 'all', self: 'all', arguments: 'all', eval: 'code', Function: 'code' }, GIVEN = /^(hana|leaf|car|data|shared)$/, HOST = /^(draw|update)$/;
// "this" in an ordinary function is usually a thing of the program's own, a star or a chart, but it holds all of the gadget when the function is called by itself. Its data and shared are taken for the program's; for the
// rest: better one word too many. car?: a car that may be one of a race game
const THIS = { ...OURS, __proto__: null, data: null, shared: null, car: 'car?' };
const NOT_VALUES = /^(get|has|info|read|watch|history|refresh|live|demo|age|state|driving|charging|then)$/, HOW = /^(get|has|info|read|watch|history|refresh|then|trip)$/, NAME = /^[A-Za-z_]\w{0,40}$/;
// the sums of a drive that come from the drive battery, and which value they need. Distance, time and speeds are there in every car
const TRIP = { __proto__: null, used: 'power', regen: 'power', charged: 'power', net: 'power', kmPerKwh: 'power', maxPower: 'power', maxRegen: 'power', socStart: 'soc', socUsed: 'soc', tempStart: 'temp', tempMax: 'temp' };
// what goes through a list one by one. ONE: with car.has() it chooses from the list, and one of the names is enough (every() wants them all)
const GOES = /^(find|findLast|filter|some|map|flatMap|forEach)$/, ONE = /^(find|findLast|filter|some)$/, SAME = /^(filter|slice|sort|toSorted|reverse|toReversed)$/;
const PICTURE = /^data:|^[\w+/=]{80,}$|^\s*[Mm][\d\s.,+eMLHVCSQTAZmlhvcsqtaz-]{12,}$/, STYLE = /^(?:[a-z0-9 -]{0,40}\d(?:\.\d+)?px\b|#[0-9a-f]{3,8}$|(?:rgb|hsl)a?\()/i;        // texts in a program that are no words for people: pictures, also drawn ones ("M10 10 L20 20"), fonts, colours

const kids = n => { const l = []; for (const k in n) for (const x of Array.isArray(n[k]) ? n[k] : [n[k]]) if (typeof x?.type === 'string') l.push(x); return l; };
const text = n => n?.type === 'Literal' && typeof n.value === 'string' ? n.value : n?.type === 'TemplateLiteral' && !n.expressions.length ? n.quasis[0].value.cooked : null;
const key = n => { const k = n.property || n.key; return n.computed ? text(k) : k.name ?? String(k.value); };                                                          // null: worked out while it runs
const bound = p => !p ? [] : p.type === 'Identifier' ? [p.name] : p.type === 'ObjectPattern' ? p.properties.flatMap(q => bound(q.value || q.argument)) : p.type === 'ArrayPattern' ? p.elements.flatMap(bound) : bound(p.left || p.argument);

function read(code, out) {
  const tree = acorn.parse(code, { ecmaVersion: 'latest', sourceType: 'script', allowAwaitOutsideFunction: true, onComment: (block, words, at) => out.words.push([at + 2, words]) }), scopes = new Map(), memo = new Map(), fixed = new Set(); let loose = false, rest = false;
  // First: which names are the program's own, and where? The "car" of a race game is not the gadget's. For each: null, or the node it was made from ("const g = hana" may stand for hana), or what draw() is given
  const declare = (n, up, fn, box) => {
    const F = /Function/.test(n.type), host = x => HOST.test((x?.type === 'MemberExpression' ? key(x) : x?.name) || ''), outer = box, own = (s, l, to = null) => l.forEach(x => s.own.set(x, to));
    if (F || /^(BlockStatement|For\w*Statement|CatchClause|SwitchStatement|Class(Declaration|Expression))$/.test(n.type)) { scopes.set(n, box = { up: box, own: new Map(), self: /^Class/.test(n.type) ? 'class' : F && n.type !== 'ArrowFunctionExpression' ? 'function' : '' }); if (F) fn = box; }
    if (box !== outer && n.id) own(/Declaration$/.test(n.type) ? outer : box, [n.id.name], F ? n : null); if (n.type === 'CatchClause') own(box, bound(n.param));
    if (F) { const h = host(n.id) || host(up.id) || host(up.left); for (const x of n.params) { const p = x.type === 'AssignmentPattern' ? x.left : x; own(box, bound(p)); if (p.type === 'Identifier' && GIVEN.test(p.name)) own(box, [p.name], { given: OURS[p.name], sure: h }); if (p.type === 'ObjectPattern') for (const q of p.properties) if (q.type === 'RestElement' || key(q) === null) { if (h) out.acts.add('any'); else rest = true; } else if (GIVEN.test(key(q))) { if (/^(Object|Array)Pattern$/.test(q.value.type)) (box.taken ||= []).push([OURS[key(q)], q.value, h]); else own(box, bound(q.value), { given: OURS[key(q)], sure: h }); } } }
    if (n.type === 'VariableDeclaration') for (const d of n.declarations) { own(n.kind === 'var' ? fn : box, bound(d.id), d.id.type === 'Identifier' ? d.init : null); if (n.kind === 'const' && d.init) fixed.add(d.init); }
    const to = n.type === 'VariableDeclarator' ? [n.id, n.init] : n.type === 'AssignmentExpression' ? [n.left, n.right] : []; if (host(to[0]) && to[1] && !/Function|Literal/.test(to[1].type)) loose = true;        // draw = something that is only known later: every function may be the one
    for (const k of kids(n)) declare(k, n, fn, box);
    // each: a name that stands for one row of a list after the other. key: which part of the row, as in "for (const [name, label] of LIST)"
    const each = (p, list) => { const put = (x, k) => { if (x?.type === 'Identifier' && !GIVEN.test(x.name)) own(box, [x.name], { each: list, key: k }); }; if (p?.type === 'ArrayPattern') p.elements.forEach((x, i) => put(x, String(i))); else if (p?.type === 'ObjectPattern') p.properties.forEach(q => put(q.value, key(q))); else put(p, null); };
    if (n.type === 'ForOfStatement' && n.left.type === 'VariableDeclaration') each(n.left.declarations[0].id, n.right); if (F && up.type === 'CallExpression' && up.arguments[0] === n && up.callee.type === 'MemberExpression' && GOES.test(key(up.callee))) each(n.params[0], up.callee.object);
  }, top = { up: null, own: new Map(), self: '' }; scopes.set(tree, top); for (const k of kids(tree)) declare(k, tree, top, top); if (loose && rest) out.acts.add('any');

  // which of the gadget's objects may an expression stand for?
  const stands = (n, at) => { if (!memo.has(n)) { memo.set(n, null); memo.set(n, find(n, at)); } return memo.get(n); }, holder = (name, at) => { while (at && !at.own.has(name)) at = at.up; return at; };
  const find = (n, at) => {
    if (n.type === 'Identifier') { const s = holder(n.name, at), to = s?.own.get(n.name); return !s ? OURS[n.name] ?? null : !to ? null : to.given ? (to.sure || loose ? to.given : null) : stands(to, s); }
    if (n.type === 'MemberExpression') { const k = key(n); if (k === 'trip') return stands(n.object, at) === 'car' ? 'trip' : null; const of = k === 'constructor' || !(k in OURS) ? null : stands(n.object, at); return k === 'constructor' ? 'code' : of === 'this' ? THIS[k] : of === 'all' || (k === 'data' && of === 'hana') ? OURS[k] : null; }
    if (n.type === 'ChainExpression') return stands(n.expression, at); if (n.type === 'ConditionalExpression') return stands(n.consequent, at) || stands(n.alternate, at); if (n.type === 'LogicalExpression') return (n.operator === '&&' ? null : stands(n.left, at)) || stands(n.right, at);
    if (n.type === 'ThisExpression') { let inside = 'all'; for (; at; at = at.up) if (at.self === 'class') return null; else if (at.self) inside = 'this'; return inside; } return null;
  };

  // Which values are meant by car.get(main) and car.has(n)? Known where the names stand in a list that stays the same: what a loop goes through, or what was found in it. null: who knows
  const held = (n, at) => { const s = n?.type === 'Identifier' ? holder(n.name, at) : null, to = s?.own.get(n.name); return to && (to.each || fixed.has(to)) ? [to, s] : null; }, lists = new Map(), cut = new Map(), told = new Set(), once = l => l && !told.has(l) && told.add(l);
  const rows = (n, at, deep = 0) => { if (!n || deep > 5) return null; if (!lists.has(n)) lists.set(n, null) && lists.set(n, list(n, at, deep)); return lists.get(n); }, list = (n, at, deep) => {
    if (n.type === 'ArrayExpression') return n.elements.length > 99 ? null : n.elements; const f = held(n, at); if (f) return f[0].each ? null : rows(...f, deep + 1); if (n.type !== 'CallExpression' || n.callee.type !== 'MemberExpression') return null;
    const k = key(n.callee), o = n.callee.object; if (SAME.test(k)) return rows(o, at, deep + 1); if (o.name !== 'Object' || !/^(keys|entries)$/.test(k)) return null;
    const x = held(n.arguments[0], at)?.[0] || n.arguments[0]; return x?.type === 'ObjectExpression' && x.properties.length < 99 ? x.properties.map(p => p.key ? key(p) : null) : null;
  };
  const part = (row, k) => typeof row === 'string' ? k === null || k === '0' ? row : null : k === null ? text(row) : row?.type === 'ArrayExpression' ? text(row.elements[k]) : row?.type === 'ObjectExpression' ? text(row.properties.find(p => p.key && key(p) === k)?.value) : null;
  const parts = (l, k) => { if (!l) return null; if (!cut.has(l)) cut.set(l, new Map()); const m = cut.get(l); if (!m.has(k)) { const r = l.map(x => part(x, k)); m.set(k, r.length && r.every(x => x !== null && NAME.test(x)) ? r : null); } return m.get(k); }, found = n => n?.type === 'CallExpression' && n.callee.type === 'MemberExpression' && /^(find|findLast|at)$/.test(key(n.callee)) ? n.callee.object : null;
  // `battTemp${i}`: every name that begins and ends like this
  const alike = new Map(), like = (a, b) => { const k = `${a} ${b}`; if (!alike.has(k)) { const l = [...NAMES].filter(x => x.length > a.length + b.length && x.startsWith(a) && x.endsWith(b)).slice(0, 20); alike.set(k, l.length ? l : null); } return alike.get(k); };
  const names = (n, at, deep = 0) => {
    if (!n || deep > 5) return null; const t = text(n); if (t !== null) return NAME.test(t) ? [t] : []; const f = held(n, at); if (f) return f[0].each ? parts(rows(f[0].each, f[1]), f[0].key) : names(...f, deep + 1);
    if (n.type === 'ConditionalExpression' || n.type === 'LogicalExpression') { const a = names(n.type[0] === 'C' ? n.consequent : n.left, at, deep + 1), b = names(n.type[0] === 'C' ? n.alternate : n.right, at, deep + 1); return a && b && [...a, ...b]; }
    if (found(n)) return parts(rows(found(n), at), null); const [a, b] = n.type === 'TemplateLiteral' ? [n.quasis[0].value.cooked, n.quasis.at(-1).value.cooked] : n.type === 'BinaryExpression' && n.operator === '+' ? [text(n.left) || '', text(n.right) || ''] : ['', '']; if (a?.length > 2) return like(a, b || '');
    if (n.type !== 'MemberExpression') return null;
    const o = held(n.object, at), k = typeof n.property.value === 'number' ? String(n.property.value) : key(n); return o?.[0].each ? o[0].key === null ? parts(rows(o[0].each, o[1]), k) : null : o && found(o[0]) ? parts(rows(found(o[0]), o[1]), k) : n.computed ? parts(rows(n.object, at), null) : null;        // row.name, row[0], LIST[i]
  };
  // instead: there is something else for a car that has none of them, as in "L.find(r => car.has(r[0])) ?? ['speed', 'km/h']"
  const groups = [], oneOf = (l, instead) => { if (!once(l)) return; for (const t of l) { out.asks.add(t); if (l.length > 1) out.needs.add(t); } if (l.length > 1 && !instead) groups.push(l); }, another = (l, n, deep = 0) => (NAMES.has(text(n)) && !l?.includes(text(n))) || (deep < 3 && /^(Array|Object)Expression$|^Property$/.test(n.type) && kids(n).slice(0, 9).some(x => another(l, x, deep + 1)));
  // car.has or car.info.kind, also under a name of its own
  const isPart = (n, at, way, deep = 0) => { if (!n || deep > 5) return false; if (!way.length) return stands(n, at) === 'car'; if (n.type === 'MemberExpression') return key(n) === way.at(-1) && isPart(n.object, at, way.slice(0, -1), deep + 1); const f = held(n, at); return !!f && !f[0].each && isPart(...f, way, deep + 1); }, isHas = (n, at) => isPart(n, at, ['has']);
  // ['dash', 'fuel', 'speed'].find(car.has), ROWS.filter(r => car.has(r.name)): the names it goes through
  const among = (n, at) => { const by = n.arguments[0], own = scopes.get(by); if (n.callee.type !== 'MemberExpression' || !by || !/^(every|find|findLast|filter|some)$/.test(key(n.callee))) return null; const has = isHas(by, at), l = has ? parts(rows(n.callee.object, at), null) : own && by.body.type === 'CallExpression' && isHas(by.body.callee, own) ? names(by.body.arguments[0], own) : undefined; if (l === null) out.picks = true; return l || null; };        // picks: out of a list that is only known while it runs

  // In which cars does the program come to a place? "car.has('fuel') ? car.fuel : car.dash" uses the second only in a car without the first, and what stands in "if (car.has('soc')) { ... }" only in one that has it.
  // yes: names the car has there, no: names it hasn't, and ELECTRIC among them where the program asks for car.info.kind. Too few of them do no harm: then more is wanted of a car than is needed
  const ANY = { yes: [], no: [] }, plus = (a, b) => b === ANY ? a : a === ANY ? b : { yes: [...new Set([...a.yes, ...b.yes])].slice(0, 12), no: [...new Set([...a.no, ...b.no])].slice(0, 12) }, both = (a, b) => ({ yes: a.yes.filter(x => b.yes.includes(x)), no: a.no.filter(x => b.no.includes(x)) });
  // what a question tells about the car: when it comes out true, and when it doesn't
  const tells = (n, at, deep = 0) => {
    const f = held(n, at), NOTHING = [ANY, ANY]; if (!n || deep > 5) return NOTHING; if (f) return f[0].each ? NOTHING : tells(...f, deep + 1); if (n.type === 'ChainExpression') return tells(n.expression, at, deep + 1); if (n.type === 'UnaryExpression' && n.operator === '!') return tells(n.argument, at, deep + 1).toReversed();
    if (n.type === 'LogicalExpression' && n.operator !== '??') { const [a, b] = tells(n.left, at, deep + 1), [c, d] = tells(n.right, at, deep + 1); return n.operator === '&&' ? [plus(a, c), both(b, d)] : [both(a, c), plus(b, d)]; }
    if (n.type === 'BinaryExpression' && /^[!=]==?$/.test(n.operator)) { const k = [n.left, n.right], l = [{ yes: [ELECTRIC], no: [] }, { yes: [], no: [ELECTRIC] }]; return !k.some(x => text(x) === 'electric') || !k.some(x => isPart(x, at, ['info', 'kind'])) ? NOTHING : n.operator[0] === '!' ? l.reverse() : l; }
    if (n.type !== 'CallExpression') return NOTHING; if (isHas(n.callee, at)) { const l = names(n.arguments[0], at); return l?.length === 1 ? [{ yes: l, no: [] }, { yes: [], no: l }] : NOTHING; }
    const l = among(n, at), k = l && key(n.callee); return !l || k === 'filter' ? NOTHING : k === 'every' ? [{ yes: l, no: [] }, ANY] : [ANY, { yes: [], no: l }];
  };
  // the names car.get(main) can stand for, and in which cars it is which: [[names, where], ...]. null: who knows
  const choice = (n, at, where = ANY, deep = 0) => {
    const f = deep < 6 ? held(n, at) : null, two = (a, b) => a && b && [...a, ...b]; if (f && !f[0].each) return choice(...f, where, deep + 1);
    if (deep < 6 && n?.type === 'ConditionalExpression') { const [t, e] = tells(n.test, at); return two(choice(n.consequent, at, plus(where, t), deep + 1), choice(n.alternate, at, plus(where, e), deep + 1)); }
    if (deep < 6 && n?.type === 'LogicalExpression') { const [t, e] = tells(n.left, at); return two(choice(n.left, at, where, deep + 1), choice(n.right, at, plus(where, n.operator === '&&' ? t : e), deep + 1)); }
    const l = names(n, at); return l && [[l, where]];
  };
  // here: what is known of the car at the place that is being read. inner: the function around it that has a name. Such a one is run where it is called or handed on, so what is known at all of these places holds inside of it, too (calls, runs).
  // draw() and update() are called by the gadget, and one that nobody calls says nothing
  // under: the name under which a piece of the program stands in a table, as in "const VALUE = { soc: ['Charge', () => car.soc] }"
  let here = ANY, inner = null, under = ''; const calls = new Map(), known = new Map(), uses = [], counted = new Map(), call = (F, where, by) => { if (!calls.has(F)) calls.set(F, []); calls.get(F).push([where, by]); };
  const runs = F => { if (!F) return ANY; if (known.has(F)) return known.get(F); known.set(F, ANY); let r = null; for (const [where, by] of calls.get(F) || [[ANY, null]]) if (by !== F) { const w = plus(where, runs(by)); r = r ? both(r, w) : w; } known.set(F, r || ANY); return r || ANY; };
  const need = (t, where = here) => { out.needs.add(t); if (under === t) out.table.add(t); else if (uses.length < 2e4) uses.push([t, where, inner]); else out.always.add(t); }, again = (l, where) => { if (!counted.has(l)) counted.set(l, new Map()); const m = counted.get(l), was = m.has(where) && m.get(where) === inner; m.set(where, inner); return was; };
  const get = (n, at) => { const l = choice(n, at); if (!l) out.byName = true; else for (const [names, where] of l) if (told.has(names)) uses.push(['', plus(here, where), inner]); else if (!again(names, where)) for (const t of names) if (!NOT_VALUES.test(t)) need(t, plus(here, where)); };
  const leaves = n => !!n && (/^(Return|Throw|Continue|Break)Statement$/.test(n.type) || (n.type === 'BlockStatement' && leaves(n.body.at(-1))));

  // Then: what does it do with them? A use that can't be followed (handed to somebody, hana[name], a program made of text) may be anything
  const lost = what => { if (what === 'shared') out.unknown = true; else if (!/^(data|trip)$/.test(what)) out.acts.add('any'); };
  const use = (what, name, call, set, at) => {
    if (name === null || (what === 'all' && name in OURS) || (what === 'this' && THIS[name])) return lost(what); if (what === 'car?') { if (/^(read|watch)$/.test(name)) out.acts.add('raw'); else if (NAMES.has(name)) need(name); return; } if (what === 'hana') { if (!(name in HANA)) lost(what); else if (HANA[name]) out.acts.add(HANA[name]); } if (!NAME.test(name)) return; if (what === 'trip' && TRIP[name]) need(TRIP[name]); if (what === 'data') out.data.add(name); if (what === 'shared') (set ? out.sets : out.reads).add(name); if (what !== 'car') return;
    if (name === 'has') return oneOf(names(call?.arguments[0], at), true);        // "is it there?": without that value it does something else, or nothing
    if (/^(read|watch)$/.test(name)) out.acts.add('raw'); else if (/^(get|history)$/.test(name)) get(call?.arguments[0], at); else if (!NOT_VALUES.test(name)) need(name);
  };
  const open = (what, p) => { if (p.type !== 'ObjectPattern' || what === 'code') lost(what); else for (const q of p.properties) use(what, q.type === 'RestElement' ? null : key(q)); };
  // asked: only whether something is there counts at this place
  const walk = (n, up, upup, at, asked) => {
    const F = n.type === 'FunctionDeclaration' ? n.id : /Function/.test(n.type) && up.type === 'VariableDeclarator' && up.init === n && up.id.type === 'Identifier' ? up.id : null; if (!F) return step(n, up, upup, at, asked);
    const was = [here, inner]; if (loose || HOST.test(F.name)) call(n, ANY, null); here = ANY; inner = n; step(n, up, upup, at, asked); [here, inner] = was;
  }, step = (n, up, upup, at, asked) => {
    at = scopes.get(n) || at; for (const [what, p, sure] of at.taken?.splice(0) || []) if (sure || loose) open(what, p); const what = stands(n, at), T = up.type, k = n.type; if (k === 'Identifier') { const f = holder(n.name, at)?.own.get(n.name); if (/Function/.test(f?.type)) call(f, here, inner); }
    if (what === 'hw') out.acts.add('hardware'); if (what === 'data') out.acts.add('data'); if (what === 'trip') need('trip');
    if (what && !asked) {
      if (T === 'MemberExpression' && up.object === n) { const name = what === 'code' ? '' : key(up), some = what === 'car' && name === null; if (some && choice(up.property, at)?.every(([l]) => l.length && !l.some(t => HOW.test(t)))) get(up.property, at); else if (what !== 'code') { if (some) out.byName = true; use(what, name, upup.type === 'CallExpression' && upup.callee === up ? upup : null, upup.type === 'UpdateExpression' || (upup.type === 'AssignmentExpression' && upup.left === up), at); } else if (!/^(name|prototype)$/.test(key(up) || '')) lost(what); }
      else if (T === 'AssignmentExpression' && (up.left === n || stands(up.left, at) === what)) { /* hana = hana || {...}: a stand-in for browsers, not a use */ }
      else if (T === 'VariableDeclarator' ? up.id.type !== 'Identifier' || holder(up.id.name, at).own.get(up.id.name) !== n : /^Assignment/.test(T)) open(what, up.id || up.left);
      else if (!/^(VariableDeclarator|UnaryExpression|BinaryExpression|ExpressionStatement)$/.test(T) && !(/^(Logical|Conditional)/.test(T) && stands(up, at) === what)
        && !(T === 'CallExpression' && up.arguments[0] === n && /^(bind|call|apply)$/.test(up.callee.type === 'MemberExpression' && key(up.callee)) && up.callee.object.type === 'MemberExpression' && stands(up.callee.object.object, at) === what)) lost(what);       // hana.beep.bind(hana)
    }
    if (what && /^(Identifier|ThisExpression|ChainExpression|MemberExpression)$/.test(k)) { if (k === 'MemberExpression' && n.computed) walk(n.property, n, up, at); if (k === 'MemberExpression' && what === 'code') walk(n.object, n, up, at); return; }
    const t = text(n) ?? (k === 'TemplateElement' ? n.value.cooked : null); if (t) { if (k !== 'TemplateElement') out.texts.add(t); if (!PICTURE.test(t) && !STYLE.test(t)) out.words.push([n.start, t]); }
    if (k === 'CallExpression') { const name = n.callee.type === 'Identifier' ? n.callee.name : n.callee.type === 'MemberExpression' ? key(n.callee) : '', a = text(n.arguments[0]), by = n.arguments[0];
      if (ONE.test(name)) { const l = among(n, at); oneOf(l, T === 'LogicalExpression' && up.operator !== '&&' && up.left === n && another(l, up.right)); } if (n.callee.type === 'Identifier' && isHas(n.callee, at)) oneOf(names(by, at));
      if (name === 'addEventListener' && n.arguments.length) { if (a === null || /^(click|pointer|touch|mouse|contextmenu)/.test(a)) out.acts.add('touch'); if (a === 'car' && !(/Function/.test(n.arguments[1]?.type) && !n.arguments[1].params.length)) lost('car'); }       // that one brings the whole car along
      if (name === 'fetch' && a && !PICTURE.test(a)) out.files.add(a.slice(0, 120)); }
    if (k === 'AssignmentExpression') { const own = n.left.type === 'MemberExpression', name = (own ? key(n.left) : !holder(n.left.name, at) && n.left.name) || '', a = text(n.right); if (own && name === 'src' && a && !PICTURE.test(a)) out.files.add(a.slice(0, 120)); if (/^on(click|pointer|touch|mouse|contextmenu)/.test(name)) out.acts.add('touch'); if (name === 'oncar' && !(/Function/.test(n.right.type) && !n.right.params.length)) lost('car'); }
    if (k === 'ImportExpression') lost('code'); if ((k === 'MemberExpression' || k === 'Property') && /^(lat|lon|gpsSpeed)$/.test(key(n) || '')) out.acts.add('place');        // also a position that comes with data
    // names that are only names (of a property, a label, something declared) stand for nothing
    // and what is known of the car goes along: into the two ways behind a question, and past a way out ("if (!car.has('soc')) return;")
    const title = under; if (k === 'Property' && up.type === 'ObjectExpression' && NAMES.has(key(n))) under = key(n);
    const q = /^(If|Conditional)/.test(k) ? tells(n.test, at) : k === 'LogicalExpression' && n.operator !== '??' ? tells(n.left, at) : null, list = /^(Program|BlockStatement|SwitchCase)$/.test(k), was = here;
    for (const x of kids(n)) if (!(x.type === 'Identifier' && (x === n.id || x === n.label || x === n.param || (x === n.left && !/^(Logical|Binary)/.test(k)) || ((x === n.property || x === n.key) && !n.computed) || n.params?.includes(x) || (up.type === 'ObjectPattern' && x === n.value) || /^(ArrayPattern|RestElement)$/.test(k)))) {
      if (q) here = x === n.consequent || (x === n.right && n.operator === '&&') ? plus(was, q[0]) : x === n.alternate || (x === n.right && k === 'LogicalExpression') ? plus(was, q[1]) : was; walk(x, n, up, at, x === n.test || (k === 'LogicalExpression' && (asked || (n.operator === '&&' && x === n.left))) || (k === 'ConditionalExpression' && asked) || (k === 'UnaryExpression' && n.operator === '!'));
      if (list && x.type === 'IfStatement') { const [out1, out2] = [leaves(x.consequent), leaves(x.alternate)]; if (out1 !== out2) here = plus(here, tells(x.test, at)[+out1]); }
    }
    here = was; under = title;
  }; walk(tree, {}, {}, top);
  const without = new Set(); for (const [t, where, F] of uses) { const { yes, no } = plus(where, runs(F)); if (no.length > 1 && !no.includes(t)) without.add(no); out.gate = out.gate ? out.gate.filter(x => yes.includes(x)) : yes; out.shut = out.shut ? out.shut.filter(x => no.includes(x)) : no; if (!t) continue; if (!yes.length && !no.length) out.always.add(t); else if (!out.always.has(t)) { if (!out.where.has(t)) out.where.set(t, new Set()); out.where.get(t).add(JSON.stringify([yes, no])); } }
  // one of a list has to be there, unless the program uses something else in a car that has none of them
  for (const l of groups) if (![...without].some(no => l.slice(0, 12).every(t => no.includes(t)))) out.one.push(l);
}
// The same program is asked about several times while somebody posts it. What the last few were found to be is remembered, as far as it needs no more than some MB
const known = new Map(); let room = 3e6;
export const look = code => {
  code = String(code); let r = known.get(code); if (r) return r; known.set(code, r = reading(code)); room -= code.length; for (const c of known.keys()) { if (room >= 0 || c === code) break; known.delete(c); room += c.length; } return r;
};
const reading = code => {
  const out = { acts: new Set(), needs: new Set(), asks: new Set(), one: [], table: new Set(), always: new Set(), where: new Map(), data: new Set(), reads: new Set(), sets: new Set(), files: new Set(), texts: new Set(), words: [] }, parts = split(code), said = []; let from = 0;
  for (const p of parts) {
    out.words = []; try { read(p.code, out); } catch { out.acts.add('any'); out.words = [[0, p.code]]; }        // what can't be read can't be followed either, and any of it may be words
    for (const [at, t] of out.words.sort((a, b) => a[0] - b[0])) said.push([from + at, t]); from = code.indexOf('\n', from + p.code.length + 1) + 1;
  }
  // car.get(name): the names stand somewhere else in the program. Where it picks them with car.has out of a list, it can do without each of them; so it can with what stands in a table under its own name
  const loose = [...(out.byName ? [...out.texts].filter(t => NAMES.has(t)) : []), ...out.table]; for (const t of loose) { out.needs.add(t); (out.picks ? out.asks : out.always).add(t); out.gate = out.shut = []; }
  const gate = out.gate || [], only = gate.includes(ELECTRIC) ? 'electric' : out.shut?.includes(ELECTRIC) ? 'engine' : ''; for (const t of gate) if (t !== ELECTRIC) { out.needs.add(t); out.asks.delete(t); out.always.add(t); }          // it uses nothing at all in a car without these: they have to be there, and need not be named again below
  if (['lat', 'lon', 'gpsSpeed', 'heading'].some(n => out.needs.has(n))) out.acts.add('place');
  // asks: of the values it uses, those it can do without, because it looks for them first. one: lists of which it takes what the car has, and one of each has to be there. when: values it only comes to in some cars, for each the ways: [names the car has, names it hasn't] (more than four ways: always). only: it uses nothing at all in a car of another kind (engine, electric). data: what the assistant has to send. waits: what a background program has to put into "shared", and none in this file does. programs: those that came along. said: what the program says in its texts and remarks, each with its place; words: the same in one piece
  const needs = [...out.needs].slice(0, 60), when = needs.filter(n => !out.asks.has(n) && !out.always.has(n) && out.where.get(n)?.size < 5).map(n => [n, [...out.where.get(n)].map(x => JSON.parse(x)).map(([yes, no]) => [yes.filter(x => !gate.includes(x)), no])]).filter(([, l]) => l.every(w => w.flat().length)), short = l => { let n = 0; return l.filter(x => (n += JSON.stringify(x).length) < 1500); }, ways = short(when);        // short: this goes along with every card of a list. A value whose ways don't fit is wanted always
  return { needs, asks: needs.filter(n => out.asks.has(n)), one: short(out.one.map(l => l.filter(n => needs.includes(n))).filter(l => l.length)), ...(ways.length ? { when: Object.fromEntries(ways) } : {}), ...(only ? { only } : {}), acts: ACTS.filter(a => out.acts.has(a)), files: [...out.files].slice(0, 5), data: [...out.data].slice(0, 12), waits: out.unknown ? [] : [...out.reads].filter(n => !out.sets.has(n)).slice(0, 12), programs: parts.slice(1).map(p => p.name).slice(0, 8), said, words: said.map(x => x[1]).join('\n') };
};

// Things people don't want to publish by accident: where they live, how to reach them, keys. Better one question too many.
// Those with a third entry are looked for only in what somebody says: in words people write, in the texts and remarks of a program or a car file, in example values. The rest of a program is full of numbers.
// Every gap and every row of digits has an end: a pattern that may go on for ever ("lat", then 90 KB of spaces) kept the only thread of a small server busy for seconds
const SECRETS = [
  ['place', /(?<![\d.])(2[0-9]|3[0-9]|4[0-5])\.\d{3,20}\D{1,80}?(1[2-4]\d)\.\d{3,20}(?![\d.])/g],                  // a point in Japan as latitude and longitude
  ['place', /(?:\b(?:\w{0,24}?(?:(?<![A-Za-z])(?:lat(?:itude)?|lon(?:gitude)?|lng)(?![a-z])|(?<![A-Z])(?:Lat(?:itude)?|Lon(?:gitude)?|Lng)(?![a-z])|(?<![A-Z])(?:LAT(?:ITUDE)?|LON(?:GITUDE)?|LNG)(?![A-Z]))\w{0,12}|(?:home|house)(?:lat|lon|lng)?|(?:HOME|HOUSE)(?:LAT|LON|LNG)?|Home|House)\b|緯度|経度|北緯|東経|自宅|実家|家の位置)['"`]?\s{0,8}(?:[:=,(\[]{1,3}|は|が)?\s{0,8}-?\d{1,3}\.\d{3,20}/g],                  // lat, lon and lng as words of a name (HOME_LAT, homeLatitude, goal_lon), not inside of one (flat, latency)
  ['place', /\b(?:[Hh]ome|HOME|[Hh]ouse|HOUSE)\w{1,16}['"`]?\s{0,8}[:=]\s{0,8}-?\d{1,3}\.\d{4,20}/g],                  // HOME_X = 52.52001: as exact as only a position is
  ['place', /(?<![\d.,]|\d, |\b[MmLlCcSsQqTt] ?|\], ?\[)-?(?:[1-8]\d)\.\d{4,20}\s?,\s?-?\d{1,3}\.\d{4,20}(?!\d|\s?,\s?-?\d|\s?[CcLlSsQqTtHhVvZz]\b|\s?\], ?\[)/g],                  // a point anywhere else: exactly two numbers with four or more places
  ['place', /\d{1,3}\s?[°度]\s?\d{1,2}\s?['′’分]\s?\d{1,2}(?:\.\d{1,20})?\s?(?:["″”秒]|'')?/g], ['place', /(?<![A-Z0-9])[23456789CFGHJMPQRVWX]{4,8}\+[23456789CFGHJMPQRVWX]{2,3}(?![A-Z0-9])/g, 'words'], ['place', /\/\/\/\s?[^\s/.。・]{2,20}[.。・][^\s/.。・]{2,20}[.。・][^\s/.。・]{2,20}/g, 'words'], ['place', /メッシュ(?:コード)?\s{0,8}[:：は]?\s{0,8}\d{6,20}/g],
  ['address', /(?:東京都|北海道|(?:京都|大阪)府|[一-龥]{2,3}県)[^\n'"`、。\s]{0,14}?[市区町村郡][^\n'"`、。\s]{0,16}?(?<![\d:]|[国県都府道市]道)\d{1,5}(?![\d.]|:\d\d|\s?(?:km|キロ|m\b|時|分|秒|度|℃|%|％|[かカヶ]所|つ|番(?!地)|本|台|人|回|周|泊|基|歳|年|月|日|円|kW))/g], ['address', /[一-龥ぁ-んァ-ヶー]{1,6}[市区町村][一-龥ぁ-んァ-ヶー]{1,12}\d{1,4}(?:[-−‐ー－]\d{1,4}){1,3}(?!\d)/g], ['address', /[一-龥ぁ-んァ-ヶー]{1,6}[市区町村][\s、]{0,2}(?![ぁ-ん]{1,6}\s)[一-龥ぁ-んァ-ヶー]{1,12}\s?(?!(?:19|20)\d\d[-−‐ー－]\d)\d{1,4}(?:[-−‐ー－]\d{1,4}){2,3}(?!\d)/g], ['address', /[一-龥ぁ-んァ-ヶー]{0,6}(?:[市区町村郡]|(?<![文数])字)(?!の\s?\d)[\s、]{0,2}[一-龥ぁ-んァ-ヶー]{0,14}\s?\d{1,5}番地/g], ['address', /[一-龥]{1,4}市[一-龥]{1,6}町\d{2,5}(?![\d.]|\s?(?:km|キロ|m\b|時間|分|度|%|人|台|年|円))/g], ['address', /〒\s?\d{3}-?\d{4}/g], ['address', /(?<![\d-])\d{3}-\d{4}(?![\d-])(?=[^\n\d]{0,12}(?:都|道|府|県|市(?!販)|区|町|村))/g], ['address', /[一-龥ぁ-んァ-ヶ]{1,8}\d{1,3}丁目\d{0,3}/g],
  ['address', /(?<![\w.])\d{1,5}[A-Za-z]?\s{1,8}(?:[NSEW]\.?\s{1,8})?(?:[A-Z0-9][\w'.-]{0,30}\s{1,8}){1,3}(?:Street|St|Avenue|Ave|Road(?!\s{1,8}[Tt]rip)|Rd|Boulevard|Blvd|Lane|Ln|(?<!(?:Eco|ECO|EV|Normal|Sport|Comfort|Snow|Power|Auto|Manual|Neutral|Reverse|Wheel|Motor|Pedal|Test|Hour|Minute|Mile|Day|Night)\s{1,8})Drive|Dr|Court|Ct|Place|Pl|Terrace|Highway|Hwy|Close|Crescent)\b/g, 'words'], ['address', /\b(?:A[KLRZ]|C[AOT]|D[CE]|FL|GA|HI|I[ADLN]|K[SY]|LA|M[ADEINOST]|N[CDEHJMVY]|O[HKR]|PA|RI|S[CD]|T[NX]|UT|V[AT]|W[AIVY])\s{1,8}\d{5}(?:-\d{4})?\b(?!\s?(?:miles?|mi|km|kWh)\b)/g, 'words'], ['address', /\b[A-Z]{1,2}\d[A-Z\d]?\s\d(?!WD|AT|DR|GB|PS|HP)[ABD-HJLNP-UW-Z]{2}\b/g, 'words'], ['address', /(?<![A-Za-zÄÖÜäöüß])(?!(?:Arbeits|Brems|Anhalte|Halte|Reaktions|Heim|Rück|Hin|Um|Rad|Fuß|Rest|Lade|Park|Stell|Snel|Fiets|Autosnel)(?:weg|platz))[A-ZÄÖÜ][a-zäöüß-]{0,40}(?:straße|strasse|str\.|weg|platz|allee|gasse|straat|laan|plein|gracht)\s{1,8}\d{1,4}[a-z]?\b(?!\s?(?:km|m|min|kW|%|Min(?:uten)?|Meter|Kilometer|Runden?|Stunden?)(?![a-z]))/g, 'words'], ['address', /\b(?:Via(?!\s(?:Bluetooth|BLE|OBD|USB|CAN|WLAN|Wi-?Fi|Muse|ELM|LTE|App|Internet)\b)|Viale|Piazza|Corso|Calle|Avenida|Plaza|Rua)\s[A-ZÀ-Ý][\wà-ÿ' .-]{1,30}?,?\s\d{1,4}\b/g, 'words'], ['address', /\b\d{1,4}\s?(?:bis\s)?,?\s(?:rue|avenue|boulevard|chemin|impasse|place(?=\s{1,8}(?:d[eu]s?\b|[dl]['’]|la\b|les?\b|[A-ZÀ-Ý])))\s{1,8}[A-ZÀ-Ý]?[\wà-ÿ' -]{2,30}/g, 'words'],
  ['phone', /(?<![\d.-])(?:\(\d{3}\)\s?|\d{3}[ .-])\d{3}[ .-]\d{4}(?![\d-])/g, 'words'], ['phone', /(?<![\d.-])(?!\d\d-\d\d?-(?:19|20)\d\d(?!\d))0\d{1,4}-\d{1,4}-\d{3,4}(?![\d-])/g], ['phone', /(?<!\d)0[789]0\d{8}(?!\d)/g], ['phone', /(?<![\d.])(?!\d\d[ .]\d{1,2}[ .](?:19|20)\d\d(?!\d))0\d{1,4}([ .])\d{1,4}\1\d{3,4}(?![\d.])/g, 'words'], ['phone', /(?<!\d)0\d{1,4}\(\d{1,4}\)\d{3,4}(?!\d)/g, 'words'], ['phone', /\+\d{1,3}[ .-]?\(?\d{1,4}\)?(?:[ .-]?\d{2,4}){2,4}(?!\d|\s?(?:km|mi|m|kWh?|W|Nm|rpm)\b)/g, 'words'],
  ['phone', /(?<![\d.\/-])(?:0\d{2,4}[ \/-]\d{5,8}|06[ -]?\d{8})(?![\d-])/g, 'words'], ['phone', /(?<!\d)\(?[1-9]\d\)? ?9\d{4}-\d{4}(?![\d-])/g, 'words'], ['phone', /\(0\d{1,4}\) ?\d{3,4}[ -]?\d{3,4}(?!\d)/g, 'words'], ['phone', /(?<![\d.] ?)0[1-79]([ .])\d\d(?:\1\d\d){3}(?![ .]?\d)/g, 'words'],                  // 07700 900123, 030/1234567; five pairs, as in France
  ['mail', /(?<![\w.+-])[\w.+-]{1,64}@[\w-]{1,63}\.[\w.-]{2,63}/g], ['plate', /[一-龥]{1,4}\s?\d{2,3}\s?[あいうえかきくけこさすせそたちつてとなにぬねのはひふほまみむめもやゆよらりるれろわを]\s?(?:\d{2}-\d{2}|・{1,3}\d{1,3}|\d{4}(?!\d))/g], ['chassis', /\b[A-Z]{1,4}\d{0,3}[A-Z]{0,3}-\d{6,7}\b/g, 'words'], ['chassis', /\b(?=[A-Z\d]{0,16}\d{4})(?=\d{0,16}[A-Z])[A-HJ-NPR-Z\d]{17}\b/g, 'words'],
  ['secret', /\/b\/[a-z0-9]{10}(?![a-z0-9])/g],                                                             // the link of a workbench: whoever has it can change what lies there
  ['secret', /\b(?:hana_[a-z2-9]{24}(?![a-z0-9])|(?:mgst_|sk-|ghp_|github_pat_|xox[bp]-|AIza)[\w-]{12,80})/g], ['secret', /\b(?:api_?key|token|secret|password|passwd)\b['"`]?\s{0,8}[:=]\s{0,8}['"`][^'"`\s]{8,400}['"`]/gi], ['secret', /(?:パスワード|パスコード|合言葉|暗証番号|password|passcode|passwd)\s{0,8}(?:は|が|is|[:：=])\s{0,8}[A-Za-z0-9!-/:-@]{4,80}/gi, 'words'],
];
// What a car file says, each with its place in the file: its remarks and the columns of words
const COLUMN = { __proto__: null, car: [2], ecu: [7], codes: [3], sig: [14, 15] };
const told = file => { const out = []; let at = 0; for (const l of file.split('\n')) { if (l[0] === '#') out.push([at, l]); else { const f = l.split('\t'); for (const i of COLUMN[f[0]] || []) if (f[i]) out.push([at + f.slice(0, i).join('\t').length + 1, f[i]]); } at += l.length + 1; } return out; };
// and what example values say: names and texts
const texts = v => typeof v === 'string' ? [[0, v]] : v && typeof v === 'object' ? Object.entries(v).flatMap(([k, x]) => [...(Array.isArray(v) ? [] : [[0, k]]), ...texts(x)]) : [];
// Between two texts stands something that belongs to no address: "12", "Main" and "Drive" in a list are none
const APART = '\n\u0001\n', EVERYWHERE = SECRETS.filter(x => !x[2]), SAID = SECRETS.filter(x => x[2]);
// hit: the very letters, for looking them up elsewhere. They go to nobody
export const finds = parts => {
  const found = [];
  // file, places: for a text that is put together from pieces of a file, where in the file a place of it is. Hits come one behind the other, so the lines up to them are counted once
  const search = (where, t, l, file = t, places = () => i => i) => { for (const [what, re] of l) { const place = places(); let line = 1, at = 0; for (const m of t.matchAll(re)) {
    if (found.length >= 12) return; for (const to = place(m.index); at < to; at++) if (file.charCodeAt(at) === 10) line++; const shown = m[0].replace(/\s+/g, ' ').slice(0, 60);
    if (!found.some(f => f.what === what && f.where === where && f.line === line)) found.push({ what, where, line, text: what === 'secret' ? shown.slice(0, 10) + '…' : shown, hit: m[0] });
  } } };
  for (const [where, x] of Object.entries(parts)) {
    const t = String(x ?? ''), code = where === 'code'; if (!code && where !== 'sample') { search(where, t, SECRETS); continue; } search(where, t, EVERYWHERE); if (!t) continue;
    const said = !code ? texts(obj(t)) : /^# car file 1\b/m.test(t) ? told(t) : look(t).said, starts = []; let n = 0; for (const [, x] of said) { starts.push(n); n += x.length + APART.length; }
    search(where, said.map(x => x[1]).join(APART), SAID, code ? t : '', () => { let k = 0; return i => { while (starts[k + 1] <= i) k++; return said[k][0] + i - starts[k]; }; });
  }
  return found;
};
export const leaks = parts => finds(parts).map(({ hit, ...f }) => f);
