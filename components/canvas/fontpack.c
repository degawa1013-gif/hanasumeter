/* fontpack.c - see fontpack.h. Own work, MIT-0. */
#include "fontpack.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ opening */
static uint32_t crc(const uint8_t *p, size_t n)
{
    uint32_t c = ~0u;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & -(c & 1)); }
    return ~c;
}
static int by_id(const fp_pack *p, const char *id)
{
    for (int i = 0; i < p->faces; i++) if (!strncmp(p->face[i].id, id, 16)) return i;
    return -1;
}
bool fp_open(fp_pack *p, const void *data, size_t len, bool check_crc)
{
    memset(p, 0, sizeof *p);
    const fp_head *h = data;
    if (len < sizeof *h || memcmp(h->magic, "LFP1", 4) || h->version != 1 || h->size > len || h->faces > FP_MAX_FACES) return false;
    if (h->face_off + h->faces * sizeof(fp_face_rec) > h->size || h->alias_off + h->aliases * sizeof(fp_alias) > h->size) return false;
    if (check_crc && crc((const uint8_t *)data + sizeof *h, h->size - sizeof *h) != h->crc32) return false;
    p->data = data; p->head = h; p->faces = h->faces; p->aliases = h->aliases;
    p->face = (const fp_face_rec *)(p->data + h->face_off);
    p->alias = (const fp_alias *)(p->data + h->alias_off);
    p->pool = (const char *)(p->alias + h->aliases);
    for (int i = 0; i < p->faces; i++) {
        const fp_face_rec *f = &p->face[i];
        if (f->off + f->len > h->size) return false;
#ifndef FP_NO_TTF
        if (f->format == 0 && !stbtt_InitFont(&p->tt[i], p->data + f->off, 0)) return false;
#else
        if (f->format == 0) return false;
#endif
    }
    p->jp_main = by_id(p, "jp-gothic"); p->symbols = by_id(p, "symbols"); p->emoji = by_id(p, "emoji"); p->icons = by_id(p, "icons");
    p->ui = by_id(p, "ui"); p->mono = by_id(p, "mono"); p->seg7 = by_id(p, "seg7"); p->serif = by_id(p, "book");
    p->jp_serif = by_id(p, "jp-mincho"); p->jp_round = by_id(p, "jp-maru"); p->hand = by_id(p, "hand"); p->pixel = by_id(p, "arcade"); p->cond = by_id(p, "cond");
    return p->jp_main >= 0;
}

