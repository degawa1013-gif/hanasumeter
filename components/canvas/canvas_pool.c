/* SPDX-License-Identifier: MIT */
#include "canvas_pool.h"
#include "canvas_js.h"

#include "canvas_port.h"

#include <stddef.h>

/* ESP32 の PSRAM は、下半分をコア 0 の、上半分をコア 1 のキャッシュが受け持つ（どちらのコアから読んでも）。
 * JavaScript はコア 1 で動くので、その値を下半分に置けば、命令とキャッシュを取り合わない。起動のときにまとめて取っておき、足りなくなったらふつうの所から。 */
#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "multi_heap.h"
static multi_heap_handle_t s_low;
static uint8_t *s_from, *s_to;
void canvas_reserve(size_t n) {
    if (s_low) return;
    uint8_t *p = c2d_malloc(n);
    if (!p || !(s_low = multi_heap_register(p, n))) { c2d_free_mem(p); return; }
    s_from = p;
    s_to = p + n;
    ESP_LOGI("canvas", "JavaScript memory %p-%p%s", p, s_to, (uintptr_t)s_to > 0x3fa00000 ? ": partly in the half that shares a cache with the code" : "");
}
/* それも足りないとき（プログラムが 4 つなど）は、ふつうの所からひとかたまり借りて、その中から配る。4 KB ずつばらばらに取ると、間に大きな絵を置けなくなる。使い終わったら、かたまりごと返す */
#define MORE (420 * 1024)
#define MORE_LEFT (400 * 1024)          /* 借りたあとに、続きでこれだけは残っているように */
static multi_heap_handle_t s_more;
static uint8_t *s_more_from;
static int s_more_used;
static bool in_low(const void *p) { return (const uint8_t *)p >= s_from && (const uint8_t *)p < s_to; }
static bool in_more(const void *p) { return s_more && (const uint8_t *)p >= s_more_from && (const uint8_t *)p < s_more_from + MORE; }
static void *take(size_t n) {
    void *p = s_low ? multi_heap_malloc(s_low, n) : NULL;
    if (p || !s_low) return p ? p : c2d_malloc(n);
    if (!s_more && heap_caps_get_largest_free_block(C2D_BIG) >= MORE + MORE_LEFT && (s_more_from = c2d_malloc(MORE))) {
        s_more_used = 0;
        if (!(s_more = multi_heap_register(s_more_from, MORE))) c2d_free_mem(s_more_from);
    }
    if (s_more && (p = multi_heap_malloc(s_more, n))) { s_more_used++; return p; }
    return c2d_malloc(n);
}
static void give(void *p) {
    if (in_low(p)) { multi_heap_free(s_low, p); return; }
    if (!in_more(p)) { c2d_free_mem(p); return; }
    multi_heap_free(s_more, p);
    if (--s_more_used == 0) { s_more = NULL; c2d_free_mem(s_more_from); }
}
static void *again(void *p, size_t old, size_t n) {
    bool low = in_low(p);
    if (!low && !in_more(p)) return c2d_realloc(p, n);
    void *q = multi_heap_realloc(low ? s_low : s_more, p, n);
    if (!q && (q = take(n))) { memcpy(q, p, old < n ? old : n); give(p); }
    return q;
}
void canvas_reserved(size_t *spare, size_t *largest) {
    multi_heap_info_t i = {0};
    if (s_low) multi_heap_get_info(s_low, &i);
    *spare = i.total_free_bytes; *largest = i.largest_free_block;
}
#else
void canvas_reserve(size_t n) { (void)n; }
void canvas_reserved(size_t *spare, size_t *largest) { *spare = *largest = 0; }
#define take c2d_malloc
#define give c2d_free_mem
#define again(p, old, n) c2d_realloc(p, n)
#endif

/* ひととき使う大きな作業場。JavaScript が動いていない間に、その置き場所の空きを借りる（ふつうの所は、細切れになると大きなものが取れない） */
void *canvas_borrow(size_t n) { return take(n); }
void canvas_return(void *p) { if (p) give(p); }

#ifdef POOL_FAIL                           /* 試験用: 決めた回数めの確保を失敗させる（test/canvas/starve.py） */
extern bool c2d_fail(void);
#else
#define c2d_fail() false
#endif

