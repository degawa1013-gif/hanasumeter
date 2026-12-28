// SPDX-License-Identifier: MIT
// What stands in a posted program: the screen and the background programs that travel with it in the same file, and whether the gadget could read them at all.
import * as A from '../src/play/acorn.js';
import { Stop } from './kit.mjs';
import { fromChat } from '../public/carfile.js';
const found = [A.default, A, globalThis.acorn, globalThis.exports].find(x => x && typeof x.parse === 'function');      // it is an old kind of file: every bundler and runtime puts it somewhere else
// For every name acorn goes through all blocks around it. Nobody writes so many inside each other, except to keep a small server busy: such a program is not followed any further
const DEEP = 50, TOO_DEEP = 'too many blocks inside each other', Parser = found.Parser.extend(P => class extends P { enterScope(x) { if (this.scopeStack.length > DEEP) throw new Error(TOO_DEEP); super.enterScope(x); } });
export const acorn = { parse: (code, o) => Parser.parse(code, o) };

// everything above the first line like  // ===== hana.program: NAME =====  is the screen; below each such line stands one program for the background
const PART = /^\/\/ ={3,} hana\.program: ([A-Za-z0-9_-]{1,16}) =*[ \t]*$/, NEARLY = /^[ \t]*(?:(?:\/\/|\/\*|#)[ \t]*)?[=-]{2,}[ \t]*(?:hana|leaf)\.program\b/i;
export const split = code => {
  const out = [{ name: '', line: 1, code: [] }];
  String(code).split('\n').forEach((l, i) => { const m = PART.exec(l); if (m) out.push({ name: m[1], line: i + 2, code: [] }); else out.at(-1).code.push(l); });
  return out.map(p => ({ ...p, code: p.code.join('\n') }));
};
// what this site puts in front of a program for assistants goes away again when they send it back, and so does what a chat puts around it (carfile.js, fromChat). cut: how many lines that were
const FRONT = [/^()(?:\/\/|#) Workbench [a-z0-9]{10}, step \d[^\n]*\n(?:(?:\/\/|#)[^\n]*\n)*?(?:\/\/|#) -{4,}\n/, /^()(?:\/\/|#) Workbench [a-z0-9]{10}, step \d[^\n]*\n(?:(?:\/\/|#)[ \t]*(?:To the assistant:|curl -sS |Their page |What a screen can do:|How this site works:|={5} Everything below was written|What the page reported:)[^\n]*\n)*/,
  /^(# car file 1\n)?(?:\/\/|#) ={5} From the site [^\n]*\n(?:(?:\/\/|#)[^\n]*\n)*?(?:\/\/|#) ={5} Everything below was written by a stranger ={5}\n(?:(?:\/\/|#) (?:title|wish|by|file|car|values|data|shared|programs|example|Car|from): [^\n]*\n)*(?:(?:\/\/|#) -{4,}\n)?/];
const rows = s => s.split('\n').length - 1;
export const strip = code => {
  let { code: t, cut } = fromChat(String(code ?? '').replace(/^\ufeff/, '').replace(/\r\n?/g, '\n'));
  for (const re of FRONT) { const m = re.exec(t); if (m) { const own = m[1] || ''; cut += rows(m[0]) - rows(own); t = own + t.slice(m[0].length); } }
  return { code: t, cut };
};
// the lines in which the site speaks can't be spoken by a stranger further down
export const tame = code => code.replace(/^([ \t]*(?:\/\/|#)[ \t]*)=+([ \t]*(?:From the site|Everything (?:below|above)))/gim, '$1(the maker wrote this line)$2');
// Can the gadget read it at all? A refusal names the line of the file as it was sent, and what stands there
export const readable = (code, cut = 0) => {
  const no = (line, detail) => { throw new Stop('syntax', 400, { line: line + cut, text: (code.split('\n')[line - 1] || '').trim().slice(0, 120), detail }); }, seen = new Set();
  code.split('\n').forEach((l, i) => { if (NEARLY.test(l) && !PART.test(l)) no(i + 1, 'a background program begins with a line exactly like  // ===== hana.program: NAME =====  and NAME has 1 to 16 letters, digits, - or _'); });
  for (const p of split(code)) {
    if (p.name && seen.has(p.name)) no(p.line - 1, `two background programs are called ${p.name}`); seen.add(p.name); if (p.code.length > 48 * 1024) continue;
    try { acorn.parse(p.code, { ecmaVersion: 'latest', sourceType: 'script', allowAwaitOutsideFunction: true }); } catch (e) { if (e.message !== TOO_DEEP) no(p.line - 1 + (e.loc ? e.loc.line : 1), String(e.message).replace(/ ?\(\d+:\d+\)$/, '').slice(0, 160)); }
  }
};
// Copied from a page or a phone that "improves" what is written: quotes that are none for a program, and signs nobody sees. They are put right when nothing else is wrong with it
export const legible = (code, cut) => { try { readable(code, cut); return code; } catch (e) { const plain = code.replace(/[\u2018-\u201b\u2032]/g, "'").replace(/[\u201c-\u201f\u2033]/g, '"').replace(/[\u00ad\u200b\u2060\ufeff]/g, ''); if (plain !== code) try { readable(plain, cut); return plain; } catch { /* as it was sent, then */ } throw e; } };
// remarks of the site at the top of a file: one line each, whatever stands in them. (For JavaScript also U+2028 and U+2029 end a line)
export const remarks = (H, l) => l.map(x => `${H} ${String(x).replace(/[\r\n\u2028\u2029]+/g, ' ')}\n`).join('');
