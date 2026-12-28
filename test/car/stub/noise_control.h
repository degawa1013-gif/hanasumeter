#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef uint32_t noise_ctrl_session_generation_t;
#define NOISE_TASK_USER 1
#define NOISE_CTRL_USER_TASK_MS 120000
void noise_ctrl_task_hold(int, int);
