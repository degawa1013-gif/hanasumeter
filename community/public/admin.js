// SPDX-License-Identifier: MIT
// For the operators: what waits for a look, people, news, settings, numbers, the diary. All its words stand in words.js (ops).
import { T, api, area, busy, copy, dialog, el, empty, face, fail, field, input, link, make, named, nav, number, press, refreshMe, say, state, sure, tabs, when } from './kit.js';
import { PATH, unit } from './parts.js';
import { showCar } from './tags.js';

const O = new Proxy({}, { get: (_, k) => T.ops[k] }), day = t => new Date(t).toLocaleDateString(state.lang === 'ja' ? 'ja-JP' : 'en-GB', { year: 'numeric', month: 'short', day: 'numeric' }), date = t => new Date(t).toLocaleString(state.lang === 'ja' ? 'ja-JP' : 'en-GB'), quoted = t => state.lang === 'ja' ? `「${t}」` : `“${t}”`;
let acted = false; const again = () => { acted = true; nav.again(); };
// moved_on: the maker has changed it meanwhile. The list is fetched again, so that the next look is one at what is there now
const late = e => { fail(e); if (e.code === 'moved_on') again(); };
// an order, and before it, if there is an ask, a word to the person it concerns. how: what happens then, and how it is undone
const act = (path, body, ask, how) => async () => {
  const run = async note => { await api('/admin/' + path, { body: { ...body, ...(note ? { note } : {}) } }); say(O.done); again(); }; if (!ask) return run().catch(late);
  const t = area('', { rows: 3, maxlength: 300 }), d = dialog(ask, how ? el('p', {}, how) : null, field(O.note, t), el('div', { class: 'row' }, press(() => { d.close(); run(t.value).catch(late); }, { class: 'btn main' }, ask), press(() => d.close(), { class: 'btn' }, T.cancel)));
};
const small = (word, run, main) => press(e => busy(e.currentTarget, async () => run()), { class: 'btn small' + (main ? ' main' : '') }, word), order = (word, path, body, ask, main, how) => small(word, act(path, body, ask, how), main);
const blocks = (id, name) => order(O.block, 'people/' + id, { do: 'block' }, O.block, false, O.blockP(name || O.who)), holds = s => order(O.hold, 'posts/' + s.id, { do: 'hold' }, O.hold, false, O.holdP), drops = s => order(O.drop, 'posts/' + s.id, { do: 'delete' }, O.drop, false, O.dropP);
const lists = (s, main) => order((s.want || s.state) === 'link' ? O.stays : O.list, 'posts/' + s.id, { do: 'show', updated: s.updated }, null, main), unnames = id => small(O.unname, () => sure(O.unname, O.unnameP, O.unname, act('people/' + id, { do: 'rename' })));