/* ------------------------------------------------------------------ family names */
static int norm(const char *s, size_t n, char *o, int cap) /* same rule as build_fonts.py norm() */
{
    while (n && strchr(" \t\r\n\"'", *s)) s++, n--;
    while (n && strchr(" \t\r\n\"'", s[n - 1])) n--;
    int k = 0;
    for (size_t i = 0; i < n && k < cap - 1; i++) {
        unsigned char c = s[i];
        if (c == ' ' || c == '-' || c == '_' || c == '.' || c == '\\') continue;
        if (c == 0xE3 && i + 2 < n && (unsigned char)s[i + 1] == 0x80 && (unsigned char)s[i + 2] == 0x80) { i += 2; continue; }
        o[k++] = c >= 'A' && c <= 'Z' ? c + 32 : c;
    }
    o[k] = 0; return k;
}
static int find(const fp_pack *p, const char *key, int *weight)
{
    int lo = 0, hi = p->aliases - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2, c = strcmp(key, p->pool + p->alias[m].name);
        if (!c) { if (weight && p->alias[m].weight) *weight = p->alias[m].weight * 100; return p->alias[m].face; }
        if (c < 0) hi = m - 1; else lo = m + 1;
    }
    return -1;
}
static int family(const fp_pack *p, char *k, int n, int *weight)
{
    static const struct { const char *w; short v; } suf[] = { /* "Orbitron-Bold", "HelveticaNeue-Light", "Inter Variable" */
        {"extralight", 200}, {"ultralight", 200}, {"semibold", 600}, {"demibold", 600}, {"extrabold", 800}, {"ultrabold", 800}, {"light", 300}, {"thin", 100}, {"medium", 500},
        {"bold", 700}, {"heavy", 900}, {"black", 900}, {"regular", 0}, {"normal", 0}, {"book", 0}, {"italic", 0}, {"oblique", 0}, {"variable", 0}, {"webfont", 0}, {"subset", 0},
        {"vf", 0}, {"mt", 0}, {"ps", 0}, {"std", 0}, {"pro", 0}, {"text", 0}, {"display", 0}, {"w3", 0}, {"w4", 0}, {"w6", 700}, {"w8", 900}, {"regular400", 0} };
    int f = find(p, k, weight);
    for (int again = 1; f < 0 && again;) {
        again = 0;
        for (size_t i = 0; i < sizeof suf / sizeof *suf; i++) {
            int l = strlen(suf[i].w);
            if (n - l >= 3 && !strcmp(k + n - l, suf[i].w)) {
                k[n -= l] = 0; if (suf[i].v && weight) *weight = suf[i].v;
                f = find(p, k, weight); again = 1; break;
            }
        }
    }
    if (f < 0) for (int i = 0, best = 4; i < p->aliases; i++) { /* "Futura PT", "Anton SC": the longest known name it starts with */
        const char *a = p->pool + p->alias[i].name; int l = strlen(a);
        if (l > best && l < n && !strncmp(k, a, l)) { best = l; f = p->alias[i].face; if (weight && p->alias[i].weight) *weight = p->alias[i].weight * 100; }
    }
    return f;
}
int fp_family(const fp_pack *p, const char *name, size_t len, int *weight)
{
    char k[80]; int n = norm(name, len, k, sizeof k);
    return n ? family(p, k, n, weight) : -1;
}
static int guess(const fp_pack *p, const char *k) /* -1 = no hint in the name */
{
    static const struct { const char *w, *id; } hint[] = { /* first hit wins */
        {"emoji", "emoji"}, {"icons", "icons"}, {"iconfont", "icons"}, {"awesome", "icons"}, {"glyphicon", "icons"}, {"symbol", "symbols"}, {"14seg", "seg14"}, {"16seg", "seg14"}, {"dseg14", "seg14"}, {"segment", "seg7"}, {"7seg", "seg7"}, {"dseg", "seg7"}, {"lcd", "seg7"}, {"digital", "seg7"},
        {"calculator", "seg7"}, {"pixelm", "jp-pixel12"}, {"dotgothic", "jp-pixel16"}, {"ドット", "jp-pixel16"}, {"明朝", "jp-mincho"}, {"mincho", "jp-mincho"}, {"serifjp", "jp-mincho"}, {"serifcjk", "jp-mincho"}, {"丸", "jp-maru"}, {"maru", "jp-maru"},
        {"手書", "jp-hand"}, {"行書", "jp-hand"}, {"筆", "jp-hand"}, {"ポップ", "jp-maru"}, {"ペン", "jp-hand"}, {"教科書", "jp-gothic"}, {"ゴシック", "jp-gothic"}, {"gothicpro", "jp-gothic"}, {"kaku", "jp-gothic"}, {"角ゴ", "jp-gothic"}, {"sansjp", "jp-gothic"}, {"sanscjk", "jp-gothic"}, {"typewriter", "typewriter"},
        {"terminal", "terminal"}, {"vt220", "terminal"}, {"vt100", "terminal"}, {"msdos", "terminal"}, {"pixel", "arcade"}, {"8bit", "arcade"}, {"16bit", "arcade"}, {"arcade", "arcade"}, {"gameboy", "arcade"}, {"mono", "mono"}, {"code", "mono"}, {"console", "mono"}, {"courier", "mono"}, {"fixed", "mono"},
        {"condensed", "cond"}, {"narrow", "cond"}, {"compressed", "cond"}, {"stencil", "stencil"}, {"military", "stencil"}, {"marker", "marker"}, {"brush", "script"}, {"script", "script"}, {"calligra", "script"}, {"hand", "hand"}, {"pencil", "hand"}, {"note", "hand"},
        {"comic", "comic"}, {"bubble", "bubble"}, {"cute", "bubble"}, {"kawaii", "bubble"}, {"candy", "bubble"}, {"balloon", "bubble"}, {"round", "soft"}, {"neon", "neon"}, {"cyber", "cyber"}, {"glitch", "cyber"}, {"tech", "techno"}, {"space", "techno"},
        {"future", "techno"}, {"futuris", "techno"}, {"scifi", "techno"}, {"star", "techno"}, {"tron", "techno"}, {"robot", "techno"}, {"racing", "racing"}, {"race", "racing"}, {"turbo", "racing"}, {"sport", "racing"}, {"hud", "hud"}, {"gauge", "cockpit"},
        {"avion", "cockpit"}, {"aero", "cockpit"}, {"poster", "heavy"}, {"roman", "roman"}, {"greek", "roman"}, {"bodoni", "elegant"}, {"didone", "elegant"}, {"elegan", "elegant"}, {"luxur", "elegant"},
        {"garamond", "book"}, {"caslon", "book"}, {"baskerville", "book"}, {"antiqua", "book"}, {"slab", "book"}, {"times", "book"}, {"sans", "ui"}, {"grotes", "ui"}, {"serif", "book"}, {"gothic", "ui"} };
    for (size_t i = 0; i < sizeof hint / sizeof *hint; i++) if (strstr(k, hint[i].w)) return by_id(p, hint[i].id);
    return -1;
}
int fp_family_guess(const fp_pack *p, const char *name, size_t len)
{
    char k[80]; int n = norm(name, len, k, sizeof k), w = 0, f = n ? family(p, k, n, &w) : -1;
    if (f < 0) { norm(name, len, k, sizeof k); f = guess(p, k); }
    return f < 0 ? p->ui : f;
}

