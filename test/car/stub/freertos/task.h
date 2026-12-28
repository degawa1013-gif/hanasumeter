#pragma once
#include "freertos/FreeRTOS.h"
typedef struct task *TaskHandle_t;
int xTaskCreatePinnedToCore(void (*f)(void *), const char *name, unsigned stack, void *arg, int prio, TaskHandle_t *h, int core);
int xTaskCreate(void (*f)(void *), const char *name, unsigned stack, void *arg, int prio, TaskHandle_t *h);
void vTaskDelay(TickType_t t); void vTaskDelete(TaskHandle_t); uint32_t ulTaskNotifyTake(int clear, TickType_t t); void xTaskNotifyGive(TaskHandle_t);
