/* SPDX-License-Identifier: MIT
 * 一覧を塗る。画面を数行ずつの帯に分け、帯は内蔵 RAM（24 ビット色）で仕上げてから、画面用のメモリ（16 ビット色）へ写す。
 * 形は、辺ごとに「その画素の右側をどれだけ覆うか」を足し込み、左から足し上げて濃さにする（縁がなめらか）。 */
#include <math.h>

#include "canvas2d_priv.h"
#include "canvas_font.h"

#ifndef C2D_BAND
#define C2D_BAND 8
#endif
#define BW 320                      /* 帯の幅の上限。広い紙は横にも分ける */
#define DITHER C2D_DITHER           /* グラデーションの画素の印: 16 ビットにするとき、縞が出ないよう散らす */
#define READY 0x02000000u           /* 下の 16 ビットが、もう出来上がった 16 ビット色（グラデーションや絵をじかに書いたもの）。DITHER は、上に色を重ねたとき散らすか */
static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static inline uint32_t wide(uint32_t p) {
    uint32_t r = p >> 11 & 31, g = p >> 5 & 63, b = p & 31;
    return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}
/* 24 → 16 ビット。いちばん近い色に丸める（切り捨てると、灰色に色が付く）。k: 丸める境目 */
static inline uint32_t narrow(uint32_t p, uint32_t k) {
    return ((p >> 16 & 255) * 249 + k) >> 11 << 11 | ((p >> 8 & 255) * 253 + (k >> 1)) >> 10 << 5 | ((p & 255) * 249 + k) >> 11;
}

static struct {
    uint32_t *px;                   /* BW × C2D_BAND */
    float *acc;                     /* (BW + 2) × C2D_BAND */
    uint8_t *clip;                  /* 切り抜きの濃さ。BW × C2D_BAND */
    int x0, y0, w, h;               /* 今の帯（紙の上の場所） */
    uint32_t clip_hash;             /* clip に入っている形。0: なし */
    bool clipped;
    uint8_t *al;                    /* 紙の透け具合。NULL: 不透明な紙とみなす。あるとき、px は透け具合を掛けた色 */
    bool exact;                     /* 16 ビット色をじかに書く近道を使わない（あとで 24 ビットの色が要る） */
    bool grain;                     /* 薄い色を重ねるときの端数を、画素ごとにばらして丸める（毎回同じ向きに丸めると、残像が薄いまま消えずに残る） */
    uint32_t seed;
    bool over;                      /* 重ね方を見ない（layered() が、もう 1 枚の帯に下塗りしている間） */
    const c2d_list_t *list;
} B;
static uint8_t *s_al;               /* B.al の置き場所。使うときだけ取る */
static struct { uint32_t *px; uint8_t *al; } L;   /* layered() のもう 1 枚の帯 */

static bool ready(void) {
    if (B.px) return true;
    uint32_t *px = c2d_fast32(BW * C2D_BAND * 4);   /* いつも 32 ビットで読み書きする */
    float *acc = c2d_fast((BW + 2) * C2D_BAND * sizeof(float));
    uint8_t *clip = c2d_fast(BW * C2D_BAND);
    if (!px || !acc || !clip) { c2d_free_mem(px); c2d_free_mem(acc); c2d_free_mem(clip); return false; }
    memset(acc, 0, (BW + 2) * C2D_BAND * sizeof(float));
    B.px = px; B.acc = acc; B.clip = clip;
    return true;
}

/* ---- 色を混ぜる ---- */

/* a: 0〜256 */
static inline uint32_t mix(uint32_t d, uint32_t s, uint32_t a) {
    if (d & READY) d = wide(d) | (d & DITHER);
    uint32_t rb = d & 0xff00ff, g = d & 0xff00;
    rb += (((s & 0xff00ff) - rb) * a) >> 8;
    g += (((s & 0xff00) - g) * a) >> 8;
    return (d & 0xff000000) | (rb & 0xff00ff) | (g & 0xff00);
}
static inline uint32_t mul8(uint32_t a, uint32_t b) { uint32_t t = a * b + 128; return (t + (t >> 8)) >> 8; }   /* 0〜255 どうし */
static inline uint32_t to256(uint32_t a) { return a + (a >> 7); }
/* 透け具合 a（0〜255）を掛けた色。四捨五入する（mix は切り捨てなので、何も無い所に置く薄い色が、そのたびに暗くなる） */
static inline uint32_t thin_of(uint32_t c, uint32_t a) { a = to256(a); return (((c & 0xff00ff) * a + 0x800080) >> 8 & 0xff00ff) | (((c & 0xff00) * a + 0x8000) >> 8 & 0xff00); }

static uint32_t blend_px(uint32_t d, uint32_t s, uint32_t a, int how) {   /* a: 0〜255 */
    uint32_t out = 0;
    if (d & READY) d = wide(d) | (d & DITHER);
    if (how == C2D_ERASE) return mix(d, 0, to256(a));
    for (int k = 0; k < 24; k += 8) {
        uint32_t x = d >> k & 255, y = s >> k & 255, r;
        switch (how) {
        case C2D_LIGHTER: r = x + mul8(y, a); if (r > 255) r = 255; out |= r << k; continue;
        case C2D_MULTIPLY: r = mul8(x, y); break;
        case C2D_SCREEN: r = x + y - mul8(x, y); break;
        case C2D_DARKEN: r = x < y ? x : y; break;
        case C2D_LIGHTEN: r = x > y ? x : y; break;
        default: r = y; break;
        }
        out |= ((x * (255 - a) + r * a + 127) / 255) << k;
    }
    return out | (d & 0xff000000);
}

/* ---- 塗り方（単色・グラデーション） ---- */

typedef struct {
    int kind, blend;                /* kind 0: 単色 */
    uint32_t argb;                  /* 全体の透け具合を掛けてある */
    const uint32_t *lut;            /* 256 段 */
    const uint16_t *near;           /* 不透明なら: 16 ビット色 [縦 4][横 4][256 段] */
    float p[6];
    c2d_mat_t inv;
} ink_t;

#define LUTS 6
typedef struct { uint32_t key, used; bool solid; uint32_t c[256]; uint16_t near[4][4][256]; } lut_t;
static lut_t *s_lut;
static uint32_t s_tick;

static const lut_t *lut_of(const uint32_t *stops, int n, uint32_t alpha) {
    if (!s_lut) { s_lut = c2d_calloc(LUTS, sizeof(*s_lut)); if (!s_lut) return NULL; }
    uint32_t key = 0x811c9dc5u ^ alpha;
    for (int i = 0; i < n * 2; i++) { key ^= stops[i]; key *= 0x01000193u; key ^= key >> 13; }
    if (!key) key = 1;
    int at = 0;
    for (int i = 0; i < LUTS; i++) {
        if (s_lut[i].key == key) { s_lut[i].used = ++s_tick; return &s_lut[i]; }
        if (s_lut[i].used < s_lut[at].used) at = i;
    }
    uint32_t *c = s_lut[at].c;
    s_lut[at].key = key;
    s_lut[at].used = ++s_tick;
    float pos[C2D_STOPS];
    for (int i = 0; i < n; i++) memcpy(&pos[i], &stops[i * 2], 4);
    for (int i = 0, k = 0; i < 256; i++) {
        float t = (float)i / 255;
        while (k < n && pos[k] <= t) k++;       /* k: 次の色 */
        uint32_t v;
        if (k == 0) v = stops[1];
        else if (k == n) v = stops[n * 2 - 1];
        else {
            float span = pos[k] - pos[k - 1], f = span > 0 ? (t - pos[k - 1]) / span : 1;
            uint32_t a = stops[k * 2 - 1], b = stops[k * 2 + 1];
            int q = (int)(f * 256 + 0.5f);
            v = 0;
            for (int s = 0; s < 32; s += 8) { int x = (int)(a >> s & 255), y = (int)(b >> s & 255); v |= (uint32_t)(x + (((y - x) * q) >> 8)) << s; }
        }
        c[i] = (v & 0xffffff) | mul8(v >> 24, alpha) << 24;
        s_lut[at].solid = (!i || s_lut[at].solid) && c[i] >> 24 == 255;
    }
    if (s_lut[at].solid) for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) for (int i = 0; i < 256; i++) s_lut[at].near[y][x][i] = (uint16_t)narrow(c[i], BAYER[y][x] * 128u + 64);
    return &s_lut[at];
}

static const uint32_t *ink_of(const uint32_t *op, ink_t *k) {   /* 返り値: 塗り方の続き */
    const uint32_t *w = op + C2D_HEAD;
    uint32_t alpha = op[5] & 255, flags = op[5] >> 16;
    k->blend = B.over ? C2D_OVER : (int)(op[5] >> 8 & 255);
    if (!(flags & C2D_F_GRAD)) {
        k->kind = 0;
        k->argb = (w[0] & 0xffffff) | mul8(w[0] >> 24, alpha) << 24;
        k->near = NULL;
        return w + 1;
    }
    int n = (int)w[0];
    k->kind = (int)(flags & C2D_F_KIND);
    memcpy(k->p, w + 1, 24);
    memcpy(&k->inv, w + 7, 24);
    const lut_t *t = lut_of(w + 13, n, alpha);
    if (!t) { k->kind = 0; k->argb = w[14]; return w + 13 + n * 2; }
    k->lut = t->c;
    k->near = t->solid ? &t->near[0][0][0] : NULL;
    return w + 13 + n * 2;
}

