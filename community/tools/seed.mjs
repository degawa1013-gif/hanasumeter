// SPDX-License-Identifier: MIT
// Fills an empty gallery with the example screens:  node tools/seed.mjs http://localhost:8787 OPERATORS_KEY   (they are posted by an account called as in seeds/index.json)
import { existsSync, readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
const SEEDS = join(dirname(fileURLToPath(import.meta.url)), '../seeds'), [site, key] = process.argv.slice(2), S = JSON.parse(readFileSync(join(SEEDS, 'index.json'), 'utf8')); let cookie = '';
if (!site || !key) { console.error('node tools/seed.mjs https://the-site OPERATORS_KEY'); process.exit(2); }
const stop = (...l) => { console.error(l.join('\n')); process.exit(1); };
const go = async (method, path, body) => { const r = await fetch(site + path, { method, headers: { 'content-type': 'application/json', origin: new URL(site).origin, 'x-lang': 'ja', ...(cookie ? { cookie } : {}) }, body: body && JSON.stringify(body) }).catch(() => stop(`${site} が答えません。手元で試すなら、先に別の窓で node server/dev.mjs を動かしてください。止まった所から続けるには、同じ行をもう一度。`, `${site} doesn’t answer. On your own computer start it first, in another window: node server/dev.mjs. The same line once more goes on where it stopped.`)); const c = r.headers.getSetCookie()[0]; if (c) cookie = c.split(';')[0]; return [r.status, await r.json()]; };
let r = await go('POST', '/api/admin/login', { key }); if (r[0] !== 200) stop(`運営の鍵（ADMIN_KEY）で入れませんでした: ${r[1].error}`, 'The operators’ key (ADMIN_KEY) didn’t open the site.'); r = await go('PUT', '/api/me', { name: S.author, bio: S.bio, agree: true }); if (r[0] !== 200) throw new Error(JSON.stringify(r));       // only operators may take that name
for (const s of [...S.screens].reverse()) {
  const pic = ['png', 'jpg'].find(x => existsSync(join(SEEDS, `${s.name}.${x}`))), poster = pic ? `data:image/${pic === 'png' ? 'png' : 'jpeg'};base64,` + readFileSync(join(SEEDS, `${s.name}.${pic}`)).toString('base64') : undefined;
  const [status, a] = await go('POST', '/api/screens', { ...s, poster, code: readFileSync(join(SEEDS, s.name + '.js'), 'utf8') }); console.log(status === 201 ? '✓' : status === 409 ? '=' : '✗', s.title, a.url || a.error, a.found ? JSON.stringify(a.found) : ''); if (status === 429) await new Promise(ok => setTimeout(ok, 61e3)); await new Promise(ok => setTimeout(ok, site.includes('localhost') ? 0 : 1200));
}
for (const f of existsSync(join(SEEDS, 'cars.json')) ? JSON.parse(readFileSync(join(SEEDS, 'cars.json'), 'utf8')) : []) { const [status, a] = await go('POST', '/api/cars', { ...f, code: readFileSync(join(SEEDS, f.file), 'utf8'), sure: true }); console.log(status === 201 ? '✓' : '✗', f.title, a.url || JSON.stringify(a)); }
for (const w of S.wishes || []) { const [status, a] = await go('POST', '/api/wishes', w); console.log(status === 201 ? '✓' : '✗', w.title, a.url || a.error); }
