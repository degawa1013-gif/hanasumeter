#pragma once
#include <stdio.h>
#include <stdlib.h>
#define LOG_(k, t, ...) do { (void)(t); if (getenv("V")) { printf("  " k " " __VA_ARGS__); printf("\n"); } } while (0)
#define ESP_LOGE(t, ...) LOG_("E", t, __VA_ARGS__)
#define ESP_LOGW(t, ...) LOG_("W", t, __VA_ARGS__)
#define ESP_LOGI(t, ...) LOG_("I", t, __VA_ARGS__)