/* グラデーションの 1 行ぶんの段（0〜255。256: 塗らない）。x・y は紙の上の画素。 */
static inline int step_of(int q) { int c = q >> 12; return c < 0 ? 0 : c > 255 ? 255 : c; }
static float turn(float y, float x) {   /* atan2 の近似（誤差 0.01 度くらい）。1 周 = 1 */
    float ax = fabsf(x), ay = fabsf(y), hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax;
    if (hi < 1e-9f) return 0;
    float r = lo * c2d_inv(hi), q = r * r, a = r * (0.159146f + q * (-0.053003f + q * (0.031329f + q * (-0.019974f + q * (0.010063f + q * -0.002561f)))));
    if (ay > ax) a = 0.25f - a;
    if (x < 0) a = 0.5f - a;
    return y < 0 ? 1 - a : a;
}
static void C2D_HOT ink_row(const ink_t *k, int x, int y, int n, uint16_t *out) {
    float X = (float)x + 0.5f, Y = (float)y + 0.5f;
    float u = k->inv.a * X + k->inv.c * Y + k->inv.e, v = k->inv.b * X + k->inv.d * Y + k->inv.f;   /* 図形の座標 */
    float du = k->inv.a, dv = k->inv.b;
    const float *p = k->p;
    if (k->kind == C2D_LINEAR) {
        float dx = p[2] - p[0], dy = p[3] - p[1], l = dx * dx + dy * dy;
        if (!(l > 0)) { for (int i = 0; i < n; i++) out[i] = 256; return; }   /* 始まりと終わりが同じ: 何も塗らない */
        float t = ((u - p[0]) * dx + (v - p[1]) * dy) / l, dt = (du * dx + dv * dy) / l;
        t = t < -900 ? -900 : t > 900 ? 900 : t;       /* 64 画素ぶん進めても整数があふれない範囲 */
        dt = dt < -14 ? -14 : dt > 14 ? 14 : dt;
        int q = (int)(t * (255 * 4096)) + 2048, dq = (int)(dt * (255 * 4096));
        for (int i = 0; i < n; i++, q += dq) out[i] = (uint16_t)step_of(q);
    } else if (k->kind == C2D_RADIAL) {
        float cx = p[3] - p[0], cy = p[4] - p[1], r0 = p[2], dr = p[5] - p[2];
        if (cx * cx + cy * cy < 1e-6f) {        /* 中心が同じ（ふつう） */
            if (fabsf(dr) < 1e-6f) { for (int i = 0; i < n; i++) out[i] = 256; return; }
            float g = 255 * 4096 / dr, lim = 2000000000.0f;
            u -= p[0]; v -= p[1];
            float d = c2d_sqrt(u * u + v * v);
            for (int i = 0; i < n; i += 8) {      /* 8 画素ごとに平方根、間は直線で */
                int m = n - i < 8 ? n - i : 8;
                u += du * (float)m; v += dv * (float)m;
                float e = c2d_sqrt(u * u + v * v), qf = (d - r0) * g, df = (e - d) * g;
                qf = qf < -lim ? -lim : qf > lim ? lim : qf;
                df = df < -lim / 16 ? -lim / 16 : df > lim / 16 ? lim / 16 : df;
                int q = (int)qf + 2048, dq = m == 8 ? (int)df / 8 : (int)df / m;
                for (int j = 0; j < m; j++, q += dq) out[i + j] = (uint16_t)step_of(q);
                d = e;
            }
            return;
        }
        float a = cx * cx + cy * cy - dr * dr;
        for (int i = 0; i < n; i++, u += du, v += dv) {   /* 中心がずれた 2 つの円 */
            float px = u - p[0], py = v - p[1], b = px * cx + py * cy + r0 * dr, c = px * px + py * py - r0 * r0, t;
            if (fabsf(a) < 1e-6f) t = fabsf(b) > 1e-6f ? c / (2 * b) : -1;
            else {
                float disc = b * b - a * c;
                if (disc < 0) { out[i] = 256; continue; }
                disc = c2d_sqrt(disc);
                float ia = c2d_inv(a), hi = (b + disc) * ia, lo = (b - disc) * ia;
                if (hi < lo) { float s = hi; hi = lo; lo = s; }
                t = r0 + hi * dr >= 0 ? hi : lo;
            }
            if (r0 + t * dr < 0) { out[i] = 256; continue; }
            out[i] = (uint16_t)(t <= 0 ? 0 : t >= 1 ? 255 : (int)(t * 255 + 0.5f));
        }
    } else {
        float from = p[0] * (1 / 6.28318531f);
        u -= p[1]; v -= p[2];
        for (int i = 0; i < n; i++, u += du, v += dv) {
            float t = turn(v, u) - from;
            t -= floorf(t);
            out[i] = (uint16_t)(int)(t * 255 + 0.5f);
        }
    }
}

/* 透け具合も覚えながら塗る。色は、透け具合を掛けた形で持つ（黒の上に重ねるのと同じ計算） */
static void __attribute__((noinline)) span_al(const ink_t *k, int x, int row, int n, uint32_t cov) {
    uint32_t *d = B.px + row * BW + x;
    uint8_t *q = B.al + row * BW + x;
    if (!k->kind) {                 /* 単色 */
        uint32_t v = k->argb & 0xffffff, a = mul8(k->argb >> 24, cov);
        if (!a) return;
        if (k->blend == C2D_ERASE && a >= 255) { memset(d, 0, (size_t)n * 4); memset(q, 0, (size_t)n); return; }   /* 全面なら、帯はまだ前のごみのまま */
        if (k->blend == C2D_ERASE) {    /* 画面全体を少しずつ消していく残像でよく使う。もう何も無い所は飛ばす */
            uint32_t m = 256 - to256(a);
            for (; n--; d++, q++) {
                if (!*q) continue;
                uint32_t p = *d;
                *d = (p & 0xff000000) | ((p & 0xff00ff) * m >> 8 & 0xff00ff) | ((p & 0xff00) * m >> 8 & 0xff00);
                *q = (uint8_t)mul8(*q, 255 - a);
            }
            return;
        }
        if (a >= 255) { memset(q, 255, (size_t)n); while (n--) *d++ = v; return; }
        for (; n--; d++, q++) {
            uint32_t g = mul8(255u - *q, a);
            *d = *q ? mix(*d, v, to256(a)) : thin_of(v, a);
            *q = (uint8_t)(*q + (g ? g : *q < 255));   /* 薄い色でも、重ね続ければ必ずふさがる */
        }
        return;
    }
    uint16_t c[64];
    while (n > 0) {
        int m = n < 64 ? n : 64;
        ink_row(k, B.x0 + x, B.y0 + row, m, c);
        for (int i = 0; i < m; i++, d++, q++) {
            if (c[i] > 255) continue;
            uint32_t v = k->lut[c[i]], a = mul8(v >> 24, cov);
            if (!a) continue;
            if (k->blend == C2D_ERASE) { *d = mix(*d, 0, to256(a)); *q = (uint8_t)mul8(*q, 255 - a); continue; }
            uint32_t g = mul8(255u - *q, a);
            *d = (a >= 255 ? v & 0xffffff : *q ? mix(*d, v, to256(a)) : thin_of(v, a)) | DITHER;
            *q = (uint8_t)(*q + (g ? g : *q < 255));
        }
        x += m; n -= m;
    }
}
/* 濃さが同じ横の並び。x は帯の中の位置。 */
static void __attribute__((noinline)) C2D_HOT span(const ink_t *k, int x, int row, int n, uint32_t cov) {
    uint32_t *d = B.px + row * BW + x;
    if (B.clipped) {                /* 切り抜きの縁: 1 画素ずつ薄める */
        const uint8_t *m = B.clip + row * BW + x;
        B.clipped = false;
        for (int i = 0; i < n;) {
            int j = i + 1;
            while (j < n && m[j] == m[i]) j++;
            uint32_t c = mul8(cov, m[i]);
            if (c) span(k, x + i, row, j - i, c);
            i = j;
        }
        B.clipped = true;
        return;
    }
    if (B.al) { span_al(k, x, row, n, cov); return; }
    if (!k->kind) {
        uint32_t a = mul8(k->argb >> 24, cov), c = k->argb & 0xffffff;
        if (k->blend != C2D_OVER && k->blend != C2D_COPY) { while (n--) { *d = blend_px(*d, c, a, k->blend); d++; } return; }
        if (a >= 255) { while (n--) *d++ = c; return; }
        a = to256(a);
        if (B.grain) {
            uint32_t k = B.seed;
            for (; n--; d++) {
                uint32_t p = *d, rb = p & 0xff00ff, g = p & 0xff00, q = (k = k * 1664525u + 1013904223u) >> 24;
                rb += (((c & 0xff00ff) - rb) * a + q * 0x10001u) >> 8;
                g += (((c & 0xff00) - g) * a + (q << 8)) >> 8;
                *d = (p & 0xff000000) | (rb & 0xff00ff) | (g & 0xff00);
            }
            B.seed = k;
            return;
        }
        while (n--) { *d = mix(*d, c, a); d++; }
        return;
    }
    uint16_t c[64];
    bool over = k->blend == C2D_OVER || k->blend == C2D_COPY;
    if (k->kind == C2D_LINEAR && k->inv.a * (k->p[2] - k->p[0]) + k->inv.b * (k->p[3] - k->p[1]) == 0 && n > 2 && over) {   /* 横には変わらない: 1 行が 1 色 */
        ink_row(k, B.x0 + x, B.y0 + row, 1, c);
        if (c[0] > 255) return;
        uint32_t v = k->lut[c[0]], a = mul8(v >> 24, cov);
        v = (v & 0xffffff) | DITHER;
        if (a >= 255) while (n--) *d++ = v;
        else if (a) { a = to256(a); while (n--) { *d = mix(*d, v, a) | DITHER; d++; } }
        return;
    }
    while (n > 0) {
        int m = n < 64 ? n : 64;
        ink_row(k, B.x0 + x, B.y0 + row, m, c);
        if (cov == 255 && k->near && over && !B.exact) {   /* 不透明: 16 ビット色をじかに */
            const uint16_t *t = k->near + ((B.y0 + row) & 3) * 1024;
            for (int i = 0, at = B.x0 + x; i < m; i++, at++) if (c[i] < 256) d[i] = READY | DITHER | t[(at & 3) * 256 + c[i]];
        } else for (int i = 0; i < m; i++) {
            if (c[i] > 255) continue;
            uint32_t v = k->lut[c[i]], a = cov == 255 ? v >> 24 : mul8(v >> 24, cov);
            if (!a) continue;
            if (!over) d[i] = blend_px(d[i], v, a, k->blend) | DITHER;
            else d[i] = a >= 255 ? (v & 0xffffff) | DITHER : mix(d[i], v, to256(a)) | DITHER;
        }
        d += m; x += m; n -= m;
    }
}
/* 1 画素ずつ濃さが違う並び（文字など）。 */
static void __attribute__((noinline)) C2D_HOT mask_row(const ink_t *k, int x, int row, int n, const uint8_t *m) {
    if (!k->kind && !B.clipped && !B.al && (k->blend == C2D_OVER || k->blend == C2D_COPY)) {
        uint32_t *d = B.px + row * BW + x, c = k->argb & 0xffffff, ka = to256(k->argb >> 24);
        for (int i = 0; i < n; i++) {
            uint32_t a = m[i];
            if (!a) continue;
            a = a * ka >> 8;
            d[i] = a >= 255 ? c : mix(d[i], c, to256(a));
        }
        return;
    }
    for (int i = 0; i < n;) {
        if (!m[i]) { i++; continue; }
        int j = i + 1;
        while (j < n && m[j] == m[i]) j++;
        span(k, x + i, row, j - i, m[i]);
        i = j;
    }
}

