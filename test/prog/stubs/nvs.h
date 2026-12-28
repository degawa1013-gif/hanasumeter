#pragma once
#include <stdint.h>
typedef int nvs_handle_t;
#define NVS_READONLY 0
static inline int nvs_open(const char *n, int m, nvs_handle_t *h) { (void)n; (void)m; (void)h; return -1; }
static inline int nvs_get_u8(nvs_handle_t h, const char *k, uint8_t *v) { (void)h; (void)k; (void)v; return -1; }
static inline void nvs_close(nvs_handle_t h) { (void)h; }