/* 1 つずつの前に 8 バイトの札: 持ち主（束）と、大きさの段（大きい物は、大きさそのもの | BIG） */
#define STEP 16
#ifdef POOL_FAIL
#define KINDS 0                            /* 試験では 1 つずつ別に取り、メモリ検査が効くようにする */
#else
#define KINDS 20                           /* 16, 32, … 320 バイト */
#endif
#define BLOCK (16 * 1024)
#define BIG 0x80000000u
typedef struct tag { pool_t *pool; uint32_t size; } tag_t;
typedef struct cell { struct cell *next; } cell_t;
typedef struct block { struct block *next; size_t used; } block_t;
typedef struct big { struct big *prev, *next; tag_t tag; } big_t;   /* 大きい物も、束ごと返せるように数珠つなぎにしておく */
struct pool { cell_t *spare[KINDS + 1]; block_t *blocks; big_t *bigs; bool starved; };
static big_t *big_of(tag_t *t) { return (big_t *)(void *)((uint8_t *)t - offsetof(big_t, tag)); }
static void chain(pool_t *p, big_t *b) { b->prev = NULL; b->next = p->bigs; if (p->bigs) p->bigs->prev = b; p->bigs = b; }
static void unchain(pool_t *p, big_t *b) { if (b->prev) b->prev->next = b->next; else p->bigs = b->next; if (b->next) b->next->prev = b->prev; }

pool_t *pool_new(void) { return c2d_calloc(1, sizeof(pool_t)); }
void pool_free(pool_t *p) {
    if (!p) return;
    for (block_t *b = p->blocks, *n; b; b = n) { n = b->next; give(b); }
    for (big_t *b = p->bigs, *n; b; b = n) { n = b->next; give(b); }
    c2d_free_mem(p);
}
bool pool_starved(pool_t *p) { bool b = p->starved; p->starved = false; return b; }
void *pool_malloc(pool_t *p, size_t n) {
    size_t k = (n + STEP - 1) / STEP;
    if (!k) k = 1;
    if (c2d_fail()) return NULL;
    if (k > KINDS) {                       /* 大きい物は、ふつうに */
        big_t *b = take(n + sizeof(big_t));
        if (!b) { p->starved = true; return NULL; }
        chain(p, b);
        b->tag.pool = p;
        b->tag.size = (uint32_t)n | BIG;
        return &b->tag + 1;
    }
    cell_t *c = p->spare[k];
    if (c) { p->spare[k] = c->next; return c; }
    size_t need = k * STEP + sizeof(tag_t);
    block_t *b = p->blocks;
    if (!b || b->used + need > BLOCK) {
        b = take(BLOCK);
        if (!b) { p->starved = true; return NULL; }
        b->next = p->blocks;
        b->used = (sizeof(block_t) + 7) & ~(size_t)7;
        p->blocks = b;
    }
    tag_t *t = (tag_t *)(void *)((uint8_t *)b + b->used);
    b->used += need;
    t->pool = p;
    t->size = (uint32_t)k;
    return t + 1;
}
void pool_release(void *m) {
    if (!m) return;
    tag_t *t = (tag_t *)m - 1;
    if (t->size & BIG) { big_t *b = big_of(t); unchain(t->pool, b); give(b); return; }
    cell_t *c = m;
    c->next = t->pool->spare[t->size];
    t->pool->spare[t->size] = c;
}
size_t pool_size(const void *m) {
    if (!m) return 0;
    const tag_t *t = (const tag_t *)m - 1;
    return t->size & BIG ? t->size & ~BIG : (size_t)t->size * STEP;
}
void *pool_realloc(pool_t *p, void *m, size_t n) {
    if (!m) return pool_malloc(p, n);
    tag_t *t = (tag_t *)m - 1;
    size_t have = pool_size(m);
    if (!(t->size & BIG) && n <= have) return m;
    if (c2d_fail()) return NULL;
    if ((t->size & BIG) && n > KINDS * STEP) {
        big_t *b = big_of(t), *q;
        unchain(p, b);
        q = again(b, have + sizeof(big_t), n + sizeof(big_t));
        chain(p, q ? q : b);
        if (!q) { p->starved = true; return NULL; }
        q->tag.size = (uint32_t)n | BIG;
        return &q->tag + 1;
    }
    void *q = pool_malloc(p, n);
    if (!q) return NULL;
    memcpy(q, m, have < n ? have : n);
    pool_release(m);
    return q;
}
