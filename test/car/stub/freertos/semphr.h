#pragma once
#include "freertos/FreeRTOS.h"
typedef struct sem *SemaphoreHandle_t; typedef struct { int x[24]; } StaticSemaphore_t;
SemaphoreHandle_t xSemaphoreCreateMutex(void), xSemaphoreCreateBinary(void), xSemaphoreCreateRecursiveMutex(void), xSemaphoreCreateBinaryStatic(StaticSemaphore_t *);
int xSemaphoreTake(SemaphoreHandle_t, TickType_t), xSemaphoreGive(SemaphoreHandle_t);
