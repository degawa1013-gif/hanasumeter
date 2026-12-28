#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
typedef uint32_t TickType_t; typedef int BaseType_t; typedef unsigned UBaseType_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(x) ((TickType_t)(x))
#ifndef strlcpy
static inline size_t my_strlcpy(char *d, const char *s, size_t n) { size_t k = strlen(s); if (n) { size_t c = k < n ? k : n - 1; memcpy(d, s, c); d[c] = 0; } return k; }
static inline size_t my_strlcat(char *d, const char *s, size_t n) { size_t k = strlen(d); return k < n ? k + my_strlcpy(d + k, s, n - k) : n; }
#define strlcpy my_strlcpy
#define strlcat my_strlcat
#endif
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(m) ((void)(m))
#define portEXIT_CRITICAL(m) ((void)(m))
