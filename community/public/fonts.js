// SPDX-License-Identifier: MIT
// Hands fonts to the frames in which screens run. They have no network of their own, and visitors' browsers ask nobody but this site.
const lists = new Map(), files = new Map(), once = (m, k, f) => { if (!m.has(k)) m.set(k, f().catch(() => { m.delete(k); return null; })); return m.get(k); };
export async function giveFont(m, post) {
  const q = String(m.q);
  if (m.hana === 'font' && /^[A-Za-z0-9 ]{1,40}$/.test(q)) { const l = await once(lists, q, async () => { const r = await fetch(`/fonts/${q.toLowerCase().replace(/ /g, '-')}.json`); if (!r.ok) throw 0; return (await r.json()).map(([weight, range, url]) => ({ family: q, weight: String(weight), range, url })); }); post({ do: 'faces', q, list: l || [] }); }
  if (m.hana === 'file' && /^[0-9a-f]{16}\.woff2$/.test(q)) post({ do: 'file', q, data: await once(files, q, async () => { const r = await fetch('/fonts/' + q); if (!r.ok) throw 0; return r.arrayBuffer(); }) });
}
