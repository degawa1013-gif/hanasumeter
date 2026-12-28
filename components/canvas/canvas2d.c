/* SPDX-License-Identifier: MIT
 * 状態・道・線の太らせ方・一覧への記録・前のコマとの比べ方。塗るのは canvas_paint.c。 */
#include "canvas2d_priv.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "canvas_font.h"

#define TOL 0.1f              /* 曲線を折れ線にするときのずれ（画素） */
#define PI 3.14159265358979f
#define MAX_POINTS 24000      /* 1 つの道の点 */
#define MAX_WORDS (96 * 1024) /* 1 コマの一覧: 384 KB */
#define MAX_DEPTH 256
#ifndef DEEP_AT               /* 試験（test/canvas/base.sh）では変える */
#define DEEP_AT 6
#endif
/* 描き足しだけのコマが続き、塗る広さの合計が画面の何枚分を超えたら、一覧をやめて絵にするか */

/* ---- 小物 ---- */

static bool finite_all(const float *v, int n) {
    for (int i = 0; i < n; i++) if (!isfinite(v[i])) return false;
    return true;
}
static bool s_short;            /* 直前にメモリが足りなかった */
static void lost(c2d_t *c) { uint8_t k = s_short ? 2 : 1; if (k > c->overflow) c->overflow = k; s_short = false; }
static bool grow(void **p, int *cap, int need, size_t size) {
    if (need <= *cap) return true;
    int k = *cap ? *cap : 64;
    while (k < need) k += k / 2 + 16;
    void *q = c2d_realloc(*p, (size_t)k * size);
    if (!q) { s_short = true; return false; }
    *p = q;
    *cap = k;
    return true;
}
static c2d_box_t box_and(c2d_box_t a, c2d_box_t b) {
    c2d_box_t r = {a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0, a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1};
    return r;
}
static bool box_empty(c2d_box_t b) { return b.x1 <= b.x0 || b.y1 <= b.y0; }
static int16_t clamp16(float v) { return (int16_t)(v < -16000 ? -16000 : v > 16000 ? 16000 : v); }
static c2d_box_t box_of(float x0, float y0, float x1, float y1) {
    return (c2d_box_t){clamp16(floorf(x0)), clamp16(floorf(y0)), clamp16(ceilf(x1)), clamp16(ceilf(y1))};
}
static c2d_pt_t map(const c2d_mat_t *m, float x, float y) { return (c2d_pt_t){m->a * x + m->c * y + m->e, m->b * x + m->d * y + m->f}; }

c2d_mat_t c2d_mul(const c2d_mat_t *l, const c2d_mat_t *r) {
    return (c2d_mat_t){l->a * r->a + l->c * r->b, l->b * r->a + l->d * r->b, l->a * r->c + l->c * r->d, l->b * r->c + l->d * r->d,
                       l->a * r->e + l->c * r->f + l->e, l->b * r->e + l->d * r->f + l->f};
}
bool c2d_invert(const c2d_mat_t *m, c2d_mat_t *o) {
    float det = m->a * m->d - m->b * m->c;
    if (!isfinite(det) || fabsf(det) < 1e-12f) return false;
    float k = 1 / det;
    *o = (c2d_mat_t){m->d * k, -m->b * k, -m->c * k, m->a * k, (m->c * m->f - m->d * m->e) * k, (m->b * m->e - m->a * m->f) * k};
    return true;
}
static float scale_of(const c2d_mat_t *m) { return sqrtf(fabsf(m->a * m->d - m->b * m->c)); }

/* ---- 参照を数えるもの ---- */

c2d_grad_t *c2d_grad_new(c2d_kind_t kind, const float p[6]) {
    c2d_grad_t *g = c2d_calloc(1, sizeof(*g));
    if (!g) return NULL;
    g->refs = 1;
    g->kind = (uint8_t)kind;
    memcpy(g->p, p, sizeof(g->p));
    return g;
}
bool c2d_grad_stop(c2d_grad_t *g, float at, uint32_t argb) {
    if (g->n >= C2D_STOPS) return false;
    int i = g->n++;
    for (; i > 0 && g->stop[i - 1].at > at; i--) g->stop[i] = g->stop[i - 1];   /* 小さい順。同じ所は足した順 */
    g->stop[i].at = at;
    g->stop[i].argb = argb;
    return true;
}
c2d_grad_t *c2d_grad_ref(c2d_grad_t *g) { if (g) g->refs++; return g; }
void c2d_grad_unref(c2d_grad_t *g) { if (g && --g->refs == 0) c2d_free_mem(g); }

c2d_image_t *c2d_image_new(int w, int h, bool alpha) {
    static uint32_t id;
    if (w < 1 || h < 1 || w > 2048 || h > 2048) return NULL;
    c2d_image_t *im = c2d_calloc(1, sizeof(*im));
    if (!im) return NULL;
    im->refs = 1;
    im->id = ++id;
    im->w = w;
    im->h = h;
    im->px = c2d_malloc((size_t)w * (size_t)h * 2);
    if (alpha) im->alpha = c2d_malloc((size_t)w * (size_t)h);
    if (!im->px || (alpha && !im->alpha)) { s_short = true; c2d_image_unref(im); return NULL; }
    return im;
}
void c2d_image_solid(c2d_image_t *im) {   /* どこも透けていないなら、透け具合の表を捨てる: 全面に置く絵なら「塗りつぶし」とみなせて、塗るのもずっと速い */
    if (!im || !im->alpha) return;
    const uint8_t *a = im->alpha, *e = a + (size_t)im->w * (size_t)im->h;
    while (a < e && *a == 255) a++;
    if (a < e) return;
    c2d_free_mem(im->alpha);
    im->alpha = NULL;
}
c2d_image_t *c2d_image_ref(c2d_image_t *im) { if (im) im->refs++; return im; }
void c2d_image_unref(c2d_image_t *im) {
    if (!im || --im->refs) return;
    c2d_free_mem(im->px);
    c2d_free_mem(im->alpha);
    c2d_free_mem(im);
}

/* ---- 道の部品（Path2D） ---- */

c2d_path_t *c2d_path_new(void) {
    c2d_path_t *p = c2d_calloc(1, sizeof(*p));
    if (p) p->refs = 1;
    return p;
}
c2d_path_t *c2d_path_ref(c2d_path_t *p) { if (p) p->refs++; return p; }
void c2d_path_unref(c2d_path_t *p) { if (p && --p->refs == 0) { c2d_free_mem(p->v); c2d_free_mem(p); } }
void c2d_path_add(c2d_path_t *p, int verb, const float *args, int n) {
    if (p->n + n + 1 > MAX_POINTS * 2 || !grow((void **)&p->v, &p->cap, p->n + n + 1, sizeof(float))) { p->bad = true; return; }
    p->v[p->n++] = (float)(verb * 16 + n);
    if (n) memcpy(p->v + p->n, args, (size_t)n * sizeof(float));
    p->n += n;
}

static const char *svg_number(const char *s, float *out) {
    while (*s == ' ' || *s == ',' || *s == '\n' || *s == '\t' || *s == '\r') s++;
    const char *t = s;
    float sign = 1, v = 0, k = 1;
    if (*t == '+' || *t == '-') sign = *t++ == '-' ? -1 : 1;
    int digits = 0;
    while (*t >= '0' && *t <= '9') { v = v * 10 + (float)(*t++ - '0'); digits++; }
    if (*t == '.') { t++; while (*t >= '0' && *t <= '9') { k *= 0.1f; v += (float)(*t++ - '0') * k; digits++; } }
    if (!digits) return NULL;
    if ((*t == 'e' || *t == 'E') && ((t[1] >= '0' && t[1] <= '9') || ((t[1] == '-' || t[1] == '+') && t[2] >= '0' && t[2] <= '9'))) {
        t++;
        int es = 1, e = 0;
        if (*t == '+' || *t == '-') es = *t++ == '-' ? -1 : 1;
        while (*t >= '0' && *t <= '9') e = e * 10 + *t++ - '0';
        v *= powf(10, (float)(es * (e > 30 ? 30 : e)));
    }
    *out = sign * v;
    return t;
}
static const char *svg_flag(const char *s, float *out) {   /* 円弧の印は 0 か 1 の 1 文字で、続けて書ける */
    while (*s == ' ' || *s == ',' || *s == '\n' || *s == '\t' || *s == '\r') s++;
    if (*s != '0' && *s != '1') return NULL;
    *out = (float)(*s - '0');
    return s + 1;
}
/* SVG の円弧（端点で指定）を、中心と角度に直す。 */
static void svg_arc(c2d_path_t *p, float x0, float y0, float rx, float ry, float rot, bool large, bool sweep, float x, float y) {
    if (x0 == x && y0 == y) return;
    rx = fabsf(rx); ry = fabsf(ry);
    if (rx < 1e-6f || ry < 1e-6f) { c2d_path_add(p, C2D_V_LINE, (float[]){x, y}, 2); return; }
    float phi = rot * PI / 180, cs = cosf(phi), sn = sinf(phi), dx = (x0 - x) / 2, dy = (y0 - y) / 2;
    float x1 = cs * dx + sn * dy, y1 = -sn * dx + cs * dy, l = x1 * x1 / (rx * rx) + y1 * y1 / (ry * ry);
    if (l > 1) { rx *= sqrtf(l); ry *= sqrtf(l); }
    float a = rx * rx * y1 * y1 + ry * ry * x1 * x1, k = (rx * rx * ry * ry - a) / a;
    k = k > 0 ? sqrtf(k) : 0;
    if (large == sweep) k = -k;
    float cx1 = k * rx * y1 / ry, cy1 = -k * ry * x1 / rx;
    float cx = cs * cx1 - sn * cy1 + (x0 + x) / 2, cy = sn * cx1 + cs * cy1 + (y0 + y) / 2;
    float t0 = atan2f((y1 - cy1) / ry, (x1 - cx1) / rx), t1 = atan2f((-y1 - cy1) / ry, (-x1 - cx1) / rx);
    if (sweep && t1 < t0) t1 += 2 * PI;
    if (!sweep && t1 > t0) t1 -= 2 * PI;
    c2d_path_add(p, C2D_V_ELLIPSE, (float[]){cx, cy, rx, ry, phi, t0, t1, sweep ? 0 : 1}, 8);
    c2d_path_add(p, C2D_V_LINE, (float[]){x, y}, 2);
}

