#pragma once
typedef enum { ESP_RST_POWERON, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT } esp_reset_reason_t;
extern int g_reset;
#define esp_reset_reason() ((esp_reset_reason_t)g_reset)
