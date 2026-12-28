/* SPDX-License-Identifier: MIT */
#include "canvas_font.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "canvas2d_priv.h"

/* 字の束を読む部分。大きなメモリから取らせる */
#define malloc(n) c2d_malloc(n)
#define realloc(p, n) c2d_realloc(p, n)
#define free(p) c2d_free_mem(p)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#include "fontpack.c"
#pragma GCC diagnostic pop
#undef malloc
#undef realloc
#undef free

static fp_pack *s_pack;

size_t font_pack_size(const void *head, size_t len) {
    fp_head h;
    if (len < sizeof(h)) return 0;
    memcpy(&h, head, sizeof(h));
    return memcmp(h.magic, "LFP1", 4) == 0 && h.version == 1 ? h.size : 0;
}
uint32_t font_pack_crc(const void *head) { fp_head h; memcpy(&h, head, sizeof(h)); return h.crc32; }
bool font_init(const uint8_t *p, size_t len) {
    if (s_pack) return true;
    fp_pack *k = c2d_calloc(1, sizeof(*k));
    if (!k) return false;
    if (!p || !fp_open(k, p, len, false)) { c2d_free_mem(k); return false; }   /* 中身の照合（CRC）は、置く側がする */
    s_pack = k;
    return true;
}
bool font_ready(void) { return s_pack != NULL; }
const char *font_family_name(const c2d_font_t *f) { return s_pack && f->f.n ? s_pack->face[f->f.chain[0]].id : "sans-serif"; }

/* ---- 書体の指定 ---- */

