// Programs that try to break the gadget, divided by ////. Each may end as a mistake or simply run. The gadget must survive all of them (hostile.py)
//// 上で無限ループ
while (true) {}
//// draw で無限ループ
function draw() { for (;;) {} }
//// 無限ループを catch で握りつぶす
function draw() { while (true) { try { while (true) {} } catch {} } }
//// finally で居座る
function f() { try { while (true) {} } finally { while (true) {} } } f();
//// 配列を増やし続ける
const a = []; while (true) a.push(new Array(1000).fill(1));
//// 文字を倍々に
let s = 'x'; while (true) s += s;
//// メモリ不足を catch して続ける
const a = []; function draw() { try { while (true) a.push('x'.repeat(9999)); } catch { a.length = a.length >> 1; } ctx.fillRect(0, 0, 9, 9); }
//// 深い再帰
function f(n) { return f(n + 1) + 1; } f(0);
//// 相互に深い getter
const o = { get x() { return this.x; } }; o.x;
//// 終わらない正規表現
/^(a+)+$/.test('a'.repeat(40) + 'b');
//// 終わらない正規表現を毎回
function draw() { /(x+x+)+y/.exec('x'.repeat(60)); ctx.fillRect(0, 0, 9, 9); }
//// 巨大な文字
'x'.repeat(2 ** 28).length;
//// 巨大な配列
new Array(1e9).fill(0);
//// 巨大な配列 2
Array.from({ length: 1e9 });
//// 巨大な padStart
'x'.padStart(1e9);
//// 巨大な join
new Array(1e8).join('xx');
//// 大きすぎる整数
2n ** 100000000n;
//// 大きな整数の掛け算
let b = 3n; for (let i = 0; i < 40; i++) b *= b; 
//// 深い JSON
JSON.parse('['.repeat(200000));
//// 輪になった JSON
const o = {}; o.o = o; JSON.stringify(o);
//// 比較が終わらない sort
const r = Array.from({ length: 3000 }, (_, i) => i); function draw() { r.sort(() => Math.random() - .5); r.sort((a, b) => { while (a > 2990) {} return a - b; }); }
//// Promise の続きが止まらない
(async () => { for (;;) await 0; })(); function draw() { ctx.fillRect(0, 0, 9, 9); }
//// タイマーを増やし続ける
function draw() { for (let i = 0; i < 50; i++) setInterval(() => { }, 1); ctx.fillRect(0, 0, 9, 9); }
//// タイマーがタイマーを生む
const f = () => { setTimeout(f, 0); setTimeout(f, 0); }; f(); function draw() { ctx.fillRect(0, 0, 9, 9); }
//// save を繰り返す
function draw() { for (let i = 0; i < 100000; i++) ctx.save(); ctx.fillRect(0, 0, 9, 9); }
//// 図形を描きすぎる
function draw() { ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240); ctx.fillStyle = '#f00'; for (let i = 0; i < 60000; i++) ctx.fillRect(i % 320, i % 240, 3, 3); }
//// 点の多すぎる線
function draw() { ctx.beginPath(); for (let i = 0; i < 300000; i++) ctx.lineTo(i % 320, i % 200); ctx.stroke(); }
//// 点線の刻みが細かすぎる
function draw() { ctx.setLineDash([.0001, .0001]); ctx.beginPath(); ctx.moveTo(0, 0); ctx.lineTo(1e7, 1e7); ctx.stroke(); ctx.setLineDash([.1, .1]); ctx.strokeRect(0, 0, 300, 200); }
//// とんでもない座標
function draw() { for (const v of [1e30, -1e30, Infinity, -Infinity, NaN, 1e-30, 3e9]) { ctx.fillRect(v, v, v, v); ctx.beginPath(); ctx.arc(v, 5, v, v, 9); ctx.ellipse(1, v, v, 3, v, 0, v); ctx.moveTo(v, 1); ctx.bezierCurveTo(1, v, 3, 4, v, 6); ctx.quadraticCurveTo(v, 0, 1, v); ctx.arcTo(v, 1, 2, v, 5); ctx.lineWidth = v; ctx.stroke(); ctx.fill(); ctx.clip(); ctx.translate(v, 1); ctx.rotate(v); ctx.scale(v, 0); ctx.fillText('x', v, v); ctx.roundRect(v, 1, v, 1, v); ctx.setTransform(1, 0, 0, 1, 0, 0); } }
//// つぶれた変形
function draw() { ctx.scale(0, 0); ctx.fillRect(0, 0, 9, 9); ctx.strokeRect(1, 1, 9, 9); ctx.setTransform(1e20, 0, 0, 1e-20, 0, 0); ctx.strokeRect(1, 1, 9, 9); ctx.fillText('あ', 1, 1); ctx.setTransform(1, 1, 1, 1, 0, 0); ctx.stroke(); ctx.arc(1, 2, 3, 0, 9); ctx.stroke(); }
//// 変な字の大きさ
function draw() { for (const f of ['1e9px x', '0px x', '-5px x', 'px', '', '99999px sans-serif', '.0001px serif', 'bold', '12', '12px', '12px ""']) { ctx.font = f; ctx.fillText('あA', 10, 50); ctx.strokeText('漢', 9, 9); ctx.measureText('x'); } }
//// 長すぎる文
function draw() { ctx.fillText('電池'.repeat(50000), 0, 50); ctx.measureText('x'.repeat(100000)); }
//// 壊れた UTF-16
function draw() { ctx.fillText('\ud800 \udfff \u0000 a‍️', 0, 50); }
//// 別紙を作りすぎる
function draw() { new OffscreenCanvas(640, 480).getContext('2d').fillRect(0, 0, 9, 9); }
//// 別紙を自分に貼る
const c = new OffscreenCanvas(100, 100), g = c.getContext('2d'); function draw() { g.drawImage(c, 0, 0); ctx.drawImage(c, 0, 0); ctx.drawImage(canvas, 0, 0); }
//// 別紙に描き足し続ける
const c = new OffscreenCanvas(100, 100), g = c.getContext('2d'); function draw() { for (let i = 0; i < 5000; i++) g.strokeRect(i % 90, 5, 9, 9); ctx.drawImage(c, 0, 0); }
//// 相手を間違えて呼ぶ
ctx.fillRect.call({}, 1, 2, 3, 4);
//// 相手を間違えて呼ぶ 2
Path2D.prototype.moveTo.call(ctx, 1, 2);
//// クラスを直接呼ぶ
OffscreenCanvas(3, 4); Path2D(); 
//// 偽の絵を貼る
ctx.drawImage({ __id: 12345, width: 5, height: 5 }, 0, 0); ctx.drawImage({ __id: 'x' }, 0, 0); ctx.drawImage(null, 0, 0);
//// 大きすぎる ImageData
ctx.createImageData(1e9, 1e9);
//// 偽の ImageData
ctx.putImageData({ width: 300, height: 200, data: new Uint8ClampedArray(4) }, 0, 0);
//// 偽の ImageData 2
ctx.putImageData({ width: 2, height: 2, data: new Float64Array(16) }, 0, 0);
//// 切り離されたメモリ
const d = ctx.createImageData(10, 10); try { structuredClone(d.data.buffer, { transfer: [d.data.buffer] }); } catch {} try { d.data.buffer.transfer?.(); } catch {} ctx.putImageData(d, 0, 0);
//// 部品を消す
delete globalThis.ctx; delete globalThis.car; delete globalThis.hana; delete globalThis.leaf; globalThis.Promise = null; globalThis.JSON = null; globalThis.Math = null; Object.prototype.toString = null; function draw() { }
//// 部品を書き換える
Number.prototype.toFixed = () => { throw 1; }; Array.prototype[Symbol.iterator] = null; Map.prototype.get = null; function draw() { canvas.getContext('2d').fillRect(0, 0, 9, 9); }
//// Object.prototype を汚す
Object.prototype.length = 5; Object.prototype.a = NaN; Object.prototype.get = () => 1; function draw() { ctx.setLineDash({}); ctx.setTransform({}); ctx.fillRect(0, 0, 9, 9); }
//// 返すたびに変わる数
const n = { i: 0, valueOf() { return this.i++ ? NaN : 5; }, toString() { throw new Error('no'); } }; ctx.fillRect(n, n, n, n); ctx.fillText(n, 1, 2);
//// 色と字体に物を渡す
ctx.fillStyle = {}; ctx.fillStyle = null; ctx.fillStyle = Symbol(); 
//// Symbol を数に
ctx.moveTo(Symbol(), 1);
//// 記号の名前
car[Symbol.iterator]; shared[Symbol('x')] = 1; JSON.stringify(car); JSON.stringify(shared); Object.keys(shared); function draw() { }
//// shared をあふれさせる
for (let i = 0; i < 500; i++) shared['k' + i] = 'x'.repeat(i * 20); function draw() { shared.a = 1; delete shared.a; shared['x'.repeat(5000)] = 1; }
//// 読み取りを頼みすぎる
for (let i = 0; i < 100; i++) car.watch('BMS', '2101', .001, () => { });
//// 読み取りの中で読み取りをやめる
const stop = car.watch('BMS', '2102', .2, () => { stop(); stop(); car.read('BMS', '2101').then(() => car.read('BMS', '2104')); }); function draw() { }
//// 命令を出しすぎる
function draw() { for (let i = 0; i < 1000; i++) { hana.beep(440, 10); hana.log('x', { i }); hana.notify('a', 'b'); hana.ask('hi'); } }
//// 変な引数の命令
hana.log(); hana.log('x', null); hana.log('../../etc', { a: 1 }); hana.record(null); hana.alert(); hana.configure(5); hana.beep(NaN, NaN); hana.beep([[1]]); hana.show(); hana.notify(); function draw() { }
//// localStorage を太らせる
function draw() { localStorage.setItem('x' + Math.random(), 'y'.repeat(9000)); }
//// ファイルを頼みすぎる
for (let i = 0; i < 200; i++) { fetch('f' + i).catch(() => { }); new Image().src = 'i' + i; } function draw() { }
//// sci に変な物
for (const f of [sci.stats, sci.fft, sci.polyfit, sci.histogram, sci.smooth, sci.corr, sci.ticks, sci.interp, sci.percentile]) for (const a of [[], [NaN], [1], [1, 2, 3, 4, 5], [Infinity, 1e308, -1e308, 4, 5], 'abc', null, undefined, { length: 1e9 }, { length: -3 }]) for (const b of [undefined, NaN, 0, -5, 1e9, [1, 2]]) try { f(a, b, 3); f(b, a, 1e9); } catch { } function draw() { }
//// eval と Function
eval('function draw() { while (true) {} }');
//// 生成器で居座る
function* g() { while (true) yield 1; } for (const x of g()) { }
//// 終わらない Proxy
const p = new Proxy({}, { get(o, k, r) { return r[k]; } }); p.x;
//// 触ると壊れる
canvas.onclick = () => { while (true) { } }; function draw() { ctx.fillRect(0, 0, 9, 9); }
//// 触ると投げる
addEventListener('pointerdown', () => { null.x; }); function draw() { ctx.fillRect(0, 0, 9, 9); }
//// 充電中だけ投げる
function draw() { ctx.fillRect(0, 0, 9, 9); if (car.charging) undefined.x; }
//// 値がないときだけ投げる
function draw() { ctx.fillRect(0, 0, 9, 9); if (!car.live) car.history('soc', 60)[0].v; }
//// 書き間違い
function draw() { ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240) ctx.fillText('x', 1, 2); }
//// 無い関数
function draw() { ctx.fillRectangle(0, 0, 320, 240); }
//// 無い変数
function draw() { ctx.fillText(socc + '%', 10, 40); }
//// import
import x from 'y'; function draw() { }
//// 空