/* ------------------------------------------------------------------ CSS font shorthand */
static bool eq(const char *s, int n, const char *w)
{
    for (int i = 0; i < n; i++) if ((s[i] | 32) != w[i] && s[i] != w[i]) return false;
    return !w[n];
}
static void chain_add(fp_font *f, int face)
{
    if (face < 0 || f->n >= FP_CHAIN) return;
    for (int i = 0; i < f->n; i++) if (f->chain[i] == face) return;
    f->chain[f->n++] = (uint8_t)face;
}
bool fp_css_font(const fp_pack *p, const char *css, fp_font *out)
{
    static const struct { const char *w; float v; } unit[] = {{"px", 1}, {"pt", 4.f / 3}, {"rem", 16}, {"em", 16}, {"%", .16f}, {"vw", 3.2f}, {"vh", 2.4f}, {"vmin", 2.4f}, {"vmax", 3.2f}, {"pc", 16}, {"in", 96}, {"cm", 37.795f}, {"mm", 3.7795f}, {"q", .9449f}, {"ex", 8}, {"ch", 8}},
        named[] = {{"xx-small", 9}, {"x-small", 10}, {"small", 13}, {"medium", 16}, {"large", 18}, {"x-large", 24}, {"xx-large", 32}, {"xxx-large", 48}, {"larger", 19.2f}, {"smaller", 13.3f}},
        wide[] = {{"ultra-condensed", .5f}, {"extra-condensed", .625f}, {"condensed", .75f}, {"semi-condensed", .875f}, {"semi-expanded", 1.125f}, {"expanded", 1.25f}, {"extra-expanded", 1.5f}, {"ultra-expanded", 2}};
    static const char *const sys[] = {"caption", "icon", "menu", "message-box", "small-caption", "status-bar"};
    static const char *const generic[] = {"sansserif", "serif", "monospace", "cursive", "fantasy", "systemui", "uisansserif", "uiserif", "uimonospace", "uirounded", "applesystem", "blinkmacsystemfont", "emoji", "math"};
    fp_font f = {.weight = 400, .stretch = 1}; const char *s = css; int fam_w = 0; bool got = false;
    while (!got) {
        while (*s == ' ' || *s == '\t' || *s == '\n') s++;
        if (!*s) return false;
        const char *t = s; while (*s && !strchr(" \t\n/,", *s)) s++;
        int n = s - t;
        if ((*t >= '0' && *t <= '9') || *t == '.' || *t == '+') {
            char *e; float v = strtof(t, &e); int u = s - e;
            if (!u) { if (v < 1 || v > 1000) return false; f.weight = (uint16_t)v; continue; }   /* "700" */
            for (size_t i = 0; i < sizeof unit / sizeof *unit; i++) if (eq(e, u, unit[i].w)) { f.px = v * unit[i].v; got = true; }
            if (!got && !(u == 3 && eq(e, 3, "deg"))) return false;                             /* "oblique 10deg" is fine */
            continue;
        }
        bool hit = eq(t, n, "normal");
        if (eq(t, n, "italic") || eq(t, n, "oblique")) f.italic = hit = true;
        if (eq(t, n, "small-caps")) f.small_caps = hit = true;
        if (eq(t, n, "bold") || eq(t, n, "bolder")) f.weight = 700, hit = true;
        if (eq(t, n, "lighter")) f.weight = 200, hit = true;
        for (size_t i = 0; i < sizeof wide / sizeof *wide; i++) if (eq(t, n, wide[i].w)) f.stretch = wide[i].v, hit = true;
        for (size_t i = 0; i < sizeof named / sizeof *named; i++) if (eq(t, n, named[i].w)) f.px = named[i].v, got = hit = true;
        for (size_t i = 0; i < sizeof sys / sizeof *sys; i++) if (eq(t, n, sys[i])) { f.px = 13; chain_add(&f, p->ui); f.families = 1; chain_add(&f, p->jp_main); chain_add(&f, p->symbols); chain_add(&f, p->mono); chain_add(&f, p->emoji); *out = f; return true; }
        if (!hit) return false;
    }
    if (!(f.px > 0)) return false;
    if (f.px > 1000) f.px = 1000;
    while (*s == ' ') s++;
    if (*s == '/') { s++; while (*s == ' ') s++; while (*s && *s != ' ') s++; }  /* line height: canvas ignores it */
    int gen[4], ng = 0; bool first = true;
    while (*s) {
        while (*s == ' ' || *s == ',' || *s == '\t' || *s == '\n') s++;
        if (!*s) break;
        const char *t = s; char q = *s == '"' || *s == '\'' ? *s++ : 0;
        while (*s && (q ? *s != q : *s != ',')) s++;
        if (q && *s) s++;
        char k[80]; int n = norm(t, s - t, k, sizeof k), w = 0; if (!n) continue;
        bool g = false; if (!q) for (size_t i = 0; i < sizeof generic / sizeof *generic; i++) if (!strcmp(k, generic[i])) g = true;
        int face = family(p, k, n, &w);
        if (face < 0 && first) { norm(t, s - t, k, sizeof k); face = guess(p, k); }              /* an unknown first choice: keep its intent */
        if (face < 0) { first = false; continue; }
        if (g) { if (ng < 4) gen[ng++] = face; } else if (f.n < 4) { if (!f.n) fam_w = w; chain_add(&f, face); }
        first = false;
    }
    f.families = f.n;
    if (!f.n) { chain_add(&f, ng ? gen[0] : p->jp_main); f.families = 1; }
    chain_add(&f, p->face[f.chain[0]].jp);          /* Japanese in the style of the first family, before the generic fallback */
    for (int i = 0; i < ng; i++) chain_add(&f, gen[i]);
    chain_add(&f, p->jp_main); chain_add(&f, p->ui); chain_add(&f, p->symbols); chain_add(&f, p->mono); chain_add(&f, p->emoji);   /* ui: Vietnamese and other Latin, Russian; mono: box drawing */
    if (fam_w && f.weight == 400) f.weight = (uint16_t)fam_w;                                  /* "Arial Black", "Orbitron-Bold" */
    if (f.weight >= 600 && p->face[f.chain[0]].bold != 255) f.chain[0] = p->face[f.chain[0]].bold;
    *out = f; return true;
}