/* ---- 形を濃さにする ---- */

typedef struct { float *acc; int stride, w, h; float x0, y0; int lo, hi, top, end; } grid_t;   /* 足し込み先。x0・y0: 左上の、紙の上の場所。lo〜hi・top〜end: 足し込みのあった範囲 */
static inline grid_t grid(float *acc, int stride, int w, int h, float x0, float y0) { return (grid_t){acc, stride, w, h, x0, y0, w, -1, h, 0}; }

static void __attribute__((noinline)) C2D_HOT edge(grid_t *g, float ax, float ay, float bx, float by) {
    float dir = 1;
    ay -= g->y0; by -= g->y0;
    if (ay == by) return;
    if (ay > by) { float t = ax; ax = bx; bx = t; t = ay; ay = by; by = t; dir = -1; }
    float bottom = (float)g->h;
    if (by <= 0 || ay >= bottom) return;
    ax -= g->x0; bx -= g->x0;
    float right = (float)g->w;
    if (ax >= right && bx >= right) return;        /* 右の外は、帯の中に影響しない */
    float slope = by - ay > 1e-4f ? (bx - ax) * c2d_inv(by - ay) : (bx - ax) / (by - ay);
    if (ay < 0) { ax -= ay * slope; ay = 0; }
    if (by > bottom) by = bottom;
    int row = (int)ay, lo = g->lo, hi = g->hi;
    float *a = g->acc + row * g->stride;
    if (row < g->top) g->top = row;
    float x = ax;
    for (; ay < by; row++, a += g->stride) {
        float ny = (float)(row + 1);
        if (ny > by) ny = by;
        float dy = ny - ay, nx = x + slope * dy, d = dy * dir;
        float l = x < nx ? x : nx, r = x < nx ? nx : x;
        ay = ny;
        x = nx;
        if (l >= right) continue;
        if (r <= 0) { a[0] += d; lo = 0; if (hi < 0) hi = 0; continue; }
        /* 帯の外にはみ出した分は、きっちり切り分ける（塗る範囲が変わっても同じ濃さになるように） */
        if (l < 0) { float q = d * l * c2d_inv(l - r); a[0] += q; d -= q; l = 0; }
        if (r > right) { d *= (right - l) * c2d_inv(r - l); r = right; }
        int i = (int)l, e = (int)r;
        if (e == i || r - (float)i <= 1) {         /* 1 画素の中 */
            float m = (l + r) * 0.5f - (float)i;
            a[i] += d - d * m;
            a[i + 1] += d * m;
            e = i;
        } else {                                   /* 横に何画素もまたぐ */
            float s = c2d_inv(r - l), f = l - (float)i, o = 1 - f, first = 0.5f * s * o * o;
            if ((float)e == r) e--;                /* e: 最後の画素 */
            float t = r - (float)e, last = 0.5f * s * t * t;
            a[i] += d * first;
            if (e == i + 1) {
                a[i + 1] += d * (1 - first - last);
            } else {
                float second = s * (1.5f - f);
                a[i + 1] += d * (second - first);
                for (int k = i + 2; k < e; k++) a[k] += d * s;
                a[e] += d * (1 - (second + (float)(e - i - 2) * s) - last);
            }
            a[e + 1] += d * last;
        }
        if (i < lo) lo = i;
        if (e + 1 > hi) hi = e + 1;
    }
    g->lo = lo;
    g->hi = hi;
    if (row > g->end) g->end = row;
}
static void __attribute__((noinline)) C2D_HOT runs_in(grid_t *g, const uint32_t *w, uint32_t runs) {
    int top = (int)g->y0, end = top + g->h;
    while (runs--) {
        uint32_t n = *w++;
        const c2d_pt_t *p = (const c2d_pt_t *)w;
        w += n * 2;
        for (uint32_t i = 0; i < n; i += 8) {   /* 8 辺ずつ。帯にかからなければ、点を読まずに飛ばす */
            uint32_t r = *w++;
            if ((int16_t)(r >> 16) <= top || (int16_t)r >= end) continue;
            uint32_t to = i + 8 < n ? i + 8 : n;
            const c2d_pt_t *q = &p[i ? i - 1 : n - 1];
            float px = q->x, py = q->y;
            for (uint32_t j = i; j < to; j++) { edge(g, px, py, p[j].x, p[j].y); px = p[j].x; py = p[j].y; }
        }
    }
}
static inline uint32_t cover(float s, bool evenodd) {
    if (s < 0) s = -s;
    if (evenodd) { s -= 2 * (float)(int)(s * 0.5f); if (s > 1) s = 2 - s; }
    return s >= 0.998f ? 255 : (uint32_t)(s * 255 + 0.5f);
}
static void __attribute__((noinline)) C2D_HOT acc_paint(const ink_t *k, bool evenodd, const grid_t *g, int x0, int x1, int y0, int y1) {
    int lo = g->lo, hi = g->hi + 1;        /* hi: 足し込みのあった最後の次 */
    if (hi <= 0) return;
    bool plain = !k->kind && !B.clipped && !B.al && (k->blend == C2D_OVER || k->blend == C2D_COPY);   /* いちばん多い単色は、ここでじかに塗る */
    uint32_t color = k->argb & 0xffffff, alpha = to256(k->argb >> 24);
    for (int row = g->top; row < g->end; row++) {
        float *a = g->acc + row * g->stride, sum = 0;
        if (row < y0 || row >= y1) { memset(a + lo, 0, (size_t)(hi - lo) * sizeof(float)); continue; }   /* 塗らない行も、足し込んだ分は消す */
        int end = hi < B.w ? hi : B.w;
        for (int x = lo; x < end;) {
            sum += a[x];
            a[x] = 0;
            int s = x++;
            while (x < end && *(const uint32_t *)(const void *)&a[x] == 0) x++;
            uint32_t c = cover(sum, evenodd);
            if (!c) continue;
            int l = s < x0 ? x0 : s, r = x >= end ? x1 : x > x1 ? x1 : x;   /* 最後の濃さは、右の端まで続く */
            if (r <= l) continue;
            if (!plain) { span(k, l, row, r - l, c); continue; }
            uint32_t *d = B.px + row * BW + l, *e = B.px + row * BW + r, m = to256(c) * alpha >> 8;
            if (m >= 256) do *d = color; while (++d < e);
            else do *d = mix(*d, color, m); while (++d < e);
        }
        for (int x = end; x < hi; x++) a[x] = 0;
    }
}

/* 切り抜きの道を、今の帯の濃さにしておく。 */
static void clip_set(uint32_t hash) {
    if (!hash) { B.clipped = false; return; }
    if (B.clip_hash == hash) { B.clipped = true; return; }
    memset(B.clip, 255, BW * C2D_BAND);
    B.clip_hash = hash;
    for (int depth = 0; hash && depth < 16; depth++) {
        const uint32_t *op = NULL;
        for (int i = 0; i < B.list->clips; i++) if (B.list->clip[i].hash == hash) op = B.list->w + B.list->clip[i].at;
        if (!op) break;
        const uint32_t *w = op + C2D_HEAD;
        hash = w[0];
        bool evenodd = w[1] >> 31;
        grid_t g = grid(B.acc, BW + 2, B.w, B.h, (float)B.x0, (float)B.y0);
        runs_in(&g, w + 2, w[1] & 0x7fffffff);
        for (int row = 0; row < B.h; row++) {
            float *a = B.acc + row * (BW + 2), sum = 0;
            uint8_t *m = B.clip + row * BW;
            for (int x = 0; x < B.w; x++) {
                sum += a[x];
                a[x] = 0;
                m[x] = (uint8_t)mul8(m[x], cover(sum, evenodd));
            }
            a[B.w] = a[B.w + 1] = 0;
        }
    }
    B.clipped = true;
}

/* ---- 影 ---- */

typedef struct { uint32_t key, used; int x, y, w, h, scale; uint8_t *a; size_t bytes; } shade_t;   /* x・y: 紙の上の場所、w・h: 粗い紙の大きさ、scale: 粗さ */
#define SHADES 24
#define SHADE_BYTES (200 * 1024)
static shade_t s_shade[SHADES];
static size_t s_shade_bytes;

static void blur_rows(uint8_t *a, uint8_t *t, int w, int h, int r) {   /* 横に 1 回ならす。t: w バイト */
    uint32_t k = 65536 / (uint32_t)(2 * r + 1);
    for (int y = 0; y < h; y++, a += w) {
        uint32_t sum = 0;
        memcpy(t, a, (size_t)w);
        for (int x = 0; x < r && x < w; x++) sum += t[x];
        for (int x = 0; x < w; x++) {
            if (x + r < w) sum += t[x + r];
            a[x] = (uint8_t)((sum * k + 32768) >> 16);
            if (x - r >= 0) sum -= t[x - r];
        }
    }
}
static void blur_cols(uint8_t *a, int w, int h, int r, uint8_t *ring, uint16_t *sum) {   /* 縦。ring: w × (2r+1) に、書き換える前の行を取っておく */
    uint32_t k = 65536 / (uint32_t)(2 * r + 1);
    int n = 2 * r + 1;
    memset(sum, 0, (size_t)w * 2);
    memset(ring, 0, (size_t)(w * n));
    for (int y = -r; y < h; y++) {
        uint8_t *slot = ring + ((y + r) % n) * w;         /* y - r - 1 行目が入っている */
        const uint8_t *in = y + r < h ? a + (y + r) * w : NULL;
        for (int x = 0; x < w; x++) sum[x] = (uint16_t)(sum[x] - slot[x] + (in ? in[x] : 0));
        if (in) memcpy(slot, in, (size_t)w); else memset(slot, 0, (size_t)w);
        if (y >= 0) { uint8_t *o = a + y * w; for (int x = 0; x < w; x++) o[x] = (uint8_t)((sum[x] * k + 32768) >> 16); }
    }
}

