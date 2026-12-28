// SPDX-License-Identifier: MIT
// Makes the pictures of the two README files again. Every screen in them is a program from community/seeds/, run by the gadget's own drawing engine (hanasim) with sample values, at its real speed.
// What somebody says there is the wish the program was made from (community/seeds/index.json), shortened.
//   docs/demo.en.webp, demo.ja.webp                     the film at the top: a sentence, and the screen changes; the next one, and it changes again
//   docs/demo.en.png, demo.ja.png                       one picture out of it, for people who want no motion
//   docs/preview.png                                    another one, 1280 x 640 on paper: what others see of a link (on GitHub: Settings, Social preview)
//   docs/gallery-prompts.png, gallery-prompts.ja.png    eight screens, each under its sentence. The first one is in English
//   docs/gallery.png                                    thirty screens, for docs/NOTES.ja.md
//     node tools/pictures.mjs [demo] [prompts] [gallery]        without a word: all of them (two minutes). FRAMES=folder keeps the single frames of the film
// Once before:  components/canvas/sim/build.sh  (HANASIM=/path/to/hanasim if it went elsewhere)  and  python3 community/tools/get_fonts.py  (the typeface of the sentences).
// Needs Playwright with Chrome (PLAYWRIGHT=/path/to/playwright/index.mjs, CHANNEL=chrome) and python3 with numpy and Pillow.
import { execFile } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { homedir, tmpdir } from 'node:os';
import { dirname, join, relative } from 'node:path';
import { fileURLToPath } from 'node:url';
import { split } from '../community/server/code.mjs';
const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..'), DOCS = join(ROOT, 'docs'), SEEDS = join(ROOT, 'community/seeds'), LETTERS = join(ROOT, 'community/public/fonts');
const SIM = process.env.HANASIM || join(homedir(), '.cache/hanasumeter/sim/hanasim'), FONT = 'Zen Maru Gothic';

// ---- the film ----
// program: community/seeds/NAME.js, written by an AI that played Muse. car: its car file; without one it is hanasim's sample car, which has a drive battery. with: what that car does meanwhile, as in hanasim --with
// show: seconds the screen has for itself before the next one speaks. In a sentence | begins a new line; in the Japanese ones a space is only a breath, and \u00a0 one that is seen
const FILM = [
  { program: 'digital', car: 'standard-obd', show: 1.85, paper: '#bfeee4', ja: '若いころの 車の|デジタルメーター|もう一回 見たいな', en: 'The digital dash|I used to have,|one more time',
    with: { speed: 31, rpm: 2960, then: [[1.2, 38, 3630], [1.5, 44, 4200], [1.8, 50, 4780], [2.1, 56, 5350], [2.4, 61, 5830], [2.7, 63, 4100], [3.0, 66, 4290], [3.3, 70, 4550]].map(([at, speed, rpm]) => ({ at, speed, rpm })) } },      // second gear, then third
  { program: 'fugu', car: 'standard-obd', show: 1.85, paper: '#cfdcf5', ja: 'ターボが 効いたら|フグが ぷくーって|ふくらむやつ', en: 'A pufferfish|that swells when|the turbo kicks in',
    with: { then: [{ at: 0.6, values: { accelerator: 100 } }, { at: 2.3, values: { accelerator: 18 } }] } },
  { program: 'cat', show: 2.2, paper: '#d8d3f0', ja: 'ねこ。 寝てて、|ブレーキ 踏んだら|びくって なるの', en: 'A cat. It sleeps,|and when I brake|it jumps',
    with: { hour: 21.5, then: [{ at: 0.9, speed: 42, power: -31 }] } },
  { program: 'candle', scene: 'charging', show: 1.85, paper: '#f7d88a', ja: '充電中は|ろうそくの 炎が|ゆらゆら してて', en: 'While charging,|a candle flame|that flickers' },
];
const FPS = 20, WRITES = 0.45, LEAVES = 0.1, STILL = 1.5, LINK = 4.7;     // 20 a second is the most a program gets on the gadget. Muse writes (it really takes longer), an old sentence leaves; STILL and LINK: the seconds shown without motion and as the preview