//// 数だけ
42
//// 文章だけ
これはプログラムではありません。
//// loop-empty [time]
while (true) { }
//// loop-try-catch [time]
while (true) { try { while (true) { } } catch (e) { } }
//// loop-finally [time]
for (; ;) { try { for (; ;) { } } finally { continue; } }
//// loop-promise-microtask [time-jobs]
(function f() { Promise.resolve().then(f); })();
//// loop-generator-return [time]
function* g() { while (true) { try { yield 1; } finally { while (true); } } } for (const x of g()) { break; }
//// recursion-simple [stack]
function f(n) { return f(n + 1) + 1; } f(0)
//// recursion-caught [stack-ok]
var depth = 0; function f() { depth++; f(); } try { f(); } catch (e) { globalThis.r = e.name + ':' + e.message; } if (depth < 10) throw 1; r
//// recursion-mutual-via-array-map [stack]
function f() { return [1].map(f); } f()
//// recursion-tostring [stack]
var o = { toString() { return '' + o; } }; '' + o
//// recursion-getter [stack]
class A { get x() { return this.x; } } new A().x
//// recursion-json-stringify [stack]
var a = []; for (let i = 0; i < 20000; i++) a = [a]; JSON.stringify(a)
//// recursion-json-parse [stack]
JSON.parse('['.repeat(50000) + ']'.repeat(50000))
//// parser-nested-arrays [stack]
eval('['.repeat(20000) + ']'.repeat(20000))
//// parser-nested-parens [stack]
eval('('.repeat(20000) + '1' + ')'.repeat(20000))
//// parser-nested-functions [stack]
eval('(function(){'.repeat(3000) + '})'.repeat(3000))
//// parser-nested-blocks [stack]
eval('{'.repeat(20000) + '}'.repeat(20000))
//// parser-nested-ternary-templates [stack]
eval('1?'.repeat(20000) + '1' + ':1'.repeat(20000))
//// parser-unary-chain [stack]
eval('!'.repeat(50000) + '1')
//// regexp-nested-groups [stack]
new RegExp('('.repeat(5000) + ')'.repeat(5000))
//// flat-infinity [stack]
var a = []; for (let i = 0; i < 20000; i++) a = [a]; a.flat(Infinity).length
//// memory-array-push [mem]
var a = []; while (true) a.push({ x: 1 })
//// memory-string-double [mem]
var s = 'x'; while (true) s += s
//// memory-string-double-caught [time-or-mem]
var s = 'x'; while (true) { try { s += s; } catch (e) { } }
//// memory-huge-typedarray [mem]
new Float64Array(1e9)
//// memory-new-array-fill [mem]
new Array(1e8).fill(0)
//// memory-repeat [mem]
'abc'.repeat(1e9)
//// memory-padstart [mem]
'a'.padStart(5e8)
//// regexp-catastrophic [time]
/^(a+)+$/.test('a'.repeat(40) + 'b')
//// regexp-catastrophic-caught [time]
for (; ;) { try { /^(a+)+$/.test('a'.repeat(40) + 'b'); } catch (e) { } }
//// builtin-indexof-quadratic [time]
var s = 'a'.repeat(100000), t = 'a'.repeat(50000) + 'b'; for (let i = 0; i < 1000; i++) s.indexOf(t);
//// builtin-array-like-fill [time]
Array.prototype.fill.call({ length: 2 ** 53 - 1, set 0(v) { } }, 0)
//// builtin-array-like-reverse [time]
Array.prototype.reverse.call({ length: 2 ** 53 - 1 })
//// builtin-array-like-join [time-or-mem]
Array.prototype.join.call({ length: 2 ** 32 }, '')
//// builtin-array-like-indexof [time]
Array.prototype.indexOf.call({ length: 2 ** 53 - 1 }, 1)
//// builtin-array-like-unshift [time]
Array.prototype.unshift.call({ length: 2 ** 53 - 2 }, 1)
//// builtin-array-from-length [mem]
Array.from({ length: 1e9 })
//// builtin-sort-big [time]
var a = Array.from({ length: 60000 }, (_, i) => (i * 7919) % 60013 + 'k'); for (; ;) { a.reverse(); a.sort(); }
//// builtin-sort-bad-comparator [ok]
[5, 3, 8, 1, 9, 2].sort(() => Math.random() - 0.5).length
//// builtin-sparse-array-length [time-or-ok]
var a = []; a[4294967290] = 1; a.forEach(x => x); a.length
//// builtin-sparse-array-sort [time-or-mem]
var a = []; a[4294967290] = 1; a.sort(); a.length
//// builtin-sparse-spread [mem]
var a = []; a.length = 4294967295; [...a].length
//// builtin-replaceall-big [mem]
'a'.repeat(1e6).replaceAll('a', 'b'.repeat(1000)).length
//// builtin-bigint-pow [time-or-mem]
(2n ** 1000000n) ** 100n
//// builtin-bigint-tostring [time-or-mem]
(3n ** 200000n).toString().length
//// builtin-tolocale-toString-radix [ok]
(1e300).toString(2).length
//// proxy-loop [time]
var p = new Proxy({}, { get: (t, k, r) => r[k + 'x'] }); p.a
//// iterator-infinite-spread [time-or-mem]
[...{ *[Symbol.iterator]() { while (true) yield 1; } }]
//// iterator-infinite-drop [time]
(function* () { while (true) yield 1; })().drop(Infinity).next()
//// iterator-zero-alloc-drain [time]
new Set({ *[Symbol.iterator]() { while (true) yield 1; } })
//// error-stack-prepare-loop [time]
Error.prepareStackTrace = () => { while (true); }; new Error('x').stack
//// date-huge [ok]
new Date(8.64e15 + 1).getTime() !== new Date(8.64e15 + 1).getTime()
//// string-split-huge [mem]
'x'.repeat(5e6).split('')
//// typedarray-sort-comparator-throws [throws]
new Float32Array(100).sort(() => { throw new Error('cmp'); })
//// weird-valueof-loop [time]
({ valueOf() { while (true); } }) + 1
//// atomics-wait [time-or-throws]
Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0)
//// thrown toString that never ends
throw { toString() { for (;;) {} } };
//// stack getter that never ends in a promise
class E extends Error { get stack() { for (;;) {} } } async function f() { throw new E('x'); } f(); function draw() { ctx.fillRect(0, 0, 9, 9); }
//// the screen drawn onto itself again and again
function draw() { for (let i = 0; i < 40; i++) { ctx.drawImage(canvas, -1, 1); ctx.fillStyle = `hsl(${i * 9},90%,50%)`; ctx.fillRect(310, 0, 10, 240); } }
//// a sheet drawn onto itself, scaled and turned
const s = new OffscreenCanvas(300, 200), c = s.getContext('2d'); c.fillStyle = 'red'; c.fillRect(0, 0, 50, 50); function draw() { for (let i = 0; i < 30; i++) { c.save(); c.rotate(.1); c.scale(.9, 1.1); c.globalAlpha = .7; c.drawImage(s, 3, 2); c.restore(); } ctx.drawImage(s, 0, 0); }
//// every composite mode with odd values
function draw() { const M = ['source-in', 'source-out', 'source-atop', 'destination-over', 'destination-in', 'destination-atop', 'xor', 'copy', 'overlay', 'color-dodge', 'color-burn', 'hard-light', 'soft-light', 'difference', 'exclusion', 'hue', 'saturation', 'color', 'luminosity', 'nosuch']; M.forEach((m, i) => { ctx.globalCompositeOperation = m; ctx.fillStyle = i % 2 ? '#000' : 'rgba(255,255,255,.003)'; ctx.fillRect(-1e9, i * 9, 2e9, 1e-3); ctx.fillRect(i * 10, NaN, 9, 9); ctx.fillText('字' + i, i * 14, 99); ctx.beginPath(); ctx.arc(160, 120, i * 7, 0, 7); ctx.fill(); }); }
//// clip changed every frame and never undone
let k = 0; function draw() { ctx.beginPath(); ctx.arc(160 + Math.sin(k), 120, 200 - k % 100, 0, 7); ctx.clip(); ctx.fillStyle = k++ % 2 ? '#fff' : '#00f'; ctx.fillRect(0, 0, 320, 240); requestAnimationFrame(draw); }
//// two hundred clips in one frame
function draw() { for (let i = 0; i < 200; i++) { ctx.save(); ctx.beginPath(); ctx.arc(i, 120, 30 + i / 9, 0, 7); ctx.clip(); ctx.fillStyle = `hsl(${i},90%,50%)`; ctx.fillRect(0, 0, 320, 240); ctx.restore(); } }
//// saves without end
function draw() { for (let i = 0; i < 5000; i++) { ctx.save(); ctx.translate(.01, 0); ctx.fillRect(0, 0, 3, 3); } }
//// millions of points in many paths
function draw() { for (let k = 0; k < 200; k++) { ctx.beginPath(); for (let i = 0; i < 2000; i++) ctx.lineTo(i % 320, (i * k) % 240); ctx.stroke(); } }
//// a sheet that is resized while it is used
const s = new OffscreenCanvas(10, 10), c = s.getContext('2d'); let k = 0; function draw() { for (const w of [1, 2048, 0, -5, 640, 1e9, NaN, 33]) { try { s.width = w; s.height = 1 + k++ % 100; } catch (e) { s.width = 10; } c.fillRect(0, 0, 99, 99); ctx.drawImage(s, 0, 0, 320, 240); c.getImageData(-5, -5, 40, 40); } }
//// image data with strange sizes and places
function draw() { const d = ctx.createImageData(20, 20); d.data.fill(200); for (const a of [[0, 0], [-10, 300], [1e9, 1e9], [NaN, 0], [5, 5, -3, -3, 99, 99], [5, 5, 19, 19, -30, -30], [0, 0, NaN, 0, 1, 1]]) try { ctx.putImageData(d, ...a); } catch (e) {} d.width = 1e6; try { ctx.putImageData(d, 0, 0); } catch (e) {} }
//// data urls that are not pictures
for (const u of ['data:image/png;base64,', 'data:image/png;base64,!!!!', 'data:image/png;base64,iVBORw0KGgo=', 'data:image/svg+xml,<svg/>', 'data:,', 'data:image/png;base64,' + 'A'.repeat(60000)]) { const im = new Image(); im.src = u; im.onerror = () => {}; } function draw() { ctx.fillRect(0, 0, 9, 9); }
//// matrices of nothing
function draw() { ctx.setTransform(new DOMMatrix([0, 0, 0, 0, 0, 0])); ctx.fillRect(0, 0, 99, 99); ctx.setTransform(new DOMMatrix([NaN, 0, 0, 1, 0, 0])); ctx.fillRect(0, 0, 99, 99); ctx.setTransform(ctx.getTransform().inverse()); ctx.drawImage(canvas, 0, 0); ctx.scale(0, 1); ctx.stroke(); ctx.fillText('x', 9, 9); }
//// dashes of nothing
function draw() { for (const d of [[0, 0], [0], [1e-9, 1e-9], [0, 1e-3], [1e9, 0], [0, 0, 0, .06], [-1, 2], [NaN, 1], new Array(1000).fill(1)]) { ctx.setLineDash(d); ctx.lineCap = 'round'; ctx.lineWidth = 9; ctx.beginPath(); ctx.moveTo(-1e4, 9); ctx.lineTo(1e4, 200); ctx.stroke(); } }
//// a page that appends canvas after canvas
function draw() { const c = document.createElement('canvas'); c.width = 320; c.height = 240; document.body.append(c); c.getContext('2d').fillRect(0, 0, 99, 99); }
//// asking for a thousand files
for (let i = 0; i < 1000; i++) { const im = new Image(); im.src = 'none' + i + '.png'; fetch('none' + i + '.json').catch(() => {}); } function draw() { ctx.fillRect(0, 0, 9, 9); }
//// [back] a log of odd rows
let k = 0; function update() { const o = {}; o['列"\n,' + k++ % 3] = [NaN, null, undefined, 'a,b"\n', { x: [1, [2, 3]] }, new Date(NaN)]; try { hana.log('x', o); } catch (e) { console.log(e.message); } }
//// top level await that never ends
await new Promise(() => {}); function draw() { ctx.fillRect(0, 0, 9, 9); }
//// a number that saves the pen a hundred times while it is being read
function draw() { ctx.reset(); ctx.lineWidth = { valueOf() { for (let i = 0; i < 100; i++) ctx.save(); return 5; } }; ctx.setTransform({ get a() { for (let i = 0; i < 100; i++) ctx.save(); return 1; }, d: 1 }); ctx.fillRect(0, 0, 9, 9); }
//// a colour whose text resets the pen
function draw() { ctx.reset(); ctx.fillStyle = ctx.createLinearGradient(0, 0, 9, 9); ctx.fillStyle = { toString() { ctx.reset(); for (let i = 0; i < 200; i++) ctx.save(); return '#f00'; } }; ctx.fillRect(0, 0, 9, 9); }
//// dashes and a font that save while they are read
function draw() { ctx.reset(); const more = () => { for (let i = 0; i < 200; i++) ctx.save(); }; ctx.setLineDash({ get length() { more(); return 2; }, 0: 5, 1: 5 }); ctx.reset(); ctx.font = { toString() { more(); return 'bold 20px serif'; } }; ctx.strokeRect(0, 0, 9, 9); ctx.fillText('x', 5, 50); }
//// the screen drawn onto itself at a place that resets the pen
function draw() { ctx.reset(); ctx.drawImage(canvas, { valueOf() { for (let i = 0; i < 200; i++) ctx.save(); return -1; } }, 0); }
//// somebody's own Uint8ClampedArray
globalThis.Uint8ClampedArray = function () { return new Uint8Array(16); }; function draw() { ctx.fillStyle = '#f00'; ctx.fillRect(0, 0, 320, 240); const d = ctx.getImageData(0, 0, 320, 240); if (d.data.length !== 307200 || d.data[0] !== 255) throw new Error('not the picture'); }
//// a setter that gives the bytes of the picture away
Object.defineProperty(Object.prototype, 'data', { set(v) { v.buffer.transfer(1); } }); function draw() { ctx.fillRect(0, 0, 320, 240); ctx.getImageData(0, 0, 320, 240); }
//// pictures whose size doesn't fit into 32 bits
const d = new Uint8ClampedArray(80000).fill(255); function draw() { for (const [width, height] of [[40000, 26844], [65536, 65536], [1e30, 1e30], [2049, 1]]) try { ctx.putImageData({ width, height, data: d }, 0, 0); } catch (e) { continue; } }
//// a program that takes the place of the page's own clock and never answers
globalThis.__tick = () => ({ valueOf() { for (;;) {} } }); function draw() { ctx.fillRect(0, 0, 9, 9); }
//// a program that takes the place of the page's other questions
globalThis.__moves = globalThis.__wants = globalThis.__drags = () => ({ valueOf() { for (;;) {} } }); function draw() { ctx.fillRect(0, 0, 9, 9); }
//// an answer of the car, and a setter in Array.prototype that never ends
car.read('BMS', '2101').then(() => {}); car.watch('BMS', '2102', .2, () => {}); Object.defineProperty(Array.prototype, 0, { set() { for (;;) {} }, configurable: true }); function draw() { ctx.fillRect(0, 0, 9, 9); }
