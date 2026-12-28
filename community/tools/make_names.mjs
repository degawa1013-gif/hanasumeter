// SPDX-License-Identifier: MIT
// Writes src/play/names.js: what the JavaScript engine of the gadget knows about lists, texts, numbers, dates and so on. The web player takes everything else away (runner.js), so that a program which uses something newer
// than the gadget stops here as well, and not only in the car. After a new engine in the gadget:  HANASIM=/path/to/hanasim node tools/make_names.mjs && python3 tools/build.py      (hanasim: ../components/canvas/sim/build.sh)
import { execFileSync } from 'node:child_process';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { homedir, tmpdir } from 'node:os';
import { join } from 'node:path';
const SIM = process.env.HANASIM || join(homedir(), '.cache/hanasumeter/sim/hanasim'), FONTS = new URL('../../components/canvas/fonts/fonts.bin', import.meta.url).pathname, dir = mkdtempSync(join(tmpdir(), 'names-'));
const OF = ['Array', 'ArrayBuffer', 'BigInt', 'DataView', 'Date', 'Iterator', 'JSON', 'Map', 'Math', 'Number', 'Object', 'Promise', 'Reflect', 'Set', 'String', 'Uint8Array', 'WeakMap', 'WeakSet'];
const code = n => `for (const p of ['', '.prototype']) { const o = p ? ${n}.prototype : ${n}, l = o ? Reflect.ownKeys(o).filter(k => typeof k === 'string').sort() : []; while (l.length) console.log('@' + p + ' ' + l.splice(0, 9).join(' ')); } console.log('@end');
function draw() { ctx.fillStyle = '#fff'; ctx.fillRect(0, 0, 9, 9); }`;
try {
  const file = join(dir, 'names.js'), all = {};
  for (const n of OF) { writeFileSync(file, code(n)); const l = JSON.parse(execFileSync(SIM, ['--fonts', FONTS, '--seconds', '.3', file], { encoding: 'utf8', maxBuffer: 1e8 })).console; if (!l.includes('@end')) throw new Error('the gadget didn’t say all of ' + n); for (const x of l) { const [p, ...k] = x.slice(1).split(' '); if (x[0] === '@' && x !== '@end') (all[n + p] ||= []).push(...k); } }
  writeFileSync(new URL('../src/play/names.js', import.meta.url), `// SPDX-License-Identifier: MIT\n// Made by tools/make_names.mjs from the gadget's own engine\nconst ENGINE_HAS = {\n${Object.entries(all).map(([n, l]) => `  ${JSON.stringify(n)}: '${l.join(' ')}'`).join(',\n')}\n};\n`); console.log(Object.keys(all).length, 'objects,', Object.values(all).flat().length, 'names');
} finally { rmSync(dir, { recursive: true, force: true }); }
