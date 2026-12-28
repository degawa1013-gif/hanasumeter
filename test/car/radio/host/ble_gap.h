/* SPDX-License-Identifier: MIT
 * As much of NimBLE and FreeRTOS as hana_ble.c needs, for the simulated car (test/car/radio/radio.c) */
#pragma once
#include "host/ble_hs.h"
enum { BLE_GAP_EVENT_CONNECT, BLE_GAP_EVENT_DISCONNECT, BLE_GAP_EVENT_CONN_UPDATE, BLE_GAP_EVENT_DISC, BLE_GAP_EVENT_DISC_COMPLETE, BLE_GAP_EVENT_NOTIFY_RX };
struct ble_gap_conn_desc { uint16_t conn_itvl; };
struct ble_gap_event { uint8_t type; union { struct { int status; uint16_t conn_handle; } connect; struct { int reason; } disconnect; struct { int status; uint16_t conn_handle; } conn_update; struct { ble_addr_t addr; int8_t rssi; const uint8_t *data; uint8_t length_data; } disc; struct { struct os_mbuf *om; uint16_t attr_handle, conn_handle; } notify_rx; }; };
typedef int ble_gap_event_fn(struct ble_gap_event *, void *);
struct ble_gap_conn_params { uint16_t scan_itvl, scan_window, itvl_min, itvl_max, latency, supervision_timeout; };
struct ble_gap_upd_params { uint16_t itvl_min, itvl_max, latency, supervision_timeout; };
struct ble_gap_disc_params { uint16_t itvl, window; uint8_t passive, filter_duplicates; };
int ble_gap_conn_find(uint16_t h, struct ble_gap_conn_desc *d);
int ble_gap_connect(uint8_t own, const ble_addr_t *a, int32_t ms, const struct ble_gap_conn_params *p, ble_gap_event_fn *cb, void *arg);
int ble_gap_terminate(uint16_t h, uint8_t why); int ble_gap_update_params(uint16_t h, const struct ble_gap_upd_params *p);
int ble_gap_disc(uint8_t own, int32_t ms, const struct ble_gap_disc_params *p, ble_gap_event_fn *cb, void *arg); int ble_gap_disc_cancel(void);