// An operator may put words right or empty them: a name that slipped in, a rude title. The maker is told. Only what was changed here is sent, and only onto what was read here: better words of the maker that came meanwhile stay
const words = s => small(O.fix, async () => {
  const at = `/${PATH[s.kind]}/${s.id}`, f = await api(at), car = s.kind === 'car', all = [], alt = {};
  const add = (label, i, value, send) => { i.value = value ?? ''; all.push({ i, was: i.value, send }); return field(label, i); }, one = (label, k, max, value = f[k]) => add(label, input('', { maxlength: max }), value, v => ({ [k]: v }));
  const other = ([k, a]) => { const put = w => v => { alt[k] ||= { title: a.title, wish: a.wish, about: a.about }; alt[k][w] = v; if (!Object.values(alt[k]).some(Boolean)) alt[k] = null; return { alt }; }; return el('details', { open: true }, el('summary', {}, O.langs(k)), el('div', { class: 'in' }, add(O.name, input('', { maxlength: 80 }), a.title, put('title')), s.kind === 'screen' ? add(O.wish, input('', { maxlength: 300 }), a.wish, put('wish')) : null, add(O.about, area('', { rows: 3, maxlength: 1000 }), a.about, put('about')))); };
  const notes = el('ul', { class: 'found' }, (s.notes || []).map(([n, t]) => { const li = el('li', {}, O.noteOf(n, t), ' ', press(() => sure(O.drop, O.dropNoteP, O.drop, async () => { await api(`${at}/versions/${n}/note`, { method: 'DELETE', body: {} }); li.remove(); }), { class: 'quiet' }, O.drop)); return li; }));
  const save = async () => { const l = all.filter(x => x.i.value !== x.was); try { if (l.length) await api(at, { method: 'PUT', body: { ...Object.assign({}, ...l.map(x => x.send(x.i.value))), updated: f.updated, sure: true } }); d.close(); say(O.fixed); again(); } catch (e) { if (e.code === 'moved_on') d.close(); late(e); } };
  const d = dialog(O.fix, one(O.name, 'title', 80), s.kind === 'screen' ? one(O.wish, 'wish', 300) : null, add(O.about, area('', { rows: 4, maxlength: 1000 }), f.about, v => ({ about: v })), one(O.tags, 'tags', 80, f.tags.join(' ')), car ? [one(O.maker, 'maker', 30, make(f.maker)), one(O.model, 'model', 40, f.facts.model), one(O.years, 'years', 24, f.facts.years), one(O.source, 'source', 160, f.facts.source)] : null,
    f.wishes.length ? add(O.rounds, area('', { rows: 3 }), f.wishes.join('\n'), v => ({ wishes: v.split('\n') })) : null, f.sample ? add(O.sample, area('', { rows: 3, class: 'code' }), JSON.stringify(f.sample), v => ({ sample: v })) : null, Object.entries(f.alt || {}).map(other), notes.children.length ? el('div', { class: 'field' }, el('label', {}, O.notes), notes) : null, el('div', { class: 'row' }, press(save, { class: 'btn main' }, O.fixGo)));
});

// ---- a post with everything that people can read of it ----
const rest = s => [s.kind === 'car' && O.car([...new Set([state.lang, 'ja', 'en'].map(l => [...showCar(s.maker, s.facts, l), s.facts.years].filter(Boolean).join(' ')))].join(' / ')), s.facts?.source && O.sourceIs(s.facts.source), s.tags.length && O.tagsAre(s.tags.join(' ')), s.wishes?.length && O.roundsAre(s.wishes.join(' → ')), s.waved?.length && O.wavedIs(s.waved.map(([k, line]) => (T.form.leak[k] || k) + (line ? ' ' + T.form.line(line) : '')).join(T.and)), s.sample && O.sampleIs(s.sample), ...(s.notes || []).map(([n, t]) => O.changedIs(n, t)), s.origin && O.origin(s.origin.title, s.origin.name, s.origin.shown), s.kind !== 'wish' && !/^gallery-/.test(s.name) && O.file(s.name), s.acts.includes('any') && O.any, s.bio && O.bio(s.bio)].filter(Boolean).map(t => el('p', { class: 'dimmed' }, t));
const place = s => s.state === 'gone' ? O.inTrash([s.dropped && 'maker', s.tossed && 'us'].filter(Boolean)) : (s.want || s.state) === 'link' ? O.linkOnly : '';
const row = (s, ...more) => el('li', { class: 'case' }, unit(s, { points: false }), el('div', {}, link(s.url, {}, el('b', {}, s.title)), el('p', { class: 'dimmed' }, [s.by.name, when(s.listed), O.held[s.why] || s.why].filter(Boolean).join('　')), place(s) ? el('p', {}, el('b', {}, place(s))) : null, s.wish ? el('p', {}, quoted(s.wish)) : null, s.about ? el('p', { class: 'pre' }, s.about) : null, s.lang !== state.lang && !s.alt?.[state.lang] ? el('p', { class: 'dimmed' }, O.langIs(s.lang)) : null,
  // what visitors from abroad read is somebody's words, too
  Object.entries(s.alt || {}).map(([k, a]) => el('p', { class: 'dimmed pre' }, O.alt(k, [a.title, a.wish && quoted(a.wish), a.about].filter(Boolean).join('\n')))), rest(s), ...more));