// ---- the sheet: four drivers with an engine, four without ----
const SHEET = [
  { program: 'scarf', car: 'standard-obd', paper: '#cfe3cf', ja: 'マフラー編んで。|あ、首に巻く|ほうね', en: 'Knit me a muffler.|The kind you wear|round your neck' },
  { program: 'cells', paper: '#d3e4e6', ja: '96\u00a0個のセル、|どれが低いか|研究室っぽく', en: 'Which of the 96|cells are low?|Like in a lab' },
  { program: 'pump', car: 'standard-obd', paper: '#f5c3b5', ja: '親父のスタンドの|古い計量機|みたいに', en: 'Like an old pump|at my dad’s|filling station' },
  { program: 'water', scene: 'quick', paper: '#cfe3f2', ja: '80%\u00a0まで何分？|水が満ちてく|みたいに', en: 'How long till|80%? Like water|filling up' },
  { program: 'gate', car: 'standard-obd', paper: '#f0dfb9', ja: 'いま何速？|昔のスポーツカー|みたいに', en: 'Which gear am I|in? Like in old|sports cars', with: { speed: 41, rpm: 1886 } },
  { program: 'poster', paper: '#f2dcc4', ja: '航続距離|だけの|ポスターにして', en: 'A Bauhaus|poster with just|the range' },
  { program: 'cylinders', car: 'standard-obd', paper: '#cdeadf', ja: 'エンジンのなか|どうなってるの？|みせて！', en: 'What does it look|like inside|the engine?' },
  { picture: 'by-muse.png', ja: 'これは|本物の\u00a0Muse\u00a0が|作りました', en: 'This one was|made by Muse|itself' },      // not made here: the gadget sent it on 24 December 2026. The program isn't in the repository, and nobody wrote down what was said for it
];
// ---- thirty screens, each in the situation in which the gallery shows it, or in a better one ----
const GRID = ['digital', 'chime', 'cells', 'scarf', 'starship', 'candle', 'heart', 'pump', 'gforce', 'warm-up', 'songs', 'poster', 'gate', 'nixie', 'cat', 'kettle', 'water', 'shake', 'noodles', 'fugu', 'mountain', 'cup', 'icicles', 'paper', 'scatter', 'cylinders', 'yen', 'train', 'race', 'heating'];
const ELSE = { fugu: { with: { values: { accelerator: 100 } } }, gate: { with: { speed: 26, rpm: 1820 } }, cylinders: { scene: 'driving' } };      // boost, a gear that stays in, an engine at work

const dir = mkdtempSync(join(tmpdir(), 'pictures-')), run = (cmd, a) => new Promise(done => execFile(cmd, a, { maxBuffer: 1e8 }, (e, out, err) => done([out, err || e?.message])));
const python = async (code, ...a) => { const [out, wrong] = await run('python3', ['-c', code, ...a]); if (!out) throw new Error(`python3 with numpy and Pillow: ${wrong}`); return out.trim(); };
const each = async (l, f, many = 4) => { const out = [], left = l.map((x, i) => [x, i]); await Promise.all(Array.from({ length: many }, async () => { while (left.length) { const [x, i] = left.shift(); out[i] = await f(x, i); } })); return out; };

// ---- what the gadget shows: a program's screen, 320 x 240, at each of these moments (frames after its start), as PNG in base64 ----
const seeds = JSON.parse(readFileSync(join(SEEDS, 'index.json'), 'utf8')).screens; let files = 0;
async function screens({ program, car, scene = 'driving', with: w = {} }, lang, moments) {
  const seed = seeds.find(s => s.name === program); if (!seed) throw new Error(`${program} is not in community/seeds/index.json`);
  const n = ++files, js = join(dir, `${n}.js`); writeFileSync(js, split(readFileSync(join(SEEDS, program + '.js'), 'utf8'))[0].code);      // without the programs for the background that come along
  const { hour = 12, ...rest } = w, clock = `${String(Math.floor(hour)).padStart(2, '0')}:${String(Math.round(hour % 1 * 60)).padStart(2, '0')}`, values = { time: `2026-12-28T${clock}`, ...(seed.sample && { data: seed.sample }), ...rest };
  const always = ['--fonts', join(ROOT, 'components/canvas/fonts/fonts.bin'), ...(car ? ['--car', join(ROOT, `components/hana/cars/${car}.car.tsv`)] : []), '--taste', lang, '--scene', scene, '--with', JSON.stringify(values), '--seconds', '0.05'];
  return each(moments, async f => {                           // from the start every time: only the last picture of a run is as large as the glass
    const png = join(dir, `${n}-${f}.png`), [out, wrong] = await run(SIM, [...always, ...(f ? ['--frames', String(f + 1), '--every', String(1000 / FPS)] : []), '--picture', png, js]);
    let r; try { r = JSON.parse(out); } catch { throw new Error(`no answer from ${SIM} (components/canvas/sim/build.sh makes it): ${wrong}`); }
    if (!r.ok) throw new Error(`${program}: ${r.error}, line ${r.line}`); return readFileSync(png).toString('base64');
  });
}
// a finished picture into docs/, as small as it gets without loss
const told = f => console.log(`${relative(process.cwd(), f)}: ${Math.round(statSync(f).size / 1000)} KB`);
const save = async (name, png) => { const f = join(DOCS, name); writeFileSync(f, Buffer.from(png, 'base64')); await python('import sys\nfrom PIL import Image\nImage.open(sys.argv[1]).save(sys.argv[1], optimize=True); print("done")', f); told(f); };

