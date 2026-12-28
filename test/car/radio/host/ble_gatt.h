/* SPDX-License-Identifier: MIT
 * As much of NimBLE and FreeRTOS as hana_ble.c needs, for the simulated car (test/car/radio/radio.c) */
#pragma once
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#define BLE_GATT_CHR_PROP_WRITE 0x08
struct ble_gatt_error { uint16_t status, att_handle; };
struct ble_gatt_svc { uint16_t start_handle, end_handle; ble_uuid_any_t uuid; };
struct ble_gatt_chr { uint16_t def_handle, val_handle; uint8_t properties; ble_uuid_any_t uuid; };
struct ble_gatt_dsc { uint16_t handle; ble_uuid_any_t uuid; };
struct ble_gatt_attr { uint16_t handle; };
typedef int ble_gatt_disc_svc_fn(uint16_t, const struct ble_gatt_error *, const struct ble_gatt_svc *, void *);
typedef int ble_gatt_chr_fn(uint16_t, const struct ble_gatt_error *, const struct ble_gatt_chr *, void *);
typedef int ble_gatt_dsc_fn(uint16_t, const struct ble_gatt_error *, uint16_t, const struct ble_gatt_dsc *, void *);
typedef int ble_gatt_attr_fn(uint16_t, const struct ble_gatt_error *, struct ble_gatt_attr *, void *);
int ble_gattc_disc_svc_by_uuid(uint16_t c, const ble_uuid_t *u, ble_gatt_disc_svc_fn *cb, void *arg);
int ble_gattc_disc_all_chrs(uint16_t c, uint16_t a, uint16_t b, ble_gatt_chr_fn *cb, void *arg);
int ble_gattc_disc_all_dscs(uint16_t c, uint16_t a, uint16_t b, ble_gatt_dsc_fn *cb, void *arg);
int ble_gattc_write_flat(uint16_t c, uint16_t h, const void *d, uint16_t n, ble_gatt_attr_fn *cb, void *arg);
int ble_gattc_write_no_rsp_flat(uint16_t c, uint16_t h, const void *d, uint16_t n);
