#pragma once
#include <pthread.h>
#include <unistd.h>
static void *idle_thread(void *f) { for (;;) { ((bool (*)(void))f)(); usleep(2000); } return 0; }   /* 手の空いているタスクのふり */
static inline int esp_register_freertos_idle_hook_for_cpu(bool (*f)(void), int cpu) { (void)cpu; pthread_t t; return pthread_create(&t, 0, idle_thread, (void *)f); }