const buttons = (...l) => el('div', { class: 'row' }, ...l);

// Everything of somebody who is blocked: how much it is, and then into the trash or for good
const clears = p => small(O.clear, async () => { try {
  const m = await api('/admin/people/' + p.id), n = Object.values(m.posts).reduce((a, x) => a + x, 0), path = '/admin/people/' + p.id;
  const trash = press(async () => { d.close(); try { const r = await api(path, { body: { do: 'toss' } }); say(O.moved(number(r.posts))); again(); } catch (e) { fail(e); } }, { class: 'btn main' }, O.clearTrash);
  const good = press(() => { d.close(); sure(O.clearGood, O.clearSure(number(n), number(m.comments)) + (m.kids ? ' ' + O.eraseKids(number(m.kids)) : ''), O.clearGood, async () => { for (let left = n, more = false; left || !more; more = true) { say(O.clearing(number(left)), 60e3); left = (await api(path, { body: { do: 'erase', more } })).left; } say(O.cleared); again(); }); }, { class: 'btn' }, O.clearGood);
  const d = dialog(O.clear, el('p', {}, O.clearP(m.name || O.who, number(n), number(m.comments), m.tossed && number(m.tossed))), el('p', {}, O.clearHow), buttons(n > m.tossed ? trash : null, good, press(() => d.close(), { class: 'btn' }, T.cancel)));
} catch (e) { fail(e); } });
const brings = p => p.tossed ? order(O.clearBack, 'people/' + p.id, { do: 'back' }) : null, unblocks = p => order(O.unblock, 'people/' + p.id, { do: 'unblock' });

