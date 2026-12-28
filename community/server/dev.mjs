// SPDX-License-Identifier: MIT
// The gallery on your own computer:  node server/dev.mjs [port] [--data FILE]     (Node 22.16 or newer, no packages)
// Also good enough to run it for real behind a web server that adds https: set SECRET, ADMIN_KEY, ORIGIN=https://... and TRUST_PROXY=1 (README.md). Without the first two it doesn't start then: the ones for trying
// it out stand in this file, and anybody could become an operator with them.
import { createServer } from 'node:http';
import { DatabaseSync } from 'node:sqlite';
import { existsSync, mkdirSync, readFileSync, readdirSync, statSync } from 'node:fs';
import { dirname, extname, join, normalize } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { clock, handle } from './app.mjs';
import { nowhere } from './files.mjs';
import { dress, headers } from './page.mjs';

const HERE = dirname(fileURLToPath(import.meta.url)), PUBLIC = join(HERE, '../public');
const TYPE = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8', '.md': 'text/markdown; charset=utf-8', '.png': 'image/png', '.jpg': 'image/jpeg', '.svg': 'image/svg+xml', '.json': 'application/json', '.webmanifest': 'application/manifest+json', '.txt': 'text/plain; charset=utf-8', '.ico': 'image/x-icon', '.woff2': 'font/woff2' };

// node:sqlite with the manners of Cloudflare's D1
export const MIGRATIONS = join(HERE, '../migrations');
// the numbered files of migrations/, each once and in order, noted in the same table wrangler uses. One that fails changes nothing
export function migrate(db, dir = MIGRATIONS, upto = Infinity) {
  db.exec('CREATE TABLE IF NOT EXISTS d1_migrations (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT UNIQUE, applied_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP NOT NULL)'); const had = new Set(db.prepare('SELECT name FROM d1_migrations').all().map(r => r.name)), did = [];
  for (const f of readdirSync(dir).filter(f => /^\d{4}_.+\.sql$/.test(f)).sort()) if (!had.has(f) && +f.slice(0, 4) <= upto) { db.exec('BEGIN'); try { db.exec(readFileSync(join(dir, f), 'utf8')); db.prepare('INSERT INTO d1_migrations (name) VALUES (?)').run(f); db.exec('COMMIT'); did.push(f); } catch (e) { db.exec('ROLLBACK'); throw /module: fts5/.test(e.message) ? new Error(`Node 22.16 or newer is needed: the SQLite of ${process.version} has no full-text search`) : e; } }
  return did;
}
export function database(file, schema = true) {
  if (file !== ':memory:') mkdirSync(dirname(file), { recursive: true });
  const db = new DatabaseSync(file); db.exec('PRAGMA journal_mode = WAL; PRAGMA busy_timeout = 4000; PRAGMA synchronous = FULL'); if (schema) migrate(db);
  const plain = r => r && { ...r }, cache = new Map(), of = q => { if (!cache.has(q)) cache.set(q, db.prepare(q)); return cache.get(q); };
  const size = () => (db.prepare('PRAGMA page_count').get().page_count - db.prepare('PRAGMA freelist_count').get().freelist_count) * db.prepare('PRAGMA page_size').get().page_size;
  const args = (q, a) => /\?\d/.test(q) ? [Object.fromEntries(a.map((v, i) => ['?' + (i + 1), v]).filter(([k]) => new RegExp('\\' + k + '(?!\\d)').test(q)))] : a;       // ?1 ?2 are names to node
  const bound = (q, a) => ({ first: async () => plain(of(q).get(...args(q, a))) ?? null, all: async () => ({ results: of(q).all(...args(q, a)).map(plain), meta: { size_after: size() } }), now: () => ({ meta: { changes: Number(of(q).run(...args(q, a)).changes) } }), async run() { return this.now(); } });
  return { raw: db, prepare: q => ({ bind: (...a) => bound(q, a) }), batch: async l => { db.exec('BEGIN'); try { const r = l.map(s => s.now()); db.exec('COMMIT'); return r; } catch (e) { db.exec('ROLLBACK'); throw e; } } };
}
// What was written last stands in a second file beside each database (-wal). It goes into the first one, so that whoever copies that one has everything
export const flush = env => { for (const db of [env.DB, env.KEEP]) db.raw.exec('PRAGMA wal_checkpoint(TRUNCATE)'); };
// the same promise as Cloudflare's rate limiter, kept in memory: n requests a minute from one address
export const brake = (n = 60) => { const seen = new Map(); setInterval(() => seen.clear(), 60e3).unref(); return { limit: async ({ key }) => { const k = (seen.get(key) || 0) + 1; seen.set(key, k); return { success: k <= n }; } }; };

