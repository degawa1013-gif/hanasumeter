// SPDX-License-Identifier: MIT
// A copy of the whole gallery on your own computer:  KEY=hana_... node tools/backup.mjs https://the-site [folder]
// KEY is a key that is good for nothing else: an operator makes it on /admin, Settings (運営 → 設定 → 控え用の鍵). Good for a timer; the newest 60 files are kept, but none for longer than half a year. The files hold accounts, so they belong in no public place.
import { mkdirSync, readdirSync, renameSync, statSync, unlinkSync, writeFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
export async function backup(site, key, dir = join(homedir(), 'gallery-backups')) {
  const get = async p => { for (let i = 0; ; i++) { const r = await fetch(site + p, { headers: { authorization: 'Bearer ' + key, 'user-agent': 'gallery-backup/1' } }).catch(() => null); if (r && r.ok) return r.json(); if (r && /^40[13]$/.test(r.status)) throw new Error(`the key does not open the copies: ${(await r.json().catch(() => ({}))).error || r.status}. An operator makes one for them on ${site}/admin, Settings (設定)`); if (i >= 6) throw new Error(`${p}: ${r ? r.status : 'no answer'}`); await new Promise(ok => setTimeout(ok, 1500 * 2 ** i)); } };
  const all = { site, at: Date.now() }, { tables } = await get('/api/admin/export'), short = [];
  // Every page begins after the last row of the one before, so nothing falls through a gap when somebody deletes something meanwhile. With the last page the site tells how many rows it has: as many have to be here
  for (const t of tables) for (let i = 1; ; i++) { let r, from = 0; all[t] = []; do { r = await get(`/api/admin/export?table=${t}&from=${from}`); all[t].push(...r.rows); from = r.next; } while (from !== null); if (all[t].length >= r.count) break; if (i === 3) { short.push(`${t}: ${all[t].length} of ${r.count} rows`); break; } }
  if (short.length) throw new Error(`the copy is not complete and was not kept. ${short.join(', ')}`);
  mkdirSync(dir, { recursive: true, mode: 0o700 }); const name = `gallery-${new Date(all.at).toISOString().slice(0, 16).replace(/[:T]/g, '-')}.json`, file = join(dir, name); writeFileSync(file + '.part', JSON.stringify(all), { mode: 0o600 }); renameSync(file + '.part', file);
  // half a year: that is what the privacy page promises to everybody whose things are in there
  const older = readdirSync(dir).filter(f => /^gallery-\d{4}-\d\d-\d\d.*\.json$/.test(f) && f !== name).sort().reverse(), size = f => statSync(join(dir, f)).size, less = older.length && size(name) < .7 * size(older[0]); older.forEach((f, i) => { if (i >= 59 || all.at - Date.parse(f.slice(8, 18)) > 180 * 864e5) unlinkSync(join(dir, f)); });
  return { file, counts: Object.fromEntries(tables.map(t => [t, all[t].length])), note: less ? 'This copy is much smaller than the one before. Has something been lost on the site?' : '' };
}
if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) { const [site, dir] = process.argv.slice(2); if (!site || !process.env.KEY) { console.error('KEY=hana_... node tools/backup.mjs https://the-site [folder]'); process.exit(2); } const r = await backup(site.replace(/\/$/, ''), process.env.KEY, dir).catch(e => { console.error(e.message); process.exit(1); }); console.log(r.file, JSON.stringify(r.counts)); if (r.note) console.log('!! ' + r.note); }