// ---- what waits for a look: the serious things first, and of each kind the first 60 and how many more there are. They move up when these are done ----
async function queue(body) {
  const r = await api('/admin/queue'), all = [...r.reports.flatMap(g => g.list.map(x => [x.who, g]))];
  const sec = (head, l, total, shown = l.length, how, button) => l.length ? [el('h2', { class: 'sec' }, head + O.among(number(l.length), total > shown && number(total - shown))), how ? el('p', { class: 'dimmed' }, how) : null, el('ul', { class: 'cases' }, l), button ? buttons(button) : null].filter(Boolean) : [];
  // who reported it: by name, or the same nobody as elsewhere. A flood of reports from one of them goes with one button
  const thing = g => g.post?.title || g.comment?.text.slice(0, 30) || g.person?.name || '', from = (x, g) => { const others = [...new Set(all.filter(([who, o]) => who === x.who && o !== g).map(([, o]) => thing(o)).filter(Boolean))].slice(0, 3); return el('div', { class: 'by' }, el('span', { class: 'who' }, face(x.who), el('span', {}, x.from || O.who)), el('time', {}, when(x.at)), x.his > 1 ? el('span', {}, O.same(number(x.his - 1), others.join(T.and))) : null, link('/admin?tab=people&q=' + x.who, { class: 'quiet' }, O.whoP)); };
  const reported = g => { const t = g.post, c = g.comment, p = g.person, l = el('ul', { class: 'found' }, g.list.map(x => el('li', {}, el('b', {}, O.why[x.why] || x.why), ' ', x.text, from(x, g))), g.n > g.list.length ? el('li', {}, O.more(number(g.n - g.list.length))) : null), fine = small(O.yes, () => sure(O.yes, O.yesP(number(g.n)), O.yes, act(`reports/${g.kind}/${g.target}`, t ? { updated: t.updated } : {})));
    if (t) return row(t, l, buttons(fine, ...(t.state === 'gone' ? [] : [words(t), /^(open|link)$/.test(t.state) ? holds(t) : lists(t), drops(t)]), blocks(t.by.id, t.by.name)));
    if (c) return el('li', { class: 'case' }, el('div', {}, el('p', {}, quoted(c.text), ' ', c.name), l, buttons(fine, c.state === 'open' ? order(O.hold, 'comments/' + c.id, { do: 'hold' }) : null, dropsComment(c), blocks(c.person, c.name))));
    return p ? el('li', { class: 'case' }, face(p.id, true), el('div', {}, link('/u/' + p.id, {}, el('b', {}, p.name)), el('p', {}, p.bio), l, buttons(fine, unnames(p.id), blocks(p.id, p.name)))) : null; };
  const dropsComment = c => small(O.drop, () => sure(O.drop, O.dropComment, O.drop, act('comments/' + c.id, { do: 'delete' })));
  // exactly what is shown here is marked as seen: what was changed meanwhile stays
  const seen = o => small(O.all, async () => { try { const n = await api('/admin/seen', { body: o }); say(O.allDone(number(n.posts + n.people + n.comments))); again(); } catch (e) { fail(e); } }, true);

  if (r.copies?.late) body.append(el('div', { class: 'state' }, el('b', {}, r.copies.why), el('p', {}, O.late)));
  body.append(...sec(O.reports, r.reports.map(reported).filter(Boolean), r.total.reports, r.reports.length),
    ...sec(O.waiting, r.waiting.map(s => row(s, buttons(lists(s, true), words(s), holds(s), blocks(s.by.id, s.by.name)))), r.total.waiting),
    ...sec(O.fresh, r.fresh.map(s => row(s, buttons(order(O.seen, 'posts/' + s.id, { do: 'seen', updated: s.updated }, null, true), words(s), holds(s), drops(s), blocks(s.by.id, s.by.name)))), r.total.fresh, undefined, O.freshP),
    ...sec(O.known, r.known.map(s => row(s, buttons(el('span', { class: 'mark dim' }, s.anew ? O.anew : O.other)), buttons(words(s), holds(s), drops(s), blocks(s.by.id, s.by.name)))), r.total.known, undefined, O.knownP, seen({ posts: r.known.map(s => [s.id, s.updated]) })),
    ...sec(O.names, r.names.map(p => el('li', { class: 'case' }, el('div', {}, el('div', { class: 'row' }, face(p.id), link('/u/' + p.id, {}, el('b', {}, p.name))), p.bio ? el('p', { class: 'pre' }, p.bio) : null, buttons(unnames(p.id), blocks(p.id, p.name))))), r.total.names, undefined, O.namesP, seen({ people: r.names.map(p => [p.id, p.fresh]) })),
    ...sec(O.said, r.said.map(x => el('li', { class: 'case' }, el('div', {}, el('p', {}, quoted(x.text), ' ', x.name, '　', link(x.url + '#talk', { class: 'quiet' }, when(x.created))), x.found.length ? el('p', {}, el('b', {}, O.looks(x.found.map(k => T.form.leak[k] || k).join(T.and)))) : null, buttons(order(O.hold, 'comments/' + x.id, { do: 'hold' }), dropsComment(x), blocks(x.person, x.name))))), r.total.said, undefined, O.saidP, seen({ comments: r.said.map(x => x.id) })),
    ...sec(O.comments, r.comments.map(x => el('li', { class: 'case' }, el('div', {}, el('p', {}, quoted(x.text), ` ${x.name}　${when(x.created)}`), buttons(order(O.show, 'comments/' + x.id, { do: 'show' }), dropsComment(x))))), r.total.comments),
    ...sec(O.heldPosts, r.held.map(s => row(s, buttons(lists(s), drops(s)))), r.total.held),
    ...sec(O.blocked, r.blocked.map(p => el('li', { class: 'case' }, el('div', {}, el('div', { class: 'row' }, face(p.id), el('b', {}, p.name || O.who), el('span', { class: 'dimmed' }, O.has(number(p.posts), p.tossed && number(p.tossed)))), p.why ? el('p', { class: 'dimmed' }, O.whyBlocked(p.why)) : null, buttons(clears(p), brings(p), unblocks(p))))), r.total.blocked, undefined, O.blockedP),
    ...sec(O.trash, r.trash.map(s => row(s, buttons(s.tossed ? order(s.dropped ? O.undo : O.back, 'posts/' + s.id, { do: 'back' }) : el('span', { class: 'dimmed' }, O.onlyMaker), small(O.erase, () => sure(O.erase, O.eraseP + (s.kids ? ' ' + O.eraseKids(number(s.kids)) : ''), O.erase, async () => { await api('/admin/posts/' + s.id, { body: { do: 'erase' } }); again(); }))))), r.total.trash));
  if (!body.children.length) body.append(empty(O.nothing));
  // what was done is gone from the list, and the next one stands in its place: a second touch that was meant for the first doesn't count
  if (acted) { acted = false; body.inert = true; setTimeout(() => { body.inert = false; }, 1000); }
}
// on the page of a post: what an operator can do with it, also when it was looked at long ago and stands in none of the lists above
export const hand = s => s.state === 'gone' ? [] : [words(s), s.state === 'held' ? null : holds(s), /^(held|wait)$/.test(s.state) ? lists(s) : null, blocks(s.by.id, s.by.name)].filter(Boolean);