typedef struct { const uint32_t *w; uint32_t runs; const c2d_poly_t *q; } form_t;   /* 一覧の中の道か、折れ線の束 */
/* 道を 1/scale に縮めて足し込む（影の下絵） */
static void runs_small(grid_t *g, const uint32_t *w, uint32_t runs, float k) {
    while (runs--) {
        uint32_t n = *w++;
        const c2d_pt_t *p = (const c2d_pt_t *)w;
        float px = p[n - 1].x * k, py = p[n - 1].y * k;
        for (uint32_t i = 0; i < n; i++) { float x = p[i].x * k, y = p[i].y * k; edge(g, px, py, x, y); px = x; py = y; }
        w += n * 2 + (n + 7) / 8;
    }
}
static void form_mask(const form_t *f, bool evenodd, c2d_box_t box, int scale, uint8_t *out) {   /* box: 縮めたあとの範囲 */
    int w = box.x1 - box.x0, h = box.y1 - box.y0;
    size_t bytes = ((size_t)w + 2) * C2D_BAND * sizeof(float);
    float *acc = w + 2 <= BW + 2 && B.acc ? B.acc : c2d_malloc(bytes);
    if (!acc) return;
    if (acc != B.acc) memset(acc, 0, bytes);
    for (int y = 0; y < h; y += C2D_BAND) {
        int m = h - y < C2D_BAND ? h - y : C2D_BAND;
        grid_t g = grid(acc, w + 2, w, m, box.x0, (float)(box.y0 + y));
        if (f->w && scale > 1) runs_small(&g, f->w, f->runs, 1 / (float)scale);
        else if (f->w) runs_in(&g, f->w, f->runs);
        else {
            const c2d_pt_t *p = f->q->p;
            for (int i = 0; i < f->q->lines; p += f->q->len[i].n, i++) {
                uint32_t n = f->q->len[i].n;
                if (n < 3) continue;
                for (uint32_t j = 0, k = n - 1; j < n; k = j++) edge(&g, p[k].x, p[k].y, p[j].x, p[j].y);
            }
        }
        for (int i = 0; i < m; i++) {
            float *a = acc + i * (w + 2), sum = 0;
            uint8_t *o = out + (y + i) * w;
            for (int x = 0; x < w; x++) { sum += a[x]; a[x] = 0; o[x] = (uint8_t)cover(sum, evenodd); }
            a[w] = a[w + 1] = 0;
        }
    }
    if (acc != B.acc) c2d_free_mem(acc);
}
void c2d_poly_mask(const c2d_poly_t *q, c2d_box_t box, uint8_t *out) { form_mask(&(form_t){NULL, 0, q}, false, box, 1, out); }

/* 図形 op の濃さを、1/scale の紙に写す。box: 縮めたあとの範囲 */
static void shape_mask(const uint32_t *op, c2d_box_t box, int scale, uint8_t *out) {
    int w = box.x1 - box.x0, h = box.y1 - box.y0, type = (int)(op[1] >> 24);
    ink_t k;
    memset(out, 0, (size_t)(w * h));
    if (type == C2D_OP_PATH) {
        const uint32_t *p = ink_of(op, &k);
        form_mask(&(form_t){p + 1, *p & 0x7fffffff, NULL}, *p >> 31, box, scale, out);
    } else if (type == C2D_OP_RECT) {
        float r[4];
        memcpy(r, ink_of(op, &k), 16);
        c2d_pt_t p[4] = {{r[0], r[1]}, {r[2], r[1]}, {r[2], r[3]}, {r[0], r[3]}};
        for (int i = 0; i < 4; i++) { p[i].x /= (float)scale; p[i].y /= (float)scale; }
        c2d_run_t one = {4, true};
        c2d_poly_t q = {.p = p, .n = 4, .len = &one, .lines = 1};
        form_mask(&(form_t){NULL, 0, &q}, false, box, 1, out);
    } else if (type == C2D_OP_IMAGE) {     /* 絵の、透けていない所の形 */
        const uint32_t *p = op + C2D_HEAD;
        const c2d_image_t *im = NULL;
        for (int i = 0; i < B.list->images && !im; i++) if (B.list->image[i]->id == p[0]) im = B.list->image[i];
        float src[4];
        c2d_mat_t m;
        memcpy(src, p + 2, 16);
        memcpy(&m, p + 6, 24);
        for (int y = 0; im && y < h; y++) for (int x = 0; x < w; x++) {
            float X = ((float)(box.x0 + x) + 0.5f) * (float)scale, Y = ((float)(box.y0 + y) + 0.5f) * (float)scale, u = m.a * X + m.c * Y + m.e, v = m.b * X + m.d * Y + m.f;
            if (u < fmaxf(src[0], 0) || v < fmaxf(src[1], 0) || u >= fminf(src[0] + src[2], (float)im->w) || v >= fminf(src[1] + src[3], (float)im->h)) continue;
            out[y * w + x] = im->alpha ? im->alpha[(int)v * im->w + (int)u] : 255;
        }
    } else if (type == C2D_OP_TEXT) {
        const uint32_t *p = ink_of(op, &k);
        float px;
        memcpy(&px, p, 4);
        uint32_t look = p[1];
        int n = (int)p[2], sq = scale * scale;
        p += 3;
        uint16_t *sum = scale > 1 ? c2d_calloc((size_t)(w * h), 2) : NULL;   /* 粗い 1 画素に入る濃さを足す */
        if (scale > 1 && !sum) return;
        for (int i = 0; i < n; i++, p += 2) {
            int qx = (int16_t)p[1], gy = (int16_t)(p[1] >> 16);
            const font_mask_t *g = font_mask(p[0], look, px, qx & 3);
            if (!g) continue;
            int ox = (qx >> 2) + g->x - box.x0 * scale, oy = gy + g->y - box.y0 * scale;
            for (int y = 0; y < g->h; y++) {
                int Y = oy + y < 0 ? -1 : (oy + y) / scale;
                if (Y < 0 || Y >= h) continue;
                const uint8_t *s = g->a + y * g->w;
                for (int x = 0; x < g->w; x++) {
                    int X = ox + x < 0 ? -1 : (ox + x) / scale;
                    if (!s[x] || X < 0 || X >= w) continue;
                    if (sum) sum[Y * w + X] = (uint16_t)(sum[Y * w + X] + s[x]);
                    else if (s[x] > out[Y * w + X]) out[Y * w + X] = s[x];
                }
            }
        }
        if (sum) for (int i = 0; i < w * h; i++) { int v = sum[i] / sq; out[i] = (uint8_t)(v > 255 ? 255 : v); }
        c2d_free_mem(sum);
    }
}

