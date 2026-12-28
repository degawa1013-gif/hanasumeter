// SPDX-License-Identifier: MIT
// Takes the pictures of the example screens with the site's own player:  node tools/shoot.mjs   (needs Playwright; the pictures are kept in seeds/)
import { readFileSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { environment, serve } from '../server/dev.mjs';
import { madeFor } from '../server/posts.mjs';
const HERE = dirname(fileURLToPath(import.meta.url)), SEEDS = join(HERE, '../seeds'), { chromium } = await import(process.env.PLAYWRIGHT || 'playwright');
const only = process.argv.slice(2), list = JSON.parse(readFileSync(join(SEEDS, 'index.json'), 'utf8')).screens.filter(s => !only.length || only.includes(s.name)), server = await serve(environment(), +process.env.PORT || 0), SITE = `http://localhost:${server.address().port}`, browser = await chromium.launch({ channel: process.env.CHANNEL || 'chrome' }), page = await browser.newPage({ locale: 'ja-JP', timezoneId: 'Asia/Tokyo' });
await page.goto(SITE + '/nothing'); await page.evaluate(() => { document.body.innerHTML = '<div id="a"></div>'; }); let bad = 0;
for (const s of list) {
  if (s.car) s.madeFor = await madeFor(null, s.car, readFileSync(join(SEEDS, s.name + '.js'), 'utf8'));
  const r = await page.evaluate(async ([s, code]) => { const { giveFont } = await import('/fonts.js'); return new Promise(done => {
    const f = document.createElement('iframe'); f.sandbox = 'allow-scripts'; f.src = '/play/'; f.width = 320; f.height = 240; let wrong = null; const end = u => { removeEventListener('message', hear); f.remove(); done([u, wrong]); };
    const hear = e => { if (e.source !== f.contentWindow) return; const m = e.data; if (m.hana === 'here') f.contentWindow.postMessage({ do: 'run', code, scene: s.scene, hour: s.night ? 21.5 : 12, offset: s.offset || 8, data: s.sample || {}, car: s.madeFor || null, lang: 'ja' }, '*'); if (m.hana === 'font' || m.hana === 'file') giveFont(m, a => f.contentWindow.postMessage(a, '*')); if (m.hana === 'error') { wrong = m.message; end(null); } if (m.hana === 'drawn') setTimeout(() => f.contentWindow.postMessage({ do: 'shot' }, '*'), (s.wait || 4) * 1000); if (m.hana === 'shot') end(m.url); }; addEventListener('message', hear); document.getElementById('a').append(f); setTimeout(() => end(null), 20000);
  }); }, [s, readFileSync(join(SEEDS, s.name + '.js'), 'utf8')]);
  if (!r[0]) { bad++; console.log('✗', s.name, r[1]); continue; }
  const jpg = await page.evaluate(async u => { const i = new Image(); i.src = u; await i.decode(); const c = document.createElement('canvas'); c.width = 640; c.height = 480; c.getContext('2d').drawImage(i, 0, 0); return c.toDataURL('image/jpeg', .88); }, r[0]); const best = r[0].length < 90e3 ? r[0] : jpg;
  rmSync(join(SEEDS, s.name + (best === jpg ? '.png' : '.jpg')), { force: true }); writeFileSync(join(SEEDS, s.name + (best === jpg ? '.jpg' : '.png')), Buffer.from(best.split(',')[1], 'base64')); console.log('✓', s.name, best === jpg ? 'jpg' : 'png', Math.round(best.length * .75 / 1024) + ' KB');
}
await browser.close(); server.close(); process.exit(bad ? 1 : 0);
