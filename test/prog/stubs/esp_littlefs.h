#pragma once
#include <stdbool.h>
#include <stddef.h>
typedef struct { const char *base_path, *partition_label; bool format_if_mount_failed; } esp_vfs_littlefs_conf_t;
#ifndef ESP_OK
#define ESP_OK 0
#endif
#define esp_vfs_littlefs_register(c) ((void)(c), 0)
#define esp_vfs_littlefs_unregister(p) ((void)0)
static inline int esp_littlefs_info(const char *p, size_t *t, size_t *u) { (void)p; *t = 4 << 20; *u = 0; return 0; }