static int floor_div(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static const shade_t *shade_of(const uint32_t *op) {
    int slot = -1;
    for (int i = 0; i < SHADES; i++) {
        if (s_shade[i].a && s_shade[i].key == op[0]) { s_shade[i].used = ++s_tick; return &s_shade[i]; }
        if (slot < 0 || (s_shade[slot].a && (!s_shade[i].a || s_shade[i].used < s_shade[slot].used))) slot = i;
    }
    const uint32_t *w = op + C2D_HEAD, *shape = op + (op[1] & 0xffffff);
    float sigma, dx, dy;
    memcpy(&sigma, w + 1, 4); memcpy(&dx, w + 2, 4); memcpy(&dy, w + 3, 4);
    /* ぼけた絵に細かさは要らない。粗い紙で作ると、画素の数が 1/4・1/16 で済む */
    int scale = sigma >= 5 ? 4 : sigma >= 2.4f ? 2 : 1, r = (int)(sigma / (float)scale * 0.94f + 0.5f), pad = r * 3 + 1;   /* 3 回ならすとガウスに近い */
    int ox = (int)roundf(dx), oy = (int)roundf(dy);
    c2d_box_t b = {(int16_t)op[2], (int16_t)(op[2] >> 16), (int16_t)op[3], (int16_t)(op[3] >> 16)};
    c2d_box_t big = {(int16_t)(floor_div(b.x0 - ox, scale) - pad), (int16_t)(floor_div(b.y0 - oy, scale) - pad), (int16_t)(floor_div(b.x1 - ox, scale) + 1 + pad), (int16_t)(floor_div(b.y1 - oy, scale) + 1 + pad)};
    int W = big.x1 - big.x0, H = big.y1 - big.y0;
    size_t need = (size_t)(W * H);
    if (need > 200 * 1024) return NULL;
    while (s_shade_bytes + need > SHADE_BYTES) {   /* 古いものから捨てる */
        int old = -1;
        for (int i = 0; i < SHADES; i++) if (s_shade[i].a && (old < 0 || s_shade[i].used < s_shade[old].used)) old = i;
        if (old < 0) break;
        s_shade_bytes -= s_shade[old].bytes;
        c2d_free_mem(s_shade[old].a);
        s_shade[old] = (shade_t){0};
        slot = old;
    }
    if (s_shade[slot].a) { s_shade_bytes -= s_shade[slot].bytes; c2d_free_mem(s_shade[slot].a); s_shade[slot] = (shade_t){0}; }
    uint8_t *a = c2d_malloc(need);
    if (!a) return NULL;
    shape_mask(shape, big, scale, a);
    if (r > 0) {
        /* ならしは内蔵 RAM の足し込み用の場所を借りると速い。入らなければ PSRAM で */
        size_t line = (size_t)W * (size_t)(2 * r + 4), room = (BW + 2) * C2D_BAND * sizeof(float);
        bool fast = need + line + (size_t)W * 2 + 8 <= room;
        uint8_t *t = fast ? (uint8_t *)B.acc : c2d_malloc(line + (size_t)W * 2 + 8);
        if (t) {
            uint16_t *sum = (uint16_t *)(void *)t;
            uint8_t *ring = t + (size_t)W * 2, *m = a;
            if (fast) { m = ring + line; memcpy(m, a, need); }
            for (int i = 0; i < 3; i++) { blur_rows(m, ring, W, H, r); blur_cols(m, W, H, r, ring, sum); }
            if (fast) { memcpy(a, m, need); memset(B.acc, 0, room); } else c2d_free_mem(t);
        }
    }
    s_shade[slot] = (shade_t){op[0], ++s_tick, big.x0 * scale + ox, big.y0 * scale + oy, W, H, scale, a, need};
    s_shade_bytes += need;
    return &s_shade[slot];
}
/* 粗い影の 1 行を、なめらかに伸ばす。x・y: 影の左上から見た画素 */
static void C2D_HOT shade_row(const shade_t *s, int x, int y, int n, uint8_t *out) {
    if (s->scale == 1) { memcpy(out, s->a + y * s->w + x, (size_t)n); return; }
    int k = s->scale, qy = (2 * y + 1) * 128 / k - 128, iy = qy >> 8, fy = qy & 255;
    if (iy < 0) { iy = 0; fy = 0; }
    int jy = iy + 1 < s->h ? iy + 1 : iy;
    const uint8_t *a = s->a + iy * s->w, *b = s->a + jy * s->w;
    int qx = (2 * x + 1) * 128 / k - 128, dq = 256 / k, last = -2, v0 = 0, v1 = 0;
    for (int i = 0; i < n; i++, qx += dq) {
        int ix = qx >> 8, fx = qx & 255;
        if (ix != last) {
            int l = ix < 0 ? 0 : ix, r = ix + 1 < s->w ? ix + 1 : s->w - 1;
            if (l > r) l = r;
            v0 = a[l] * (256 - fy) + b[l] * fy;
            v1 = a[r] * (256 - fy) + b[r] * fy;
            last = ix;
        }
        out[i] = (uint8_t)((v0 * (256 - fx) + v1 * fx) >> 16);
    }
}
void c2d_paint_drop_cache(void) {
    for (int i = 0; i < SHADES; i++) { c2d_free_mem(s_shade[i].a); s_shade[i] = (shade_t){0}; }
    s_shade_bytes = 0;
}

/* ---- 1 つずつ塗る ---- */

static inline void put_px(uint32_t *d, uint8_t *al, uint32_t c, uint32_t a, int blend) {   /* 絵の 1 画素。a: 0〜255 */
    if (blend == C2D_PUT) { *d = a >= 255 ? c : thin_of(c, a); if (al) *al = (uint8_t)a; return; }
    if (!a) return;
    if (al) {
        if (blend == C2D_ERASE) { *d = mix(*d, 0, to256(a)); *al = (uint8_t)mul8(*al, 255 - a); return; }
        *d = a >= 255 ? c : *al ? mix(*d, c, to256(a)) : thin_of(c, a);
        *al = (uint8_t)(*al + mul8(255u - *al, a));
        return;
    }
    *d = blend != C2D_OVER && blend != C2D_COPY ? blend_px(*d, c, a, blend) : a >= 255 ? c : mix(*d, c, to256(a));
}
/* 4 画素を混ぜる。透けた画素の色が、にじみ出ないように、濃さで重みを付ける */
static uint32_t four(const uint16_t *r0, const uint16_t *r1, const uint8_t *a0, const uint8_t *a1, int u0, int u1, uint32_t wu, uint32_t wv, uint32_t *a) {
    uint32_t w0 = a0[u0] * (256 - wu) * (256 - wv), w1 = a0[u1] * wu * (256 - wv), w2 = a1[u0] * (256 - wu) * wv, w3 = a1[u1] * wu * wv, t = w0 + w1 + w2 + w3;
    *a = t >> 16;
    if (!*a) return 0;
    uint32_t p0 = wide(r0[u0]), p1 = wide(r0[u1]), p2 = wide(r1[u0]), p3 = wide(r1[u1]), q = t >> 8, c = 0;
    w0 >>= 8; w1 >>= 8; w2 >>= 8; w3 >>= 8;
    for (int s = 0; s < 24; s += 8) { uint32_t k = ((p0 >> s & 255) * w0 + (p1 >> s & 255) * w1 + (p2 >> s & 255) * w2 + (p3 >> s & 255) * w3) / q; c |= (k > 255 ? 255 : k) << s; }
    return c;
}
static inline int64_t fix(float v) { return (int64_t)floorf(v * 65536 + 0.5f); }
/* 絵の中の場所は、紙の左上から数えた固定小数（1/65536 画素）で決める。塗る範囲がどこから始まっても、同じ画素は同じ色になる */
static void C2D_HOT paint_image(const uint32_t *op, int x0, int x1, int y0, int y1) {
    const uint32_t *w = op + C2D_HEAD;
    const c2d_image_t *im = NULL;
    for (int i = 0; i < B.list->images && !im; i++) if (B.list->image[i]->id == w[0]) im = B.list->image[i];
    if (!im) return;
    float src[4];
    c2d_mat_t m;
    memcpy(src, w + 2, 16);
    memcpy(&m, w + 6, 24);
    uint32_t alpha = op[5] & 255;
    int blend = B.over ? C2D_OVER : (int)(op[5] >> 8 & 255);
    bool simple = alpha == 255 && !B.clipped && (blend == C2D_OVER || blend == C2D_COPY || blend == C2D_PUT), level = m.b == 0 && m.c == 0;   /* simple: 透けていない画素は、そのまま置くだけ */
    int64_t A = fix(m.a), Bx = fix(m.b), Cy = fix(m.c), D = fix(m.d), E = fix(m.e) + (A + Cy) / 2, F = fix(m.f) + (Bx + D) / 2;
    int32_t lx = (int32_t)fix(fmaxf(src[0], 0)), ly = (int32_t)fix(fmaxf(src[1], 0)), hx = (int32_t)fix(fminf(src[0] + src[2], (float)im->w)), hy = (int32_t)fix(fminf(src[1] + src[3], (float)im->h));
    bool even = level && A == 65536 && D == 65536 && fabsf(m.e - roundf(m.e)) < 1e-3f && fabsf(m.f - roundf(m.f)) < 1e-3f, smooth = w[1] && !even;
    if (even) { E = (int64_t)roundf(m.e) * 65536 + 32768; F = (int64_t)roundf(m.f) * 65536 + 32768; }
    for (int row = y0; row < y1; row++) {
        int64_t X = B.x0 + x0, Y = B.y0 + row, U = E + A * X + Cy * Y, V = F + Bx * X + D * Y;
        uint32_t *d = B.px + row * BW + x0, *end = B.px + row * BW + x1;
        const uint8_t *cl = B.clipped ? B.clip + row * BW + x0 : NULL;
        uint8_t *al = B.al ? B.al + row * BW + x0 : NULL;
        if (level) {                               /* 絵にかからない行と、左右のはみ出しは、先に除く */
            if (V < ly || V >= hy) continue;
            while (d < end && (U < lx || U >= hx)) { U += A; d++; if (cl) cl++; if (al) al++; }
            while (end > d && (U + A * (end - d - 1) < lx || U + A * (end - d - 1) >= hx)) end--;
        }
        if (even) {                                /* 拡大も回転もなし */
            const uint16_t *s = im->px + (V >> 16) * im->w + (U >> 16);
            const uint8_t *sa = im->alpha ? im->alpha + (V >> 16) * im->w + (U >> 16) : NULL;
            if (simple && !sa) {
                if (al) memset(al, 255, (size_t)(end - d));
                if (al || B.exact) while (d < end) *d++ = wide(*s++);
                else while (d < end) *d++ = READY | *s++;
                continue;
            }
            for (; d < end; d++, s++) {
                uint32_t a = sa ? mul8(alpha, *sa++) : alpha;
                uint8_t *q = al ? al++ : NULL;
                if (cl && !(a = mul8(a, *cl++))) continue;
                put_px(d, q, wide(*s), a, blend);
            }
            continue;
        }
        int32_t u = (int32_t)U, v = (int32_t)V, du = (int32_t)A, dv = (int32_t)Bx;
        if (smooth && level && !im->alpha) {       /* 縦に混ぜた左右の 2 画素を取っておき、横に混ぜる。拡大した絵は、同じ 2 画素が続く */
            int32_t fv = v - 32768;
            int iv = fv >> 16, last = INT32_MIN, v0 = iv < 0 ? 0 : iv, v1 = iv + 1 >= im->h ? im->h - 1 : iv + 1;
            uint32_t wv = (uint32_t)fv >> 8 & 255, l = 0, r = 0;
            const uint16_t *r0 = im->px + v0 * im->w, *r1 = im->px + v1 * im->w;
            for (; d < end; d++, u += du) {
                int32_t fu = u - 32768;
                int iu = fu >> 16;
                if (iu != last) {
                    int u0 = iu < 0 ? 0 : iu, u1 = iu + 1 >= im->w ? im->w - 1 : iu + 1;
                    l = iu == last + 1 ? r : mix(wide(r0[u0]), wide(r1[u0]), wv);
                    r = mix(wide(r0[u1]), wide(r1[u1]), wv);
                    last = iu;
                }
                uint32_t c = mix(l, r, (uint32_t)fu >> 8 & 255), a = alpha;
                uint8_t *q = al ? al++ : NULL;
                if (simple) { *d = c; if (q) *q = 255; continue; }
                if (cl && !(a = mul8(a, *cl++))) continue;
                put_px(d, q, c, a, blend);
            }
            continue;
        }
        for (; d < end; d++, u += du, v += dv) {
            uint32_t a = alpha, c;
            uint8_t *q = al ? al++ : NULL;
            if (cl && !(a = mul8(a, *cl++))) continue;
            if (u < lx || v < ly || u >= hx || v >= hy) continue;
            if (!smooth) {
                int i = (v >> 16) * im->w + (u >> 16);
                c = wide(im->px[i]);
                if (im->alpha) a = mul8(a, im->alpha[i]);
            } else {                               /* まわりの 4 画素を混ぜる */
                int32_t fu = u - 32768, fv = v - 32768;
                int iu = fu >> 16, iv = fv >> 16;
                uint32_t wu = (uint32_t)fu >> 8 & 255, wv = (uint32_t)fv >> 8 & 255;
                int u0 = iu < 0 ? 0 : iu, u1 = iu + 1 >= im->w ? im->w - 1 : iu + 1, v0 = iv < 0 ? 0 : iv, v1 = iv + 1 >= im->h ? im->h - 1 : iv + 1;
                const uint16_t *r0 = im->px + v0 * im->w, *r1 = im->px + v1 * im->w;
                const uint8_t *a0 = im->alpha ? im->alpha + v0 * im->w : NULL, *a1 = im->alpha ? im->alpha + v1 * im->w : NULL;
                if (!a0 || (a0[u0] & a0[u1] & a1[u0] & a1[u1]) == 255) c = mix(mix(wide(r0[u0]), wide(r0[u1]), wu), mix(wide(r1[u0]), wide(r1[u1]), wu), wv);
                else {
                    uint32_t t;
                    c = four(r0, r1, a0, a1, u0, u1, wu, wv, &t);
                    if (!t) { if (blend == C2D_PUT) { *d = 0; if (q) *q = 0; } continue; }
                    a = mul8(a, t);
                }
            }
            put_px(d, q, c, a, blend);
        }
    }
}

static void paint_rect(const ink_t *k, const float *r, int x0, int x1, int y0, int y1) {
    float ax = r[0] - (float)B.x0, bx = r[2] - (float)B.x0, ay = r[1] - (float)B.y0, by = r[3] - (float)B.y0;
    if (ax > (float)x0 + 1) x0 = ax < (float)x1 ? (int)ax : x1;      /* 範囲が形より広いことがある（形の外側まで変わる重ね方） */
    if (bx < (float)x1 - 1) x1 = bx > (float)x0 ? (int)ceilf(bx) : x0;
    for (int row = y0; row < y1; row++) {
        float cy = fminf(by, (float)(row + 1)) - fmaxf(ay, (float)row);
        if (cy <= 0) continue;
        int l = x0, e = x1;
        /* 左右の端の、欠けた画素 */
        if (l < e && ax > (float)l) { float c = fminf(bx, (float)(l + 1)) - ax; if (c > 0) span(k, l, row, 1, cover(c * cy, false)); l++; }
        if (l < e && bx < (float)e) { float c = bx - fmaxf(ax, (float)(e - 1)); e--; if (c > 0) span(k, e, row, 1, cover(c * cy, false)); }
        if (e > l) span(k, l, row, e - l, cover(cy, false));
    }
}

/* 1 つを、帯の中の x0〜x1・y0〜y1 に塗る */
static void paint_op(const uint32_t *op, int x0, int x1, int y0, int y1) {
    ink_t k;
    switch (op[1] >> 24) {
    case C2D_OP_RECT: { float r[4]; memcpy(r, ink_of(op, &k), 16); paint_rect(&k, r, x0, x1, y0, y1); break; }
    case C2D_OP_CLEAR: { float r[4]; memcpy(r, ink_of(op, &k), 16); k = (ink_t){.argb = 0xff000000u, .blend = B.al ? C2D_ERASE : C2D_OVER}; paint_rect(&k, r, x0, x1, y0, y1); break; }
    case C2D_OP_PATH: {
        const uint32_t *p = ink_of(op, &k);
        grid_t g = grid(B.acc, BW + 2, B.w, B.h, (float)B.x0, (float)B.y0);
        runs_in(&g, p + 1, *p & 0x7fffffff);
        acc_paint(&k, *p >> 31, &g, x0, x1, y0, y1);
        break;
    }
    case C2D_OP_TEXT: {
        const uint32_t *p = ink_of(op, &k);
        float px;
        memcpy(&px, p, 4);
        uint32_t look = p[1];
        int n = (int)p[2];
        p += 3;
        for (int j = 0; j < n; j++, p += 2) {
            int qx = (int16_t)p[1], gy = (int16_t)(p[1] >> 16);
            const font_mask_t *m = font_mask(p[0], look, px, qx & 3);
            if (!m) continue;
            int ox = (qx >> 2) + m->x - B.x0, oy = gy + m->y - B.y0;
            int sx = ox < x0 ? x0 - ox : 0, ex = ox + m->w > x1 ? x1 - ox : m->w;
            if (ex <= sx) continue;
            for (int row = oy < y0 ? y0 : oy; row < y1 && row < oy + m->h; row++) mask_row(&k, ox + sx, row, ex - sx, m->a + (row - oy) * m->w + sx);
        }
        break;
    }
    case C2D_OP_IMAGE: paint_image(op, x0, x1, y0, y1); break;
    case C2D_OP_SHADOW: {
        const shade_t *s = shade_of(op);
        if (!s) break;
        uint32_t c = op[C2D_HEAD];
        k = (ink_t){.argb = (c & 0xffffff) | mul8(c >> 24, op[5] & 255) << 24, .blend = B.over ? C2D_OVER : (int)(op[5] >> 8 & 255)};
        int w = s->w * s->scale, h = s->h * s->scale, ox = B.x0 - s->x, oy = B.y0 - s->y;
        uint8_t line[BW];
        for (int row = y0; row < y1; row++) {
            int sy = oy + row;
            if (sy < 0 || sy >= h) continue;
            int l0 = x0 + ox < 0 ? -ox : x0, r0 = x1 + ox > w ? w - ox : x1;
            if (r0 > l0) {
                shade_row(s, ox + l0, sy, r0 - l0, line);
                mask_row(&k, l0, row, r0 - l0, line);
                for (uint32_t *d = B.px + row * BW + l0, *e = d + r0 - l0; d < e; d++) if (!(*d & READY)) *d |= DITHER;
            }
        }
        break;
    }
    default: break;
    }
}

/* ---- 重ね方（globalCompositeOperation）のうち、下の透け具合や色どうしの計算が要るもの ---- */

static float lum(const float c[3]) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; }
static float sat(const float c[3]) { return fmaxf(c[0], fmaxf(c[1], c[2])) - fminf(c[0], fminf(c[1], c[2])); }
static void set_lum(float c[3], float l) {
    float d = l - lum(c);
    for (int i = 0; i < 3; i++) c[i] += d;
    float n = fminf(c[0], fminf(c[1], c[2])), x = fmaxf(c[0], fmaxf(c[1], c[2]));
    l = lum(c);
    if (n < 0) for (int i = 0; i < 3; i++) c[i] = l + (c[i] - l) * l / (l - n);
    if (x > 1) for (int i = 0; i < 3; i++) c[i] = l + (c[i] - l) * (1 - l) / (x - l);
}
static void set_sat(float c[3], float s) {
    float n = fminf(c[0], fminf(c[1], c[2])), x = fmaxf(c[0], fmaxf(c[1], c[2]));
    for (int i = 0; i < 3; i++) c[i] = x > n ? (c[i] - n) * s / (x - n) : 0;
}
static float blend_one(int how, float b, float s) {   /* 色どうしの混ぜ方（W3C Compositing and Blending）。b: 下、s: 上 */
    switch (how) {
    case C2D_MULTIPLY: return b * s;
    case C2D_SCREEN: return b + s - b * s;
    case C2D_OVERLAY: return b <= 0.5f ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
    case C2D_DARKEN: return fminf(b, s);
    case C2D_LIGHTEN: return fmaxf(b, s);
    case C2D_DODGE: return b <= 0 ? 0 : s >= 1 ? 1 : fminf(1, b / (1 - s));
    case C2D_BURN: return b >= 1 ? 1 : s <= 0 ? 0 : 1 - fminf(1, (1 - b) / s);
    case C2D_HARD: return s <= 0.5f ? 2 * b * s : 1 - 2 * (1 - b) * (1 - s);
    case C2D_SOFT: return s <= 0.5f ? b - (1 - 2 * s) * b * (1 - b) : b + (2 * s - 1) * ((b <= 0.25f ? ((16 * b - 12) * b + 4) * b : sqrtf(b)) - b);
    case C2D_DIFFERENCE: return fabsf(b - s);
    case C2D_EXCLUSION: return b + s - 2 * b * s;
    default: return s;
    }
}
/* s・d: 透け具合（as・ab）を掛けた色。返りも同じ形 */
static uint32_t compose(int how, uint32_t s, uint32_t as, uint32_t d, uint32_t ab, uint32_t *ao) {
    uint32_t fa = 255, fb = 0, out = 0;
    switch (how) {
    case C2D_IN: fa = ab; break;
    case C2D_OUT: fa = 255 - ab; break;
    case C2D_ATOP: fa = ab; fb = 255 - as; break;
    case C2D_UNDER: fa = 255 - ab; fb = 255; break;
    case C2D_KEEP_IN: fa = 0; fb = as; break;
    case C2D_KEEP_ATOP: fa = 255 - ab; fb = as; break;
    case C2D_XOR: fa = 255 - ab; fb = 255 - as; break;
    case C2D_ERASE: fa = 0; fb = 255 - as; break;
    case C2D_LIGHTER: fb = 255; break;
    case C2D_COPY: break;
    default: {
        float cs[3], cb[3], r[3], A = (float)as / 255, G = (float)ab / 255;
        for (int i = 0; i < 3; i++) {
            cs[i] = as ? fminf(1, (float)(s >> (16 - 8 * i) & 255) / (float)as) : 0;
            cb[i] = ab ? fminf(1, (float)(d >> (16 - 8 * i) & 255) / (float)ab) : 0;
        }
        if (how == C2D_HUE) { memcpy(r, cs, sizeof(r)); set_sat(r, sat(cb)); set_lum(r, lum(cb)); }
        else if (how == C2D_SATURATION) { memcpy(r, cb, sizeof(r)); set_sat(r, sat(cs)); set_lum(r, lum(cb)); }
        else if (how == C2D_COLOR) { memcpy(r, cs, sizeof(r)); set_lum(r, lum(cb)); }
        else if (how == C2D_LUMINOSITY) { memcpy(r, cb, sizeof(r)); set_lum(r, lum(cs)); }
        else for (int i = 0; i < 3; i++) r[i] = blend_one(how, cb[i], cs[i]);
        for (int i = 0; i < 3; i++) {
            float v = cs[i] * A * (1 - G) + cb[i] * G * (1 - A) + A * G * r[i];
            out = out << 8 | (uint32_t)(fmaxf(0, fminf(1, v)) * 255 + 0.5f);
        }
        *ao = as + ab - mul8(as, ab);
        return out;
    }
    }
    for (int i = 0; i < 24; i += 8) { uint32_t v = mul8(s >> i & 255, fa) + mul8(d >> i & 255, fb); out |= (v > 255 ? 255 : v) << i; }
    *ao = mul8(as, fa) + mul8(ab, fb);
    if (*ao > 255) *ao = 255;
    return out;
}
/* 形を別の帯に描いてから、画素ごとに重ねる。形の外側まで変わる重ね方（source-in・copy など）では、x0〜y1 が切り抜きの範囲いっぱいになっている */
static void __attribute__((noinline)) layered(const uint32_t *op, int how, int x0, int x1, int y0, int y1) {
    if (!L.px) L.px = c2d_malloc(BW * C2D_BAND * 4);
    if (!L.al) L.al = c2d_malloc(BW * C2D_BAND);
    if (!L.px || !L.al) return;
    for (int row = y0; row < y1; row++) { memset(L.px + row * BW + x0, 0, (size_t)(x1 - x0) * 4); memset(L.al + row * BW + x0, 0, (size_t)(x1 - x0)); }
    uint32_t *px = B.px;
    uint8_t *al = B.al;
    bool clipped = B.clipped, exact = B.exact;
    B.px = L.px; B.al = L.al; B.clipped = false; B.exact = B.over = true;
    paint_op(op, x0, x1, y0, y1);
    B.px = px; B.al = al; B.clipped = clipped; B.exact = exact; B.over = false;
    bool wide_reach = how == C2D_IN || how == C2D_OUT || how == C2D_KEEP_IN || how == C2D_KEEP_ATOP || how == C2D_COPY;
    for (int row = y0; row < y1; row++) for (int i = row * BW + x0, e = row * BW + x1; i < e; i++) {
        uint32_t as = L.al[i], cov = clipped ? B.clip[i] : 255;
        if (!cov || (!as && !wide_reach)) continue;
        uint32_t d = px[i], ab = al ? al[i] : 255, ao;
        if (d & READY) d = wide(d) | (d & DITHER);
        uint32_t c = compose(how, L.px[i] & 0xffffff, as, d & 0xffffff, ab, &ao);
        if (cov < 255) { c = mix(d & 0xffffff, c, to256(cov)); ao = ab + (((ao - ab) * to256(cov)) >> 8); }
        px[i] = c | ((d | L.px[i]) & DITHER);
        if (al) al[i] = (uint8_t)ao;
    }
}