// ---- in the browser: what both the film and the sheet are drawn with ----
/* global SCREEN, load, letters, png, bubble, paint, link -- brushes() and stage() leave them in the page */
function brushes({ FONT }) {
  const G = globalThis, bytes = b => Uint8Array.from(atob(b), c => c.charCodeAt(0)); G.SCREEN = {};
  G.load = async (name, l) => { SCREEN[name] = await Promise.all(l.map(b => createImageBitmap(new Blob([bytes(b)], { type: 'image/png' })))); };
  G.letters = l => Promise.all(l.map(async ([unicodeRange, b]) => { const f = new FontFace(FONT, bytes(b), { weight: '700', unicodeRange }); await f.load(); document.fonts.add(f); }));
  G.png = async c => { const a = new Uint8Array(await (await c.convertToBlob({ type: 'image/png' })).arrayBuffer()); let s = ''; for (let i = 0; i < a.length; i += 0x8000) s += String.fromCharCode(...a.subarray(i, i + 0x8000)); return btoa(s); };
  // a speech bubble with its tail at the lower left (Muse's: at the lower right). said: how much of the sentence is out, 0 to 1. grown: its size, from the tail on. seen: less than 1 while it fades. wide: at least so wide
  G.bubble = (x, sentence, lang, X, Y, { px, pad, tail, paper, said = 1, grown = 1, seen = 1, wide = 0, muse = false }) => {
    const words = sentence.split('|').map(l => l.split(' ').map((w, i, all) => lang === 'ja' || i === all.length - 1 ? w : w + ' ')); x.save(); x.font = `700 ${px}px "${FONT}"`; x.textBaseline = 'alphabetic'; x.textAlign = 'left';
    const w = Math.max(wide, Math.max(...words.map(l => l.reduce((a, w) => a + x.measureText(w).width, 0))) + px * pad * 2), line = px * 1.37, h = words.length * line + px * 0.97, r = px * 0.74, B = Y + h, at = muse ? X + w - 4 : X + 4, s = muse ? -1 : 1;
    const sides = [[r + 34, r + 17, 0.86], [r, r - 2, 0.62]], [[a, p, u], [b, q, v]] = muse ? sides.reverse() : sides;      // both ways round like the paper, or there would be a hole
    x.translate(at, B + tail); x.scale(grown, grown); x.translate(-at, -B - tail); x.globalAlpha = seen; x.fillStyle = paper;
    x.beginPath(); x.roundRect(X, Y, w, h, r); x.moveTo(at + s * a, B - 5); x.quadraticCurveTo(at + s * p, B + tail * u, at, B + tail); x.quadraticCurveTo(at + s * q, B + tail * v, at + s * b, B - 5); x.closePath(); x.fill();
    const out = said * (words.flat().join('').length + 3); let n = 0; x.fillStyle = '#1c1b19';
    words.forEach((l, i) => { let c = X + px * pad; for (const w of l) { x.globalAlpha = seen * Math.sqrt(Math.max(0, Math.min(1, out - n))); x.fillText(w, c, Y + px * 1.5 + i * line); n += w.length; c += x.measureText(w).width; } }); x.restore();
  };
}
const typeface = text => {                                    // those files of it in which these characters are
  const f = join(LETTERS, FONT.toLowerCase().replaceAll(' ', '-') + '.json'); if (!existsSync(f)) throw new Error('the typeface is missing: python3 community/tools/get_fonts.py');
  const all = [...new Set(text)].map(c => c.codePointAt(0)), has = r => r.split(',').some(x => { const [a, b = a] = x.replace('U+', '').split('-').map(v => parseInt(v, 16)); return all.some(c => c >= a && c <= b); });
  return JSON.parse(readFileSync(f, 'utf8')).filter(([weight, range]) => weight === 700 && has(range)).map(([, range, file]) => [range, readFileSync(join(LETTERS, file)).toString('base64')]);
};

