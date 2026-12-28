#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef uint32_t noise_ctrl_session_generation_t;
#define NOISE_TASK_USER 1
#define NOISE_CTRL_USER_TASK_MS 120000
void noise_ctrl_task_hold(int, int);
typedef void (*noise_ctrl_body_cb_t)(void *ctx, int status, const uint8_t *data, size_t len, bool end);
typedef void (*noise_ctrl_header_cb_t)(void *ctx, const char *name, size_t nn, const char *val, size_t vn);
int64_t noise_ctrl_req_open_hdr(const char *verb, const char *path, const char *const *headers, bool end, noise_ctrl_body_cb_t b, noise_ctrl_header_cb_t h, void *ctx);
int64_t noise_ctrl_req_open(const char *verb, const char *path, const char *const *headers, bool end, noise_ctrl_body_cb_t b, void *ctx);
bool noise_ctrl_req_send(int64_t id, const void *d, size_t n, bool last, int ms);
void noise_ctrl_req_cancel(int64_t id);
bool noise_ctrl_is_connected(void);