/* 何に時間がかかったか。見張っている間だけ測る */
enum { COST_REST = 12, COSTS };
static const char *const COST[COSTS] = {"plain rectangles", "clearRect", "fill", "stroke", "fillText", "strokeText", "turned or huge text", "drawImage", "drawImage scaled or turned", "shadowBlur", "gradients", "blend modes", "background and copying to the screen"};
static struct { int64_t (*us)(void); uint32_t t[COSTS]; } C;
void c2d_cost(int64_t (*us)(void)) { memset(&C, 0, sizeof(C)); C.us = us; }
static int cost_of(const uint32_t *op, bool easy) {
    uint32_t type = op[1] >> 24, f = op[5] >> 16;
    if (!easy) return 11;
    if (type == C2D_OP_IMAGE) { float m[4]; memcpy(m, op + C2D_HEAD + 6, 16); return m[1] == 0 && m[2] == 0 && fabsf(m[0] - 1) < 1e-4f && fabsf(m[3] - 1) < 1e-4f ? 7 : 8; }
    if (type == C2D_OP_SHADOW) return 9;
    if (f & C2D_F_WORD) return f & C2D_F_LINE ? 5 : 6;
    if (f & C2D_F_GRAD) return 10;
    return type == C2D_OP_RECT ? 0 : type == C2D_OP_CLEAR ? 1 : type == C2D_OP_TEXT ? 4 : f & C2D_F_LINE ? 3 : 2;
}
void c2d_cost_say(int frames, char *out, size_t cap) {
    if (cap) *out = 0;
    for (int at = 0, i = 0, k = 0; i < 4 && frames > 0; i++, k = 0) {
        for (int j = 1; j < COSTS; j++) if (C.t[j] > C.t[k]) k = j;
        double ms = C.t[k] / 1000.0 / frames;
        if (ms < 2 || at >= (int)cap) break;
        at += snprintf(out + at, cap - (size_t)at, "%s%s %.0f ms", at ? ", " : "", COST[k], ms);
        C.t[k] = 0;
    }
}

