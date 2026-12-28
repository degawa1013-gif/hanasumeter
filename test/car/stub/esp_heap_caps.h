#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
void *sim_malloc(size_t n); void *sim_realloc(void *p, size_t n); void sim_free(void *p);
#define heap_caps_malloc(n, c) sim_malloc(n)
#define heap_caps_calloc(a, b, c) calloc(a, b)
#define heap_caps_realloc(p, n, c) sim_realloc(p, n)
#define heap_caps_malloc_prefer(n, ...) malloc(n)
#define heap_caps_free(p) free(p)
static inline size_t heap_caps_get_free_size(int c) { return c & MALLOC_CAP_INTERNAL ? 30000 : 1500000; }
static inline size_t heap_caps_get_minimum_free_size(int c) { return heap_caps_get_free_size(c) - 1000; }
static inline size_t heap_caps_get_largest_free_block(int c) { return heap_caps_get_free_size(c) / 2; }
