/* SPDX-License-Identifier: MIT
 * 画面（RGB565）を PNG にする。Muse が自分の作った画面を見て直すため。 */
#include "canvas_png.h"
#include "canvas_js.h"
#include "canvas_port.h"

#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *p; size_t n, cap; void *(*re)(void *, size_t); bool bad; } out_t;

static void put(out_t *o, const void *d, size_t n) {
    if (o->bad) return;
    if (o->n + n > o->cap) {
        size_t cap = o->cap ? o->cap : 16384;
        while (cap < o->n + n) cap *= 2;
        uint8_t *p = o->re(o->p, cap);
        if (!p) { o->bad = true; return; }
        o->p = p; o->cap = cap;
    }
    memcpy(o->p + o->n, d, n);
    o->n += n;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint32_t crc(const uint8_t *d, size_t n) {
    uint32_t c = 0xffffffffu;
    while (n--) {
        c ^= *d++;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}
static void chunk_end(out_t *o, size_t at) {   /* at: 長さ欄の場所。長さと CRC を書き込む */
    if (o->bad) return;
    uint8_t c[4];
    be32(o->p + at, (uint32_t)(o->n - at - 8));
    be32(c, crc(o->p + at + 4, o->n - at - 4));
    put(o, c, 4);
}

#ifdef ESP_PLATFORM
#include "miniz.h"   /* ESP32 の ROM に入っている */
static mz_bool sink(const void *d, int n, void *u) { put(u, d, (size_t)n); return !((out_t *)u)->bad; }
typedef tdefl_compressor squeeze_t;
static bool squeeze_begin(squeeze_t *z, out_t *o) { return tdefl_init(z, sink, o, 48 | TDEFL_WRITE_ZLIB_HEADER) == TDEFL_STATUS_OKAY; }
static bool squeeze_add(squeeze_t *z, const uint8_t *d, size_t n) { return tdefl_compress_buffer(z, d, n, TDEFL_NO_FLUSH) == TDEFL_STATUS_OKAY; }
static bool squeeze_end(squeeze_t *z) { return tdefl_compress_buffer(z, NULL, 0, TDEFL_FINISH) == TDEFL_STATUS_DONE; }
#else
#include <zlib.h>
typedef struct { z_stream z; out_t *o; } squeeze_t;
static bool squeeze_run(squeeze_t *s, int how) {
    uint8_t b[4096];
    int r;
    do {
        s->z.next_out = b; s->z.avail_out = sizeof(b);
        r = deflate(&s->z, how);
        put(s->o, b, sizeof(b) - s->z.avail_out);
    } while (s->z.avail_out == 0 && r != Z_STREAM_END);
    if (r == Z_STREAM_END) deflateEnd(&s->z);
    return r == Z_OK || r == Z_STREAM_END || r == Z_BUF_ERROR;
}
static bool squeeze_begin(squeeze_t *s, out_t *o) { memset(s, 0, sizeof(*s)); s->o = o; return deflateInit(&s->z, 6) == Z_OK; }
static bool squeeze_add(squeeze_t *s, const uint8_t *d, size_t n) { s->z.next_in = (Bytef *)d; s->z.avail_in = (uInt)n; return squeeze_run(s, Z_NO_FLUSH); }
static bool squeeze_end(squeeze_t *s) { return squeeze_run(s, Z_FINISH); }
#endif

uint8_t *canvas_png_rows(void (*get)(const void *arg, int y, uint16_t *out), const void *arg, int w, int h, size_t *len, void *(*re)(void *, size_t)) {
    out_t o = {.re = re};
    uint8_t head[8 + 25] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10, 0, 0, 0, 13, 'I', 'H', 'D', 'R'};
    be32(head + 16, (uint32_t)w);
    be32(head + 20, (uint32_t)h);
    head[24] = 8; head[25] = 2;
    be32(head + 29, crc(head + 12, 17));
    put(&o, head, sizeof(head));
    size_t at = o.n;
    put(&o, "\0\0\0\0IDAT", 8);
    squeeze_t *z = canvas_borrow(sizeof(*z));      /* 本体では約 170 KB */
    uint8_t *row = re(NULL, (size_t)w * 3 + 1);
    uint16_t *s = re(NULL, (size_t)w * 2);
    bool ok = z && row && s && squeeze_begin(z, &o);
    for (int y = 0; ok && y < h; y++) {
        uint8_t *d = row;
        get(arg, y, s);
        *d++ = 0;
        for (int x = 0; x < w; x++) {
            unsigned r = s[x] >> 11, g = s[x] >> 5 & 63, b = s[x] & 31;
            *d++ = (uint8_t)(r << 3 | r >> 2); *d++ = (uint8_t)(g << 2 | g >> 4); *d++ = (uint8_t)(b << 3 | b >> 2);
        }
        ok = squeeze_add(z, row, (size_t)w * 3 + 1);
    }
    ok = ok && squeeze_end(z);
    canvas_return(z);
    free(row);
    free(s);
    chunk_end(&o, at);
    at = o.n;
    put(&o, "\0\0\0\0IEND", 8);
    chunk_end(&o, at);
    if (!ok || o.bad) { free(o.p); return NULL; }
    *len = o.n;
    return o.p;
}
typedef struct { const uint16_t *px; int w, stride; } flat_t;
static void flat_row(const void *arg, int y, uint16_t *out) { const flat_t *f = arg; memcpy(out, f->px + y * f->stride, (size_t)f->w * 2); }
uint8_t *canvas_png(const uint16_t *px, int w, int h, int stride, size_t *len, void *(*re)(void *, size_t)) {
    flat_t f = {px, w, stride};
    return canvas_png_rows(flat_row, &f, w, h, len, re);
}

/* ---- 詰めた絵。1 行 = 0〜127: 次の n+1 画素はそのまま / 128〜191: 次の 1 画素が n-128+3 個続く / 192〜255: 次の 4 画素の模様が n-192+2 回（縞を消すための点々） ---- */
static size_t pack_row(const uint16_t *s, int w, uint8_t *o) {   /* o が NULL なら、長さだけ数える */
    size_t n = 0;
    int from = 0, i = 0;                   /* from〜i: まだ書いていない、そのままの画素 */
    for (;;) {
        int run = 0, tile = 0;
        if (i < w) {
            for (run = 1; i + run < w && run < 66 && s[i + run] == s[i]; run++) {}
            if (run < 3) { for (tile = 4; i + tile < w && tile < 260 && s[i + tile] == s[i + tile - 4]; tile++) {} tile &= ~3; }
        }
        bool found = run >= 3 || tile >= 12;
        if (i > from && (found || i == w || i - from == 128)) {
            if (o) { o[n] = (uint8_t)(i - from - 1); memcpy(o + n + 1, s + from, (size_t)(i - from) * 2); }
            n += 1 + (size_t)(i - from) * 2;
            from = i;
        }
        if (i == w) return n;
        if (!found) { i++; continue; }
        int k = run >= 3 ? 1 : 4;
        if (o) { o[n] = (uint8_t)(k == 1 ? 128 + run - 3 : 192 + tile / 4 - 2); memcpy(o + n + 1, s + i, (size_t)k * 2); }
        n += 1 + (size_t)k * 2;
        from = i += k == 1 ? run : tile;
    }
}
cpic_t *cpic_new(const uint16_t *px, int w, int h, int stride) {
    size_t head = sizeof(cpic_t) + (size_t)h * 4, n = head;
    cpic_t *p = NULL;
    for (int pass = 0; pass < 2; pass++) {
        size_t at = head, last = head;
        for (int y = 0; y < h; y++) {
            const uint16_t *s = px + y * stride;
            if (y && memcmp(s, s - stride, (size_t)w * 2) == 0) { if (p) p->at[y] = (uint32_t)last; continue; }   /* 上と同じ行 */
            last = at;
            if (p) p->at[y] = (uint32_t)at;
            at += pack_row(s, w, p ? (uint8_t *)p + at : NULL);
        }
        n = at;
        if (!p && !(p = c2d_malloc(n))) return NULL;
        p->w = w; p->h = h;
    }
    return p;
}
void cpic_row(const cpic_t *p, int y, uint16_t *out) {
    const uint8_t *s = (const uint8_t *)p + p->at[y];
    for (int x = 0; x < p->w;) {
        int c = *s++, n = c < 128 ? c + 1 : c < 192 ? c - 125 : (c - 190) * 4, k = c < 128 ? n : c < 192 ? 1 : 4;
        for (int i = 0; i < n; i++) memcpy(out + x + i, s + i % k * 2, 2);
        s += k * 2;
        x += n;
    }
}
