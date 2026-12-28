/* SPDX-License-Identifier: MIT
 * As much of NimBLE and FreeRTOS as hana_ble.c needs, for the simulated car (test/car/radio/radio.c) */
#pragma once
#include <stdint.h>
#include <string.h>
typedef struct { uint8_t type; } ble_uuid_t;
typedef struct { ble_uuid_t u; uint16_t value; } ble_uuid16_t;
typedef struct { ble_uuid_t u; uint8_t value[16]; } ble_uuid128_t;
typedef union { ble_uuid_t u; ble_uuid16_t u16; ble_uuid128_t u128; } ble_uuid_any_t;
#define BLE_UUID16_INIT(v) {.u = {16}, .value = (v)}
#define BLE_UUID128_INIT(...) {.u = {128}, .value = {__VA_ARGS__}}
static inline uint16_t ble_uuid_u16(const ble_uuid_t *u) { return u->type == 16 ? ((const ble_uuid16_t *)u)->value : 0; }
static inline int ble_uuid_cmp(const ble_uuid_t *a, const ble_uuid_t *b) { if (a->type != b->type) return 1; return a->type == 16 ? ble_uuid_u16(a) != ble_uuid_u16(b) : memcmp(((const ble_uuid128_t *)a)->value, ((const ble_uuid128_t *)b)->value, 16); }
