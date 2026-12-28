#pragma once
#include <stddef.h>
typedef struct { const char *base_path, *partition_label; int format_if_mount_failed; } esp_vfs_littlefs_conf_t;
#define ESP_OK 0
int esp_littlefs_info(const char *, size_t *, size_t *);
#define esp_vfs_littlefs_register(c) ((void)(c), 0)
#define esp_vfs_littlefs_unregister(p) ((void)0)