bool c2d_path_svg(c2d_path_t *p, const char *d) {
    float x = 0, y = 0, sx = 0, sy = 0, cx = 0, cy = 0, v[7];
    char cmd = 0, prev = 0;
    for (;;) {
        while (*d == ' ' || *d == ',' || *d == '\n' || *d == '\t' || *d == '\r') d++;
        if (!*d) return true;
        if ((*d >= 'A' && *d <= 'Z') || (*d >= 'a' && *d <= 'z')) cmd = *d++;
        else if (!cmd || cmd == 'Z' || cmd == 'z') return false;
        bool rel = cmd >= 'a';
        char u = rel ? (char)(cmd - 32) : cmd;
        int need = u == 'M' || u == 'L' || u == 'T' ? 2 : u == 'H' || u == 'V' ? 1 : u == 'C' ? 6 : u == 'S' || u == 'Q' ? 4 : u == 'A' ? 7 : u == 'Z' ? 0 : -1;
        if (need < 0) return false;
        for (int i = 0; i < need; i++) {
            d = u == 'A' && (i == 3 || i == 4) ? svg_flag(d, &v[i]) : svg_number(d, &v[i]);
            if (!d) return false;
        }
        float ox = rel ? x : 0, oy = rel ? y : 0;
        switch (u) {
        case 'M':
            x = v[0] + ox; y = v[1] + oy; sx = x; sy = y;
            c2d_path_add(p, C2D_V_MOVE, (float[]){x, y}, 2);
            cmd = rel ? 'l' : 'L';   /* 続く数は線 */
            break;
        case 'L': x = v[0] + ox; y = v[1] + oy; c2d_path_add(p, C2D_V_LINE, (float[]){x, y}, 2); break;
        case 'H': x = v[0] + ox; c2d_path_add(p, C2D_V_LINE, (float[]){x, y}, 2); break;
        case 'V': y = v[0] + oy; c2d_path_add(p, C2D_V_LINE, (float[]){x, y}, 2); break;
        case 'C': case 'S': {
            float a[6];
            if (u == 'C') { a[0] = v[0] + ox; a[1] = v[1] + oy; memmove(v, v + 2, 4 * sizeof(float)); }
            else { bool c = prev == 'C' || prev == 'S'; a[0] = c ? 2 * x - cx : x; a[1] = c ? 2 * y - cy : y; }
            a[2] = v[0] + ox; a[3] = v[1] + oy; a[4] = v[2] + ox; a[5] = v[3] + oy;
            c2d_path_add(p, C2D_V_CUBIC, a, 6);
            cx = a[2]; cy = a[3]; x = a[4]; y = a[5];
            break;
        }
        case 'Q': case 'T': {
            if (u == 'Q') { cx = v[0] + ox; cy = v[1] + oy; memmove(v, v + 2, 2 * sizeof(float)); }
            else { bool c = prev == 'Q' || prev == 'T'; cx = c ? 2 * x - cx : x; cy = c ? 2 * y - cy : y; }
            x = v[0] + ox; y = v[1] + oy;
            c2d_path_add(p, C2D_V_QUAD, (float[]){cx, cy, x, y}, 4);
            break;
        }
        case 'A': svg_arc(p, x, y, v[0], v[1], v[2], v[3] != 0, v[4] != 0, v[5] + ox, v[6] + oy); x = v[5] + ox; y = v[6] + oy; break;
        default: c2d_path_add(p, C2D_V_CLOSE, NULL, 0); x = sx; y = sy; break;
        }
        prev = u;
        if (p->bad) return false;
    }
}

/* ---- 用紙 ---- */

static void state_init(c2d_t *c, c2d_state_t *s) {
    memset(s, 0, sizeof(*s));
    s->m = (c2d_mat_t){1, 0, 0, 1, 0, 0};
    s->fill = s->stroke = 0xff000000;
    s->width = 1;
    s->miter = 10;
    s->alpha = 1;
    s->smooth = true;
    s->align = C2D_ALIGN_START;
    font_parse("10px sans-serif", &s->font_set, NULL, 0);
    s->font = s->font_set;
    s->box = (c2d_box_t){0, 0, (int16_t)c->w, (int16_t)c->h};
}

c2d_t *c2d_new(int w, int h) {
    c2d_t *c = c2d_calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->w = w; c->h = h;
    c->st = c2d_calloc(1, sizeof(c2d_state_t));
    if (!c->st) { c2d_free_mem(c); return NULL; }
    c->st_cap = 1;
    c->whole = true;           /* 空の一覧 = 真っ黒 */
    state_init(c, &c->st[0]);
    return c;
}
static void list_reset(c2d_list_t *l) {
    for (int i = 0; i < l->images; i++) c2d_image_unref(l->image[i]);
    l->images = 0;
    l->n = l->count = l->clips = 0;
}
static void list_free(c2d_list_t *l) {
    list_reset(l);
    c2d_free_mem(l->w); c2d_free_mem(l->at); c2d_free_mem(l->image);
    memset(l, 0, sizeof(*l));
}
static void drop_grads(c2d_state_t *s) { c2d_grad_unref(s->fill_grad); c2d_grad_unref(s->stroke_grad); s->fill_grad = s->stroke_grad = NULL; }
void c2d_free(c2d_t *c) {
    if (!c) return;
    for (int i = 0; i <= c->depth; i++) drop_grads(&c->st[i]);
    list_free(&c->now); list_free(&c->shown);
    c2d_free_mem(c->st); c2d_free_mem(c->path.p); c2d_free_mem(c->path.len); c2d_free_mem(c->out.p); c2d_free_mem(c->out.len); c2d_free_mem(c->tmp.p); c2d_free_mem(c->tmp.len);
    c2d_image_unref(c->baked);
    c2d_free_mem(c->deep);
    c2d_free_mem(c->low);
    c2d_free_mem(c->veil);
    c2d_free_mem(c->saved);
    c2d_free_mem(c);
}
void c2d_as_sheet(c2d_t *c) { c->sheet = true; }
int c2d_width(const c2d_t *c) { return c->w; }
int c2d_height(const c2d_t *c) { return c->h; }
c2d_state_t *c2d_state(c2d_t *c) { return &c->st[c->depth]; }
bool c2d_save(c2d_t *c) {
    if (c->depth + 1 >= MAX_DEPTH || !grow((void **)&c->st, &c->st_cap, c->depth + 2, sizeof(c2d_state_t))) { c->lost_saves++; return false; }   /* save だけを繰り返す間違いで、際限なく増えないように */
    c->st[c->depth + 1] = c->st[c->depth];
    c->depth++;
    c2d_grad_ref(c->st[c->depth].fill_grad);
    c2d_grad_ref(c->st[c->depth].stroke_grad);
    return true;
}
void c2d_restore(c2d_t *c) {
    if (c->lost_saves) { c->lost_saves--; return; }
    if (!c->depth) return;
    drop_grads(&c->st[c->depth]);
    c->depth--;
}
void c2d_reset(c2d_t *c) {
    for (int i = 0; i <= c->depth; i++) drop_grads(&c->st[i]);
    c->depth = c->lost_saves = 0;
    state_init(c, &c->st[0]);
    c->path.n = c->path.lines = 0;
}
void c2d_resize(c2d_t *c, int w, int h) {
    c->w = w; c->h = h;
    c2d_reset(c);
    list_reset(&c->now);
    list_reset(&c->shown);
    c2d_free_mem(c->deep);
    c->deep = NULL;
    c->whole = true;
    c->fb_ok = false;
    c->serial++;
}
void c2d_transform(c2d_t *c, const c2d_mat_t *m) {
    if (!finite_all(&m->a, 6)) return;
    c2d_state_t *s = c2d_state(c);
    s->m = c2d_mul(&s->m, m);
}

/* ---- 道 ---- */

static bool poly_point(c2d_poly_t *q, float x, float y) {
    if (q->n >= MAX_POINTS || !grow((void **)&q->p, &q->cap, q->n + 1, sizeof(c2d_pt_t))) { q->bad = true; return false; }
    q->p[q->n++] = (c2d_pt_t){x, y};
    q->len[q->lines - 1].n++;
    return true;
}
static bool poly_line(c2d_poly_t *q) {   /* 新しい折れ線を始める */
    if (!grow((void **)&q->len, &q->len_cap, q->lines + 1, sizeof(c2d_run_t))) { q->bad = true; return false; }
    q->len[q->lines++] = (c2d_run_t){0, false};
    return true;
}
static void poly_reset(c2d_poly_t *q) { q->n = q->lines = 0; q->bad = false; }

static void dev_move(c2d_poly_t *q, c2d_pt_t p) {
    if (q->lines && q->len[q->lines - 1].n == 1 && !q->len[q->lines - 1].closed) { q->p[q->n - 1] = p; return; }   /* 続けて moveTo */
    if (poly_line(q)) poly_point(q, p.x, p.y);
}
static c2d_pt_t dev_last(const c2d_poly_t *q) { return q->n ? q->p[q->n - 1] : (c2d_pt_t){0, 0}; }
static void dev_line(c2d_poly_t *q, c2d_pt_t p) {
    if (!q->lines) { dev_move(q, p); return; }
    if (q->len[q->lines - 1].closed) {   /* 閉じたあとは、その始まりから続く */
        c2d_pt_t s = q->p[q->n - (int)q->len[q->lines - 1].n];
        if (poly_line(q)) poly_point(q, s.x, s.y);
    }
    poly_point(q, p.x, p.y);
}
static void dev_close(c2d_poly_t *q) { if (q->lines && q->len[q->lines - 1].n > 0) q->len[q->lines - 1].closed = true; }

static int steps_for(float d) {   /* d: 折れ線からの最大のずれの目安 */
    int n = (int)ceilf(sqrtf(d / TOL));
    return n < 1 ? 1 : n > 64 ? 64 : n;
}
static void dev_quad(c2d_poly_t *q, c2d_pt_t a, c2d_pt_t b) {
    c2d_pt_t s = dev_last(q);
    float dx = s.x - 2 * a.x + b.x, dy = s.y - 2 * a.y + b.y;
    int n = steps_for(0.25f * sqrtf(dx * dx + dy * dy));
    for (int i = 1; i <= n; i++) {
        float t = (float)i / (float)n, u = 1 - t;
        dev_line(q, (c2d_pt_t){u * u * s.x + 2 * u * t * a.x + t * t * b.x, u * u * s.y + 2 * u * t * a.y + t * t * b.y});
    }
}
static void dev_cubic(c2d_poly_t *q, c2d_pt_t a, c2d_pt_t b, c2d_pt_t e) {
    c2d_pt_t s = dev_last(q);
    float d1 = hypotf(s.x - 2 * a.x + b.x, s.y - 2 * a.y + b.y), d2 = hypotf(a.x - 2 * b.x + e.x, a.y - 2 * b.y + e.y);
    int n = steps_for(0.75f * fmaxf(d1, d2));
    for (int i = 1; i <= n; i++) {
        float t = (float)i / (float)n, u = 1 - t, c0 = u * u * u, c1 = 3 * u * u * t, c2 = 3 * u * t * t, c3 = t * t * t;
        dev_line(q, (c2d_pt_t){c0 * s.x + c1 * a.x + c2 * b.x + c3 * e.x, c0 * s.y + c1 * a.y + c2 * b.y + c3 * e.y});
    }
}
/* ends: 両端のすぐそばに点を足す。折れ線の最初と最後の向きが、弧の接線にそろう（太い線の切り口が傾かない） */
static void dev_ellipse(c2d_poly_t *q, const c2d_mat_t *m, const float v[8], bool ends) {
    float rx = v[2], ry = v[3], a0 = v[5], a1 = v[6], sweep = a1 - a0;
    bool ccw = v[7] != 0;
    if (rx < 0 || ry < 0) return;
    /* ブラウザと同じ: 逆向きに 0 から 2π（よくある書き方）でも、まる 1 周になる */
    if (!ccw) { if (sweep >= 2 * PI - 1e-5f) sweep = 2 * PI; else if (sweep < 0) sweep = 2 * PI - fmodf(-sweep, 2 * PI); }
    else { if (sweep <= -2 * PI + 1e-5f) sweep = -2 * PI; else if (sweep > 0) sweep = fmodf(sweep, 2 * PI) - 2 * PI; }
    float r = fmaxf(rx, ry) * fmaxf(hypotf(m->a, m->b), hypotf(m->c, m->d));
    float step = r > TOL ? 2 * acosf(1 - TOL / r) : PI;
    int n = (int)ceilf(fabsf(sweep) / step);
    n = n < 1 ? 1 : n > 200 ? 200 : n;
    if (fabsf(sweep) > PI && n < 8) n = 8;
    float cr = cosf(v[4]), sr = sinf(v[4]);
    /* 1 点ずつ cos・sin を呼ばず、回して進める */
    float cs = cosf(sweep / (float)n), sn = sinf(sweep / (float)n), cx = cosf(a0), sx = sinf(a0);
    bool full = fabsf(sweep) >= 2 * PI - 1e-4f;
    c2d_pt_t first = {0, 0};
    float near = fminf(fabsf(sweep) / (float)n * 0.12f, 0.02f) * (sweep < 0 ? -1 : 1);
    ends = ends && r > 2 && fabsf(near) * r > 0.02f;
    for (int i = 0; i <= n; i++) {
        if (ends && (i == 1 || i == n)) {
            float at = i == 1 ? a0 + near : a0 + sweep - near, x = rx * cosf(at), y = ry * sinf(at);
            dev_line(q, map(m, v[0] + x * cr - y * sr, v[1] + x * sr + y * cr));
            if (n == 1) { at = a0 + sweep - near; x = rx * cosf(at); y = ry * sinf(at); dev_line(q, map(m, v[0] + x * cr - y * sr, v[1] + x * sr + y * cr)); }
        }
        float ex = rx * cx, ey = ry * sx;
        c2d_pt_t p = map(m, v[0] + ex * cr - ey * sr, v[1] + ex * sr + ey * cr);
        if (!i) first = p;
        if (i == n && full) p = first;
        dev_line(q, p);
        float t = cx * cs - sx * sn;
        sx = sx * cs + cx * sn;
        cx = t;
    }
}
static void round_rect(c2d_poly_t *q, const c2d_mat_t *m, const float *v) {
    float x = v[0], y = v[1], w = v[2], h = v[3], r[4] = {fmaxf(v[4], 0), fmaxf(v[5], 0), fmaxf(v[6], 0), fmaxf(v[7], 0)};
    if (w < 0) { x += w; w = -w; }
    if (h < 0) { y += h; h = -h; }
    float k = 1, sum[4] = {r[0] + r[1], r[2] + r[3], r[0] + r[3], r[1] + r[2]}, lim[4] = {w, w, h, h};
    for (int i = 0; i < 4; i++) if (sum[i] > lim[i] && sum[i] > 0) k = fminf(k, lim[i] / sum[i]);
    for (int i = 0; i < 4; i++) r[i] *= k;
    if (poly_line(q)) {
        const float cx[4] = {x + r[0], x + w - r[1], x + w - r[2], x + r[3]}, cy[4] = {y + r[0], y + r[1], y + h - r[2], y + h - r[3]};
        for (int i = 0; i < 4; i++) {
            if (r[i] > 0) dev_ellipse(q, m, (float[]){cx[i], cy[i], r[i], r[i], 0, PI + PI / 2 * (float)i, PI * 1.5f + PI / 2 * (float)i, 0}, false);
            else dev_line(q, map(m, cx[i], cy[i]));
        }
        dev_close(q);
        dev_move(q, map(m, x, y));
    }
}
static void arc_to(c2d_poly_t *q, const c2d_mat_t *m, const float *v) {
    c2d_mat_t inv;
    if (!q->lines) { dev_move(q, map(m, v[0], v[1])); return; }
    if (!c2d_invert(m, &inv)) return;
    c2d_pt_t l = q->len[q->lines - 1].closed ? q->p[q->n - (int)q->len[q->lines - 1].n] : dev_last(q), s = map(&inv, l.x, l.y);
    float ax = s.x - v[0], ay = s.y - v[1], bx = v[2] - v[0], by = v[3] - v[1], la = hypotf(ax, ay), lb = hypotf(bx, by), r = v[4];
    float cross = ax * by - ay * bx;
    if (la < 1e-6f || lb < 1e-6f || r <= 0 || fabsf(cross) < 1e-6f * la * lb) { dev_line(q, map(m, v[0], v[1])); return; }
    ax /= la; ay /= la; bx /= lb; by /= lb;
    float half = acosf(fmaxf(-1, fminf(1, ax * bx + ay * by))) / 2, d = r / tanf(half), hy = r / sinf(half);
    float mx = ax + bx, my = ay + by, ml = hypotf(mx, my);
    float cx = v[0] + mx / ml * hy, cy = v[1] + my / ml * hy;
    float a0 = atan2f(v[1] + ay * d - cy, v[0] + ax * d - cx), a1 = atan2f(v[1] + by * d - cy, v[0] + bx * d - cx);
    dev_ellipse(q, m, (float[]){cx, cy, r, r, 0, a0, a1, cross > 0 ? 1 : 0}, false);
}