export function environment({ file = ':memory:', keep = ':memory:', old, secret = 'only for this pc', admin = 'admin', origin, limit = 600, notify, room } = {}) {
  const read = async p => { const f = join(PUBLIC, normalize(p)); return f.startsWith(PUBLIC) && existsSync(f) ? readFileSync(f, 'utf8') : null; };
  return { DB: database(file), KEEP: database(keep, false), KEEP_ROOM: room, SECRET: secret, SECRET_OLD: old, ADMIN_KEY: admin, ORIGIN: origin, BRAKE: brake(limit), READS: brake(2 * limit), notify, read, page: async (request, meta = {}, status = 200) => new Response(dress(readFileSync(join(PUBLIC, 'shell.html'), 'utf8'), meta), { status, headers: { 'content-type': TYPE['.html'], 'cache-control': 'no-cache', ...headers('/') } }) };
}
export function serve(env, port, { proxy = false, host } = {}) {
  const server = createServer(async (q, a) => {
    try {
      const chunks = []; let size = 0; for await (const c of q) { size += c.length; if (size > 1e6) { a.writeHead(413); a.end(); q.destroy(); return; } chunks.push(c); }
      const h = new Headers(); for (const [k, v] of Object.entries(q.headers)) if (!/^(cf-connecting-ip|x-real-ip)$/.test(k)) h.set(k, Array.isArray(v) ? v.join(', ') : String(v)); h.set('x-real-ip', (proxy && String(q.headers['x-forwarded-for'] || '').split(',').pop().trim()) || q.socket.remoteAddress || 'local');
      const request = new Request(`${env.ORIGIN && env.ORIGIN.startsWith('https') ? 'https' : 'http'}://${q.headers.host || 'localhost'}${q.url}`, { method: q.method, headers: h, body: /GET|HEAD/.test(q.method) ? undefined : Buffer.concat(chunks) });
      let p = normalize(decodeURIComponent(new URL(request.url).pathname)); if (p === '/play' || p === '/play/') p = '/play/index.html'; const f = join(PUBLIC, p); let r = null;
      if (/GET|HEAD/.test(q.method) && f.startsWith(PUBLIC + '/') && existsSync(f) && statSync(f).isFile()) r = new Response(readFileSync(f), { headers: { 'content-type': TYPE[extname(f)] || 'application/octet-stream', 'cache-control': p.endsWith('.woff2') ? 'public, max-age=31536000, immutable' : 'no-cache', ...headers(p) } });      // files first, as on Workers
      r ||= await handle(request, env); r ||= await env.page(request, nowhere(request), 404);
      const out = {}; for (const [k, v] of r.headers) if (k !== 'set-cookie') out[k] = v; const jar = r.headers.getSetCookie(); if (jar.length) out['set-cookie'] = jar; a.writeHead(r.status, out); a.end(q.method === 'HEAD' ? undefined : Buffer.from(await r.arrayBuffer()));
    } catch (e) { console.error(e); if (!a.headersSent) a.writeHead(500); a.end('something broke'); }
  });
  return new Promise((ok, no) => { server.once('error', no); server.listen(port, host, () => ok(server)); });
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const a = process.argv.slice(2), port = +(a.find(x => /^\d+$/.test(x)) || 8787), file = a.includes('--data') ? a[a.indexOf('--data') + 1] : join(HERE, '../.data/gallery.sqlite'), E = process.env, keep = E.KEEP || (file === ':memory:' ? file : file.replace(/(\.\w+)?$/, '-copies.sqlite'));
  if (/^https:/i.test(E.ORIGIN || '') && !((E.SECRET || '').length >= 20 && E.ADMIN_KEY !== undefined)) { console.error('ORIGIN is an https address, so this is for real: set SECRET (a random text of at least 20 signs; keep a copy) and ADMIN_KEY (opens /admin the first time; empty after that), too. README.md says more.'); process.exit(2); }
  const env = environment({ file, keep, old: E.SECRET_OLD, secret: E.SECRET, admin: E.ADMIN_KEY, origin: E.ORIGIN, limit: +E.LIMIT || 600, room: E.KEEP_ROOM, notify: E.NOTIFY_URL ? text => fetch(E.NOTIFY_URL, { method: 'POST', body: text }) : text => console.log('» ' + text) });
  // with the key that stands in the README only this computer gets in: otherwise everybody in the same Wi-Fi could become an operator
  await serve(env, port, { proxy: !!E.TRUST_PROXY, host: E.ADMIN_KEY === undefined ? '127.0.0.1' : undefined }).catch(e => { if (e.code !== 'EADDRINUSE') throw e; console.error(`ポート ${port} は、もう使われています。ギャラリーがもう 1 つ動いているなら、それが http://localhost:${port} です。別の番号なら: node server/dev.mjs 8788\nPort ${port} is in use. If the gallery runs already, it is there: http://localhost:${port}. With another number: node server/dev.mjs 8788`); process.exit(1); }); setInterval(() => clock(env).then(() => flush(env)).catch(console.error), 300e3).unref();
  for (const s of ['SIGINT', 'SIGTERM']) process.on(s, () => { for (const db of [env.DB, env.KEEP]) db.raw.close(); process.exit(0); });
  console.log(`http://localhost:${port}   data: ${file}   copies: ${keep}${E.ADMIN_KEY === undefined ? '   operators’ key: admin' : ''}\n動いているあいだ、この窓はそのままに。止めるのは Ctrl+C。次の命令は、別の窓で打ってください。 / Leave this window open while it runs, and end it with Ctrl+C. Type what comes next in a second window.`);
}