async function people(body, q) {
  const word = q.get('q') || '', only = !!q.get('blocked'), f = input(word, { type: 'search', placeholder: O.find, 'aria-label': O.find }), r = await api(`/admin/people?q=${encodeURIComponent(word)}${only ? '&blocked=1' : ''}`);
  // out of the wrong hands: asks for ADMIN_KEY once more
  const dismisses = p => small(O.dismiss, () => { const k = input('', { type: 'password', autocomplete: 'off' }), go = press(() => busy(go, async () => { await api('/admin/people/' + p.id, { body: { do: 'dismiss', key: k.value } }); d.close(); say(O.done); again(); }), { class: 'btn main' }, O.dismiss), d = dialog(O.dismiss, el('p', {}, O.dismissP(p.name)), field(O.key, k), buttons(go, press(() => d.close(), { class: 'btn' }, T.cancel))); });
  const does = p => p.role === 'admin' ? [el('span', { class: 'mark dim' }, O.role), p.id === state.me.id ? null : dismisses(p)] : p.blocked ? [unblocks(p), p.posts || p.comments ? clears(p) : null, brings(p), unnames(p.id)] : [unnames(p.id), p.trusted ? order(O.untrust, 'people/' + p.id, { do: 'untrust' }) : order(O.trust, 'people/' + p.id, { do: 'trust' }), blocks(p.id, p.name)];
  body.append(el('div', { class: 'row' }, el('form', { class: 'find wide', on: { submit: e => { e.preventDefault(); nav.go('/admin?tab=people&q=' + encodeURIComponent(f.value)); } } }, f), only ? link('/admin?tab=people', { class: 'quiet' }, O.everybody) : link('/admin?tab=people&blocked=1', { class: 'quiet' }, O.whoBlocked)),
    el('ul', { class: 'plainlist' }, r.people.map(p => el('li', {}, face(p.id), p.name ? link('/u/' + p.id, {}, p.name) : el('span', {}, O.who), el('span', { class: 'dimmed' }, `${T.postsN(number(p.posts))}　${when(p.last)}`), p.blocked && p.why ? el('span', { class: 'dimmed' }, O.whyBlocked(p.why)) : null, el('span', { class: 'row' }, does(p))))));
}