static void verb(c2d_poly_t *q, const c2d_mat_t *m, int what, const float *v, int n) {
    if (!finite_all(v, n)) return;   /* Canvas の決まり: NaN が混じった命令は何もしない（まだ読めていない値で壊れない） */
    switch (what) {
    case C2D_V_MOVE: dev_move(q, map(m, v[0], v[1])); break;
    case C2D_V_LINE: dev_line(q, map(m, v[0], v[1])); break;
    case C2D_V_QUAD: if (!q->lines) dev_move(q, map(m, v[0], v[1])); dev_quad(q, map(m, v[0], v[1]), map(m, v[2], v[3])); break;
    case C2D_V_CUBIC: if (!q->lines) dev_move(q, map(m, v[0], v[1])); dev_cubic(q, map(m, v[0], v[1]), map(m, v[2], v[3]), map(m, v[4], v[5])); break;
    case C2D_V_ARC: dev_ellipse(q, m, (float[]){v[0], v[1], v[2], v[2], 0, v[3], v[4], v[5]}, true); break;
    case C2D_V_ARCTO: arc_to(q, m, v); break;
    case C2D_V_ELLIPSE: dev_ellipse(q, m, v, true); break;
    case C2D_V_RECT:
        if (poly_line(q)) {
            const float x[4] = {v[0], v[0] + v[2], v[0] + v[2], v[0]}, y[4] = {v[1], v[1], v[1] + v[3], v[1] + v[3]};
            for (int i = 0; i < 4; i++) { c2d_pt_t p = map(m, x[i], y[i]); poly_point(q, p.x, p.y); }
            dev_close(q);
            dev_move(q, map(m, v[0], v[1]));
        }
        break;
    case C2D_V_ROUND: round_rect(q, m, v); break;
    case C2D_V_CLOSE: dev_close(q); break;
    default: break;
    }
}
void c2d_begin(c2d_t *c) { poly_reset(&c->path); }
void c2d_verb(c2d_t *c, int what, const float *args, int n) { verb(&c->path, &c2d_state(c)->m, what, args, n); }

static const c2d_poly_t *path_of(c2d_t *c, const c2d_path_t *p) {
    if (!p) return &c->path;
    c2d_poly_t *q = &c->tmp;
    c2d_mat_t m[4] = {c2d_state(c)->m};
    int deep = 0;
    poly_reset(q);
    for (int i = 0; i < p->n;) {
        int code = (int)p->v[i++], what = code / 16, n = code % 16;
        if (what == C2D_V_MATRIX) { c2d_mat_t t; memcpy(&t, p->v + i, sizeof(t)); if (deep < 3) { m[deep + 1] = c2d_mul(&m[deep], &t); deep++; } }
        else if (what == C2D_V_UNMATRIX) { if (deep) deep--; }
        else verb(q, &m[deep], what, p->v + i, n);
        i += n;
    }
    return q;
}

/* ---- 線を太らせる ---- */

typedef struct { c2d_poly_t *o; float w, miter; uint8_t cap, join; float iw2; struct { c2d_pt_t n; float l; } *seg; int cap_seg; } pen_t;   /* seg: 線ごとの法線と長さ（行きと帰りで 2 度使う） */

static void pen_arc(pen_t *k, c2d_pt_t p, c2d_pt_t n0, c2d_pt_t n1, float turn) {   /* n0 から n1 へ turn ラジアン。両端は含まない */
    float step = k->w > TOL ? 2 * acosf(1 - TOL / k->w) : PI;
    int n = (int)ceilf(fabsf(turn) / step);
    if (n > 64) n = 64;
    (void)n1;
    float cs = cosf(turn / (float)n), sn = sinf(turn / (float)n), x = n0.x, y = n0.y;
    for (int i = 1; i < n; i++) {
        float t = x * cs - y * sn;
        y = x * sn + y * cs;
        x = t;
        poly_point(k->o, p.x + x, p.y + y);
    }
}
/* 曲がり角。n0・n1: 前後の線の、今たどっている側への法線（長さ w）。l: 前後の線の短い方の長さ */
static void pen_join(pen_t *k, c2d_pt_t p, c2d_pt_t n0, c2d_pt_t n1, float l) {
    float dot = (n0.x * n1.x + n0.y * n1.y) * k->iw2, cross = (n0.x * n1.y - n0.y * n1.x) * k->iw2;
    if (dot > 0.9f && l > k->w * fabsf(cross)) {   /* ほぼまっすぐ: 1 点で足りる（曲線をなめらかに） */
        float q = c2d_inv(1 + dot);
        poly_point(k->o, p.x + (n0.x + n1.x) * q, p.y + (n0.y + n1.y) * q);
        return;
    }
    poly_point(k->o, p.x + n0.x, p.y + n0.y);
    if (cross > 0) {          /* 外側 */
        if (k->join == C2D_JOIN_ROUND) pen_arc(k, p, n0, n1, atan2f(cross, dot));
        else if (k->join == C2D_MITER && dot > -0.9999f && 2 / (1 + dot) <= k->miter * k->miter)
            poly_point(k->o, p.x + (n0.x + n1.x) / (1 + dot), p.y + (n0.y + n1.y) / (1 + dot));
    } else if (cross == 0 && dot < 0) {   /* 折り返し */
        if (k->join == C2D_JOIN_ROUND) pen_arc(k, p, n0, n1, PI);
    } else {
        poly_point(k->o, p.x, p.y);       /* 内側は中心を通る（重なりが必ず足し算になる） */
    }
    poly_point(k->o, p.x + n1.x, p.y + n1.y);
}
static void pen_cap(pen_t *k, c2d_pt_t p, c2d_pt_t n) {   /* n から -n へ回る。進む向きは n を +90 度回した向き */
    c2d_pt_t f = {-n.y, n.x};
    poly_point(k->o, p.x + n.x, p.y + n.y);
    if (k->cap == C2D_ROUND) pen_arc(k, p, n, (c2d_pt_t){-n.x, -n.y}, PI);
    else if (k->cap == C2D_SQUARE) { poly_point(k->o, p.x + n.x + f.x, p.y + n.y + f.y); poly_point(k->o, p.x - n.x + f.x, p.y - n.y + f.y); }
    poly_point(k->o, p.x - n.x, p.y - n.y);
}
static c2d_pt_t normal(c2d_pt_t a, c2d_pt_t b, float w, float *len) {   /* 進む向きを -90 度回した側（画面では左） */
    float dx = b.x - a.x, dy = b.y - a.y, q = dx * dx + dy * dy, i = c2d_rsqrt(q);
    *len = q * i;
    i *= w;
    return (c2d_pt_t){dy * i, -dx * i};
}
static void pen_run(pen_t *k, c2d_pt_t *p, int n, bool closed) {
    int m = 0;
    for (int i = 0; i < n; i++) if (!m || fabsf(p[i].x - p[m - 1].x) + fabsf(p[i].y - p[m - 1].y) > 1e-3f) p[m++] = p[i];   /* 同じ点を除く */
    if (closed && m > 1 && fabsf(p[0].x - p[m - 1].x) + fabsf(p[0].y - p[m - 1].y) <= 1e-3f) m--;
    if (m < 2) return;         /* 決まり: 長さ 0 の線は描かない */
    if (m == 2) closed = false;
    int segs = closed ? m : m - 1;
    if (!grow((void **)&k->seg, &k->cap_seg, segs, sizeof(*k->seg))) { k->o->bad = true; return; }
    for (int i = 0; i < segs; i++) k->seg[i].n = normal(p[i], p[i + 1 < m ? i + 1 : 0], k->w, &k->seg[i].l);
#define N(i) k->seg[i].n
#define BACK(i) (c2d_pt_t){-k->seg[i].n.x, -k->seg[i].n.y}
    if (!poly_line(k->o)) return;
    if (closed) {              /* 外回りと内回りの 2 周 */
        for (int i = 0; i < m; i++) { int q = i ? i - 1 : m - 1; pen_join(k, p[i], N(q), N(i), fminf(k->seg[q].l, k->seg[i].l)); }
        if (!poly_line(k->o)) return;
        for (int i = m - 1; i >= 0; i--) { int q = i ? i - 1 : m - 1; pen_join(k, p[i], BACK(i), BACK(q), fminf(k->seg[q].l, k->seg[i].l)); }
    } else {                   /* 行って、端を回って、帰る */
        for (int i = 1; i < m - 1; i++) pen_join(k, p[i], N(i - 1), N(i), fminf(k->seg[i - 1].l, k->seg[i].l));
        pen_cap(k, p[m - 1], N(m - 2));
        for (int i = m - 2; i > 0; i--) pen_join(k, p[i], BACK(i), BACK(i - 1), fminf(k->seg[i - 1].l, k->seg[i].l));
        pen_cap(k, p[0], BACK(0));
    }
#undef N
#undef BACK
}
/* 点線に切って太らせる。長さ 0 の「描く」は、端の形だけの点になる（丸い点線）。 */
static void pen_dash(pen_t *k, const c2d_pt_t *p, int n, bool closed, const float *dash, int nd, float off, c2d_pt_t *work) {
    float total = 0;
    for (int i = 0; i < nd; i++) total += dash[i];
    if (!(total > 0.05f)) return;
    off = fmodf(off, total);
    if (off < 0) off += total;
    int di = 0;
    while (off >= dash[di] && off > 0) { off -= dash[di]; di = (di + 1) % nd; }
    float left = dash[di] - off;
    bool on = di % 2 == 0;
    int m = 0, segs = closed ? n : n - 1, pieces = 0;
    if (on) work[m++] = p[0];
    for (int i = 0; i < segs; i++) {
        c2d_pt_t a = p[i], b = p[(i + 1) % n];
        float dx = b.x - a.x, dy = b.y - a.y, l = c2d_sqrt(dx * dx + dy * dy), at = 0;
        if (l < 1e-5f) continue;
        while (l - at >= left) {
            at += left;
            c2d_pt_t q = {a.x + dx * at / l, a.y + dy * at / l};
            if (on && dash[di] <= 0) {
                if (k->cap != C2D_BUTT && poly_line(k->o)) { c2d_pt_t v = {dy / l * k->w, -dx / l * k->w}; pen_cap(k, q, v); pen_cap(k, q, (c2d_pt_t){-v.x, -v.y}); }
            } else if (on) { work[m++] = q; pen_run(k, work, m, false); }
            m = 0;
            if (++pieces > 4000 || k->o->bad) return;
            on = !on;
            di = (di + 1) % nd;
            left = dash[di];
            if (on) work[m++] = q;
        }
        left -= l - at;
        if (on) work[m++] = b;
    }
    if (on && m > 1) pen_run(k, work, m, false);
}

