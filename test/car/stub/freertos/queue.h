#pragma once
#include "freertos/FreeRTOS.h"
typedef struct que *QueueHandle_t;
QueueHandle_t xQueueCreate(int n, int size); int xQueueSend(QueueHandle_t, const void *, TickType_t), xQueueReceive(QueueHandle_t, void *, TickType_t);
