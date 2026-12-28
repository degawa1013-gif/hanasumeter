#pragma once
#include <stdint.h>
typedef int gpio_num_t;
#define GPIO_MODE_INPUT 1
typedef struct { uint64_t pin_bit_mask; int mode; } gpio_config_t;
static inline int gpio_config(const gpio_config_t *c) { (void)c; return 0; }
int gpio_get_level(int pin);