/* ------------------------------------------------------------------ characters */
uint32_t fp_utf8(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s; uint32_t c = *p; int n;
    if (!c) return 0;
    if (c < 0x80) { *s += 1; return c; }
    n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0; c &= 0x3F >> n;
    if (!n) { *s += 1; return 0xFFFD; }
    for (int i = 1; i <= n; i++) { if ((p[i] & 0xC0) != 0x80) { *s += i; return 0xFFFD; } c = c << 6 | (p[i] & 0x3F); }
    *s += n + 1; return c;
}
static uint16_t u16(const uint8_t *p) { return p[0] | p[1] << 8; }
typedef struct { int count, w, h, base, em, stride, half_adv, half; const uint8_t *codes, *bits; } cells;
static cells cell_head(const uint8_t *d)
{
    cells c = {u16(d), d[2], d[3], d[4], d[5], d[6], d[7], u16(d + 8), d + 12, 0}; c.bits = c.codes + 2 * c.count; return c;
}
static int cell_find(const uint8_t *d, uint32_t cp)
{
    cells c = cell_head(d); if (cp > 0xFFFF) return 0;
    for (int part = 0; part < 2; part++) {
        int lo = part ? c.half : 0, hi = (part ? c.count : c.half) - 1;
        while (lo <= hi) { int m = (lo + hi) / 2; uint32_t v = u16(c.codes + 2 * m); if (v == cp) return m + 1; if (cp < v) hi = m - 1; else lo = m + 1; }
    }
    return 0;
}
/* packed outlines: u16 codes, u16 kerning pairs, u32 start of the glyph data, u8 "F000..FFFF means 1F000..1FFFF"; then the tables */
static int packed_find(const uint8_t *d, uint32_t cp)
{
    int lo = 0, hi = u16(d) - 1;
    if (d[8] && cp >= 0xF000) { if (cp < 0x1F000 || cp > 0x1FFFF) return 0; cp &= 0xFFFF; }
    if (cp > 0xFFFF) return 0;
    while (lo <= hi) { int m = (lo + hi) / 2; uint32_t v = u16(d + 12 + 2 * m); if (v == cp) return m + 1; if (cp < v) hi = m - 1; else lo = m + 1; }
    return 0;
}
static const uint8_t *packed_glyph(const uint8_t *d, int glyph)
{
    const uint8_t *g = d + (u16(d + 4) | (uint32_t)u16(d + 6) << 16); int n = u16(d);
    if (glyph > 0 && glyph <= n) { const uint8_t *o = d + 12 + 2 * n + 3 * (glyph - 1); g += o[0] | o[1] << 8 | (uint32_t)o[2] << 16; }
    return g;
}
static int glyph_of(const fp_pack *p, int face, uint32_t cp)
{
    const fp_face_rec *r = &p->face[face]; const uint8_t *d = p->data + r->off;
    if (r->format == 1) return cell_find(d, cp);
#ifndef FP_NO_TTF
    if (r->format == 0) return stbtt_FindGlyphIndex(&p->tt[face], cp);
#endif
    return packed_find(d, cp);
}
float fp_kern(const fp_pack *p, const fp_font *f, fp_glyph a, uint32_t ca, fp_glyph b, uint32_t cb)
{
    if (a.face < 0 || a.face != b.face || !a.glyph || !b.glyph || ca > 127 || cb > 127) return 0;
    const fp_face_rec *r = &p->face[a.face]; int v = 0;
#ifndef FP_NO_TTF
    if (r->format == 0) v = stbtt_GetGlyphKernAdvance(&p->tt[a.face], a.glyph, b.glyph);
#endif
    if (r->format == 2) {
        const uint8_t *d = p->data + r->off, *t = d + 12 + 5 * u16(d); int lo = 0, hi = u16(d + 2) - 1; uint32_t key = ca << 8 | cb;
        while (lo <= hi) { int m = (lo + hi) / 2; const uint8_t *e = t + 3 * m; uint32_t k = e[0] << 8 | e[1]; if (k == key) { v = (int8_t)e[2]; break; } if (key < k) hi = m - 1; else lo = m + 1; }
    }
    return v * f->px * f->stretch / r->upem;
}
static float adv(const fp_pack *p, int face, int glyph, float px)
{
    const fp_face_rec *r = &p->face[face];
    if (r->format == 2) { const uint8_t *g = packed_glyph(p->data + r->off, glyph); return px * (*g ? (g[0] - 1) << 8 | g[1] : r->upem) / r->upem; }
    if (r->format) { cells c = cell_head(p->data + r->off); return px * (glyph && glyph <= c.half ? c.half_adv : c.w) / c.em; }
#ifndef FP_NO_TTF
    int a, l; stbtt_GetGlyphHMetrics(&p->tt[face], glyph, &a, &l); return px * a / r->upem;
#else
    return 0;
#endif
}
static bool emoji_first(uint32_t cp) /* Unicode Emoji_Presentation below U+1F000: browsers draw these in colour without U+FE0F */
{
    static const uint16_t r[][2] = {{0x231A, 0x231B}, {0x23E9, 0x23EC}, {0x23F0, 0x23F0}, {0x23F3, 0x23F3}, {0x25FD, 0x25FE}, {0x2614, 0x2615}, {0x2648, 0x2653}, {0x267F, 0x267F}, {0x2693, 0x2693}, {0x26A1, 0x26A1},
        {0x26AA, 0x26AB}, {0x26BD, 0x26BE}, {0x26C4, 0x26C5}, {0x26CE, 0x26CE}, {0x26D4, 0x26D4}, {0x26EA, 0x26EA}, {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD}, {0x2705, 0x2705}, {0x270A, 0x270B},
        {0x2728, 0x2728}, {0x274C, 0x274C}, {0x274E, 0x274E}, {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797}, {0x27B0, 0x27B0}, {0x27BF, 0x27BF}, {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50}, {0x2B55, 0x2B55}};
    for (size_t i = 0; i < sizeof r / sizeof *r && cp >= r[i][0]; i++) if (cp <= r[i][1]) return true;
    return false;
}
fp_glyph fp_lookup(const fp_pack *p, const fp_font *f, uint32_t cp, uint32_t next)
{
    fp_glyph g = {-1, 0, 0, 0};
    if ((cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2060 && cp <= 0x2064) || (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0xFEFF || cp == 0x20E3 ||
        (cp >= 0x1F3FB && cp <= 0x1F3FF) || (cp >= 0xE0000 && cp <= 0xE0FFF)) return g;         /* joiners, variation selectors, keycap frame, skin tones, tags */
    if (cp < 0x20 || cp == 0x2028 || cp == 0x2029) cp = ' ';                                   /* canvas draws control characters as spaces */
    if (cp >= 0x1F1E6 && cp <= 0x1F1FF) cp = 'A' + cp - 0x1F1E6;                               /* flags: show the country letters */
    if (p->emoji >= 0 && (cp >= 0x1F000 || (next == 0xFE0F && cp >= 0xA0) || (next != 0xFE0E && emoji_first(cp)))) { g.glyph = glyph_of(p, p->emoji, cp); if (g.glyph) g.face = p->emoji; }
    for (int i = 0; g.face < 0 && i < f->n; i++) { g.glyph = glyph_of(p, f->chain[i], cp); if (g.glyph) g.face = f->chain[i]; }
    if (g.face < 0 && cp >= 0xFF01 && cp <= 0xFF5E) return fp_lookup(p, f, cp - 0xFEE0, 0);    /* fullwidth ASCII the Japanese faces left out */
    if (g.face < 0) { static const uint16_t same[][2] = {{0xA0, ' '}, {0x2002, ' '}, {0x2003, 0x3000}, {0x2009, ' '}, {0x202F, ' '}, {0x2010, '-'}, {0x2011, '-'}, {0x2012, 0x2013}, {0x2015, 0x2014}, {0x2212, '-'}, {0x3BC, 0xB5}, {0xB5, 0x3BC}, {0x2126, 0x3A9}, {0x301C, 0xFF5E}, {0xFF5E, 0x301C}, {0x2016, 0x2225}, {0x2022, 0xB7}};
        for (size_t i = 0; i < sizeof same / sizeof *same; i++) if (same[i][0] == cp && same[i][1] != cp) { cp = same[i][1]; for (int k = 0; g.face < 0 && k < f->n; k++) { g.glyph = glyph_of(p, f->chain[k], cp); if (g.glyph) g.face = f->chain[k]; } break; } }
    if (g.face < 0) { g.face = p->jp_main; g.glyph = 0; }                                       /* the "tofu" box */
    g.advance = adv(p, g.face, g.glyph, f->px) * f->stretch;
    const fp_face_rec *r = &p->face[g.face];
    if (f->tabular && cp >= '0' && cp <= '9') { float w = r->digit_w * f->px / r->upem * f->stretch; if (w > g.advance) { g.shift = (w - g.advance) / 2; g.advance = w; } }
    if (f->weight != r->weight && !(r->flags & (FP_MONO | FP_SEGMENT | FP_PIXEL | FP_EMOJI | FP_ICONS)) && g.advance < .95f * f->px * f->stretch) {
        float wx, wy; fp_weight_offset(r, f->weight, f->px, cp, &wx, &wy);                          /* bolder letters need more room; full-width characters keep their cell */
        wx *= .6f * f->px / r->upem * f->stretch; g.advance += wx; g.shift += wx / 2;
    }
    return g;
}
int fp_icon(const fp_pack *p, const char *name, size_t len)
{
    if (p->icons < 0 || !p->face[p->icons].extra) return 0;
    char k[48]; size_t n = 0; if (len > 3 && !strncmp(name, "fa-", 3)) name += 3, len -= 3;     /* "fa-bolt", "ev-station", "EV Station" */
    for (; n < len && n < sizeof k - 1; n++) k[n] = name[n] == '-' || name[n] == ' ' ? '_' : name[n] >= 'A' && name[n] <= 'Z' ? name[n] + 32 : name[n];
    k[n] = 0; name = k; len = n;
    const uint8_t *d = p->data + p->face[p->icons].extra; int lo = 0, hi = u16(d) - 1; const char *pool = (const char *)d + 4 + 4 * u16(d);
    while (lo <= hi) {
        int m = (lo + hi) / 2; const char *s = pool + u16(d + 4 + 4 * m); int c = strncmp(name, s, len); if (!c && s[len]) c = -1;
        if (!c) return u16(d + 6 + 4 * m);
        if (c < 0) hi = m - 1; else lo = m + 1;
    }
    return 0;
}
uint32_t fp_tint(const fp_pack *p, uint32_t cp)
{
    if (p->emoji < 0 || !p->face[p->emoji].extra) return 0;
    const uint8_t *d = p->data + p->face[p->emoji].extra, *t = d + 4 + 4 * u16(d + 2); int lo = 0, hi = u16(d) - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2; const uint8_t *e = t + 4 * m; uint32_t v = e[0] | e[1] << 8 | (uint32_t)e[2] << 16;
        if (v == cp) { const uint8_t *c = d + 4 + 4 * e[3]; return e[3] ? (uint32_t)c[0] << 16 | c[1] << 8 | c[2] : 0; }
        if (cp < v) hi = m - 1; else lo = m + 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ outlines */
typedef struct { fp_seg *v; int n, cap; } vec;
static void put(vec *o, uint8_t op, float x, float y, float cx, float cy)
{
    if (o->n == o->cap) {
        int cap = o->cap ? o->cap * 2 : 32; fp_seg *v = realloc(o->v, (size_t)cap * sizeof *v);
        if (!v) return;                                  /* out of memory: the glyph stays incomplete */
        o->cap = cap; o->v = v;
    }
    o->v[o->n++] = (fp_seg){x, y, cx, cy, op};
}
static void trace(const cells *c, const uint8_t *b, vec *o) /* ink on the right of the walk, so contours are clockwise with y up */
{
    uint8_t seen[(32 * 33 + 7) / 8] = {0};
#define INK(X, Y) ((X) >= 0 && (X) < c->w && (Y) >= 0 && (Y) < c->h && (b[((c->h - 1 - (Y)) * c->w + (X)) >> 3] >> (7 - (((c->h - 1 - (Y)) * c->w + (X)) & 7)) & 1))
    int dn = c->h - c->base;
    for (int y = 0; y < c->h; y++) for (int x = 0; x < c->w; x++) {
        if (!INK(x, y) || INK(x - 1, y) || (seen[(y * 33 + x) >> 3] >> ((y * 33 + x) & 7) & 1)) continue;
        int px = x, py = y, d = 0, first = 1; float sx = 0, sy = 0;
        do {
            if (d == 0) seen[(py * 33 + px) >> 3] |= 1 << ((py * 33 + px) & 7);
            int nx = px + (d == 1) - (d == 3), ny = py + (d == 0) - (d == 2);
            int rx = d == 0 ? nx : d == 1 ? nx : nx - 1, ry = d == 0 ? ny : d == 1 ? ny - 1 : d == 2 ? ny - 1 : ny;
            int lx = d == 0 ? nx - 1 : d == 1 ? nx : d == 2 ? nx : nx - 1, ly = d == 0 ? ny : d == 1 ? ny : ny - 1;
            int nd = !INK(rx, ry) ? (d + 1) & 3 : INK(lx, ly) ? (d + 3) & 3 : d;
            if (nd != d) { if (first) { sx = nx; sy = ny - dn; put(o, 'M', sx, sy, 0, 0); first = 0; } else put(o, 'L', nx, ny - dn, 0, 0); }
            px = nx; py = ny; d = nd;
        } while (px != x || py != y || d != 0);
        put(o, 'L', sx, sy, 0, 0);
    }
#undef INK
}
static void unpack(const uint8_t *g, vec *o) /* points are stored like in the WOFF2 glyf transform */
{
    g += *g ? 2 : 1; int nc = *g++, x = 0, y = 0; const uint8_t *cnt = g;
    for (int i = 0; i < nc; i++) while (*g++ == 255) {}
    for (int i = 0; i < nc; i++) {
        int n = 0, k; do { k = *cnt++; n += k; } while (k == 255);
        float sx = 0, sy = 0, cx = 0, cy = 0; bool off = false;
        for (int j = 0; j < n; j++) {
            int f = *g & 127, on = !(*g++ & 128), dx = 0, dy = 0;
            if (f < 10) dy = (f & 14) << 7 | *g++; else if (f < 20) dx = ((f - 10) & 14) << 7 | *g++;
            else if (f < 84) { int b = f - 20; dx = 1 + (b & 0x30) + (*g >> 4); dy = 1 + ((b & 0x0C) << 2) + (*g++ & 15); }
            else if (f < 120) { int b = f - 84; dx = 1 + (b / 12 << 8) + g[0]; dy = 1 + (b % 12 >> 2 << 8) + g[1]; g += 2; }
            else if (f < 124) { dx = g[0] << 4 | g[1] >> 4; dy = (g[1] & 15) << 8 | g[2]; g += 3; }
            else { dx = g[0] << 8 | g[1]; dy = g[2] << 8 | g[3]; g += 4; }
            int s = f < 10 ? (f & 1) << 1 | 1 : f < 20 ? f | 2 : f;       /* low bits = signs: x in bit 0, y in bit 1 */
            if (!(s & 1)) dx = -dx;
            if (!(s & 2)) dy = -dy;
            x += dx; y += dy;
            if (!j) { sx = x; sy = y; put(o, 'M', sx, sy, 0, 0); continue; }   /* the builder starts every contour on the curve */
            if (on) { if (off) put(o, 'Q', x, y, cx, cy); else put(o, 'L', x, y, 0, 0); off = false; }
            else { if (off) put(o, 'Q', (cx + x) / 2, (cy + y) / 2, cx, cy); cx = x; cy = y; off = true; }
        }
        if (off) put(o, 'Q', sx, sy, cx, cy); else put(o, 'L', sx, sy, 0, 0);
    }
}
int fp_outline(const fp_pack *p, int face, int glyph, fp_seg **out)
{
    const fp_face_rec *r = &p->face[face]; vec o = {0};
    if (r->format == 2) unpack(packed_glyph(p->data + r->off, glyph), &o);
    else if (r->format) {
        cells c = cell_head(p->data + r->off);
        if (glyph > 0 && glyph <= c.count) trace(&c, c.bits + (glyph - 1) * c.stride, &o);
    }
#ifndef FP_NO_TTF
    else {
        stbtt_vertex *v; int n = stbtt_GetGlyphShape(&p->tt[face], glyph, &v);
        for (int i = 0; i < n; i++) put(&o, v[i].type == STBTT_vmove ? 'M' : v[i].type == STBTT_vline ? 'L' : 'Q', v[i].x, v[i].y, v[i].cx, v[i].cy);
        if (n > 0) stbtt_FreeShape(&p->tt[face], v);
    }
#endif
    *out = o.v; return o.n;
}

/* ------------------------------------------------------------------ synthetic weight */
void fp_weight_offset(const fp_face_rec *r, int css, float px, uint32_t cp, float *wx, float *wy)
{
    *wx = *wy = 0;
    if (r->grid) { if (css >= 600 && (r->format == 1 || r->emb_x)) *wx = (float)r->upem / r->grid; return; }   /* pixel type: one more dot to the side */
    float d = (css - r->weight) * .01f * r->emb_x * 1e-4f * r->upem;
    if (d < 0) {                                             /* thinning: leave 45 % of the stem and 0.9 px on the screen */
        float keep = .45f * r->stem, vis = .9f * r->upem / px; if (vis > keep) keep = vis;
        float lim = r->stem - keep; if (lim < 0) lim = 0;
        if (-d > lim) d = -lim;
    }
    int share = r->emb_y; if ((r->flags & FP_JP) && !(cp >= 0x3400 && cp < 0xFB00)) share = share < 20 ? 40 : 60;  /* kana, digits: horizontals grow too */
    *wx = d; *wy = d * share * .01f;
}
typedef struct { float x0, y0, cx, cy, x1, y1; signed char sx, sy; uint8_t q; } piece;
static int sgn(float v) { return v > 1e-4f ? 1 : v < -1e-4f ? -1 : 0; }
static void contour(const piece *P, int n, float hx, float hy, vec *o)
{
    static const signed char ring[4][2] = {{-1, -1}, {-1, 1}, {1, 1}, {1, -1}};   /* corners of the box, clockwise */
    float ex = 0, ey = 0, fx = 0, fy = 0;
    for (int i = 0; i <= n; i++) {
        const piece *c = &P[i % n], *b = &P[(i + n - 1) % n]; float ox = c->sx * hx, oy = c->sy * hy, qx = c->x0 + ox, qy = c->y0 + oy;
        if (i == 0) { put(o, 'M', qx, qy, 0, 0); fx = qx; fy = qy; }
        else if (b->sx != c->sx || b->sy != c->sy) {
            if (b->sx != c->sx && b->sy != c->sy) {      /* the turn passes a whole side of the box: visit the corner in between */
                float t = (b->x1 - b->x0) * (c->y1 - c->y0) - (b->y1 - b->y0) * (c->x1 - c->x0); int k = 0;
                while (ring[k][0] != b->sx || ring[k][1] != b->sy) k++;
                k = (k + (t < 0 ? 1 : 3)) & 3; put(o, 'L', c->x0 + ring[k][0] * hx, c->y0 + ring[k][1] * hy, 0, 0);
            }
            put(o, 'L', qx, qy, 0, 0);
        }
        if (i == n) break;
        ex = c->x1 + ox; ey = c->y1 + oy;
        if (c->q) put(o, 'Q', ex, ey, c->cx + ox, c->cy + oy); else put(o, 'L', ex, ey, 0, 0);
    }
    if (ex != fx || ey != fy) put(o, 'L', fx, fy, 0, 0);
}
int fp_embolden(const fp_seg *in, int n, float wx, float wy, fp_seg **out)
{
    /* Minkowski sum with a wx * wy box: every monotone piece moves to the box corner on its outer side (the outline is
     * clockwise with y up, so outside is on the left) and the gaps are closed along the box. Needs non-zero filling. */
    vec o = {0}; piece *P = malloc((size_t)(n + 1) * 4 * sizeof *P); int m = 0; float x = 0, y = 0;
    *out = NULL;
    if (!P) return 0;
    for (int i = 0; i <= n; i++) {
        if (i == n || in[i].op == 'M') {
            if (m) {
                for (int k = 0; k < 2 * m; k++) { piece *c = &P[k % m]; const piece *b = &P[(k + m - 1) % m]; if (!c->sx) c->sx = b->sx; if (!c->sy) c->sy = b->sy; }
                for (int k = 0; k < m; k++) { if (!P[k].sx) P[k].sx = 1; if (!P[k].sy) P[k].sy = 1; }
                contour(P, m, wx / 2, wy / 2, &o); m = 0;
            }
            if (i == n) break;
            x = in[i].x; y = in[i].y; continue;
        }
        const fp_seg *s = &in[i]; float cx = s->cx, cy = s->cy, X = s->x, Y = s->y, t[3]; int nt = 0;
        if (s->op == 'Q') {                               /* cut where the direction changes quadrant */
            float dx = x - 2 * cx + X, dy = y - 2 * cy + Y, a = dx ? (x - cx) / dx : 0, b = dy ? (y - cy) / dy : 0;
            if (a > .001f && a < .999f) t[nt++] = a;
            if (b > .001f && b < .999f && fabsf(b - a) > .001f) t[nt++] = b;
            if (nt == 2 && t[0] > t[1]) { float z = t[0]; t[0] = t[1]; t[1] = z; }
        }
        t[nt++] = 1; float last = 0, ax = x, ay = y;
        for (int k = 0; k < nt; k++) {
            float u = (t[k] - last) / (1 - last), ex = X, ey = Y, qx = cx, qy = cy; last = t[k];
            if (s->op == 'Q' && u < 1) {
                float rx = cx + (X - cx) * u, ry = cy + (Y - cy) * u; qx = ax + (cx - ax) * u; qy = ay + (cy - ay) * u; ex = qx + (rx - qx) * u; ey = qy + (ry - qy) * u; cx = rx; cy = ry;
            }
            if (ex != ax || ey != ay) P[m++] = (piece){ax, ay, qx, qy, ex, ey, sgn(-(ey - ay)), sgn(ex - ax), s->op == 'Q'};
            ax = ex; ay = ey;
        }
        x = X; y = Y;
    }
    free(P); *out = o.v; return o.n;
}
