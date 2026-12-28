#pragma once
#include <stdint.h>
#include <stddef.h>
typedef int nvs_handle_t;
#define NVS_READONLY 0
#define NVS_READWRITE 1
#ifndef ESP_OK
#define ESP_OK 0
#endif
int nvs_open(const char *n, int m, nvs_handle_t *h); void nvs_close(nvs_handle_t h); int nvs_commit(nvs_handle_t h);
int nvs_get_u8(nvs_handle_t h, const char *k, uint8_t *v), nvs_set_u8(nvs_handle_t h, const char *k, uint8_t v), nvs_get_u32(nvs_handle_t h, const char *k, uint32_t *v), nvs_set_u32(nvs_handle_t h, const char *k, uint32_t v);
int nvs_get_blob(nvs_handle_t h, const char *k, void *v, size_t *n), nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t n), nvs_erase_key(nvs_handle_t h, const char *k);
int nvs_get_str(nvs_handle_t h, const char *k, char *v, size_t *n), nvs_set_str(nvs_handle_t h, const char *k, const char *v);
