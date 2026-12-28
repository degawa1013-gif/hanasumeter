/* SPDX-License-Identifier: MIT
 * JavaScript 用の小さなメモリの束。JavaScript は小さな物を大量に作っては捨てるので、
 * 大きさごとの空き札から渡して、ふつうの確保（鍵・探索つき）を通らないようにする。1 つのタスクからだけ使う。 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
typedef struct pool pool_t;
pool_t *pool_new(void);
void pool_free(pool_t *p);                 /* 束ごと返す */
void *pool_malloc(pool_t *p, size_t n);
void pool_release(void *m);
void *pool_realloc(pool_t *p, void *m, size_t n);
size_t pool_size(const void *m);
bool pool_starved(pool_t *p);               /* 前に聞いてから、本体の空きが足りずに断ったことがあるか */
