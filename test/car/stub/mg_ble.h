#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
bool mg_ble_connected(void);
typedef struct { const char *(*model)(void); int (*battery_pct)(void); void (*clock_set)(int64_t, bool, int16_t, bool, uint8_t, bool); void (*clock_get)(int64_t *, int16_t *, uint8_t *); bool (*speaker_write)(const int16_t *, size_t); uint32_t (*speaker_depth_us)(void); int (*speaker_volume)(void); void (*set_speaker_volume)(uint8_t); void (*assistant_state)(uint8_t); } mg_ble_platform_t;
