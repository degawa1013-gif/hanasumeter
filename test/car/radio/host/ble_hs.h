/* SPDX-License-Identifier: MIT
 * As much of NimBLE and FreeRTOS as hana_ble.c needs, for the simulated car (test/car/radio/radio.c) */
#pragma once
#include <stdint.h>
#include <string.h>
#define BLE_HS_CONN_HANDLE_NONE 0xffff
#define BLE_HS_EAGAIN 1
#define BLE_HS_EALREADY 2
#define BLE_HS_ENOMEM 6
#define BLE_HS_ENOTCONN 7
#define BLE_HS_ETIMEOUT 13
#define BLE_HS_EDONE 14
#define BLE_HS_EBUSY 15
#define BLE_HS_ESTALLED 31
#define BLE_ERR_REM_USER_CONN_TERM 0x13
typedef struct { uint8_t type; uint8_t val[6]; } ble_addr_t;
static inline int ble_addr_cmp(const ble_addr_t *a, const ble_addr_t *b) { return memcmp(a, b, sizeof(*a)); }
struct os_mbuf { uint8_t *om_data; uint16_t om_len; struct { struct os_mbuf *sle_next; } om_next; };
#define SLIST_NEXT(e, f) ((e)->f.sle_next)
int ble_hs_id_infer_auto(int privacy, uint8_t *own);
struct ble_hs_adv_fields { const uint8_t *name; uint8_t name_len; };
int ble_hs_adv_parse_fields(struct ble_hs_adv_fields *f, const uint8_t *d, uint8_t n);
