// SPDX-License-Identifier: MIT
// Comments, reports, and what the operators say to everybody.
import { DAY, LIMIT, Stop, byHand, clean, json, lines, moved, still, watched } from './kit.mjs';
import { leaks } from './look.mjs';
import { KIND, visible, settle } from './posts.mjs';

export const WHY = ['private', 'rights', 'offensive', 'spam', 'danger', 'broken', 'other'];
// What can't wait: somebody's address, somebody's work, a danger on the road. It stands on top of the operators' list and is told at once; that something doesn't work comes last
export const WEIGHT = "CASE WHEN why IN ('private', 'rights', 'danger') THEN 0 WHEN why = 'broken' THEN 2 ELSE 1 END";
// the reports that count toward taking something down: open ones, and nobody's who is blocked. again: counted anew for what somebody has reported, when they are blocked or freed
export const COUNTS = "done = 0 AND why <> 'broken' AND NOT EXISTS (SELECT 1 FROM people WHERE id = reports.person AND blocked = 1)";
export const again = person => [
  [`UPDATE posts SET reports = (SELECT COUNT(*) FROM reports WHERE kind = 'post' AND target = posts.id AND ${COUNTS}) WHERE id IN (SELECT target FROM reports WHERE done = 0 AND kind = 'post' AND person = ?)`, person],
  [`UPDATE comments SET reports = (SELECT COUNT(*) FROM reports WHERE kind = 'comment' AND target = CAST(comments.id AS TEXT) AND ${COUNTS}) WHERE id IN (SELECT CAST(target AS INTEGER) FROM reports WHERE done = 0 AND kind = 'comment' AND person = ?)`, person]];
// wait: nobody has looked at it yet. That is something else than taken down
const said = r => ({ id: r.id, text: r.text, tone: r.tone, at: r.created, by: { id: r.person, name: r.name }, maker: r.person === r.owner, state: r.state === 'held' && !r.seen && !r.reports ? 'wait' : r.state }), SAID = 'SELECT x.*, p.name, ? AS owner FROM comments x JOIN people p ON p.id = x.person WHERE x.post = ? AND x.person = ?';

// One report per person, thing and reason. Whoever reports the same thing for another reason, or once more after it was settled or changed, has something new to say; what comes on top of an open report is added
async function report(c, kind, target) {
  const b = await c.body(5e3), why = String(b.why || ''), broken = why === 'broken', text = lines(b.text, 500, 12); if (!WHY.includes(why)) throw new Stop('why');
  const m = await c.some(), what = kind === 'post' ? await c.one('SELECT person, title AS words, state, updated FROM posts WHERE id = ?', target) : kind === 'comment' ? await c.one('SELECT person, text AS words FROM comments WHERE id = ?', +target) : await c.one('SELECT id AS person, name AS words FROM people WHERE id = ?', target); if (!what) throw new Stop('not_here', 404);
  await c.pace('report', 12); await c.pace('report.day', m.name ? 30 : 10, 1, 24); const had = await c.one('SELECT at, done FROM reports WHERE kind = ? AND target = ? AND person = ? AND why = ?', kind, target, m.id, why);
  // the sign of the address is made with the thing itself: the same person counts once for it, however many days and private windows they take, and can't be followed from one thing to another
  await c.run("INSERT INTO reports (kind, target, person, addr, why, text, at) VALUES (?, ?, ?, ?, ?, ?, ?) ON CONFLICT (kind, target, person, why) DO UPDATE SET addr = excluded.addr, text = CASE WHEN done = 1 OR text = '' THEN excluded.text WHEN instr(text, excluded.text) > 0 THEN text ELSE substr(text || char(10) || excluded.text, 1, 1500) END, at = excluded.at, done = 0", kind, target, m.id, broken ? '' : await c.sign(`report ${kind} ${target}`, c.ip), why, text, c.now);
  if (had && !had.done && !(had.at < what.updated)) return json({ ok: true });
  if (broken) { const say = clean(b.text, 200), fit = /https?:|www\./i.test(say) || leaks({ say }).length || watched(await c.settings(), say) ? '' : say; if (kind === 'post') await c.run('INSERT INTO events (person, kind, post, text, sender, at) SELECT ?, \'broken\', ?, ?, ?, ? WHERE NOT EXISTS (SELECT 1 FROM events WHERE person = ? AND kind = \'broken\' AND post = ? AND at > ?)', what.person, target, fit, fit && m.id, c.now, what.person, target, c.now - 7 * DAY); return json({ ok: true }); }
  // told at once: what can't wait (of one address three times an hour, then it is said with the others), and that there are enough reports now. Three different people from three different addresses take a post down until an operator has looked, two a comment. What an operator has looked at as it is now stays, and so do picked posts and operators' own
  const OPEN = `FROM reports WHERE kind = ?1 AND target = ?2 AND ${COUNTS}`, THEIRS = "person IN (SELECT id FROM people WHERE role = 'admin')", n = (await c.one(`SELECT COUNT(DISTINCT addr) AS n ${OPEN}`, kind, target)).n; let down = false;
  if (kind === 'post') { await c.run(`UPDATE posts SET reports = (SELECT COUNT(*) ${OPEN}) WHERE id = ?2`, kind, target);
    if (n >= 3) try { await moved('moved_on', () => c.batch([still(target, `held = '' AND gone = 0 AND tossed = 0 AND picked = 0 AND seen <> updated AND NOT ${THEIRS}`), ["UPDATE posts SET held = 'reports' WHERE id = ?", target], ...settle(c, target), ["INSERT INTO events (person, kind, post, text, at) VALUES (?, 'held', ?, ?, ?)", what.person, target, what.words, c.now]])); down = true; } catch (e) { if (!(e instanceof Stop)) throw e; } }
  if (kind === 'comment') await c.run(`UPDATE comments SET reports = (SELECT COUNT(*) ${OPEN}), state = CASE WHEN ?3 >= 2 AND state = 'open' AND seen = 0 AND NOT ${THEIRS} THEN 'held' ELSE state END WHERE id = CAST(?2 AS INTEGER)`, kind, target, n);
  const urgent = /^(private|rights|danger)$/.test(why) && await c.pace('urgent', 3).then(() => true, () => false);
  await c.tell('report', { why, kind, up: n >= 3 && !down && /^(open|link|wait)$/.test(what.state), now: urgent || n === (kind === 'comment' ? 2 : 3) }); return json({ ok: true });
}

