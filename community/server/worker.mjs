// SPDX-License-Identifier: MIT
// The gallery on Cloudflare Workers (free plan). Files in public/ are served by Cloudflare itself and cost nothing; only what is not a file comes here.
import { clock, handle } from './app.mjs';
import { nowhere } from './files.mjs';
import { dress, headers } from './page.mjs';

let shell = null;                                       // the empty page, kept while this instance lives
const around = env => {
  const asset = async p => { const r = await env.ASSETS.fetch(new Request('https://assets.local' + p)); return r.ok ? r.text() : null; };
  return { DB: env.DB, KEEP: env.KEEP, KEEP_ROOM: env.KEEP_ROOM, SECRET: env.SECRET, SECRET_OLD: env.SECRET_OLD, ADMIN_KEY: env.ADMIN_KEY, ORIGIN: env.ORIGIN || undefined, BRAKE: env.BRAKE, READS: env.READS, read: asset, notify: env.NOTIFY_URL ? text => fetch(env.NOTIFY_URL, { method: 'POST', body: text }) : undefined,
    page: async (request, meta = {}, status = 200) => { shell ??= await asset('/shell.html') || await asset('/shell'); return new Response(dress(shell || '', meta), { status, headers: { 'content-type': 'text/html; charset=utf-8', 'cache-control': 'no-cache', ...headers('/') } }); } };
};
export default {
  async fetch(request, env, ctx) {
    if (!env.SECRET || env.SECRET.length < 20) return new Response('SECRET がないか、20 文字より短いです。 / SECRET is missing, or shorter than 20 signs.   npx wrangler secret put SECRET', { status: 500, headers: { 'content-type': 'text/plain; charset=utf-8' } });
    const e = around(env); if (e.notify) { const tell = e.notify; e.notify = async text => ctx.waitUntil(tell(text).catch(() => {})); }
    const r = await handle(request, e) || await e.page(request, nowhere(request), 404);
    return request.method === 'HEAD' ? new Response(null, r) : r;
  },
  async scheduled(event, env, ctx) { ctx.waitUntil(clock(around(env))); },
};