static const c2d_poly_t *stroke_of(c2d_t *c, const c2d_poly_t *q) {
    c2d_state_t *s = c2d_state(c);
    c2d_poly_t *o = &c->out;
    poly_reset(o);
    if (!(s->width > 0) || !isfinite(s->width)) return o;
    const c2d_mat_t *m = &s->m;
    /* ゆがむ変形（縦横で倍率が違う）なら、図形の座標に戻して太らせてから変形し直す */
    float lx = hypotf(m->a, m->b), ly = hypotf(m->c, m->d), skew = m->a * m->c + m->b * m->d;
    bool even = fabsf(lx - ly) <= 1e-3f * fmaxf(lx, ly) && fabsf(skew) <= 1e-3f * lx * ly;
    c2d_mat_t inv;
    if (!even && !c2d_invert(m, &inv)) return o;
    float k = even ? lx : 1;
    float half = s->width * k / 2;
    pen_t pen = {.o = o, .w = half, .miter = s->miter, .cap = s->cap, .join = s->join, .iw2 = 1 / (half * half)};
    float dash[C2D_DASHES];
    for (int i = 0; i < s->ndash; i++) dash[i] = s->dash[i] * k;
    c2d_pt_t *work = c2d_malloc(sizeof(c2d_pt_t) * (size_t)(q->n + 4) * 2);
    if (!work) { o->bad = s_short = true; return o; }
    const c2d_pt_t *p = q->p;
    for (int i = 0; i < q->lines && !o->bad; p += q->len[i].n, i++) {
        int n = (int)q->len[i].n;
        if (n < 2) continue;
        for (int j = 0; j < n; j++) work[j] = even ? p[j] : map(&inv, p[j].x, p[j].y);
        if (s->ndash) pen_dash(&pen, work, n, q->len[i].closed, dash, s->ndash, s->dash_off * k, work + q->n + 2);
        else pen_run(&pen, work, n, q->len[i].closed);
    }
    c2d_free_mem(work);
    c2d_free_mem(pen.seg);
    if (!even) for (int i = 0; i < o->n; i++) o->p[i] = map(m, o->p[i].x, o->p[i].y);
    return o;
}

/* ---- 一覧への記録 ---- */

static uint32_t hash_of(const uint32_t *w, uint32_t n) {
    uint32_t h = 0x9e3779b9u ^ n;
    for (uint32_t i = 0; i < n; i++) { h ^= w[i]; h *= 0x01000193u; h ^= h >> 15; }
    return h ? h : 1;
}
/* 形の外側まで変わる重ね方: 切り抜きの範囲ぜんぶが相手になる */
static bool far_reaching(const c2d_state_t *s) { return s->blend == C2D_COPY || s->blend == C2D_IN || s->blend == C2D_OUT || s->blend == C2D_KEEP_IN || s->blend == C2D_KEEP_ATOP; }
static c2d_box_t reach(const c2d_state_t *s, c2d_box_t raw) { return far_reaching(s) ? s->box : box_and(raw, s->box); }
static void make_room(c2d_t *c, uint32_t body);
static void spill(c2d_t *c);
/* 一覧に n 語ぶんの場所を取る。見出しを書いて、中身の先頭を返す。 */
static uint32_t *op_begin(c2d_t *c, int type, c2d_box_t b, uint32_t body) {
    c2d_list_t *l = &c->now;
    uint32_t n = C2D_HEAD + body;
    if (l->n + n > MAX_WORDS || !grow((void **)&l->w, &l->cap, (int)(l->n + n), 4) || !grow((void **)&l->at, &l->at_cap, l->count + 1, 4)) { lost(c); return NULL; }
    uint32_t *w = l->w + l->n;
    const c2d_state_t *s = c2d_state(c);
    float a = s->alpha < 0 ? 0 : s->alpha > 1 ? 1 : s->alpha;
    w[1] = n | (uint32_t)type << 24;
    w[2] = (uint16_t)b.x0 | (uint32_t)(uint16_t)b.y0 << 16;
    w[3] = (uint16_t)b.x1 | (uint32_t)(uint16_t)b.y1 << 16;
    w[4] = s->clip;
    w[5] = (uint32_t)(a * 255 + 0.5f) | (uint32_t)s->blend << 8;
    return w + C2D_HEAD;
}
static uint32_t op_end(c2d_t *c, uint32_t *body) {
    c2d_list_t *l = &c->now;
    uint32_t *w = body - C2D_HEAD, n = w[1] & 0xffffff;
    w[0] = hash_of(w + 1, n - 1);
    if (w[1] >> 24 != C2D_OP_CLIP) l->at[l->count++] = l->n;
    l->n += n;
    c->serial++;
    return w[0];
}

static uint32_t paint_words(const c2d_grad_t *g) { return g ? 1 + 6 + 6 + 2u * g->n : 1; }
/* 塗り方を書く。返り値は続き。全部不透明なら *opaque。 */
static uint32_t *paint_put(c2d_t *c, uint32_t *w, uint32_t argb, const c2d_grad_t *g, bool *opaque) {
    const c2d_state_t *s = c2d_state(c);
    uint32_t *head = c->now.w + c->now.n;
    *opaque = s->alpha >= 1 && s->blend == C2D_OVER && !s->clip;
    if (!g) {
        *w++ = argb;
        *opaque = *opaque && argb >> 24 == 255;
        return w;
    }
    head[5] |= (uint32_t)(g->kind | C2D_F_GRAD) << 16;
    c2d_mat_t inv = {0};
    c2d_invert(&s->m, &inv);
    *w++ = g->n;
    memcpy(w, g->p, 24); w += 6;
    memcpy(w, &inv, 24); w += 6;
    for (int i = 0; i < g->n; i++) {
        memcpy(w++, &g->stop[i].at, 4);
        *w++ = g->stop[i].argb;
        *opaque = *opaque && g->stop[i].argb >> 24 == 255;
    }
    if (g->n == 0) *opaque = false;
    if (g->kind == C2D_RADIAL && hypotf(g->p[3] - g->p[0], g->p[4] - g->p[1]) >= fabsf(g->p[5] - g->p[2])) *opaque = false;   /* 片方の円がもう片方を含まないと、塗られない所ができる */
    if (g->kind == C2D_LINEAR && g->p[0] == g->p[2] && g->p[1] == g->p[3]) *opaque = false;
    return w;
}
static bool invisible(const c2d_state_t *s, uint32_t argb, const c2d_grad_t *g) {
    if (!(s->alpha > 0.001f)) return true;
    if (g) return g->n == 0;
    return argb >> 24 == 0;
}

/* 影: 次の図形の形から作る。先に置いておき、図形が決まったら番号を書き込む。 */
static uint32_t *shadow_begin(c2d_t *c, c2d_box_t raw, uint32_t argb, const c2d_grad_t *g) {
    const c2d_state_t *s = c2d_state(c);
    uint32_t a = argb >> 24, dark = s->shadow >> 24;           /* 影の濃さは、落とす形の濃さにもよる */
    if (g) { a = 0; for (int i = 0; i < g->n; i++) a += g->stop[i].argb >> 24; a = g->n ? a / g->n : 0; }
    dark = (dark * a + 127) / 255;
    if (!dark || (!(s->blur > 0) && s->shadow_x == 0 && s->shadow_y == 0) || !finite_all(&s->blur, 3)) return NULL;
    float sigma = fminf(s->blur, 60) / 2, pad = ceilf(sigma * 3);
    c2d_box_t b = {clamp16((float)raw.x0 + s->shadow_x - pad), clamp16((float)raw.y0 + s->shadow_y - pad), clamp16((float)raw.x1 + s->shadow_x + pad), clamp16((float)raw.y1 + s->shadow_y + pad)};
    b = box_and(b, s->box);
    if (box_empty(b)) return NULL;
    uint32_t *w = op_begin(c, C2D_OP_SHADOW, b, 5);
    if (!w) return NULL;
    w[0] = (s->shadow & 0xffffff) | dark << 24;
    memcpy(w + 1, &sigma, 4);
    memcpy(w + 2, &s->shadow_x, 4);
    memcpy(w + 3, &s->shadow_y, 4);
    w[4] = 0;
    op_end(c, w);
    return w;
}
static void shadow_end(c2d_t *c, uint32_t at, uint32_t hash) {   /* at: 影の見出しの場所。形が変われば影も変わったことにする */
    if (at == UINT32_MAX) return;
    uint32_t *w = c->now.w + at;
    if (!hash) { c->now.count--; c->now.n = at; return; }        /* 図形が描けなかった */
    w[C2D_HEAD + 4] = hash;
    w[0] = hash_of(w + 1, (w[1] & 0xffffff) - 1);
}

/* 折れ線 1 本を一覧に書く: 点の数、点、8 辺ごとの縦の範囲（塗るとき、帯にかからない所をまとめて飛ばすため） */
static uint32_t run_words(uint32_t n) { return 1 + 2 * n + (n + 7) / 8; }
static uint32_t *run_put(uint32_t *w, const c2d_pt_t *p, uint32_t n) {
    *w++ = n;
    memcpy(w, p, n * 8);
    w += n * 2;
    for (uint32_t i = 0; i < n; i += 8) {
        float lo = p[i ? i - 1 : n - 1].y, hi = lo;
        for (uint32_t j = i; j < i + 8 && j < n; j++) { if (p[j].y < lo) lo = p[j].y; if (p[j].y > hi) hi = p[j].y; }
        *w++ = (uint16_t)clamp16(floorf(lo)) | (uint32_t)(uint16_t)clamp16(ceilf(hi)) << 16;
    }
    return w;
}