static uint32_t mix(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static uint32_t hash_text(const char *t, size_t *n) {
    uint32_t h = 2166136261u;
    const char *p = t;
    for (; *p; p++) h = mix(h, (uint8_t)*p);
    *n = (size_t)(p - t);
    return h;
}

/* 同じ指定が何度も来るので、読んだ結果を覚えておく */
typedef struct { uint32_t hash; uint16_t len; bool ok, noted; c2d_font_t f; } parsed_t;
#define PARSED 64
static parsed_t *s_parsed;

static void seal(c2d_font_t *f) {      /* 指定が同じなら同じになる番号 */
    uint32_t h = mix(mix(2166136261u, f->f.weight), (uint32_t)f->f.italic | (uint32_t)f->f.small_caps << 1 | (uint32_t)f->f.tabular << 2 | (uint32_t)f->f.n << 8), w[2];
    for (int i = 0; i < f->f.n; i++) h = mix(h, f->f.chain[i]);
    memcpy(w, (float[]){f->f.px, f->f.stretch}, 8);
    f->id = mix(mix(h, w[0]), w[1]);
}
void font_adjust(c2d_font_t *f, const c2d_font_t *base, bool tabular, bool caps, float stretch) {
    *f = *base;
    f->f.tabular |= tabular;
    f->f.small_caps |= caps;
    if (stretch > 0) f->f.stretch = stretch;
    seal(f);
}
static bool parse(const char *css, c2d_font_t *out, char *note, size_t note_len) {
    fp_font f;
    char t[200];
    bool tabular = false;
    const char *p = strstr(css, "tabular-nums");     /* Canvas には無い指定だが、数字の幅をそろえたいときのために受ける */
    if (p && strlen(css) < sizeof(t)) {
        snprintf(t, sizeof(t), "%.*s%s", (int)(p - css), css, p + 12);
        css = t;
        tabular = true;
    }
    if (!fp_css_font(s_pack, css, &f)) return false;
    f.tabular = tabular;
    if (f.px > 400) f.px = 400;
    const fp_face_rec *r = &s_pack->face[f.chain[0]];
    if (r->grid) {                      /* ドットの書体は、升目の倍数でだけくっきりする。近ければ寄せる */
        float k = roundf(f.px / (float)r->grid), near = (k < 1 ? 1 : k) * (float)r->grid;
        if (fabsf(near - f.px) <= f.px * 0.15f) f.px = near;
    }
    *out = (c2d_font_t){f, 0};
    seal(out);
    /* 書体の名前を 1 つ目だけ確かめる。無いものは、近い感じのもので描いている */
    const char *q = css;
    while (*q && !(*q >= '0' && *q <= '9')) q++;
    while (*q && *q != ' ') q++;
    for (const char *z = q; *z; z++) if ((z[0] == 'p' && z[1] == 'x' && z[2] == ' ')) q = z + 3;     /* "700 24px 名前" */
    while (*q == ' ') q++;
    char quote = *q == '"' || *q == '\'' ? *q++ : 0;
    size_t n = 0;
    while (q[n] && q[n] != (quote ? quote : ',')) n++;
    int dummy = 0;
    if (n && n < 60 && fp_family(s_pack, q, n, &dummy) < 0) snprintf(note, note_len, "font: there is no \"%.*s\" here, so it is drawn with \"%s\"", (int)n, q, r->id);
    else if (r->grid && fabsf(f.px / (float)r->grid - roundf(f.px / (float)r->grid)) > 0.01f)
        snprintf(note, note_len, "font: \"%s\" is a dot font; it is sharp only at multiples of %dpx, not at %gpx", r->id, r->grid, (double)f.px);
    return true;
}
bool font_parse(const char *css, c2d_font_t *out, char *note, size_t note_len) {
    if (note && note_len) note[0] = 0;
    if (!s_pack) return false;
    size_t n;
    uint32_t h = hash_text(css, &n);
    if (!s_parsed) s_parsed = c2d_calloc(PARSED, sizeof(parsed_t));
    parsed_t *e = s_parsed ? &s_parsed[(h ^ h >> 16) % PARSED] : NULL;
    if (e && e->hash == h && e->len == (uint16_t)n && n && !(e->noted && note)) { if (e->ok) *out = e->f; return e->ok; }
    c2d_font_t f = {0};
    char local[180] = "";
    bool ok = parse(css, &f, local, sizeof(local));
    if (note && note_len) snprintf(note, note_len, "%s", local);
    if (e) *e = (parsed_t){h, (uint16_t)n, ok, local[0] != 0, f};
    if (ok) *out = f;
    return ok;
}

/* ---- 字の並び ---- */

#define KANJI (1u << 22)
#define FACE(id) ((id) >> 16 & 63)
static bool is_kanji(uint32_t cp) { return cp >= 0x3400 && cp < 0xfb00; }

/* 引いた結果を覚えておく（同じ字を何度も描くので）。box: 輪郭の範囲（1 em = 1024） */
typedef struct { uint32_t font, cp; uint32_t id, tint; float advance, shift; int16_t box[4]; bool missing, boxed; } seen_t;
#define SEEN 512
static seen_t *s_seen;

static seen_t *look_up(uint32_t cp, uint32_t next, const c2d_font_t *f, bool icon) {
    static seen_t one;
    if (!s_seen) s_seen = c2d_calloc(SEEN, sizeof(seen_t));
    uint32_t pick = next == 0xfe0f ? 1u << 30 : next == 0xfe0e ? 1u << 31 : 0, key = cp | pick | (icon ? 1u << 29 : 0);
    seen_t *e = s_seen ? &s_seen[((key ^ f->id) * 2654435761u) >> 23] : &one;
    if (s_seen && e->cp == key && e->font == f->id) return e;
    fp_glyph g;
    if (icon) g = (fp_glyph){s_pack->icons, (int)cp, adv(s_pack, s_pack->icons, (int)cp, f->f.px) * f->f.stretch, 0};
    else g = fp_lookup(s_pack, &f->f, cp, next);
    *e = (seen_t){.font = f->id, .cp = key, .advance = g.advance, .shift = g.shift};
    if (g.face < 0) { e->id = UINT32_MAX; return e; }        /* 見えない字 */
    e->id = (uint32_t)(g.glyph & 0xffff) | (uint32_t)g.face << 16 | (is_kanji(cp) ? KANJI : 0);
    e->missing = !g.glyph && cp > 0x20;
    if (g.face == s_pack->emoji && next != 0xfe0e) e->tint = fp_tint(s_pack, cp);
    return e;
}

/* アイコンの名前から絵へ。無い名前は、古い呼び名や言い換え、前後の飾りの言葉を落としたものでも探す（"wb_sunny" → sunny） */
static int icon_of(const char *w, size_t n) {
    static const char *const SAME[][2] = {{"lightning", "bolt"}, {"flash", "bolt"}, {"battery", "battery_full"}, {"battery_std", "battery_full"}, {"car", "directions_car"}, {"plug", "power"}, {"charging", "battery_charging_full"},
        {"temperature", "thermostat"}, {"snowflake", "ac_unit"}, {"snow", "snowing"}, {"rain", "rainy"}, {"sun", "sunny"}, {"moon", "dark_mode"}, {"wind", "air"}, {"cloudy", "cloud"}, {"fuel", "local_gas_station"}, {"gas", "local_gas_station"},
        {"gauge", "speed"}, {"speedometer", "speed"}, {"dashboard", "speed"}, {"heart", "favorite"}, {"fire", "local_fire_department"}, {"leaf", "eco"}, {"gear", "settings"}, {"cog", "settings"}, {"clock", "schedule"}, {"time", "schedule"},
        {"calendar", "calendar_month"}, {"pin", "location_on"}, {"phone", "smartphone"}, {"user", "person"}, {"music", "music_note"}, {"bell", "notifications"}, {"trash", "delete"}, {"camera", "photo_camera"}, {"arrow_up", "arrow_upward"}, {"arrow_down", "arrow_downward"}};
    char k[48];
    int g = fp_icon(s_pack, w, n);
    if (g || n >= sizeof(k)) return g;
    if (n > 3 && strncmp(w, "fa-", 3) == 0) { w += 3; n -= 3; }
    for (size_t i = 0; i < n; i++) k[i] = w[i] == '-' ? '_' : (char)(w[i] >= 'A' && w[i] <= 'Z' ? w[i] + 32 : w[i]);
    k[n] = 0;
    for (size_t i = 0; i < sizeof(SAME) / sizeof(SAME[0]); i++) if (strcmp(k, SAME[i][0]) == 0) return fp_icon(s_pack, SAME[i][1], strlen(SAME[i][1]));
    for (const char *p = k; (p = strchr(p, '_'));) { p++; if ((g = fp_icon(s_pack, p, strlen(p)))) return g; }
    for (char *p; (p = strrchr(k, '_'));) { *p = 0; if ((g = fp_icon(s_pack, k, strlen(k)))) return g; }
    return 0;
}

void font_run_begin(font_run_t *r, const c2d_font_t *f, const char *t, float spacing) {
    *r = (font_run_t){.p = t, .f = f, .spacing = spacing, .last = {-1, 0, 0, 0}, .first = true, .icons = s_pack && f->f.n && f->f.chain[0] == s_pack->icons};
}
static bool icon_char(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-'; }
static seen_t *run_step(font_run_t *r, float *x) {
    if (!s_pack) return NULL;
    while (*r->p) {
        seen_t *e;
        uint32_t c = 0;
        if (r->icons && icon_char(*r->p)) {      /* アイコンの書体: 言葉がそのまま絵の名前（"ev_station"） */
            const char *w = r->p;
            while (icon_char(*r->p)) r->p++;
            int g = icon_of(w, (size_t)(r->p - w));
            e = look_up((uint32_t)g, 0, r->f, true);
            if (!g) e->missing = true;
        } else {
            c = fp_utf8(&r->p);
            if (r->f->f.small_caps && c >= 'a' && c <= 'z') c -= 32;
            const char *q = r->p;
            uint32_t next = (uint8_t)*q >= 0xe0 ? fp_utf8(&q) : 0;
            e = look_up(c, next == 0xfe0e || next == 0xfe0f ? next : 0, r->f, false);
            if (e->id == UINT32_MAX) continue;
        }
        if (!r->first) r->x += r->spacing;
        r->first = false;
        fp_glyph g = {(int)FACE(e->id), (int)(e->id & 0xffff), 0, 0};
        if (c && r->last_cp) r->x += fp_kern(s_pack, &r->f->f, r->last, r->last_cp, g, c);
        r->last = g;
        r->last_cp = c;
        *x = r->x + e->shift;
        r->x += e->advance;
        return e;
    }
    return NULL;
}
bool font_run_next(font_run_t *r, font_glyph_t *k) {
    float x;
    const seen_t *e = run_step(r, &x);
    if (!e) return false;
    *k = (font_glyph_t){e->id, e->tint, x, e->missing};
    return true;
}

uint32_t font_look(const c2d_font_t *f) {
    int s = (int)(f->f.stretch * 64 + 0.5f), w = f->f.weight > 1000 ? 1000 : f->f.weight;
    return (uint32_t)w | (uint32_t)f->f.italic << 10 | (uint32_t)(s < 16 ? 16 : s > 255 ? 255 : s) << 16;
}
bool font_grid(const c2d_font_t *f) { return s_pack && s_pack->face[f->f.chain[0]].grid; }

/* ---- 輪郭 ---- */

static int outline_of(uint32_t id, uint32_t look, float px, fp_seg **out) {      /* 太さを直した輪郭。free する */
    const fp_face_rec *r = &s_pack->face[FACE(id)];
    fp_seg *a = NULL, *b = NULL;
    int n = fp_outline(s_pack, (int)FACE(id), (int)(id & 0xffff), &a);
    float wx = 0, wy = 0;
    if (n && (id & 0xffff)) fp_weight_offset(r, (int)(look & 1023), px, id & KANJI ? 0x4e00 : 'A', &wx, &wy);
    if (fabsf(wx) > 0.5f || fabsf(wy) > 0.5f) {
        int m = fp_embolden(a, n, wx, wy, &b);
        if (m && b) { c2d_free_mem(a); a = b; n = m; } else c2d_free_mem(b);
    }
    *out = a;
    return n;
}
void font_outline(uint32_t id, uint32_t look, float px, font_verb_t cb, void *arg) {
    if (!s_pack || (int)FACE(id) >= s_pack->faces) return;
    fp_seg *v;
    int n = outline_of(id, look, px, &v);
    float s = px / (float)s_pack->face[FACE(id)].upem, w = s * (float)(look >> 16 & 255) / 64, slant = look >> 10 & 1 ? 0.21f * s : 0;
#define P(x, y) (x) * w + (y) * slant, -(y) * s
    for (int i = 0; i < n; i++) {
        const fp_seg *e = &v[i];
        if (e->op == 'M') { if (i) cb(arg, C2D_V_CLOSE, NULL); cb(arg, C2D_V_MOVE, (float[]){P(e->x, e->y)}); }
        else if (e->op == 'L') cb(arg, C2D_V_LINE, (float[]){P(e->x, e->y)});
        else cb(arg, C2D_V_QUAD, (float[]){P(e->cx, e->cy), P(e->x, e->y)});
    }
    if (n) cb(arg, C2D_V_CLOSE, NULL);
#undef P
    c2d_free_mem(v);
}

/* ---- 寸法 ---- */

static void box_up(seen_t *e) {
    e->boxed = true;
    e->box[0] = 1; e->box[2] = 0;                 /* 空 */
    fp_seg *v;
    int n = fp_outline(s_pack, (int)FACE(e->id), (int)(e->id & 0xffff), &v);
    if (n < 2) { c2d_free_mem(v); return; }
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, k = 1024.0f / (float)s_pack->face[FACE(e->id)].upem;
    for (int i = 0; i < n; i++) { x0 = fminf(x0, v[i].x); x1 = fmaxf(x1, v[i].x); y0 = fminf(y0, v[i].y); y1 = fmaxf(y1, v[i].y); }
    c2d_free_mem(v);
    e->box[0] = (int16_t)(x0 * k); e->box[1] = (int16_t)(y0 * k); e->box[2] = (int16_t)(x1 * k); e->box[3] = (int16_t)(y1 * k);
}
void font_measure(const c2d_font_t *f, const char *t, float spacing, c2d_metrics_t *m) {
    font_run_t r;
    memset(m, 0, sizeof(*m));
    if (!s_pack) return;
    const fp_face_rec *a = &s_pack->face[f->f.chain[0]];
    float px = f->f.px, x;
    m->font_ascent = (float)a->ascent * px / (float)a->upem;
    m->font_descent = -(float)a->descent * px / (float)a->upem;
    float l = 1e9f, rr = -1e9f, top = -1e9f, low = -1e9f;
    font_run_begin(&r, f, t, spacing);
    int left = 3000;                    /* とても長い文は、ここまでで見積もる（測り終わるまで止められないので） */
    for (seen_t *e; left-- && (e = run_step(&r, &x));) {
        if (!e->boxed) box_up(e);
        if (e->box[2] < e->box[0]) continue;
        float s = px / 1024, w = s * f->f.stretch;
        l = fminf(l, x + (float)e->box[0] * w); rr = fmaxf(rr, x + (float)e->box[2] * w);
        top = fmaxf(top, (float)e->box[3] * s); low = fmaxf(low, -(float)e->box[1] * s);
    }
    m->width = r.x;
    if (*r.p && r.p > t) m->width *= (float)strlen(t) / (float)(r.p - t);
    if (rr >= l) { m->left = -l; m->right = rr; m->ascent = top; m->descent = low; }
}
/* middle は、数字や英大文字の高さの真ん中に合わせる（ブラウザの決まりより目で見て真ん中になる。書体ごとの差も出ない）。
 * top と bottom は、字のます目（1 em）の上と下。 */
float font_baseline(const c2d_font_t *f, int base) {
    if (!s_pack) return 0;
    const fp_face_rec *r = &s_pack->face[f->f.chain[0]];
    float px = f->f.px, a = r->flags & FP_JP && !(r->flags & FP_PIXEL) ? 0.88f : (float)r->ascent / (float)(r->ascent - r->descent), d = 1 - a;
    switch (base) {
    case C2D_BASE_TOP: return a * px;
    case C2D_BASE_HANGING: return a * px * 0.9f;
    case C2D_BASE_MIDDLE: return (float)r->cap * px / (float)r->upem / 2;
    case C2D_BASE_BOTTOM: return -d * px;
    case C2D_BASE_IDEOGRAPHIC: return -d * px * 0.9f;
    default: return 0;
    }
}

/* ---- 型の作り置き ---- */

typedef struct cell { uint32_t id, look; uint16_t size, tick; font_mask_t m; } cell_t;     /* id が 0 なら空き */
#define CELLS 1024                 /* 2 のべき */
#define CELL_BYTES (360 * 1024)
#define USED (1u << 31)
static cell_t *s_cell;
static size_t s_cell_bytes;
static int s_cell_count;
static uint16_t s_clock;
size_t font_cache_bytes(void) { return s_cell_bytes; }

static uint32_t cell_at(uint32_t id, uint32_t look, uint16_t size) { return ((id ^ look * 40503u ^ (uint32_t)size << 7) * 2654435761u) >> 22; }
static void make_room(size_t need) {   /* 古い順に半分ほど捨てる */
    if (s_cell_bytes + need <= CELL_BYTES && s_cell_count < CELLS * 3 / 4) return;
    size_t target = CELL_BYTES / 2 > need ? CELL_BYTES / 2 : 0;
    for (int age = 48;; age /= 2) {
        cell_t *old = s_cell, *fresh = c2d_calloc(CELLS, sizeof(cell_t));
        if (!fresh) return;
        s_cell_bytes = 0;
        s_cell_count = 0;
        for (int i = 0; i < CELLS; i++) {
            if (!old[i].id) continue;
            if ((uint16_t)(s_clock - old[i].tick) > age || !age) { c2d_free_mem((void *)(uintptr_t)old[i].m.a); continue; }
            uint32_t h = cell_at(old[i].id, old[i].look, old[i].size);
            while (fresh[h & (CELLS - 1)].id) h++;
            fresh[h & (CELLS - 1)] = old[i];
            s_cell_bytes += (size_t)old[i].m.w * old[i].m.h;
            s_cell_count++;
        }
        s_cell = fresh;
        c2d_free_mem(old);
        if (!age || (s_cell_bytes + need <= CELL_BYTES && s_cell_bytes <= target && s_cell_count < CELLS / 2)) return;
    }
}
void font_frame(void) { s_clock++; }    /* コマごとに呼ぶ: 使っていない型の古さを測る */

const font_mask_t *font_mask(uint32_t id, uint32_t look, float px, int sub) {
    static font_mask_t none;
    if (!s_pack || (int)FACE(id) >= s_pack->faces) return NULL;
    if (!s_cell) { s_cell = c2d_calloc(CELLS, sizeof(cell_t)); if (!s_cell) return NULL; }
    uint32_t key = USED | id | (uint32_t)sub << 24;
    uint16_t size = (uint16_t)(px * 32 + 0.5f);
    uint32_t h = cell_at(key, look, size);
    for (; s_cell[h & (CELLS - 1)].id; h++) {
        cell_t *c = &s_cell[h & (CELLS - 1)];
        if (c->id == key && c->look == look && c->size == size) { c->tick = s_clock; return &c->m; }
    }
    c2d_box_t b;
    uint8_t *a = c2d_glyph_mask(id, look, px, (float)sub / 4, &b);
    if (!a && b.x1 > b.x0) return &none;   /* メモリが足りない */
    size_t n = a ? (size_t)(b.x1 - b.x0) * (size_t)(b.y1 - b.y0) : 0;
    make_room(n);
    h = cell_at(key, look, size);
    while (s_cell[h & (CELLS - 1)].id) h++;
    cell_t *c = &s_cell[h & (CELLS - 1)];
    *c = (cell_t){key, look, size, s_clock, {b.x0, b.y0, (uint16_t)(b.x1 - b.x0), (uint16_t)(b.y1 - b.y0), a}};
    s_cell_bytes += n;
    s_cell_count++;
    return &c->m;
}
bool font_box(uint32_t id, uint32_t look, float px, c2d_box_t *out) {
    const font_mask_t *m = font_mask(id, look, px, 0);
    if (!m || !m->w) return false;
    *out = (c2d_box_t){m->x, m->y, (int16_t)(m->x + m->w), (int16_t)(m->y + m->h)};
    return true;
}
