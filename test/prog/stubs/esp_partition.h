#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
typedef struct { size_t size; } esp_partition_t;
typedef int esp_partition_mmap_handle_t;
#define ESP_PARTITION_TYPE_APP 0
#define ESP_PARTITION_SUBTYPE_APP_OTA_1 0
#define ESP_PARTITION_MMAP_DATA 0
const esp_partition_t *esp_partition_find_first(int type, int sub, const char *name);
int esp_partition_read(const esp_partition_t *p, size_t at, void *to, size_t n);
int esp_partition_mmap(const esp_partition_t *p, size_t at, size_t n, int how, const void **map, esp_partition_mmap_handle_t *h);
#define esp_partition_munmap(h) ((void)(h))