static void emit_poly(c2d_t *c, const c2d_poly_t *q, bool evenodd, uint32_t argb, const c2d_grad_t *g) {
    const c2d_state_t *s = c2d_state(c);
    if (q->bad) lost(c);
    if (invisible(s, argb, g) || q->n < 3) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    uint32_t words = 1, runs = 0;
    const c2d_pt_t *p = q->p;
    for (int i = 0; i < q->lines; p += q->len[i].n, i++) {
        uint32_t n = q->len[i].n;
        if (n < 3) continue;
        runs++;
        words += run_words(n);
        for (uint32_t j = 0; j < n; j++) {
            if (p[j].x < x0) x0 = p[j].x;
            if (p[j].x > x1) x1 = p[j].x;
            if (p[j].y < y0) y0 = p[j].y;
            if (p[j].y > y1) y1 = p[j].y;
        }
    }
    if (!runs || !isfinite(x0 + x1 + y0 + y1)) return;
    c2d_box_t raw = box_of(x0, y0, x1, y1), b = reach(s, raw);
    make_room(c, paint_words(g) + words);
    uint32_t sh = c->now.n;
    if (!shadow_begin(c, raw, argb, g)) sh = UINT32_MAX;
    if (box_empty(b)) {
        if (sh == UINT32_MAX) return;
        b = (c2d_box_t){s->box.x0, s->box.y0, s->box.x0, s->box.y0};   /* 影だけ見える: 形は残す */
    }
    uint32_t *w = op_begin(c, C2D_OP_PATH, b, paint_words(g) + words), *body = w;
    if (!w) { shadow_end(c, sh, 0); return; }
    bool opaque;
    w = paint_put(c, w, argb, g, &opaque);
    body[-1] |= (uint32_t)c->mark << 16;
    *w++ = runs | (evenodd ? 1u << 31 : 0);
    p = q->p;
    for (int i = 0; i < q->lines; p += q->len[i].n, i++) {
        uint32_t n = q->len[i].n;
        if (n >= 3) w = run_put(w, p, n);
    }
    shadow_end(c, sh, op_end(c, body));
}

static const uint32_t *op_at(const c2d_list_t *l, int i) { return l->w + l->at[i]; }
static c2d_box_t op_box(const uint32_t *w) { return (c2d_box_t){(int16_t)w[2], (int16_t)(w[2] >> 16), (int16_t)w[3], (int16_t)(w[3] >> 16)}; }
static bool covers(const uint32_t *w, const c2d_t *c) {
    c2d_box_t b = op_box(w);
    return (w[5] >> 16 & C2D_F_COVER) && b.x0 <= 0 && b.y0 <= 0 && b.x1 >= c->w && b.y1 >= c->h;
}
/* 全面を塗りつぶした: それより前に描いたものはもう見えない。 */
static void forget_before(c2d_list_t *l, uint32_t at) {
    if (!at) return;
    memmove(l->w, l->w + at, (l->n - at) * 4);
    l->n -= at;
    l->at[0] = 0;
    l->count = 1;
    l->clips = 0;
    for (int i = 0; i < l->images; i++) c2d_image_unref(l->image[i]);
    l->images = 0;
}

/* 縦横にまっすぐな四角。塗りの大半はこれなので、道にせず速く塗る。 */
static void emit_rect(c2d_t *c, float x0, float y0, float x1, float y1, uint32_t argb, const c2d_grad_t *g, int type) {
    const c2d_state_t *s = c2d_state(c);
    if (type == C2D_OP_RECT && invisible(s, argb, g)) return;
    c2d_box_t raw = box_of(x0, y0, x1, y1), b = type == C2D_OP_RECT ? reach(s, raw) : box_and(raw, s->box);
    make_room(c, paint_words(g) + 4);
    uint32_t sh = c->now.n;
    if (type != C2D_OP_RECT || !shadow_begin(c, raw, argb, g)) sh = UINT32_MAX;
    if (box_empty(b)) {
        if (sh == UINT32_MAX) return;
        b = (c2d_box_t){s->box.x0, s->box.y0, s->box.x0, s->box.y0};
    }
    uint32_t *w = op_begin(c, type, b, paint_words(g) + 4), *body = w;
    if (!w) { shadow_end(c, sh, 0); return; }
    bool opaque;
    w = paint_put(c, w, argb, g, &opaque);
    if (type == C2D_OP_CLEAR) opaque = !s->clip;
    bool whole = x0 <= (float)b.x0 && y0 <= (float)b.y0 && x1 >= (float)b.x1 && y1 >= (float)b.y1;   /* 縁まで全部塗る */
    if (opaque && whole) body[-1] |= (uint32_t)C2D_F_COVER << 16;
    memcpy(w, (float[]){x0, y0, x1, y1}, 16);
    uint32_t at = c->now.n;
    shadow_end(c, sh, op_end(c, body));
    if (covers(c->now.w + at, c)) forget_before(&c->now, at);
}
static bool rect_map(const c2d_mat_t *m, float x, float y, float w, float h, float r[4]) {   /* 変形しても縦横まっすぐなら true */
    if (!((m->b == 0 && m->c == 0) || (m->a == 0 && m->d == 0))) return false;
    c2d_pt_t p = map(m, x, y), q = map(m, x + w, y + h);
    r[0] = fminf(p.x, q.x); r[1] = fminf(p.y, q.y); r[2] = fmaxf(p.x, q.x); r[3] = fmaxf(p.y, q.y);
    return true;
}
void c2d_fill_rect(c2d_t *c, float x, float y, float w, float h) {
    if (!finite_all((float[]){x, y, w, h}, 4) || w == 0 || h == 0) return;
    c2d_state_t *s = c2d_state(c);
    float r[4];
    if (rect_map(&s->m, x, y, w, h, r)) { emit_rect(c, r[0], r[1], r[2], r[3], s->fill, s->fill_grad, C2D_OP_RECT); return; }
    poly_reset(&c->tmp);
    verb(&c->tmp, &s->m, C2D_V_RECT, (float[]){x, y, w, h}, 4);
    emit_poly(c, &c->tmp, false, s->fill, s->fill_grad);
}
void c2d_clear_rect(c2d_t *c, float x, float y, float w, float h) {
    if (!finite_all((float[]){x, y, w, h}, 4) || w == 0 || h == 0) return;
    float r[4];
    if (!rect_map(&c2d_state(c)->m, x, y, w, h, r)) {   /* 斜めの消しゴム */
        c2d_state_t *s = c2d_state(c);
        uint8_t blend = s->blend;
        float alpha = s->alpha;
        uint32_t shadow = s->shadow;
        s->blend = C2D_ERASE; s->alpha = 1; s->shadow = 0;
        poly_reset(&c->tmp);
        verb(&c->tmp, &s->m, C2D_V_RECT, (float[]){x, y, w, h}, 4);
        emit_poly(c, &c->tmp, false, 0xff000000, NULL);
        s->blend = blend; s->alpha = alpha; s->shadow = shadow;
        return;
    }
    emit_rect(c, r[0], r[1], r[2], r[3], 0, NULL, C2D_OP_CLEAR);
}
void c2d_stroke_rect(c2d_t *c, float x, float y, float w, float h) {
    if (!finite_all((float[]){x, y, w, h}, 4)) return;
    c2d_state_t *s = c2d_state(c);
    poly_reset(&c->tmp);
    verb(&c->tmp, &s->m, C2D_V_RECT, (float[]){x, y, w, h}, 4);
    c->mark = C2D_F_LINE;
    emit_poly(c, stroke_of(c, &c->tmp), false, s->stroke, s->stroke_grad);
    c->mark = 0;
}
void c2d_fill(c2d_t *c, const c2d_path_t *p, bool evenodd) {
    const c2d_poly_t *q = path_of(c, p);
    c2d_state_t *s = c2d_state(c);
    /* 角の丸くない四角 1 つなら速い道へ */
    if (q->n >= 4 && q->len[0].n == 4 && q->len[0].closed && (q->lines == 1 || (q->lines == 2 && q->len[1].n < 2))) {
        const c2d_pt_t *a = q->p;
        if ((a[0].x == a[3].x && a[1].x == a[2].x && a[0].y == a[1].y && a[2].y == a[3].y) || (a[0].x == a[1].x && a[2].x == a[3].x && a[0].y == a[3].y && a[1].y == a[2].y)) {
            float x0 = fminf(a[0].x, a[2].x), x1 = fmaxf(a[0].x, a[2].x), y0 = fminf(a[0].y, a[2].y), y1 = fmaxf(a[0].y, a[2].y);
            if (x1 > x0 && y1 > y0) emit_rect(c, x0, y0, x1, y1, s->fill, s->fill_grad, C2D_OP_RECT);
            return;
        }
    }
    emit_poly(c, q, evenodd, s->fill, s->fill_grad);
}
void c2d_stroke(c2d_t *c, const c2d_path_t *p) {
    c2d_state_t *s = c2d_state(c);
    const c2d_poly_t *q = path_of(c, p);
    c->mark = C2D_F_LINE;
    emit_poly(c, stroke_of(c, q), false, s->stroke, s->stroke_grad);
    c->mark = 0;
}

void c2d_clip(c2d_t *c, const c2d_path_t *p, bool evenodd) {
    c2d_state_t *s = c2d_state(c);
    const c2d_poly_t *q = path_of(c, p);
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    int runs = 0;
    uint32_t words = 2;
    const c2d_pt_t *a = q->p;
    for (int i = 0; i < q->lines; a += q->len[i].n, i++) {
        if (q->len[i].n < 3) continue;
        runs++;
        words += run_words(q->len[i].n);
        for (uint32_t j = 0; j < q->len[i].n; j++) { x0 = fminf(x0, a[j].x); x1 = fmaxf(x1, a[j].x); y0 = fminf(y0, a[j].y); y1 = fmaxf(y1, a[j].y); }
    }
    if (!runs) { s->box.x1 = s->box.x0; return; }   /* 空の道で切り抜く = 何も見えない */
    a = q->p;
    bool one = runs == 1 && q->len[0].n == 4;
    if (one && ((a[0].x == a[3].x && a[1].x == a[2].x && a[0].y == a[1].y && a[2].y == a[3].y) || (a[0].x == a[1].x && a[2].x == a[3].x && a[0].y == a[3].y && a[1].y == a[2].y))) {
        c2d_box_t r = {clamp16(roundf(x0)), clamp16(roundf(y0)), clamp16(roundf(x1)), clamp16(roundf(y1))};   /* 四角は画素の境に合わせる */
        s->box = box_and(s->box, r);
        return;
    }
    s->box = box_and(s->box, box_of(x0, y0, x1, y1));
    if (box_empty(s->box)) return;
    make_room(c, words);
    c2d_list_t *l = &c->now;
    if (l->clips >= C2D_CLIPS - 16) spill(c);      /* 重ねた切り抜きは 16 までたどるので、その分は残す */
    if (l->clips >= C2D_CLIPS) { lost(c); return; }
    uint32_t at = l->n, *w = op_begin(c, C2D_OP_CLIP, s->box, words), *body = w;
    if (!w) return;
    *w++ = s->clip;   /* 前からの切り抜きと重ねる */
    *w++ = (uint32_t)runs | (evenodd ? 1u << 31 : 0);
    for (int i = 0; i < q->lines; a += q->len[i].n, i++) {
        uint32_t n = q->len[i].n;
        if (n >= 3) w = run_put(w, a, n);
    }
    uint32_t h = op_end(c, body);
    for (int i = 0; i < l->clips; i++) if (l->clip[i].hash == h) { l->n = at; s->clip = h; return; }   /* 同じ形はもうある */
    l->clip[l->clips].hash = h;
    l->clip[l->clips++].at = at;
    s->clip = h;
}

bool c2d_hit(c2d_t *c, const c2d_path_t *p, float x, float y, bool evenodd, bool stroke) {
    const c2d_poly_t *q = path_of(c, p);
    if (stroke) q = stroke_of(c, q);
    int wind = 0;
    const c2d_pt_t *a = q->p;
    for (int i = 0; i < q->lines; a += q->len[i].n, i++) {
        int n = (int)q->len[i].n;
        for (int j = 0; j < n; j++) {
            c2d_pt_t u = a[j], v = a[(j + 1) % n];
            if ((u.y <= y) == (v.y <= y)) continue;
            if (u.x + (y - u.y) * (v.x - u.x) / (v.y - u.y) > x) wind += u.y < v.y ? 1 : -1;
        }
    }
    return evenodd ? wind & 1 : wind != 0;
}