static void paint_ops(int from) {
    const c2d_list_t *l = B.list;
    int bx1 = B.x0 + B.w, by1 = B.y0 + B.h;
    B.clip_hash = 0;
    for (int i = from; i < l->count; i++) {
        const uint32_t *op = l->w + l->at[i];
        int x0 = (int16_t)op[2], y0 = (int16_t)(op[2] >> 16), x1 = (int16_t)op[3], y1 = (int16_t)(op[3] >> 16), how = (int)(op[5] >> 8 & 255), type = (int)(op[1] >> 24);
        if (x0 >= bx1 || y0 >= by1 || x1 <= B.x0 || y1 <= B.y0 || type == C2D_OP_NOTE) continue;
        x0 = x0 > B.x0 ? x0 - B.x0 : 0; y0 = y0 > B.y0 ? y0 - B.y0 : 0;
        x1 = x1 < bx1 ? x1 - B.x0 : B.w; y1 = y1 < by1 ? y1 - B.y0 : B.h;
        clip_set(op[4]);
        bool easy = how == C2D_OVER || how == C2D_ERASE || how == C2D_PUT || type == C2D_OP_CLEAR || (!B.al && how < C2D_ERASE);
        int64_t t = C.us ? C.us() : 0;
        if (easy) paint_op(op, x0, x1, y0, y1); else layered(op, how, x0, x1, y0, y1);
        if (C.us) C.t[cost_of(op, easy)] += (uint32_t)(C.us() - t);
    }
    B.clipped = false;
}

static int start_for(const c2d_list_t *l, c2d_box_t b) {   /* この範囲を塗りつぶす最後のものから始めればよい。-1: 無い */
    for (int i = l->count - 1; i >= 0; i--) {
        const uint32_t *op = l->w + l->at[i];
        if ((op[5] >> 16 & C2D_F_COVER) && (int16_t)op[2] <= b.x0 && (int16_t)(op[2] >> 16) <= b.y0 && (int16_t)op[3] >= b.x1 && (int16_t)(op[3] >> 16) >= b.y1) return i;
    }
    return -1;
}

/* 帯を 16 ビット色にして写す。グラデーションは、丸める境目を画素ごとに変えて縞を消す。
 * 画面の大半は同じ色の続きなので、続きの長さを数えてまとめて書く。 */
static void __attribute__((noinline)) C2D_HOT store(uint16_t *o, const uint32_t *s, int x, int y, int n) {
    const uint8_t *t = BAYER[y & 3];
    const uint32_t *e = s + n;
    while (s < e) {
        uint32_t p = *s;
        if (p & READY) { do *o++ = (uint16_t)p; while (++s < e && ((p = *s) & READY)); continue; }
        if (!(p & DITHER)) {
            uint32_t v = narrow(p, 1014);
            do *o++ = (uint16_t)v; while (++s < e && *s == p);
            continue;
        }
        const uint32_t *q = s + 1;
        while (q < e && *q == p) q++;
        int at = x + n - (int)(e - s);
        if (q - s >= 6) {              /* 同じ色の続き: 4 画素の模様のくり返し */
            uint32_t v[4];
            for (int i = 0; i < 4; i++) v[i] = narrow(p, t[(at + i) & 3] * 128u + 64);
            for (; q - s >= 4; s += 4, o += 4) { o[0] = (uint16_t)v[0]; o[1] = (uint16_t)v[1]; o[2] = (uint16_t)v[2]; o[3] = (uint16_t)v[3]; }
            for (int i = 0; s < q; i++, s++) *o++ = (uint16_t)v[i];
        } else for (; s < q; s++, at++) *o++ = (uint16_t)narrow(p, t[at & 3] * 128u + 64);
    }
}

/* 下の透け具合で結果が変わる重ね方を使っているか。使っていなければ、紙は不透明な黒とみなせて速い */
static bool see_through(const c2d_list_t *l) {
    for (int i = 0; i < l->count; i++) {
        int how = l->w[l->at[i] + 5] >> 8 & 255;
        if (how == C2D_MULTIPLY || how == C2D_DARKEN || (how > C2D_COPY && how != C2D_PUT)) return true;
    }
    return false;
}
static bool alpha_on(bool on) {
    if (on && !s_al) s_al = c2d_fast(BW * C2D_BAND);
    B.al = on ? s_al : NULL;
    return !on || s_al;
}
static bool band_at(int x, int y, c2d_box_t box) {   /* 今の帯を決める。続きの下地が要れば true */
    B.x0 = x; B.y0 = y;
    B.w = box.x1 - x < BW ? box.x1 - x : BW;
    B.h = box.y1 - y < C2D_BAND ? box.y1 - y : C2D_BAND;
    return start_for(B.list, (c2d_box_t){(int16_t)x, (int16_t)y, (int16_t)(x + B.w), (int16_t)(y + B.h)}) < 0;
}
static void band_ops(void) { int from = start_for(B.list, (c2d_box_t){(int16_t)B.x0, (int16_t)B.y0, (int16_t)(B.x0 + B.w), (int16_t)(B.y0 + B.h)}); paint_ops(from < 0 ? 0 : from); }
static void clamp_box(c2d_box_t *b, int w, int h) {
    if (b->x0 < 0) b->x0 = 0;
    if (b->y0 < 0) b->y0 = 0;
    if (b->x1 > w) b->x1 = (int16_t)w;
    if (b->y1 > h) b->y1 = (int16_t)h;
}

