/* SPDX-License-Identifier: MIT
 * As much of NimBLE and FreeRTOS as hana_ble.c needs, for the simulated car (test/car/radio/radio.c) */
#pragma once
#include <stdbool.h>
bool ble_server_is_synced(void); void ble_server_set_quiet(bool on);
