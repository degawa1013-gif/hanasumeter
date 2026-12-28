/* SPDX-License-Identifier: MIT
 * FreeRTOS の、hana_prog.c が使う所だけを pthread で。待ち時間の単位は 1 ms */
#pragma once
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef uint32_t TickType_t;
typedef int BaseType_t;
typedef unsigned UBaseType_t;
typedef void *TaskHandle_t;
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(m) ((TickType_t)(m))

/* 待ち行列。鍵と合図も、中身が 0 バイトの待ち行列として作る（FreeRTOS と同じ） */
typedef struct queue { pthread_mutex_t m; pthread_cond_t c; int cap, n, head; size_t size; char *b; pthread_t owner; int depth; } *QueueHandle_t;
typedef QueueHandle_t SemaphoreHandle_t;
static inline QueueHandle_t q_new(int cap, size_t size) {
    QueueHandle_t q = calloc(1, sizeof(*q));
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_mutex_init(&q->m, NULL);
    pthread_cond_init(&q->c, &a);
    q->cap = cap; q->size = size; q->b = malloc((size_t)cap * size + 1);
    return q;
}
static inline bool q_wait(QueueHandle_t q, TickType_t t, const struct timespec *until) {
    if (!t) return false;
    return (t == portMAX_DELAY ? pthread_cond_wait(&q->c, &q->m) : pthread_cond_timedwait(&q->c, &q->m, until)) == 0;
}
static inline void q_until(TickType_t t, struct timespec *u) {
    clock_gettime(CLOCK_MONOTONIC, u);
    if (t == portMAX_DELAY) return;
    u->tv_sec += t / 1000;
    u->tv_nsec += (long)(t % 1000) * 1000000L;
    if (u->tv_nsec >= 1000000000L) { u->tv_sec++; u->tv_nsec -= 1000000000L; }
}
static inline BaseType_t xQueueSend(QueueHandle_t q, const void *p, TickType_t t) {
    struct timespec u;
    q_until(t, &u);
    pthread_mutex_lock(&q->m);
    while (q->n >= q->cap) if (!q_wait(q, t, &u)) { pthread_mutex_unlock(&q->m); return pdFALSE; }
    if (q->size) memcpy(q->b + (size_t)((q->head + q->n) % q->cap) * q->size, p, q->size);
    q->n++;
    pthread_cond_broadcast(&q->c);
    pthread_mutex_unlock(&q->m);
    return pdTRUE;
}
static inline BaseType_t xQueueReceive(QueueHandle_t q, void *p, TickType_t t) {
    struct timespec u;
    q_until(t, &u);
    pthread_mutex_lock(&q->m);
    while (!q->n) if (!q_wait(q, t, &u)) { pthread_mutex_unlock(&q->m); return pdFALSE; }
    if (q->size) memcpy(p, q->b + (size_t)q->head * q->size, q->size);
    q->head = (q->head + 1) % q->cap;
    q->n--;
    pthread_cond_broadcast(&q->c);
    pthread_mutex_unlock(&q->m);
    return pdTRUE;
}
static inline UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q) { pthread_mutex_lock(&q->m); int n = q->n; pthread_mutex_unlock(&q->m); return (UBaseType_t)n; }
static inline UBaseType_t uxQueueSpacesAvailable(QueueHandle_t q) { return (UBaseType_t)q->cap - uxQueueMessagesWaiting(q); }
#define xQueueCreate(n, s) q_new(n, s)
#define xQueueCreateWithCaps(n, s, c) q_new(n, s)
#define xSemaphoreCreateBinary() q_new(1, 0)
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) { SemaphoreHandle_t q = q_new(1, 0); q->n = 1; return q; }
#define xSemaphoreCreateRecursiveMutex() xSemaphoreCreateMutex()
static inline BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t t) { char x; if (!s) abort(); return xQueueReceive(s, &x, t); }
static inline BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { return xQueueSend(s, "", 0); }
static inline BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t s, TickType_t t) {
    if (s->depth && pthread_equal(s->owner, pthread_self())) { s->depth++; return pdTRUE; }
    if (!xSemaphoreTake(s, t)) return pdFALSE;
    s->owner = pthread_self(); s->depth = 1;
    return pdTRUE;
}
static inline BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t s) { if (--s->depth) return pdTRUE; return xSemaphoreGive(s); }
static inline void vTaskDelay(TickType_t t) { usleep(t * 1000); }
typedef struct { void (*f)(void *); void *a; } task_t;
static inline void *task_run(void *v) { task_t k = *(task_t *)v; free(v); k.f(k.a); return NULL; }
static inline BaseType_t task_new(void (*f)(void *), void *a) {
    pthread_t p;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 8 << 20);
    task_t *k = malloc(sizeof(*k));
    k->f = f; k->a = a;
    return pthread_create(&p, &at, task_run, k) == 0 ? pdPASS : 0;
}
#define xTaskCreatePinnedToCoreWithCaps(f, n, s, a, p, h, c, m) task_new(f, a)
#define xTaskCreatePinnedToCore(f, n, s, a, p, h, c) task_new(f, a)
#define xTaskGetHandle(n) NULL
#define uxTaskGetStackHighWaterMark(h) 0
