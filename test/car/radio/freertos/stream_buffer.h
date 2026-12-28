/* SPDX-License-Identifier: MIT
 * As much of NimBLE and FreeRTOS as hana_ble.c needs, for the simulated car (test/car/radio/radio.c) */
#pragma once
#include "freertos/FreeRTOS.h"
typedef struct sbuf *StreamBufferHandle_t;
StreamBufferHandle_t xStreamBufferCreate(size_t n, size_t trigger); size_t xStreamBufferSend(StreamBufferHandle_t, const void *, size_t, TickType_t); size_t xStreamBufferReceive(StreamBufferHandle_t, void *, size_t, TickType_t); int xStreamBufferReset(StreamBufferHandle_t);