/* 一覧を 16 ビット色の絵 fb に塗る。base: fb にある絵の上に重ねる */
static bool paint_to(const c2d_list_t *l, c2d_box_t box, uint16_t *fb, int stride, bool base) {
    B.list = l;
    B.exact = false;
    if (!alpha_on(see_through(l))) return false;
    for (int y = box.y0; y < box.y1; y += C2D_BAND) for (int x = box.x0; x < box.x1; x += BW) {
        if (band_at(x, y, box)) for (int r = 0; r < B.h; r++) {
            uint32_t *d = B.px + r * BW;
            const uint16_t *s = fb + (y + r) * stride + x;
            if (base) for (int i = 0; i < B.w; i++) d[i] = wide(s[i]);
            else memset(d, 0, (size_t)B.w * 4);
            if (B.al) memset(B.al + r * BW, base ? 255 : 0, (size_t)B.w);
        }
        band_ops();
        int64_t t = C.us ? C.us() : 0;
        for (int r = 0; r < B.h; r++) store(fb + (y + r) * stride + x, B.px + r * BW, x, y + r, B.w);
        if (C.us) C.t[COST_REST] += (uint32_t)(C.us() - t);
    }
    B.al = NULL;
    return true;
}
void c2d_paint(c2d_t *c, c2d_box_t box, uint16_t *fb, int stride) {
    if (!ready()) return;
    clamp_box(&box, c->w, c->h);
    if (c->low) {                   /* commit がもう fb に塗ってある。ほかの場所に欲しいときは写す */
        for (int y = box.y0; fb != c->fb && y < box.y1; y++) if (box.x1 > box.x0) memcpy(fb + y * stride + box.x0, c->fb + y * c->stride + box.x0, (size_t)(box.x1 - box.x0) * 2);
        return;
    }
    if (fb == c->fb && c->left > 0) c->left--;
    paint_to(&c->shown, box, fb, stride, c->base_fb);
}
bool c2d_bake_solid(const c2d_list_t *l, c2d_image_t *out) { return ready() && paint_to(l, (c2d_box_t){0, 0, (int16_t)out->w, (int16_t)out->h}, out->px, out->w, false); }

/* fb（16 ビット色）と low（落ちた分）から 24 ビット色へ、またその逆。low は 赤 3 ビット・緑 2 ビット・青 3 ビットの、符号つきの差 */
static void __attribute__((noinline)) C2D_HOT load_low(uint32_t *d, const uint16_t *s, const uint8_t *q, int n) {
    for (int i = 0; i < n; i++) {
        uint32_t p = wide(s[i]), l = q[i];
        if (l) p += (uint32_t)(((int32_t)(l << 29) >> 29) * 65536 + ((int32_t)(l << 27) >> 30) * 256 + ((int32_t)(l << 24) >> 29));
        d[i] = p;
    }
}
static inline uint32_t diff(int a, int b, int lim) { int v = a - b; return (uint32_t)(v < -lim ? -lim : v > lim ? lim : v); }   /* lim: 読み戻したとき、必ず同じ 16 ビット色に丸まる範囲 */
static void __attribute__((noinline)) C2D_HOT store_low(uint16_t *o, uint8_t *q, const uint32_t *s, int x, int y, int n) {
    const uint8_t *t = BAYER[y & 3];
    uint32_t last = ~0u, v = 0, l = 0;
    for (int i = 0; i < n; i++) {
        uint32_t p = s[i];
        if (p != last || (p & DITHER)) {
            v = narrow(p, p & DITHER ? t[(x + i) & 3] * 128u + 64 : 1014);
            uint32_t w = wide(v);
            l = (diff((int)(p >> 16 & 255), (int)(w >> 16 & 255), 3) & 7) | (diff((int)(p >> 8 & 255), (int)(w >> 8 & 255), 1) & 3) << 3 | (diff((int)(p & 255), (int)(w & 255), 3) & 7) << 5;
            last = p;
        }
        o[i] = (uint16_t)v;
        q[i] = (uint8_t)l;
    }
}
/* 帯の透け具合を写す。250 以上は、もう透けていないとみなす（薄い色の塗り重ねでは、丸めのため 255 に届かない） */
static bool veil_out(uint8_t *veil, int w) {
    bool thin = false;
    for (int r = 0; r < B.h; r++) {
        const uint8_t *a = B.al + r * BW;
        memcpy(veil + (B.y0 + r) * w + B.x0, a, (size_t)B.w);
        for (int i = 0; i < B.w && !thin; i++) thin = a[i] < 250;
    }
    return thin;
}
bool c2d_veil(const c2d_list_t *l, int w, int h, uint8_t *out) {
    if (!ready() || !alpha_on(true)) return false;
    c2d_box_t box = {0, 0, (int16_t)w, (int16_t)h};
    bool thin = false;
    B.list = l;
    B.exact = false;
    for (int y = 0; y < h; y += C2D_BAND) for (int x = 0; x < w; x += BW) {
        if (band_at(x, y, box)) { memset(B.px, 0, BW * C2D_BAND * 4); memset(B.al, 0, BW * C2D_BAND); }
        band_ops();
        thin |= veil_out(out, w);
    }
    B.al = NULL;
    return thin;
}
bool c2d_render(const c2d_list_t *l, int w, int h, c2d_box_t box, uint16_t *fb, int stride, uint8_t *low, uint8_t *veil, bool *thin) {
    *thin = false;
    if (!ready()) return false;
    clamp_box(&box, w, h);
    B.list = l;
    B.exact = B.grain = true;
    if (!alpha_on(veil || see_through(l))) return false;
    for (int y = box.y0; y < box.y1; y += C2D_BAND) for (int x = box.x0; x < box.x1; x += BW) {
        if (band_at(x, y, box)) for (int r = 0; r < B.h; r++) {
            load_low(B.px + r * BW, fb + (y + r) * stride + x, low + (y + r) * w + x, B.w);
            if (veil) memcpy(B.al + r * BW, veil + (y + r) * w + x, (size_t)B.w);
            else if (B.al) memset(B.al + r * BW, 255, (size_t)B.w);
        }
        band_ops();
        for (int r = 0; r < B.h; r++) store_low(fb + (y + r) * stride + x, low + (y + r) * w + x, B.px + r * BW, x, y + r, B.w);
        if (veil) *thin |= veil_out(veil, w);
    }
    B.al = NULL;
    B.exact = B.grain = false;
    return true;
}

bool c2d_bake(const c2d_list_t *l, int w, int h, const uint32_t *under, c2d_image_t *out, uint32_t *deep) {
    if (!ready() || !alpha_on(true)) return false;
    c2d_box_t box = {0, 0, (int16_t)w, (int16_t)h};
    B.list = l;
    B.exact = true;
    for (int y = 0; y < h; y += C2D_BAND) for (int x = 0; x < w; x += BW) {
        if (band_at(x, y, box)) for (int r = 0; r < B.h; r++) {
            const uint32_t *u = under ? under + (y + r) * w + x : NULL;
            for (int i = 0; i < B.w; i++) { B.px[r * BW + i] = u ? u[i] & 0xffffff : 0; B.al[r * BW + i] = u ? (uint8_t)(u[i] >> 24) : 0; }
        }
        band_ops();
        for (int r = 0; r < B.h; r++) for (int i = 0; i < B.w; i++) {
            uint32_t k = B.px[r * BW + i], a = B.al[r * BW + i];
            if (deep) deep[(y + r) * w + x + i] = a << 24 | (k & 0xffffff);
            if (!out) continue;
            uint32_t p = 0;
            if (a) for (int s = 0; s < 24; s += 8) { uint32_t v = (k >> s & 255) * 255 / a; p |= (v > 255 ? 255 : v) << s; }
            p |= k & DITHER;
            store(out->px + (y + r) * w + x + i, &p, x + i, y + r, 1);
            out->alpha[(y + r) * w + x + i] = (uint8_t)a;
        }
    }
    B.al = NULL;
    B.exact = false;
    return true;
}

/* 速さの測定（canvas_bench.c）: 塗る・写すを別々に */
void c2d_paint_parts(int64_t (*us)(void), uint16_t *fb, double ms[4]) {
    if (!ready()) return;
    uint16_t *near = c2d_fast(BW * 2);
    ink_t k = {.argb = 0xff123456};
    B.w = BW; B.h = C2D_BAND; B.clipped = false;
    int64_t t0 = us();
    for (int i = 0; i < 30; i++) for (int r = 0; r < C2D_BAND; r++) span(&k, 0, r, BW, 255);
    int64_t t1 = us();
    for (int i = 0; i < 30; i++) for (int r = 0; r < C2D_BAND; r++) store(near, B.px + r * BW, 0, r, BW);
    int64_t t2 = us();
    for (int i = 0; i < 30; i++) for (int r = 0; r < C2D_BAND; r++) store(fb + (i * C2D_BAND + r) * BW, B.px + r * BW, 0, r, BW);
    int64_t t3 = us();
    for (int i = 0; i < BW * C2D_BAND; i++) B.px[i] |= DITHER;
    int64_t t4 = us();
    for (int i = 0; i < 30; i++) for (int r = 0; r < C2D_BAND; r++) store(near, B.px + r * BW, 0, r, BW);
    int64_t t5 = us();
    ms[0] = (double)(t1 - t0) / 1000; ms[1] = (double)(t2 - t1) / 1000; ms[2] = (double)(t3 - t2) / 1000; ms[3] = (double)(t5 - t4) / 1000;
    c2d_free_mem(near);
}
