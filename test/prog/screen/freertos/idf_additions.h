/* what hana_prog.c needs beyond test/car/stub/freertos, on the tasks of test/car/sim.c */
#pragma once
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
unsigned uxQueueMessagesWaiting(QueueHandle_t q), uxQueueSpacesAvailable(QueueHandle_t q);
int xSemaphoreTakeRecursive(SemaphoreHandle_t s, TickType_t t), xSemaphoreGiveRecursive(SemaphoreHandle_t s);
#define xQueueCreateWithCaps(n, s, c) xQueueCreate(n, s)
#define xTaskCreatePinnedToCoreWithCaps(f, n, s, a, p, h, c, m) xTaskCreatePinnedToCore(f, n, s, a, p, h, c)
#define xTaskGetHandle(n) ((TaskHandle_t)0)
#define uxTaskGetStackHighWaterMark(h) 0u