export const talk = [
  ['GET', /^\/api\/(screens|cars|wishes)\/([a-z0-9]{1,12})\/comments$/, async (c, what, ref) => {
    const r = await visible(c, KIND[what], ref), me = await c.isMe(), before = +c.q.get('before') || 2 ** 52, n = 30, boss = me && me.role === 'admin';
    const l = await c.all(`SELECT x.*, p.name, ?1 AS owner FROM comments x JOIN people p ON p.id = x.person WHERE x.post = ?2 AND x.id < ?3 AND (x.state = 'open' OR ?4 = 1 OR x.person = ?5) AND (?5 = '' OR x.person NOT IN (SELECT other FROM ties WHERE person = ?5 AND kind = 'mute')) ORDER BY x.id DESC LIMIT ?6`, r.person, r.id, before, boss ? 1 : 0, me ? me.id : '', n + 1);
    return json({ comments: l.slice(0, n).map(x => ({ ...said(x), mine: !!me && (x.person === me.id || r.person === me.id || boss) })), more: l.length > n }); }],
  ['POST', /^\/api\/(screens|cars|wishes)\/([a-z0-9]{1,12})\/comments$/, async (c, what, ref) => {
    const set = await c.settings(), m = await c.named(); if (set.comments === 'off' && m.role !== 'admin') throw new Stop('comments_off', 403);
    const r = await visible(c, KIND[what], ref), b = await c.body(5e3), text = lines(b.text, LIMIT.comment, 10), tone = r.kind === 'car' && /^(works|fails)$/.test(b.tone) ? b.tone : ''; if (!text) throw new Stop('empty'); if (/https?:|www\.|\b[\w-]+\.(com|net|jp|io|xyz|info|top|ru|cn)\b/i.test(text)) throw new Stop('links');
    const worry = leaks({ text }); if (worry.length && !b.sure) throw new Stop('private', 422, { found: worry });
    if (await c.one('SELECT 1 AS x FROM ties WHERE person = ? AND other = ? AND kind = \'mute\'', r.person, m.id)) throw new Stop('comments_off', 403);
    // the same words once more within ten minutes: the answer was lost on the way (a browser sends it again by itself, too), or the finger slipped. It is there, and that is the answer. Later they are a second "thank you"
    const had = await c.one(`${SAID} AND x.text = ? AND x.tone = ? AND x.created > ? ORDER BY x.id DESC LIMIT 1`, r.person, r.id, m.id, text, tone, c.now - 6e5); if (had) return json({ ...said(had), mine: true }); await c.pace('comment', 20);
    const bad = watched(set, text) && m.role !== 'admin' || (set.comments === 'check' && m.role !== 'admin' && !m.trusted);
    await c.run('INSERT INTO comments (post, person, text, tone, state, created) VALUES (?, ?, ?, ?, ?, ?)', r.id, m.id, text, tone, bad ? 'held' : 'open', c.now); if (bad) await c.tell('comment');
    // the name on somebody's first comment is new to the operators; that of somebody who posts stands beside the post they look at
    if (m.role !== 'admin') await c.run('UPDATE people SET fresh = ?1 WHERE id = ?2 AND fresh = 0 AND NOT EXISTS (SELECT 1 FROM posts WHERE person = ?2) AND (SELECT COUNT(*) FROM (SELECT 1 FROM comments WHERE person = ?2 LIMIT 2)) = 1', c.now, m.id);
    // the maker answers: whoever has written here hears of it. Once, until they have looked, and not when they have hidden the maker
    if (m.id === r.person && !bad) await c.run("INSERT INTO events (person, kind, post, at) SELECT p.id, 'answer', ?1, ?3 FROM (SELECT DISTINCT person FROM (SELECT person FROM comments INDEXED BY comments_post WHERE post = ?1 AND state = 'open' AND person <> ?2 ORDER BY id DESC LIMIT 60)) few CROSS JOIN people p ON p.id = few.person WHERE p.name <> '' AND NOT EXISTS (SELECT 1 FROM ties WHERE person = p.id AND other = ?2 AND kind = 'mute') AND NOT EXISTS (SELECT 1 FROM events INDEXED BY events_person WHERE person = p.id AND at > p.seen AND kind = 'answer' AND post = ?1)", r.id, m.id, c.now);
    const x = await c.one(SAID + ' ORDER BY x.id DESC LIMIT 1', r.person, r.id, m.id); return json({ ...said(x), mine: true }, 201); }],
  ['DELETE', /^\/api\/comments\/(\d{1,12})$/, async (c, id) => { const m = await c.need(), x = await c.one('SELECT x.person, x.post, s.person AS owner FROM comments x LEFT JOIN posts s ON s.id = x.post WHERE x.id = ?', +id); let boss = false; if (!x) throw new Stop('not_here', 404); if (m.id !== x.person && m.id !== x.owner) { if (m.role !== 'admin') throw new Stop('not_yours', 403); byHand(m); boss = true; } await c.batch([...(boss ? [["INSERT INTO events (person, kind, post, text, at) VALUES (?, 'said', ?, '', ?)", x.person, x.post, c.now], ["INSERT INTO diary (who, what, target, at) VALUES (?, 'comment.delete', ?, ?)", m.id, id, c.now], ["UPDATE reports SET done = 1, addr = '' WHERE kind = 'comment' AND target = ?", String(+id)]] : []), ['DELETE FROM comments WHERE id = ?', +id]]); return json({ ok: true }); }],
  ['POST', /^\/api\/(screens|cars|wishes)\/([a-z0-9]{1,12})\/report$/, async (c, what, ref) => report(c, 'post', (await visible(c, KIND[what], ref)).id)],
  ['POST', /^\/api\/comments\/(\d{1,12})\/report$/, async (c, id) => report(c, 'comment', String(+id))],
  ['POST', /^\/api\/people\/([a-z0-9]{8})\/report$/, async (c, id) => report(c, 'person', id)],
  ['GET', /^\/api\/site$/, async c => { const s = await c.settings(); return json({ posting: s.posting === 'on', comments: s.comments !== 'off', check: s.comments === 'check', cars: s.cars === 'on', first: s.guard === 'first', release: +s.release || 0, banner: s.banner, contact: s.contact, news: await c.all('SELECT id, title, text, tag, starts, ends FROM news WHERE starts <= ? AND (ends = 0 OR ends > ?) ORDER BY starts DESC LIMIT 5', c.now, c.now) }); }],
];
