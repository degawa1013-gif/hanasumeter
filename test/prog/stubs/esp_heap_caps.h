#pragma once
#include <stdlib.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
#define heap_caps_malloc(n, c) malloc(n)
#define heap_caps_calloc(n, k, c) calloc(n, k)
#define heap_caps_free free
extern size_t g_free;   /* 空きのふり。harness.c */
#define heap_caps_get_free_size(c) g_free
#define heap_caps_get_minimum_free_size(c) 0
#define heap_caps_get_largest_free_block(c) (g_free / 2)