async function news(body) {
  const title = input('', { maxlength: 60, required: true }), text = area('', { rows: 3, maxlength: 600 }), tag = input('', { maxlength: 12 }), days = input('14', { type: 'number', min: 0, max: 365, required: true }), go = el('button', { class: 'btn main', type: 'submit' }, O.publish), r = await api('/admin/news');
  const send = async () => { await api('/admin/news', { body: { title: title.value, text: text.value, tag: tag.value, ends: +days.value ? Date.now() + days.value * 864e5 : 0 } }); state.site = await api('/site'); again(); };
  body.append(el('form', { class: 'make narrow', on: { submit: e => { e.preventDefault(); busy(go, send); } } }, field(O.headline, title, O.headlineP), field(O.text, text), field(O.tag, tag, O.tagP), field(O.days, days, O.daysP), buttons(go)),
    el('ul', { class: 'plainlist' }, r.news.map(n => el('li', {}, el('b', {}, n.title), n.tag ? el('span', {}, '#' + n.tag) : null, el('span', { class: 'dimmed' }, n.ends ? O.until(day(n.ends)) : O.ever), press(() => sure(O.drop, n.title, O.drop, async () => { await api('/admin/news/' + n.id, { method: 'DELETE', body: {} }); state.site = await api('/site'); again(); }), { class: 'quiet' }, O.drop)))));
}

async function settings(body) {
  const s = await api('/admin/settings'), { snaps } = await api('/admin/snaps'), pick = k => el('select', {}, Object.entries(O.opt[k]).map(([v, w]) => el('option', { value: v, selected: s[k] === v }, w)));
  const I = { posting: pick('posting'), guard: pick('guard'), release: input(s.release, { type: 'number', min: 0, max: 720, required: true }), comments: pick('comments'), cars: pick('cars'), banner: input(s.banner, { maxlength: 300 }), contact: area(s.contact, { rows: 3, maxlength: 600 }), words: area(s.words, { rows: 4, maxlength: 4000 }), room: input(s.room, { type: 'number', min: 10, max: 99999, required: true }) }, go = el('button', { class: 'btn main', type: 'submit' }, O.change);
  // Only what was changed here is sent: this page may have stood open since before somebody closed the comments on their phone. A value that is refused is named, and the page goes to it
  const save = async () => { try { await api('/admin/settings', { method: 'PUT', body: Object.fromEntries(Object.entries(I).filter(([k, i]) => i.value !== String(s[k])).map(([k, i]) => [k, i.value])) }); } catch (e) { const k = e.more?.field; if (e.code !== 'field' || !I[k]) throw e; I[k].focus(); return say(O.refused(O.set[k]), 8000); } state.site = await api('/site'); say(O.done); again(); };
  const does = (word, run) => press(e => busy(e.currentTarget, run), { class: 'btn small' }, word);
  const backupKey = async () => { const r = await api('/me/keys', { body: { kind: 'backup' } }), line = `KEY=${r.key} node tools/backup.mjs ${location.origin}`; dialog(T.acc.kinds.backup, el('p', {}, O.backupKeyP), el('p', { class: 'speak' }, line), buttons(press(() => copy(line), { class: 'btn main' }, T.copy))); };
  body.append(el('form', { class: 'make narrow', on: { submit: e => { e.preventDefault(); busy(go, save); } } }, Object.keys(I).map(k => field(O.set[k], I[k], O.setP[k])), buttons(go)), el('h2', { class: 'sec' }, O.care), s.admin_key && location.protocol === 'https:' ? el('p', { class: 'hint' }, O.stillOpen) : '',
    buttons(does(O.recount, async () => { await api('/admin/recount', { body: {} }); say(O.recounted); }), does(O.tidy, async () => { const r = await api('/admin/tidy', { body: {} }); say(O.tidied(number(r.listed))); }), does(O.save, backup), does(O.copy, async () => { let r; do r = await api('/admin/snaps', { body: {} }); while (!r.done); say(O.copied(number(r.counts?.posts), number(r.counts?.votes))); again(); }), does(O.backupKey, backupKey)),
    el('h2', { class: 'sec' }, O.copies), el('p', { class: 'dimmed' }, O.copiesP), el('ul', { class: 'plainlist' }, snaps.slice(0, 20).map(s => el('li', {}, el('time', {}, date(s.at)), el('span', {}, s.done ? O.copyOf(number(s.counts.posts), number(s.counts.votes), number(s.counts.comments), number(s.counts.people)) : O.copying)))));
}