/* ---- 文字 ---- */

typedef struct { c2d_poly_t *q; c2d_mat_t m; } outline_t;
static void outline(void *arg, int what, const float *v) {
    outline_t *o = arg;
    static const uint8_t N[] = {0, 2, 2, 4, 6};
    if (what == C2D_V_CLOSE) { dev_close(o->q); return; }
    verb(o->q, &o->m, what, v, N[what]);
}

static void glyph_poly(c2d_poly_t *q, uint32_t id, uint32_t look, float px, const c2d_mat_t *m) {   /* q に 1 字ぶんの輪郭を入れる */
    outline_t o = {q, *m};
    poly_reset(q);
    font_outline(id, look, px, outline, &o);
}
uint8_t *c2d_glyph_mask(uint32_t id, uint32_t look, float px, float shift, c2d_box_t *box) {
    static c2d_poly_t q;
    c2d_mat_t m = {1, 0, 0, 1, shift, 0};
    glyph_poly(&q, id, look, px, &m);
    *box = (c2d_box_t){0, 0, 0, 0};
    if (q.n < 3) return NULL;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < q.n; i++) { x0 = fminf(x0, q.p[i].x); x1 = fmaxf(x1, q.p[i].x); y0 = fminf(y0, q.p[i].y); y1 = fmaxf(y1, q.p[i].y); }
    *box = box_of(x0, y0, x1, y1);
    int w = box->x1 - box->x0, h = box->y1 - box->y0;
    if (w < 1 || h < 1 || w > 700 || h > 700) { *box = (c2d_box_t){0, 0, 0, 0}; return NULL; }
    uint8_t *a = c2d_malloc((size_t)w * (size_t)h);
    if (a) c2d_poly_mask(&q, *box, a);
    return a;
}

void c2d_measure(c2d_t *c, const char *t, c2d_metrics_t *out) {
    c2d_state_t *s = c2d_state(c);
    font_measure(&s->font, t, s->spacing, out);
    float dx = s->align == C2D_ALIGN_CENTER ? out->width / 2 : s->align == C2D_ALIGN_RIGHT || s->align == C2D_ALIGN_END ? out->width : 0, dy = font_baseline(&s->font, s->base);
    out->left += dx;            /* 揃えの位置から見た値にする */
    out->right -= dx;
    out->ascent -= dy; out->font_ascent -= dy;
    out->descent += dy; out->font_descent += dy;
}

#define RUN 300                 /* 1 回の fillText で描ける字の数 */
static font_glyph_t *s_run;

/* ふちどりや、回した字の輪郭。1 字で何百もの点になり、毎コマ作り直すと遅いので、同じ字・同じ太さのものは取っておく。点は、字の置き場所を (0, 0) とした場所 */
#define WORDS 12
#define WORDS_BYTES (96 * 1024)
typedef struct { uint32_t *key; int keys, n, lines; c2d_pt_t *p; c2d_run_t *len; uint32_t used; size_t bytes; } word_t;
static word_t s_word[WORDS];
static size_t s_word_bytes;
static void word_drop(word_t *w) { s_word_bytes -= w->bytes; c2d_free_mem(w->key); *w = (word_t){0}; }
static const word_t *word_find(const uint32_t *key, int keys) {
    static uint32_t tick;
    tick++;
    for (word_t *w = s_word; w < s_word + WORDS; w++) if (w->keys == keys && memcmp(w->key, key, (size_t)keys * 4) == 0) { w->used = tick; return w; }
    return NULL;
}
static void word_keep(const uint32_t *key, int keys, const c2d_poly_t *q) {
    static uint32_t seen[16];   /* 2 度目に出てきたら取っておく（回り続ける字や変わり続ける数で、いっぱいにしない） */
    static int at;
    uint32_t h = hash_of(key, (uint32_t)keys);
    bool again = false;
    for (int i = 0; i < 16; i++) again |= seen[i] == h;
    if (!again) { seen[at++ & 15] = h; return; }
    size_t a = (size_t)keys * 4, b = (size_t)q->n * sizeof(c2d_pt_t), d = (size_t)q->lines * sizeof(c2d_run_t), all = a + b + d;
    if (q->bad || q->n < 3 || all > WORDS_BYTES / 2) return;
    word_t *to = NULL;
    for (;;) {                  /* 場所が空くまで、いちばん使っていないものから捨てる */
        word_t *old = NULL;
        to = NULL;
        for (word_t *w = s_word; w < s_word + WORDS; w++) { if (!w->keys) to = w; else if (!old || (int32_t)(w->used - old->used) < 0) old = w; }
        if (to && s_word_bytes + all <= WORDS_BYTES) break;
        word_drop(old);
    }
    uint8_t *m = c2d_malloc(all);
    if (!m) return;
    memcpy(m, key, a); memcpy(m + a, q->p, b); memcpy(m + a + b, q->len, d);
    uint32_t now = 0;
    for (word_t *w = s_word; w < s_word + WORDS; w++) if (w->keys && (int32_t)(w->used - now) > 0) now = w->used;
    *to = (word_t){(uint32_t *)(void *)m, keys, q->n, q->lines, (c2d_pt_t *)(void *)(m + a), (c2d_run_t *)(void *)(m + a + b), now + 1, all};
    s_word_bytes += all;
}
/* s_run の from 番目から、色が tint の字だけを描く。絵文字は字ごとに色が違うので、色ごとに分けて呼ぶ。 */
static void text_part(c2d_t *c, int count, uint32_t tint, const c2d_mat_t *mp, bool stroke, uint32_t argb, const c2d_grad_t *gr) {
    c2d_state_t *s = c2d_state(c);
    const c2d_mat_t m = *mp;
    const font_glyph_t *g = s_run;
    uint32_t look = font_look(&s->font);
    float px = s->font.f.px * m.d;
    bool plain = m.b == 0 && m.c == 0 && m.a > 0 && m.d > 0 && fabsf(m.a - m.d) < 1e-3f * m.d && !stroke && px <= C2D_GLYPH_MAX;
    if (!plain) {   /* 回した字・ふちどり・とても大きい字は、輪郭を道として塗る */
        static c2d_poly_t one;
        static uint32_t *key;
        int keys = 0;
        if (!key && !(key = c2d_malloc((RUN * 2 + 16 + C2D_DASHES) * 4))) return;
        float form[] = {s->font.f.px, m.a, m.b, m.c, m.d, s->m.a, s->m.b, s->m.c, s->m.d, s->width, s->miter, s->dash_off};
        key[keys++] = look;
        key[keys++] = stroke ? 1u | (uint32_t)s->cap << 4 | (uint32_t)s->join << 8 | (uint32_t)s->ndash << 16 : 0;
        memcpy(key + keys, form, stroke ? sizeof(form) : 20); keys += stroke ? 12 : 5;
        if (stroke) { memcpy(key + keys, s->dash, (size_t)s->ndash * 4); keys += s->ndash; }
        for (int i = 0; i < count; i++) if (g[i].tint == tint) { key[keys++] = g[i].id; memcpy(key + keys++, &g[i].x, 4); }
        const word_t *had = word_find(key, keys);
        c2d_poly_t *q = &c->out;
        c2d_mat_t zero = m;
        zero.e = zero.f = 0;
        poly_reset(&c->tmp);
        for (int i = 0; i < count && !had; i++) {
            if (g[i].tint != tint) continue;
            c2d_mat_t at = {1, 0, 0, 1, g[i].x, 0}, gm = c2d_mul(&zero, &at);
            glyph_poly(&one, g[i].id, look, s->font.f.px, &gm);
            const c2d_pt_t *p = one.p;
            for (int j = 0; j < one.lines; p += one.len[j].n, j++) {
                if (!poly_line(&c->tmp)) break;
                for (uint32_t k = 0; k < one.len[j].n; k++) poly_point(&c->tmp, p[k].x, p[k].y);
                c->tmp.len[c->tmp.lines - 1].closed = true;
            }
        }
        if (had) {
            poly_reset(q);
            if (!grow((void **)&q->p, &q->cap, had->n, sizeof(c2d_pt_t)) || !grow((void **)&q->len, &q->len_cap, had->lines, sizeof(c2d_run_t))) { lost(c); return; }
            memcpy(q->p, had->p, (size_t)had->n * sizeof(c2d_pt_t));
            memcpy(q->len, had->len, (size_t)had->lines * sizeof(c2d_run_t));
            q->n = had->n; q->lines = had->lines;
        } else {
            if (stroke) stroke_of(c, &c->tmp); else q = &c->tmp;
            word_keep(key, keys, q);
        }
        for (int i = 0; i < q->n; i++) { q->p[i].x += m.e; q->p[i].y += m.f; }
        c->mark = stroke ? C2D_F_WORD | C2D_F_LINE : C2D_F_WORD;
        emit_poly(c, q, false, argb, gr);
        c->mark = 0;
        return;
    }
    /* ふつうの字: 作り置きの型を並べる。小さい字は 1/4 画素で置く（字の間がそろう） */
    static int16_t *at;
    if (!at && !(at = c2d_malloc(RUN * sizeof(*at)))) return;
    int bx0 = 32000, by0 = 32000, bx1 = -32000, by1 = -32000, fine = px <= 26 && !font_grid(&s->font) ? 1 : 4, used = 0;
    float base = roundf(m.f);
    for (int i = 0; i < count; i++) {
        if (g[i].tint != tint) continue;
        used++;
        float q = roundf((m.e + g[i].x * m.a) * 4 / (float)fine) * (float)fine;   /* 1/4 画素の数 */
        at[i] = (int16_t)(q < -30000 ? -30000 : q > 30000 ? 30000 : q);
        c2d_box_t gb;
        if (!font_box(g[i].id, look, px, &gb)) continue;
        int gx = at[i] >> 2;
        if (gx + gb.x0 < bx0) bx0 = gx + gb.x0;
        if (gx + gb.x1 + 1 > bx1) bx1 = gx + gb.x1 + 1;
        if (gb.y0 < by0) by0 = gb.y0;
        if (gb.y1 > by1) by1 = gb.y1;
    }
    if (bx1 <= bx0) return;   /* 空白だけ */
    c2d_box_t raw = box_of((float)bx0, base + (float)by0, (float)bx1, base + (float)by1), b = reach(s, raw);
    make_room(c, paint_words(gr) + 3 + 2 * (uint32_t)used);
    uint32_t sh = c->now.n;
    if (!shadow_begin(c, raw, argb, gr)) sh = UINT32_MAX;
    if (box_empty(b)) {
        if (sh == UINT32_MAX) return;
        b = (c2d_box_t){s->box.x0, s->box.y0, s->box.x0, s->box.y0};
    }
    uint32_t *o = op_begin(c, C2D_OP_TEXT, b, paint_words(gr) + 3 + 2 * (uint32_t)used), *body = o;
    if (!o) { shadow_end(c, sh, 0); return; }
    bool opaque;
    o = paint_put(c, o, argb, gr, &opaque);
    memcpy(o++, &px, 4);
    *o++ = look;
    *o++ = (uint32_t)used;
    uint32_t y = (uint32_t)(uint16_t)clamp16(base) << 16;
    for (int i = 0; i < count; i++) {
        if (g[i].tint != tint) continue;
        *o++ = g[i].id;
        *o++ = (uint16_t)at[i] | y;
    }
    shadow_end(c, sh, op_end(c, body));
}
void c2d_text(c2d_t *c, const char *t, float x, float y, float max_width, bool stroke) {
    c2d_state_t *s = c2d_state(c);
    if (!isfinite(x) || !isfinite(y) || !(s->font.f.px > 0.5f) || !*t) return;
    if (!s_run && !(s_run = c2d_malloc(RUN * sizeof(*s_run)))) return;
    font_glyph_t *g = s_run;
    font_run_t r;
    int count = 0;
    bool missing = false;
    font_run_begin(&r, &s->font, t, s->spacing);
    while (count < RUN && font_run_next(&r, &g[count])) { missing |= g[count].missing; count++; }
    float width = r.x, squeeze = max_width > 0 && width > max_width ? max_width / width : 1;   /* 幅に入らなければ横に縮める（Canvas の決まり） */
    x -= s->align == C2D_ALIGN_CENTER ? width * squeeze / 2 : s->align == C2D_ALIGN_RIGHT || s->align == C2D_ALIGN_END ? width * squeeze : 0;
    y += font_baseline(&s->font, s->base);
    uint32_t argb = stroke ? s->stroke : s->fill;
    const c2d_grad_t *gr = stroke ? s->stroke_grad : s->fill_grad;
    if (!count || invisible(s, argb, gr)) return;
    c2d_mat_t local = {squeeze, 0, 0, 1, x, y}, m = c2d_mul(&s->m, &local);
    if (c->notes) {
        c2d_metrics_t mt;
        font_measure(&s->font, t, s->spacing, &mt);
        c2d_pt_t p[4] = {map(&m, -mt.left, -mt.ascent), map(&m, mt.right, -mt.ascent), map(&m, -mt.left, mt.descent), map(&m, mt.right, mt.descent)};
        float x0 = p[0].x, x1 = x0, y0 = p[0].y, y1 = y0;
        for (int i = 1; i < 4; i++) { x0 = fminf(x0, p[i].x); x1 = fmaxf(x1, p[i].x); y0 = fminf(y0, p[i].y); y1 = fmaxf(y1, p[i].y); }
        c2d_box_t raw = box_of(x0, y0, x1, y1);
        size_t len = strlen(t) < 120 ? strlen(t) : 120;
        make_room(c, 5 + (uint32_t)(len + 3) / 4);
        uint32_t *w = op_begin(c, C2D_OP_NOTE, box_and(raw, s->box), 5 + (uint32_t)(len + 3) / 4);
        if (w) {
            float size = s->font.f.px * scale_of(&s->m);
            memcpy(w, &size, 4);
            w[1] = gr && gr->n ? gr->stop[gr->n / 2].argb : argb;
            w[2] = (uint16_t)raw.x0 | (uint32_t)(uint16_t)raw.y0 << 16;
            w[3] = (uint16_t)raw.x1 | (uint32_t)(uint16_t)raw.y1 << 16;
            w[4] = (uint32_t)len << 1 | missing;
            if (len) w[4 + (len + 3) / 4] = 0;
            memcpy(w + 5, t, len);
            op_end(c, w);
        }
    }
    bool more = false;
    for (int i = 0; i < count; i++) { if (stroke) g[i].tint = 0; more |= g[i].tint != 0; }
    text_part(c, count, 0, &m, stroke, argb, gr);
    for (int i = 0; more && i < count; i++) {      /* 色つきの絵文字。同じ色のものはまとめる */
        uint32_t tint = g[i].tint;
        bool seen = !tint;
        for (int j = 0; j < i && !seen; j++) seen = g[j].tint == tint;
        if (!seen) text_part(c, count, tint, &m, false, (gr ? 0xff000000u : argb & 0xff000000u) | tint, NULL);
    }
}

