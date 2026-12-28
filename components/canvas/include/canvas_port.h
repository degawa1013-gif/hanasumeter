/* SPDX-License-Identifier: MIT
 * 実機と PC の違いはここだけ。大きなものは PSRAM、塗りの作業場は内蔵 RAM。 */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_heap_caps.h"
#define C2D_BIG (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
static inline void *c2d_malloc(size_t n) { return heap_caps_malloc(n, C2D_BIG); }
static inline void *c2d_calloc(size_t n, size_t k) { return heap_caps_calloc(n, k, C2D_BIG); }
static inline void *c2d_realloc(void *p, size_t n) { return heap_caps_realloc(p, n, C2D_BIG); }
static inline void *c2d_fast(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
/* 32 ビット単位でしか読み書きできない場所（余っている IRAM）でよいもの */
static inline void *c2d_fast32(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_32BIT); }
#define c2d_free_mem heap_caps_free
#define cjs_block_size(p) heap_caps_get_allocated_size((void *)(uintptr_t)(p))
#define C2D_HOT                    /* IRAM に置くものは linker.lf で決める */
#define CJS_STACK (52 * 1024)      /* 画面のタスクのスタック（64 KB）より 10 KB は小さく。塗りや間違いの説明に使う */
#else
#ifdef POOL_FAIL                       /* 試験用（test/canvas/starve.py） */
extern _Bool c2d_fail(void);
#define malloc(n) (c2d_fail() ? NULL : malloc(n))
#define calloc(n, k) (c2d_fail() ? NULL : calloc(n, k))
#define realloc(p, n) (c2d_fail() ? NULL : realloc(p, n))
#endif
static inline void *c2d_malloc(size_t n) { return malloc(n); }
static inline void *c2d_calloc(size_t n, size_t k) { return calloc(n, k); }
static inline void *c2d_realloc(void *p, size_t n) { return realloc(p, n); }
#undef malloc
#undef calloc
#undef realloc
static inline void *c2d_fast(size_t n) { return malloc(n); }
static inline void *c2d_fast32(size_t n) { return malloc(n); }
#define c2d_free_mem free
#include <malloc.h>
#define cjs_block_size(p) malloc_usable_size((void *)(uintptr_t)(p))
#define C2D_HOT
#define CJS_STACK (512 * 1024)
#endif

/* 長すぎて途中で切れた文の、終わりの欠けた文字を取る（壊れた文字が混じると、受け取る側が JSON ごと捨てることがある） */
static inline char *c2d_whole(char *s) {
    size_t n = strlen(s), k = n;
    while (k > 0 && ((unsigned char)s[k - 1] & 0xc0) == 0x80) k--;
    unsigned char c = k ? (unsigned char)s[k - 1] : 0;
    if (c >= 0xc0 && k - 1 + (c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : 2) > n) s[k - 1] = 0;
    return s;
}

/* 割り算と平方根。ESP32 の FPU には種になる命令しかなく、ふつうに書くと遅い関数の呼び出しになる。 */
#if defined(__XTENSA__) && __XTENSA_SOFT_FLOAT__ == 0 && !defined(C2D_PLAIN_MATH)      /* C2D_PLAIN_MATH: エミュレーターには、この命令が無い */
static inline float c2d_inv(float x) {          /* 1 / x。x が 0 に近いときは使わない */
    float y;
    __asm__("recip0.s %0, %1" : "=f"(y) : "f"(x));
    y = y * (2.0f - x * y);
    return y * (2.0f - x * y);
}
static inline float c2d_rsqrt(float x) {        /* 1 / √x。x > 0 */
    float y;
    __asm__("rsqrt0.s %0, %1" : "=f"(y) : "f"(x));
    y = y * (1.5f - 0.5f * x * y * y);
    return y * (1.5f - 0.5f * x * y * y);
}
#else
#include <math.h>
static inline float c2d_inv(float x) { return 1 / x; }
static inline float c2d_rsqrt(float x) { return 1 / sqrtf(x); }
#endif
static inline float c2d_sqrt(float x) { return x > 1e-20f ? x * c2d_rsqrt(x) : 0; }