// ---- the film: it begins where the first screen comes, and ends where that comes again ----
const frame = x => Math.round(x * FPS) / FPS;
function plan(lang) {                                         // comes: the screen is there. next: somebody begins to speak, said: and has finished; then Muse writes
  const l = FILM.map(s => ({ ...s, words: s[lang], talk: frame(Math.min(1, Math.max(0.75, s[lang].length / (lang === 'ja' ? 24 : 48)))) })); let t = 0;
  l.forEach((s, i) => { s.comes = t; s.next = frame(t + s.show); s.said = frame(s.next + LEAVES + l[(i + 1) % l.length].talk); t = s.ends = frame(s.said + WRITES); }); return l;
}
function stage({ FILM, lang, FPS, LEAVES }) {
  const S = 1.6, W = 760, H = 425, c = new OffscreenCanvas(W * S, H * S), x = c.getContext('2d'), rest = new OffscreenCanvas(W * S, H * S), G = 315, X = 335, Y = 27.5;      // the glass is 640 x 480 here: four dots for each of its own
  { // what never moves: the dashboard and the gadget, plainly drawn
    const y = rest.getContext('2d'), edge = d => { y.moveTo(0, 404 + d); y.quadraticCurveTo(230, 372 + d, 520, 369 + d); y.quadraticCurveTo(660, 367 + d, W, 375 + d); }; y.scale(S, S);
    y.beginPath(); edge(0); y.lineTo(W, H - 14); y.quadraticCurveTo(W, H, W - 14, H); y.lineTo(14, H); y.quadraticCurveTo(0, H, 0, H - 14); y.closePath();
    const g = y.createLinearGradient(0, 368, 0, H); g.addColorStop(0, '#4d5157'); g.addColorStop(0.25, '#36393e'); g.addColorStop(1, '#26282c'); y.fillStyle = g; y.fill();
    y.save(); y.clip(); y.setLineDash([9, 6]); y.lineWidth = 1.6; y.strokeStyle = '#8f939a'; y.beginPath(); edge(12); y.stroke(); y.fillStyle = 'rgba(0,0,0,0.5)'; y.beginPath(); y.ellipse(G + 220, 388, 214, 7, 0, 0, 7); y.fill(); y.restore();      // the seam, and the gadget's shadow
    y.fillStyle = '#0a0b0d'; y.beginPath(); y.roundRect(G, Y - 20, 440, 378, 26); y.fill(); y.strokeStyle = '#626973'; y.lineWidth = 1.5; y.beginPath(); y.roundRect(G + 0.75, Y - 19.25, 438.5, 376.5, 25.25); y.stroke();
    y.strokeStyle = '#7a4038'; y.lineWidth = 1.6; for (const i of [-1, 0, 1]) { y.beginPath(); y.arc(G + 220 + i * 120, Y + 329, 5.5, 0, 7); y.stroke(); }      // the strip one touches to talk
  }
  const spring = u => { u = Math.max(0, Math.min(1, u)) - 1; return 1 + u * u * (2.6 * u + 1.6); };      // a little too far, and back
  const writing = t => {                                      // Muse, on the gadget's side: three dots, as when somebody types
    const L = 192, T = 284, w = 100, h = 50, k = spring((t + 0.05) / 0.2); x.save(); x.translate(L + w + 14, T + 6); x.scale(k, k); x.translate(-L - w - 14, -T - 6);
    x.fillStyle = '#ffa83a'; x.beginPath(); x.roundRect(L, T, w, h, 25); x.fill(); x.beginPath(); x.moveTo(L + w - 26, T + 12); x.quadraticCurveTo(L + w + 6, T + 18, L + w + 14, T + 6); x.quadraticCurveTo(L + w + 10, T + 36, L + w - 22, T + 40); x.fill();
    x.fillStyle = '#2a1c08'; for (let i = 0; i < 3; i++) { x.beginPath(); x.arc(L + 29 + i * 21, T + 25 - 7 * Math.max(0, Math.sin((t * 2.4 - 0.05 - i * 0.14) * Math.PI * 2)), 5.8, 0, 7); x.fill(); } x.restore();
  };
  globalThis.paint = f => {
    const t = f / FPS + 1e-6, i = FILM.findLastIndex(s => s.comes <= t), s = FILM[i], n = FILM[(i + 1) % FILM.length], u = t - s.next - LEAVES, say = (who, more) => bubble(x, who.words, lang, 3, 34, { px: 32, pad: 0.68, tail: 28, paper: who.paper, ...more });
    x.setTransform(1, 0, 0, 1, 0, 0); x.clearRect(0, 0, W * S, H * S); x.drawImage(rest, 0, 0); x.imageSmoothingEnabled = false; x.drawImage(SCREEN[s.program][Math.round((t - s.comes) * FPS)], X * S, Y * S, 640, 480); x.scale(S, S);
    if (t < s.next) say(s); else if (u < 0) say(s, { grown: 1 + 3 * (s.next - t), seen: 0.7 - 6 * (t - s.next) }); else say(n, { grown: 0.55 + 0.45 * spring((u + 0.05) / 0.2), said: Math.max(0, (u - 0.08) / (n.talk - 0.08)) });
    if (t > s.said + 0.05) writing(t - s.said - 0.05); return png(c);
  };
  globalThis.link = () => {                                   // what paint() has just drawn, smaller, with room around it; its first and last column carry the dashboard on to the edges
    const o = new OffscreenCanvas(1280, 640), y = o.getContext('2d'), w = 1064, h = 595, L = 108, T = 65; y.fillStyle = '#f3eee4'; y.fillRect(0, 0, 1280, 640); y.imageSmoothingQuality = 'high';
    y.drawImage(rest, 0, 0, 1, H * S, 0, T, L, h); y.drawImage(rest, W * S - 1, 0, 1, H * S, L + w, T, 1280 - L - w, h); y.drawImage(c, L, T, w, h); return png(o);
  };
}
// An animated WebP, which GitHub shows in an <img>: as a GIF it would be larger, with 256 colours and hard edges. Pillow packs the single pictures, and they are put together here: its own films lay half
// transparent edges over themselves again and again. Here every change is a whole rectangle in the place of what was there. When the sentence and the screen change at once, the sentence is 20 ms ahead
const FILM_PY = String.raw`import io, sys
import numpy as np
from PIL import Image
out, ms, *files = sys.argv[1:]; ms = int(ms)
u = lambda n, size: int(n).to_bytes(size, "little")
chunk = lambda name, data: name + u(len(data), 4) + data + b"\0" * (len(data) & 1)
size = lambda a: u(a.shape[1] - 1, 3) + u(a.shape[0] - 1, 3)
def packed(a, **how):
    b = io.BytesIO(); Image.fromarray(a).save(b, "WEBP", method=6, **how); b = b.getvalue(); at = 12; got = b""
    while at < len(b):
        n = 8 + int.from_bytes(b[at + 4:at + 8], "little"); n += n & 1
        if b[at:at + 4] in (b"ALPH", b"VP8 ", b"VP8L"): got += b[at:at + n]
        at += n
    return got
small = lambda a: min(packed(a, quality=90), packed(a, lossless=True), key=len)      # flat colours take less without any loss
film, was = [], None                             # [x, y, picture, ms]
for f in files:
    now = np.asarray(Image.open(f).convert("RGBA")); new = None if was is None else (now != was).any(2)
    if new is None: film.append([0, 0, now, ms])
    elif not new.any(): film[-1][3] += ms        # nothing has changed: the last picture stays longer
    else:
        x = np.where(new.any(0))[0]; gaps = np.diff(x, append=x[-1]); k = int(gaps.argmax()) + 1; parts = [x[:k], x[k:]] if gaps.max() > 64 else [x]
        for i, p in enumerate(parts):            # the corners lie on squares of 16, as WebP cuts a picture up: so what stands still looks the same each time
            y = np.where(new[:, p[0]:p[-1] + 1].any(1))[0]; x0, y0 = p[0] & ~15, y[0] & ~15
            film.append([x0, y0, now[y0:(y[-1] | 15) + 1, x0:(p[-1] | 15) + 1], ms if len(parts) == 1 else ms - 20 if i else 20])
    was = now
data = b"WEBP" + chunk(b"VP8X", b"\x12\0\0\0" + size(was)) + chunk(b"ANIM", bytes(6)) + b"".join(chunk(b"ANMF", u(x // 2, 3) + u(y // 2, 3) + size(a) + u(t, 3) + b"\2" + small(a)) for x, y, a, t in film)
open(out, "wb").write(b"RIFF" + u(len(data), 4) + data)
print(f"{sum(f[3] for f in film) / 1000} s, {len(files)} pictures, {len(film)} changes")`;
async function film(page, lang) {
  const l = plan(lang), end = l.at(-1).ends, keep = join(process.env.FRAMES || dir, lang), out = join(DOCS, `demo.${lang}.webp`), all = []; if (end < 8 || end > 14) throw new Error(`the film in ${lang} takes ${end} s, not 8 to 14`);
  for (const s of l) await page.evaluate(([n, l]) => load(n, l), [s.program, await screens(s, lang, Array.from({ length: Math.round((s.ends - s.comes) * FPS) }, (_, i) => i))]);
  await page.evaluate(stage, { FILM: l, lang, FPS, LEAVES }); rmSync(keep, { recursive: true, force: true }); mkdirSync(keep, { recursive: true });
  for (let f = 0; f < Math.round(end * FPS); f++) { const p = await page.evaluate(f => paint(f), f); all.push(join(keep, String(f).padStart(4, '0') + '.png')); writeFileSync(all.at(-1), Buffer.from(p, 'base64')); if (f === STILL * FPS) await save(`demo.${lang}.png`, p); if (lang === 'en' && f === LINK * FPS) await save('preview.png', await page.evaluate(() => link())); }
  console.log(await python(FILM_PY, out, String(1000 / FPS), ...all), '  ', l.map(s => `${s.program} ${s.comes.toFixed(2)}`).join('  ')); told(out); if (statSync(out).size > 4e6) throw new Error('more than 4 MB');
}