/* ---- 絵 ---- */

void c2d_image(c2d_t *c, c2d_image_t *im, const float src_[4], const float dst_[4]) {
    c2d_state_t *s = c2d_state(c);
    if (!im || !finite_all(src_, 4) || !finite_all(dst_, 4) || src_[2] == 0 || src_[3] == 0 || dst_[2] == 0 || dst_[3] == 0 || !(s->alpha > 0.001f)) return;
    float src[4], dst[4];
    memcpy(src, src_, 16);
    memcpy(dst, dst_, 16);
    for (int i = 0; i < 2; i++) {      /* 決まり: 負の大きさは、四角の別の角から測るだけ。絵は裏返らない */
        if (src[2 + i] < 0) { src[i] += src[2 + i]; src[2 + i] = -src[2 + i]; }
        if (dst[2 + i] < 0) { dst[i] += dst[2 + i]; dst[2 + i] = -dst[2 + i]; }
    }
    c2d_mat_t put = {dst[2] / src[2], 0, 0, dst[3] / src[3], dst[0] - src[0] * dst[2] / src[2], dst[1] - src[1] * dst[3] / src[3]};
    c2d_mat_t m = c2d_mul(&s->m, &put), inv;
    if (!c2d_invert(&m, &inv)) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; i++) {
        c2d_pt_t p = map(&m, src[0] + (i & 1 ? src[2] : 0), src[1] + (i & 2 ? src[3] : 0));
        x0 = fminf(x0, p.x); x1 = fmaxf(x1, p.x); y0 = fminf(y0, p.y); y1 = fmaxf(y1, p.y);
    }
    c2d_box_t raw = box_of(x0, y0, x1, y1), b = reach(s, raw);
    make_room(c, 12);
    c2d_list_t *l = &c->now;
    if (!grow((void **)&l->image, &l->image_cap, l->images + 1, sizeof(c2d_image_t *))) { lost(c); return; }
    uint32_t sh = l->n;
    if (s->blend == C2D_PUT || !shadow_begin(c, raw, 0xff000000, NULL)) sh = UINT32_MAX;
    if (box_empty(b)) {
        if (sh == UINT32_MAX) return;
        b = (c2d_box_t){s->box.x0, s->box.y0, s->box.x0, s->box.y0};
    }
    uint32_t *w = op_begin(c, C2D_OP_IMAGE, b, 2 + 4 + 6);
    if (!w) { shadow_end(c, sh, 0); return; }
    w[0] = im->id;
    w[1] = s->smooth;
    memcpy(w + 2, src, 16);
    memcpy(w + 6, &inv, 24);
    bool straight = m.b == 0 && m.c == 0, solid = s->blend == C2D_PUT || (!im->alpha && s->alpha >= 1 && s->blend == C2D_OVER);
    if (solid && !s->clip && straight && x0 <= (float)b.x0 && y0 <= (float)b.y0 && x1 >= (float)b.x1 && y1 >= (float)b.y1)
        w[-1] |= (uint32_t)C2D_F_COVER << 16;
    l->image[l->images++] = c2d_image_ref(im);
    shadow_end(c, sh, op_end(c, w));
}

static int area(c2d_box_t b) { return (b.x1 - b.x0) * (b.y1 - b.y0); }
static c2d_box_t box_or(c2d_box_t a, c2d_box_t b) {
    if (box_empty(a)) return b;
    if (box_empty(b)) return a;
    return (c2d_box_t){a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1};
}
/* 塗る広さの合計が、紙 times 枚分を超えるか（最後に全面を塗りつぶしたところから数える） */
static bool heavy(const c2d_t *c, const c2d_list_t *l, int times) {
    int64_t sum = 0, limit = (int64_t)c->w * c->h * times;
    for (int i = l->count - 1; i >= 0 && sum <= limit; i--) {
        const uint32_t *op = l->w + l->at[i];
        if (op[1] >> 24 == C2D_OP_NOTE) continue;
        sum += area(op_box(op)) + 64;
        if (covers(op, c)) break;
    }
    return sum > limit;
}

/* 使っている切り抜きの道を、一覧 from から今の一覧へ写す（一覧を空にしたあとも、切り抜きが続くように） */
static uint32_t clip_copy(c2d_t *c, const c2d_list_t *from, uint32_t hash, int deep) {
    c2d_list_t *l = &c->now;
    if (!hash || deep > 15) return 0;
    for (int i = 0; i < l->clips; i++) if (l->clip[i].hash == hash) return hash;
    const uint32_t *op = NULL;
    for (int i = 0; i < from->clips && !op; i++) if (from->clip[i].hash == hash) op = from->w + from->clip[i].at;
    if (!op) return 0;
    uint32_t n = op[1] & 0xffffff;
    clip_copy(c, from, op[C2D_HEAD], deep + 1);
    if (l->clips >= C2D_CLIPS || !grow((void **)&l->w, &l->cap, (int)(l->n + n), 4)) return 0;
    memcpy(l->w + l->n, op, n * 4);
    l->clip[l->clips].hash = hash;
    l->clip[l->clips++].at = l->n;
    l->n += n;
    return hash;
}
static void clips_keep(c2d_t *c, const c2d_list_t *from) { for (int i = 0; i <= c->depth; i++) c->st[i].clip = clip_copy(c, from, c->st[i].clip, 0); }

/* 一覧をやめて、fb の上にじかに重ねていけるようにする。fb に今の絵が無ければ、一覧から塗っておく */
static void base_off(c2d_t *c) { c2d_free_mem(c->low); c2d_free_mem(c->veil); c2d_free_mem(c->saved); c->low = c->veil = NULL; c->saved = NULL; }
/* 一覧を描いたあと、紙に透けた所がありうるか。blank: まっさらな（透けた）紙に描く */
static bool holes(const c2d_t *c, const c2d_list_t *l, bool blank) {
    for (int i = 0; i < l->count; i++) {
        const uint32_t *op = op_at(l, i);
        uint32_t type = op[1] >> 24, how = op[5] >> 8 & 255;
        if (type == C2D_OP_NOTE) continue;
        bool cuts = type == C2D_OP_CLEAR || how == C2D_ERASE || how == C2D_PUT || how == C2D_COPY || how == C2D_IN || how == C2D_OUT || how == C2D_KEEP_IN || how == C2D_KEEP_ATOP || how == C2D_XOR;
        if (cuts) blank = true; else if (covers(op, c)) blank = false;
    }
    return blank;
}
static void base_back(c2d_t *c) {      /* 貸していた fb が戻ってきた */
    if (!c->saved) return;
    for (int y = 0; y < c->h; y++) memcpy(c->fb + y * c->stride, c->saved + y * c->w, (size_t)c->w * 2);
    c2d_free_mem(c->saved);
    c->saved = NULL;
}
static bool base_on(c2d_t *c, bool blank) {   /* blank: これから全面を塗りつぶすので、前の絵は要らない */
    if (!c->fb) return false;
    if (c->low) { base_back(c); return true; }
    if (!c->whole && !blank) return false;
    uint8_t *low = c2d_calloc((size_t)c->w, (size_t)c->h);
    if (!low) return false;
    if (!blank && (!c->fb_ok || c->behind || c->left > 0)) c2d_paint(c, (c2d_box_t){0, 0, (int16_t)c->w, (int16_t)c->h}, c->fb, c->stride);
    if (!blank && holes(c, &c->shown, true)) {
        c->veil = c2d_malloc((size_t)c->w * (size_t)c->h);
        if (c->veil && !c2d_veil(&c->shown, c->w, c->h, c->veil)) { c2d_free_mem(c->veil); c->veil = NULL; }
    }
    c->low = low;
    c->left = 0;
    c->behind = false;
    return true;
}
static bool lay(c2d_t *c, const c2d_list_t *l, c2d_box_t u) {     /* base_on のあとで、一覧を fb の上に重ねる */
    size_t n = (size_t)c->w * (size_t)c->h;
    if (!c->veil && holes(c, l, false) && (c->veil = c2d_malloc(n))) memset(c->veil, 255, n);
    bool thin;
    if (!c2d_render(l, c->w, c->h, u, c->fb, c->stride, c->low, c->veil, &thin)) return false;
    if (!thin && u.x0 <= 0 && u.y0 <= 0 && u.x1 >= c->w && u.y1 >= c->h) { c2d_free_mem(c->veil); c->veil = NULL; }   /* 全部ふさがった: 速い塗り方に戻る */
    return true;
}
const uint8_t *c2d_alpha_plane(c2d_t *c, uint8_t **own) {
    *own = NULL;
    if (c->low) return c->veil;
    if (!c->whole || !holes(c, &c->shown, true)) return NULL;
    *own = c2d_malloc((size_t)c->w * (size_t)c->h);
    if (*own && !c2d_veil(&c->shown, c->w, c->h, *own)) { c2d_free_mem(*own); *own = NULL; }
    return *own;
}
void c2d_screen(c2d_t *c, uint16_t *fb, int stride) { c->fb = fb; c->stride = stride; }
void c2d_keep(c2d_t *c) {
    if (!c->low || c->saved || !c->fb) return;
    c->saved = c2d_malloc((size_t)c->w * (size_t)c->h * 2);
    if (c->saved) { for (int y = 0; y < c->h; y++) memcpy(c->saved + y * c->w, c->fb + y * c->stride, (size_t)c->w * 2); return; }
    base_off(c);                       /* 写す場所が無い: まっさらから */
    list_reset(&c->shown);
    c->whole = true;
}
void c2d_touched(c2d_t *c, c2d_box_t b) { c->spill = box_or(c->spill, b); }
static c2d_box_t reach_of(const c2d_list_t *l) { c2d_box_t u = {0, 0, 0, 0}; for (int i = 0; i < l->count; i++) if (l->w[l->at[i] + 1] >> 24 != C2D_OP_NOTE) u = box_or(u, op_box(l->w + l->at[i])); return u; }

