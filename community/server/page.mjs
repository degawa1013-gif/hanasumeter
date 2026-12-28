// SPDX-License-Identifier: MIT
// The HTML that leaves the server: the empty shell of the site, dressed with a title, a picture for messengers and, for whoever has no JavaScript
// (search engines, assistants, old browsers), the plain content.
export const esc = s => String(s ?? '').replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);
// what the shell says before any JavaScript has run
const SHELL = [['<html lang="ja">', '<html lang="en">'], ['<title>みんなの画面</title>', '<title>Our Screens</title>'], ['>本文へ</a>', '>Skip to content</a>'], ['>みんなの画面</span>', '>Our Screens</span>'], ['aria-label="メニュー"', 'aria-label="Menu"']];
export const dress = (html, { title, text, image, wide, url, main, index = true, feed, lang = 'ja' } = {}) => {
  const en = lang !== 'ja'; if (en) for (const [ja, words] of SHELL) html = html.replace(ja, words);
  const tags = [text && `<meta name="description" content="${esc(text)}">`, title && `<meta property="og:title" content="${esc(title)}">`, text && `<meta property="og:description" content="${esc(text)}">`, image && `<meta property="og:image" content="${esc(image)}">`, url && `<meta property="og:url" content="${esc(url)}"><link rel="canonical" href="${esc(url)}">`, '<meta property="og:type" content="website"><meta property="og:site_name" content="' + (en ? 'Our Screens' : 'みんなの画面') + '">', `<meta name="twitter:card" content="${wide ? 'summary_large_image' : 'summary'}">`, !index && '<meta name="robots" content="noindex">', feed && `<link rel="alternate" type="application/atom+xml" title="${en ? 'New' : '新着'}" href="${esc(feed)}">`].filter(Boolean).join('\n');
  let h = html.replace('<!--share-->', () => tags); if (title) h = h.replace(/<title>[^<]*<\/title>/, () => `<title>${esc(title)}</title>`); if (main) h = h.replace(/<main([^>]*)><\/main>/, (_, a) => `<main${a} data-plain>${main}</main>`); return h;
};

// Markdown as far as our own pages need it: headings, paragraphs, lists, > sentences to say, **bold**, `code`, [links](/to), tables
const inline = s => esc(s).replace(/`([^`]+)`/g, '<code>$1</code>').replace(/\*\*([^*]+)\*\*/g, '<b>$1</b>').replace(/\[([^\]]+)\]\((\/[^\s)]*|https:\/\/[^\s)]+|#[\w-]+)\)/g, '<a href="$2">$1</a>');
export const markdown = md => {
  const out = []; let l = null, p = []; const end = () => { if (p.length) out.push(`<p>${p.map(inline).join(' ')}</p>`); p = []; if (l) out.push(`</${l}>`); l = null; };
  const rows = md.replace(/\r/g, '').split('\n');
  for (let i = 0; i < rows.length; i++) {
    const r = rows[i], h = /^(#{1,3})\s+(.+)$/.exec(r), said = /^>\s?(.+)$/.exec(r), li = /^(?:([-*])|\d+\.)\s+(.+)$/.exec(r);
    if (h) { end(); out.push(`<h${h[1].length}>${inline(h[2])}</h${h[1].length}>`); } else if (said) { end(); out.push(`<p class="speak">${inline(said[1])}</p>`); } else if (li) { const k = li[1] ? 'ul' : 'ol'; if (p.length || l !== k) { end(); out.push(`<${l = k}>`); } let t = li[2]; while (/^\s{2,}\S/.test(rows[i + 1] || '')) t += ' ' + rows[++i].trim(); out.push(`<li>${inline(t)}</li>`); }
    else if (/^```/.test(r)) { end(); const c = []; while (++i < rows.length && !/^```/.test(rows[i])) c.push(rows[i]); out.push(`<pre>${esc(c.join('\n'))}</pre>`); }
    else if (/^\|.*\|\s*$/.test(r)) { end(); const t = []; while (/^\|.*\|\s*$/.test(rows[i] || '')) t.push(rows[i++]); i--; const cells = x => x.trim().slice(1, -1).split('|').map(s => inline(s.trim())); out.push(`<div class="scroll"><table><thead><tr>${cells(t[0]).map(x => `<th>${x}</th>`).join('')}</tr></thead><tbody>${t.slice(2).map(x => `<tr>${cells(x).map(y => `<td>${y}</td>`).join('')}</tr>`).join('')}</tbody></table></div>`); }
    else if (!r.trim()) end(); else { if (l) end(); p.push(r.trim()); }
  }
  end(); return out.join('\n');
};

// The site loads nothing from elsewhere. The player (strangers' programs) stays without an origin even when somebody opens its address directly.
export const headers = path => path.startsWith('/play') ? { 'content-security-policy': "sandbox allow-scripts; frame-ancestors 'self'", 'x-content-type-options': 'nosniff', 'referrer-policy': 'no-referrer', 'permissions-policy': 'camera=(), microphone=(), geolocation=(), usb=()', 'cache-control': 'public, max-age=300' } : {
  'content-security-policy': "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; connect-src 'self'; frame-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'; object-src 'none'",
  'x-content-type-options': 'nosniff', vary: 'accept-language, x-lang', 'x-frame-options': 'DENY', 'referrer-policy': 'strict-origin-when-cross-origin', 'cross-origin-opener-policy': 'same-origin', 'permissions-policy': 'camera=(), microphone=(), geolocation=(), usb=(), payment=()' };