// ---- the sheet: two rows of four ----
async function sheet(page, lang) {
  const l = []; for (const s of SHEET) l.push({ ...s, words: s[lang], png: s.picture ? readFileSync(join(DOCS, s.picture)).toString('base64') : (await screens(s, lang, [2 * FPS]))[0] });
  await save(lang === 'en' ? 'gallery-prompts.png' : `gallery-prompts.${lang}.png`, await page.evaluate(async ({ l, lang }) => {
    const EDGE = 6, w = 320 + EDGE * 2, h = 240 + EDGE * 2, GAP = 12, px = 36, tail = 22, high = lines => lines * px * 1.37 + px * 0.97, top = Math.round(high(3) + tail + 6), row = top + h + 24, c = new OffscreenCanvas(w * 4 + GAP * 3, row * 2 - 24), x = c.getContext('2d');
    await load('sheet', l.map(s => s.png)); l.forEach((s, i) => {
      const X = i % 4 * (w + GAP), Y = Math.floor(i / 4) * row, G = Y + top; bubble(x, s.words, lang, X, Y + high(3) - high(s.words.split('|').length), { px, pad: 0.6, tail, wide: w, paper: s.paper || '#ffa83a', muse: !!s.picture });
      x.fillStyle = '#0a0b0d'; x.beginPath(); x.roundRect(X, G, w, h, 14); x.fill(); x.strokeStyle = '#626973'; x.beginPath(); x.roundRect(X + 0.5, G + 0.5, w - 1, h - 1, 13.5); x.stroke(); x.drawImage(SCREEN.sheet[i], X + EDGE, G + EDGE);
    }); return png(c);
  }, { l, lang }));
}