/* 別紙の一覧を deep に移して空にする。im: いっしょに作る絵（NULL 可） */
static bool sheet_deep(c2d_t *t, c2d_image_t *im) {
    if (!t->deep && !(t->deep = c2d_calloc((size_t)t->w * (size_t)t->h, 4))) { s_short = true; return false; }
    if (!c2d_bake(&t->now, t->w, t->h, t->deep, im, t->deep)) return false;
    c2d_list_t old = t->now;
    memset(&t->now, 0, sizeof(t->now));
    clips_keep(t, &old);
    list_free(&old);
    return true;
}
/* ここまで描いたものを絵に移して、一覧を空ける */
static void spill(c2d_t *c) {
    if (c->sheet) { sheet_deep(c, NULL); return; }
    bool blank = false;
    for (int i = c->now.count - 1; i >= 0 && !blank; i--) blank = covers(op_at(&c->now, i), c);
    c2d_box_t u = reach_of(&c->now);
    if (c->fb) {                       /* 画面が無い（裏のもの）なら、誰も見ないので捨てるだけ */
        if (!base_on(c, blank) || !lay(c, &c->now, u)) return;   /* だめなら op_begin が断る */
        if (blank) { c2d_free_mem(c->saved); c->saved = NULL; }
        c->whole = false;
        c2d_touched(c, u);
    }
    c2d_list_t old = c->now;
    memset(&c->now, 0, sizeof(c->now));
    clips_keep(c, &old);
    list_free(&old);
}
/* 一覧がいっぱいになりそうなら空ける。だから、1 コマに描ける量に限りは無い */
static void make_room(c2d_t *c, uint32_t body) { if (c->now.n + body + 64 > MAX_WORDS) spill(c); }

/* 別紙を絵にする。描き足しが続いて重くなってきたら、これまでを deep に移す（flat: 必ず移す）。 */
static c2d_image_t *bake(c2d_t *t, bool flat) {
    bool same = t->baked && t->baked_serial == t->serial && t->baked->w == t->w && t->baked->h == t->h;
    if (same && !(flat && t->now.count)) return t->baked;
    if (t->w < 1 || t->h < 1) return NULL;
    bool move = flat || (t->baked && heavy(t, &t->now, 3)), solid = !move && !t->deep && !holes(t, &t->now, true);   /* solid: はじめに全面を塗りつぶしてある（背景の別紙など、たいていはこれ） */
    c2d_image_t *im = c2d_image_new(t->w, t->h, !solid);
    if (!im) return NULL;
    if (solid ? !c2d_bake_solid(&t->now, im) : !(move && sheet_deep(t, im)) && !c2d_bake(&t->now, t->w, t->h, t->deep, im, NULL)) { c2d_image_unref(im); return NULL; }
    c2d_image_solid(im);
    c2d_image_unref(t->baked);
    t->baked = im;
    t->baked_serial = t->serial;
    return im;
}
c2d_image_t *c2d_sheet_picture(c2d_t *t) { return bake(t, false); }
void c2d_sheet(c2d_t *c, c2d_t *t, const float src[4], const float dst[4]) {
    c2d_image_t *im = bake(t, c == t);     /* 自分に貼る（ずらして描き足すなど）: 一覧に絵がたまり続けないように、そのつど絵にまとめる */
    if (im) c2d_image(c, im, src, dst);
    else c->overflow = 2;       /* 絵を作る場所が無かった */
}
c2d_image_t *c2d_screen_picture(c2d_t *c) {
    c2d_image_t *im = c->fb ? c2d_image_new(c->w, c->h, false) : NULL;
    if (!im) return NULL;
    for (int y = 0; y < c->h; y++) memcpy(im->px + y * c->w, c->fb + y * c->stride, (size_t)c->w * 2);
    c->rebase = true;
    return im;
}
bool c2d_scroll(c2d_t *c, int dx, int dy) {
    if (c->now.count || !base_on(c, false)) return false;
    int w = c->w - abs(dx), h = c->h - abs(dy), from = dx < 0 ? -dx : 0, to = dx > 0 ? dx : 0;
    for (int i = 0; w > 0 && i < h; i++) {     /* 重ならない順に、1 行ずつ */
        int y = dy > 0 ? h - 1 - i : i - dy;
        memmove(c->fb + (y + dy) * c->stride + to, c->fb + y * c->stride + from, (size_t)w * 2);
        memmove(c->low + (y + dy) * c->w + to, c->low + y * c->w + from, (size_t)w);
        if (c->veil) memmove(c->veil + (y + dy) * c->w + to, c->veil + y * c->w + from, (size_t)w);
    }
    list_reset(&c->shown);
    c->whole = false;
    c2d_touched(c, (c2d_box_t){0, 0, (int16_t)c->w, (int16_t)c->h});
    return true;
}

/* ---- コマの比べ方 ---- */

static int box_add(c2d_box_t *v, int n, c2d_box_t b) {
    if (box_empty(b)) return n;
    for (bool again = true; again;) {   /* くっつけても無駄が少ないものはまとめる */
        again = false;
        for (int i = 0; i < n; i++) {
            c2d_box_t u = box_or(v[i], b);
            if (area(u) <= area(v[i]) + area(b) + 400) { b = u; v[i] = v[--n]; again = true; break; }
        }
    }
    if (n < C2D_BOXES) { v[n++] = b; return n; }
    int best = 0, cost = INT32_MAX;
    for (int i = 0; i < n; i++) { int k = area(box_or(v[i], b)) - area(v[i]); if (k < cost) { cost = k; best = i; } }
    b = box_or(v[best], b);
    v[best] = v[--n];
    return box_add(v, n, b);
}

static int commit(c2d_t *c, c2d_box_t out[C2D_BOXES], bool redo) {   /* redo: 画面用のメモリの中身を信じない（全部塗る） */
    c2d_list_t *now = &c->now, *old = &c->shown;
    c2d_box_t all = {0, 0, (int16_t)c->w, (int16_t)c->h};
    int n = 0, first = -1;
    if (redo && c->low) base_back(c);
    if (!box_empty(c->spill)) { n = box_add(out, n, c->spill); c->spill = (c2d_box_t){0, 0, 0, 0}; }   /* もう塗ってある分 */
    if (!now->count) {         /* 何も描いていない（切り抜きを決めただけなら、次のコマのために残す） */
        if (!now->clips) list_reset(now);
        if (redo) { if (!c->whole && !c->low) { list_reset(old); c->whole = true; } c->base_fb = false; n = box_add(out, 0, all); }
        return n;
    }
    for (int i = now->count - 1; i >= 0 && first < 0; i--) if (covers(op_at(now, i), c)) first = i;
    if (first >= 0) {          /* 全面を塗り直している: 中身はこの一覧だけで決まる */
        if (first) { memmove(now->at, now->at + first, (size_t)(now->count - first) * 4); now->count -= first; }
        if (redo || !c->whole) n = box_add(out, 0, all);
        else {
            int i = 0, j = 0;
            while (i < old->count || j < now->count) {
                const uint32_t *a = i < old->count ? op_at(old, i) : NULL, *b = j < now->count ? op_at(now, j) : NULL;
                if (a && b && a[0] == b[0] && a[1] == b[1]) { i++; j++; continue; }
                /* 増えた・減っただけなら、近くに同じものがある */
                int skip = 0;
                for (int k = 1; k <= 12 && !skip; k++) {
                    if (b && i + k < old->count && op_at(old, i + k)[0] == b[0]) skip = -k;
                    else if (a && j + k < now->count && op_at(now, j + k)[0] == a[0]) skip = k;
                }
                if (skip < 0) { while (skip++) n = box_add(out, n, op_box(op_at(old, i++))); continue; }
                if (skip > 0) { while (skip--) n = box_add(out, n, op_box(op_at(now, j++))); continue; }
                if (a) { n = box_add(out, n, op_box(a)); i++; }
                if (b) { n = box_add(out, n, op_box(b)); j++; }
            }
        }
        base_off(c);
        c2d_list_t t = *old;
        *old = *now;
        *now = t;
        c->whole = true;
        c->base_fb = c->rebase = false;
    } else {                   /* 描き足しだけ: 今の絵の上に重ねる */
        for (int i = 0; i < now->count; i++) n = box_add(out, n, op_box(op_at(now, i)));
        if (redo) n = box_add(out, 0, all);
        bool room = c->whole && !c->low && !c->rebase && !heavy(c, old, DEEP_AT) && old->n + now->n <= MAX_WORDS && old->clips + now->clips <= C2D_CLIPS &&
                    grow((void **)&old->w, &old->cap, (int)(old->n + now->n), 4) && grow((void **)&old->at, &old->at_cap, old->count + now->count, 4) &&
                    grow((void **)&old->image, &old->image_cap, old->images + now->images, sizeof(c2d_image_t *));
        if (room) {            /* 一覧の続きにする: 次に全面を塗り直したとき、差だけで済む */
            memcpy(old->w + old->n, now->w, now->n * 4);
            for (int i = 0; i < now->count; i++) old->at[old->count + i] = now->at[i] + old->n;
            int clips = old->clips;
            for (int i = 0; i < now->clips; i++) {   /* 同じ形がもう表にあれば、そちらを使う */
                bool had = false;
                for (int j = 0; j < old->clips && !had; j++) had = old->clip[j].hash == now->clip[i].hash;
                if (!had) { old->clip[clips].hash = now->clip[i].hash; old->clip[clips++].at = now->clip[i].at + old->n; }
            }
            if (now->images) memcpy(old->image + old->images, now->image, (size_t)now->images * sizeof(c2d_image_t *));
            old->n += now->n; old->count += now->count; old->clips = clips; old->images += now->images;
            now->images = 0;   /* 参照は移した */
            c->base_fb = false;
        } else {
            c2d_box_t u = reach_of(now);
            bool based = base_on(c, false) && lay(c, now, u);
            c2d_list_t t = *old;
            *old = *now;
            *now = t;
            if (based) {       /* 重くなってきた: 一覧をやめて、足した分だけを画面用のメモリに重ねていく */
                c->whole = c->rebase = c->base_fb = false;
            } else {           /* その場所も無い: 色が濁るのは我慢して、あとで塗ってもらう */
                c->base_fb = !redo;
                c->whole = redo;
            }
        }
    }
    list_reset(now);
    clips_keep(c, old);        /* 切り抜いたまま次のコマへ */
    return n;
}
int c2d_commit(c2d_t *c, c2d_box_t out[C2D_BOXES]) {
    bool redo = !c->fb_ok;
    if (redo) c->behind = false; else if (c->left > 0) c->behind = true;
    c->left = c->left > 0 ? c->left : 0;
    int n = commit(c, out, redo);
    c->fb_ok = true;
    c->left = c->low ? 0 : n;
    return n;
}
void c2d_dirty(c2d_t *c) { c->fb_ok = false; }
size_t c2d_bytes(const c2d_t *c) { return c->shown.n * 4; }
int c2d_ops(const c2d_t *c) { return c->shown.count; }
int c2d_overflow(c2d_t *c) { int b = c->overflow; c->overflow = 0; return b; }
void c2d_notes(c2d_t *c, bool on) { c->notes = on; }