async function stats(body) {
  const s = await api('/admin/stats'), days = Array.from({ length: 30 }, (_, i) => s.today - 29 + i), day = d => new Date(d * 864e5).toLocaleDateString(state.lang === 'ja' ? 'ja-JP' : 'en-GB', { month: 'numeric', day: 'numeric', timeZone: 'UTC' });
  const bar = (word, m) => { const v = days.map(d => m[d] || 0), top = Math.max(1, ...v); return el('div', { class: 'spark' }, el('b', {}, O.in30(word, number(v.reduce((a, x) => a + x, 0)))), el('div', { class: 'bars', role: 'img', 'aria-label': `${word}: ${v.join(', ')}` }, v.map((x, i) => el('i', { style: `height:${Math.max(2, x / top * 60)}px`, title: `${day(days[i])}: ${x}` })))); };
  body.append(el('p', {}, O.sum(Object.fromEntries(Object.entries(s.total).map(([k, n]) => [k, number(n)])))), el('p', { class: 'dimmed' }, O.store((s.bytes / 1e6).toFixed(1), number(s.room / 1e6))), ...Object.entries(O.bars).map(([k, w]) => bar(w, s[k])));
}

async function diary(body) {
  const { diary } = await api('/admin/diary'), what = d => d.what.startsWith('setting.') ? `${O.did.setting}: ${O.set[d.what.slice(8)] || d.what.slice(8)}` : O.did[d.what] || d.what, to = d => d.now ? link(d.url, {}, d.now) : d.target ? el('span', { class: 'dimmed' }, d.target) : null,
    how = d => !/^\d+$/.test(d.note) ? d.note : /^(seen|person\.(toss|back|erase))$/.test(d.what) ? O.many(+d.note) : /^version\./.test(d.what) ? O.nth(+d.note) : d.note;
  body.append(el('p', { class: 'dimmed' }, O.diaryP), el('ul', { class: 'plainlist' }, diary.map(d => el('li', {}, el('time', {}, date(d.at)), el('b', {}, what(d)), to(d), d.note ? el('span', { class: 'dimmed' }, how(d)) : null, el('span', { class: 'dimmed' }, d.name || d.who)))));
}

export async function admin(q) {
  if (!state.me) await refreshMe();
  if (state.me?.role !== 'admin') { const k = input('', { type: 'password', autocomplete: 'off', required: true }), go = el('button', { class: 'btn main', type: 'submit' }, T.mine.enter); return { title: O.h, nodes: [el('form', { class: 'make narrow', on: { submit: e => { e.preventDefault(); busy(go, async () => { await api('/admin/login', { body: { key: k.value } }); await refreshMe(); named(again); }); } } }, el('h1', {}, O.h), field(O.key, k, O.keyP), buttons(go))] }; }
  const tab = q.get('tab') || 'queue', body = el('div', { class: 'mine' }), show = { queue, people, news, settings, stats, diary }[tab] || queue;
  return { title: O.h, nodes: [el('h1', {}, O.h), el('div', { class: 'bar' }, tabs(O.h, Object.entries(O.tabs).map(([k, w]) => ['/admin?tab=' + k, w, k]), tab)), body], after: () => show(body, q) };
}
async function backup() { const all = { at: new Date().toISOString() }; for (const t of (await api('/admin/export')).tables) { all[t] = []; for (let from = 0; from !== null;) { const r = await api(`/admin/export?table=${t}&from=${from}`); all[t].push(...r.rows); from = r.next; } } const a = el('a', { href: URL.createObjectURL(new Blob([JSON.stringify(all)], { type: 'application/json' })), download: `gallery-${all.at.slice(0, 10)}.json` }); document.body.append(a); a.click(); a.remove(); }