// ---- thirty screens, six in a row ----
async function grid(page) {
  const l = []; for (const program of GRID) { const s = seeds.find(s => s.name === program); l.push((await screens({ program, car: s?.car, scene: s?.scene, ...ELSE[program] }, 'ja', [(s?.wait || 4) * FPS]))[0]); }
  await save('gallery.png', await page.evaluate(async l => {
    await load('grid', l); const c = new OffscreenCanvas(6 * 328 - 8, 5 * 248 - 8), x = c.getContext('2d'); SCREEN.grid.forEach((s, i) => { const X = i % 6 * 328, Y = Math.floor(i / 6) * 248; x.save(); x.beginPath(); x.roundRect(X, Y, 320, 240, 8); x.clip(); x.drawImage(s, X, Y); x.restore(); }); return png(c);
  }, l));
}

const what = process.argv.slice(2), wants = w => !what.length || what.includes(w), { chromium } = await import(process.env.PLAYWRIGHT || 'playwright'), browser = await chromium.launch({ channel: process.env.CHANNEL || 'chrome' });
try {
  const page = await browser.newPage(); await page.setContent('<!doctype html>'); await page.evaluate(brushes, { FONT }); await page.evaluate(l => letters(l), typeface([...FILM, ...SHEET].flatMap(s => [s.ja, s.en]).join('')));
  for (const lang of ['en', 'ja']) { if (wants('prompts')) await sheet(page, lang); if (wants('demo')) await film(page, lang); }
  if (wants('gallery')) await grid(page);
} finally { await browser.close(); rmSync(dir, { recursive: true, force: true }); }
