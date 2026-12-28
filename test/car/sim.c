/* SPDX-License-Identifier: MIT
 * The part of the gadget that reads the car (hana_main.c, hana_collect.c, hana_all.c, hana_elm.c, hana_store.c...), the real sources, on a PC with a clock that runs as fast as it can.
 * Tasks are fibers, so every run is the same. The car answers from a list of recorded or made-up answers (car_load); the adapter is an ELM327 with the delays of the real one.
 * scenes.c drives it, test_car.py builds and checks it. */
#define _GNU_SOURCE
#include "sim.h"
#include <ucontext.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <dirent.h>
#include <zlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "miniz.h"
#include "nvs.h"
#include "esp_littlefs.h"
#include "hana.h"
#include "hana_ble.h"
#include "hana_collect.h"
#include "hana_gps.h"
#include "hana_prog.h"
#include "hana_vm.h"
#include "hana_hw.h"
#include "hana_tune.h"
#include "mg_ble.h"

int64_t sim_us = 2000000, sim_epoch0 = 1798124400; int verbose;
int64_t sim_ms(void) { return sim_us / 1000; }
int64_t esp_timer_get_time(void) { return sim_us; }
bool clock_ok = true;
time_t __wrap_time(time_t *t) { time_t v = clock_ok ? (time_t)(sim_epoch0 + sim_us / 1000000) : (time_t)(sim_us / 1000000); if (t) *t = v; return v; }
int __wrap_settimeofday(const struct timeval *tv, const void *z) { (void)z; clock_ok = true; sim_epoch0 = tv->tv_sec - sim_us / 1000000; return 0; }
int __wrap_fsync(int fd) { (void)fd; return 0; }

/* ---- fibers ---- */
struct task { ucontext_t c; void (*f)(void *); void *arg; const char *name; int prio; int64_t wake; void *on; int note; bool dead; };
static struct task *T[64]; static int nt; static struct task *me; static ucontext_t home; static int64_t stop_us;
static void enter(void) { struct task *t = me; t->f(t->arg); t->dead = true; swapcontext(&t->c, &home); }
void sim_spawn(void (*f)(void *), const char *name, void *arg, int prio) {
    struct task *t = calloc(1, sizeof(*t)); size_t n = 1 << 20;
    t->f = f; t->arg = arg; t->name = name; t->prio = prio; t->wake = sim_us;
    getcontext(&t->c); t->c.uc_stack.ss_sp = malloc(n); t->c.uc_stack.ss_size = n; t->c.uc_link = &home; makecontext(&t->c, enter, 0);
    T[nt++] = t;
}
static void block(int64_t until, void *on) { me->wake = until; me->on = on; swapcontext(&me->c, &home); me->on = NULL; }
static void wake_on(void *on) { for (int i = 0; i < nt; i++) if (!T[i]->dead && T[i]->on == on && T[i]->wake > sim_us) T[i]->wake = sim_us; }
void sim_run(int64_t until_ms) {
    stop_us = until_ms * 1000;
    for (;;) {
        struct task *b = NULL;
        for (int i = 0; i < nt; i++) if (!T[i]->dead && (!b || T[i]->wake < b->wake || (T[i]->wake == b->wake && T[i]->prio > b->prio))) b = T[i];
        if (!b || b->wake > stop_us) { sim_us = stop_us; return; }
        if (b->wake > sim_us) sim_us = b->wake;
        me = b; swapcontext(&home, &b->c);
    }
}
static int64_t dl(TickType_t t) { return t == portMAX_DELAY ? INT64_MAX / 4 : sim_us + (int64_t)t * 1000; }
void vTaskDelay(TickType_t t) { block(sim_us + (int64_t)(t ? t : 0) * 1000, NULL); }
void vTaskDelete(TaskHandle_t h) { (void)h; me->dead = true; swapcontext(&me->c, &home); }
int xTaskCreatePinnedToCore(void (*f)(void *), const char *name, unsigned st, void *arg, int prio, TaskHandle_t *h, int core) { (void)st; (void)core; sim_spawn(f, name, arg, prio); if (h) *h = T[nt - 1]; return 1; }
int xTaskCreate(void (*f)(void *), const char *name, unsigned st, void *arg, int prio, TaskHandle_t *h) { return xTaskCreatePinnedToCore(f, name, st, arg, prio, h, 0); }
uint32_t ulTaskNotifyTake(int clear, TickType_t t) { (void)clear; int64_t d = dl(t); while (!me->note) { if (sim_us >= d) return 0; block(d, me); } me->note = 0; return 1; }
void xTaskNotifyGive(TaskHandle_t h) { h->note = 1; wake_on(h); }
struct sem { int n; };
SemaphoreHandle_t xSemaphoreCreateMutex(void) { struct sem *s = calloc(1, sizeof(*s)); s->n = 1; return s; }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void) { return xSemaphoreCreateMutex(); }
SemaphoreHandle_t xSemaphoreCreateBinary(void) { return calloc(1, sizeof(struct sem)); }
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *b) { (void)b; return xSemaphoreCreateBinary(); }
int xSemaphoreTake(SemaphoreHandle_t s, TickType_t t) { int64_t d = dl(t); while (!s->n) { if (!me) abort(); if (sim_us >= d) return 0; block(d, s); } s->n--; return 1; }
int xSemaphoreGive(SemaphoreHandle_t s) { if (s->n < 1) s->n++; if (me) wake_on(s); return 1; }
struct que { int cap, size, n; char *b; };
QueueHandle_t xQueueCreate(int n, int size) { struct que *q = calloc(1, sizeof(*q)); q->cap = n; q->size = size; q->b = malloc((size_t)n * size); return q; }
int xQueueSend(QueueHandle_t q, const void *p, TickType_t t) { (void)t; if (q->n == q->cap) return 0; memcpy(q->b + q->n++ * q->size, p, q->size); wake_on(q); return 1; }
int xQueueReceive(QueueHandle_t q, void *p, TickType_t t) { int64_t d = dl(t); while (!q->n) { if (sim_us >= d) return 0; block(d, q); } memcpy(p, q->b, q->size); memmove(q->b, q->b + q->size, (size_t)--q->n * q->size); return 1; }

void sim_log(char lv, const char *tag, const char *fmt, ...) {
    if (!verbose && lv == 'I') return;
    if (verbose < 0) return;
    va_list ap; va_start(ap, fmt); fprintf(stderr, "%9.2f %c %s: ", sim_us / 1e6, lv, tag); vfprintf(stderr, fmt, ap); fputc('\n', stderr); va_end(ap);
}
bool malloc_fail; size_t malloc_from;      /* only pieces of this size and more */
void *sim_malloc(size_t n) { return malloc_fail && n >= malloc_from ? NULL : malloc(n); }
void *sim_realloc(void *p, size_t n) { return malloc_fail && n >= malloc_from ? NULL : realloc(p, n); }

/* ---- miniz over zlib ---- */
tinfl_status tinfl_decompress(tinfl_decompressor *t, const mz_uint8 *in, size_t *n, mz_uint8 *from, mz_uint8 *out, size_t *cap, mz_uint32 fl) {
    (void)t; (void)from; (void)fl; z_stream z = {0}; z.next_in = (void *)in; z.avail_in = (unsigned)*n; z.next_out = out; z.avail_out = (unsigned)*cap;
    if (inflateInit2(&z, -15) != Z_OK) return TINFL_STATUS_FAILED;
    int r = inflate(&z, Z_FINISH); *n = z.total_in; *cap = z.total_out; inflateEnd(&z); return r == Z_STREAM_END ? TINFL_STATUS_DONE : TINFL_STATUS_FAILED;
}
typedef struct { z_stream z; tdefl_put_buf_func_ptr f; void *a; } zz;
int64_t squeeze_us_per_kb = 3000;       /* how long the gadget needs */
tdefl_status tdefl_init(tdefl_compressor *c, tdefl_put_buf_func_ptr f, void *a, int fl) { (void)fl; zz *z = (zz *)c; memset(z, 0, sizeof(*z)); z->f = f; z->a = a; return deflateInit2(&z->z, 9, Z_DEFLATED, -15, 9, 0) == Z_OK ? TDEFL_STATUS_OKAY : TDEFL_STATUS_BAD_PARAM; }
tdefl_status tdefl_compress_buffer(tdefl_compressor *c, const void *p, size_t n, tdefl_flush fl) {
    zz *z = (zz *)c; z->z.next_in = (void *)p; z->z.avail_in = (unsigned)n; char o[4096]; int r;
    if (me && n) block(sim_us + squeeze_us_per_kb * (int64_t)n / 1024, NULL);
    do { z->z.next_out = (void *)o; z->z.avail_out = sizeof(o); r = deflate(&z->z, fl == TDEFL_FINISH ? Z_FINISH : Z_NO_FLUSH); int k = (int)(sizeof(o) - z->z.avail_out); if (k && !z->f(o, k, z->a)) { deflateEnd(&z->z); return TDEFL_STATUS_PUT_BUF_FAILED; } } while (!z->z.avail_out || (fl == TDEFL_FINISH && r != Z_STREAM_END));
    if (fl == TDEFL_FINISH) { deflateEnd(&z->z); return TDEFL_STATUS_DONE; }
    return TDEFL_STATUS_OKAY;
}

/* ---- nvs ---- */
static struct { char k[24]; char v[1200]; size_t n; } NV[64]; static int nnv;
static int nvfind(const char *k) { for (int i = 0; i < nnv; i++) if (!strcmp(NV[i].k, k)) return i; return -1; }
int nvs_open(const char *n, int m, nvs_handle_t *h) { (void)n; (void)m; *h = 1; return 0; }
void nvs_close(nvs_handle_t h) { (void)h; } int nvs_commit(nvs_handle_t h) { (void)h; return 0; }
int nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t n) { (void)h; int i = nvfind(k); if (strlen(k) > 15 || n > sizeof(NV[0].v)) { fprintf(stderr, "the real store refuses %s with %zu bytes\n", k, n); abort(); } if (i < 0) { i = nnv++; strcpy(NV[i].k, k); } memcpy(NV[i].v, v, n); NV[i].n = n; return 0; }
int nvs_get_blob(nvs_handle_t h, const char *k, void *v, size_t *n) { (void)h; int i = nvfind(k); if (i < 0 || NV[i].n > *n) return -1; memcpy(v, NV[i].v, NV[i].n); *n = NV[i].n; return 0; }
int nvs_erase_key(nvs_handle_t h, const char *k) { (void)h; int i = nvfind(k); if (i >= 0) NV[i] = NV[--nnv]; return 0; }
int nvs_get_u8(nvs_handle_t h, const char *k, uint8_t *v) { size_t n = 1; return nvs_get_blob(h, k, v, &n); } int nvs_set_u8(nvs_handle_t h, const char *k, uint8_t v) { return nvs_set_blob(h, k, &v, 1); }
int nvs_get_u32(nvs_handle_t h, const char *k, uint32_t *v) { size_t n = 4; return nvs_get_blob(h, k, v, &n); }
int nvs_set_u32(nvs_handle_t h, const char *k, uint32_t v) { return nvs_set_blob(h, k, &v, 4); }
int nvs_get_str(nvs_handle_t h, const char *k, char *v, size_t *n) { return nvs_get_blob(h, k, v, n); }
int nvs_set_str(nvs_handle_t h, const char *k, const char *v) { return nvs_set_blob(h, k, v, strlen(v) + 1); }

/* ---- flash size ---- */
size_t flash_total = 4 << 20;
static size_t folder(const char *d) { size_t b = 0; struct stat s; DIR *x = opendir(d); for (struct dirent *e; x && (e = readdir(x));) { char f[600]; snprintf(f, sizeof(f), "%s/%s", d, e->d_name); if (e->d_name[0] != '.' && !stat(f, &s)) b += ((size_t)s.st_size + 4095) / 4096 * 4096; } if (x) closedir(x); return b; }
int esp_littlefs_info(const char *p, size_t *t, size_t *u) { (void)p; *t = flash_total; *u = folder(ROOT "/q") + folder(ROOT "/s"); return 0; }

/* ---- the car: a recording ---- */
bool car_on = true, link_up = true, talking, rec_run = true; double rec_t; char gear_force; double speed_force = -1, shake_force = -1;
int lat_ms = 45, chunk_ms = 40, chunk_n = 120;
typedef struct { double t; short n; uint8_t *d; } val_t;
typedef struct { char tx[9], req[8]; int n, cap, at; val_t *v; uint8_t *over; int on; } key_t_;       /* tx TRUE: not a computer: "speed" (km/h x 10) and "gear" (a letter), as they really are, in a car that isn't a Leaf */
static key_t_ *Kk; static int nk; static double rec0 = 1e18, rec_end;
static key_t_ *kfind(const char *tx, const char *req) { for (int i = 0; i < nk; i++) if (!strcmp(Kk[i].tx, tx) && !strcmp(Kk[i].req, req)) return &Kk[i]; return NULL; }
static key_t_ *kadd(const char *tx, const char *req) { key_t_ *k = kfind(tx, req); if (k) return k; Kk = realloc(Kk, (size_t)(nk + 1) * sizeof(*Kk)); k = &Kk[nk++]; memset(k, 0, sizeof(*k)); strcpy(k->tx, tx); strcpy(k->req, req); return k; }
static int unhex(const char *h, uint8_t *d) { int n = 0; for (; h[0] && h[1]; h += 2) { unsigned b; if (sscanf(h, "%2x", &b) != 1) break; d[n++] = (uint8_t)b; } return n; }
void car_load(const char *path) {          /* t tx req fullhex */
    FILE *f = fopen(path, "r"); static char l[4096], h[3000]; double t; char tx[9], q[12];
    if (!f) { perror(path); exit(1); }
    while (fgets(l, sizeof(l), f)) if (sscanf(l, "%lf %8s %7s %2999s", &t, tx, q, h) == 4) {
        key_t_ *k = kadd(tx, q); if (k->n == k->cap) k->v = realloc(k->v, (size_t)(k->cap = k->cap * 2 + 4) * sizeof(val_t));
        uint8_t *d = malloc(strlen(h) / 2 + 1); k->v[k->n++] = (val_t){t, (short)unhex(h, d), d}; if (t < rec0) rec0 = t; if (t > rec_end) rec_end = t; }
    fclose(f);
}
void car_swap(const char *path) {          /* the gadget goes into another car while it runs on its own battery */
    for (int i = 0; i < nk; i++) { for (int j = 0; j < Kk[i].n; j++) free(Kk[i].v[j].d); free(Kk[i].v); free(Kk[i].over); }
    free(Kk); Kk = NULL; nk = 0; rec0 = 1e18; rec_end = 0;
    car_load(path);
}
void car_set(const char *tx, const char *req, const char *hex) { key_t_ *k = kadd(tx, req); free(k->over); k->over = NULL; if (hex) { k->over = malloc(700); k->on = unhex(hex, k->over); } }
bool rec_loop; static int64_t rec_mark; static double rec_now(void) { if (rec_run) rec_t += (sim_us - rec_mark) / 1e6; rec_mark = sim_us; while (rec_loop && rec_t > 1025) rec_t -= 960; return rec0 + rec_t; }
void car_clock(void) { rec_now(); }
static int raw_answer(const char *tx, const char *req, const uint8_t **d) {
    key_t_ *k = kfind(tx, req); if (!k) return -1;
    if (k->over) { *d = k->over; return k->on; }
    double t = rec_now(); int lo = k->at < k->n && k->v[k->at].t <= t ? k->at : 0; while (lo + 1 < k->n && k->v[lo + 1].t <= t) lo++;
    k->at = lo;
    if (!k->n) return -1; *d = k->v[lo].d; return k->v[lo].n;
}
/* What a recording may tell about the car itself besides speed and gear (tx TRUE, see test/rav4.py). awake 00: its computers are switched off or asleep; usb 00: its socket gives no power; volts: what the adapter measures,
 * hundredths of a volt; mute01 01: asked for an official number it hasn't got, it says nothing at all, as ISO 15765-4 wants it, instead of refusing. A recording without them is a car that is on */
static int true_of(const char *what, int without) { const uint8_t *d; int n = raw_answer("TRUE", what, &d); return n == 1 ? d[0] : n == 2 ? d[0] << 8 | d[1] : without; }
bool car_awake(void) { return car_on && true_of("awake", 1); }
bool car_usb(void) { return usb_power && true_of("usb", 1); }
int car_get(const char *tx, const char *req, uint8_t *out, int cap) { const uint8_t *d; int n = raw_answer(tx, req, &d); if (n > cap) n = cap; if (n > 0) memcpy(out, d, (size_t)n); return n; }
char car_gear(void) { if (gear_force) return gear_force; const uint8_t *d; if (raw_answer("TRUE", "gear", &d) > 0) return (char)d[0]; int n = raw_answer("797", "221156", &d); return n > 3 ? (d[3] == 1 ? 'P' : d[3] == 2 ? 'R' : d[3] == 3 ? 'N' : d[3] == 4 ? 'D' : 'B') : '?'; }
double car_speed(void) { if (speed_force >= 0) return speed_force; const uint8_t *d; if (raw_answer("TRUE", "speed", &d) > 1) return (d[0] << 8 | d[1]) / 10.0; int n = raw_answer("797", "22121A", &d); return n > 4 ? (d[3] << 8 | d[4]) / 10.0 : 0; }
asked_t *asked; int nasked; static int casked; long n_obd, n_at;
/* a computer that doesn't feel well: 's' silent, 'b' "busy" (21), 'p' "started, not finished" (23), 0 fine. only: a request that makes it so, "" any. 'o': the driver switches the car off right after that request.
 * 'w': silent until it is asked for that request: then it is awake and answers. 'W': only when it is asked for the second time */
typedef struct { char tx[9], how, only[8]; bool on; } ill_t; static ill_t ill[8];
void car_ill(const char *tx, char how, const char *only) { ill_t *x = NULL; for (int i = 0; i < 8; i++) if (!strcmp(ill[i].tx, tx) || (!x && !ill[i].tx[0])) x = &ill[i]; if (!x) abort(); snprintf(x->tx, sizeof x->tx, "%s", tx); x->how = how; snprintf(x->only, sizeof x->only, "%s", only ? only : ""); x->on = !x->only[0]; }
static char wakes(ill_t *x, const char *q) { if (strcmp(x->only, q)) return 's'; x->how = x->how == 'W' ? 'w' : 0; return x->how ? 's' : 0; }
static char illness(const char *tx, const char *q) { for (int i = 0; i < 8; i++) if (ill[i].how && !strcmp(ill[i].tx, tx)) { if ((ill[i].how | 32) == 'w') return wakes(&ill[i], q); if (!strcmp(ill[i].only, q)) ill[i].on = true; return ill[i].on ? ill[i].how : 0; } return 0; }

/* ---- the adapter ---- */
static bool conn; static char inb[64]; static int inn; static char sh[12] = "7DF"; static bool wide, slow;      /* wide: protocols 7 and 9, 29-bit addresses. slow: 8 and 9, 250 kbit/s */
double car_volts;                                    /* the 12 V line, as the adapter measures it. 0: as the journey says */
int car_kbit = 500; long n_wrong_speed, n_wrong_speed_moving;      /* a question at the wrong speed disturbs everybody on the bus. The second counts also the mere order to go to that speed, if the car moves */
typedef struct { int64_t at; char b[128]; int n; } chunk_t; static chunk_t *Q; static int qn, qh, qc;
static char rep[8192]; static int64_t busy_until;
static bool slow_st; int refuse_code = 0x12;
int (*car_hook)(const char *tx, const char *req, char *out, int64_t *extra_ms);     /* scenario: >0 handled */
static const char *rx_of(const char *tx) { static const char *const P[][2] = {{"79B","7BB"},{"797","79A"},{"743","763"},{"744","764"},{"745","765"},{"792","793"},{"784","78C"},{"74D","76D"},{"740","760"},{"742","762"},{"70E","70F"},{"79D","7BD"},{"752","772"},{"707","727"},{"747","767"},{"746","783"},{"73F","761"},{"70C","700"},{"74E","76E"},{"755","775"},{"75D","77D"},{"73D","73E"},{"796","7B6"},{"7D4","7D5"},{"71D","72D"},{"71E","72E"},{"7F1","7F9"}}; bool leaf = !kfind("TRUE", "speed"); for (size_t i = 0; leaf && i < sizeof(P)/sizeof(P[0]); i++) if (!strcmp(P[i][0], tx)) return P[i][1];
    /* any other car: the computers its recording knows. Most makes answer 8 higher; with 29 bits the two addresses change places */
    static char rx[12]; bool here = false; for (int i = 0; i < nk && !here; i++) here = !strcmp(Kk[i].tx, tx) && Kk[i].n; if (!here) return NULL;
    if (strlen(tx) == 8) sprintf(rx, "18DAF1%.2s", tx + 4); else sprintf(rx, "%03X", (unsigned)strtoul(tx, NULL, 16) + 8);
    return rx; }
static void send_out(const char *t, int64_t at) {
    size_t n = strlen(t); if (qh == qn) qh = qn = 0;
    for (size_t i = 0; i < n; i += (size_t)chunk_n, at += chunk_ms * 1000) { if (qn == qc) Q = realloc(Q, (size_t)(qc = qc * 2 + 64) * sizeof(*Q)); chunk_t *c = &Q[qn++]; c->at = at; c->n = (int)(n - i < (size_t)chunk_n ? n - i : (size_t)chunk_n); memcpy(c->b, t + i, (size_t)c->n); }
    busy_until = at;
}
static void frames_to(char *o, const char *rx, const uint8_t *d, int n, int most) {
    char *p = o + strlen(o); int k = 0; static char apart[16]; if (strlen(rx) == 8) { sprintf(apart, "%.2s %.2s %.2s %.2s", rx, rx + 2, rx + 4, rx + 6); rx = apart; }
    if (n <= 7) { p += sprintf(p, "%s %02X", rx, n); for (int i = 0; i < n; i++) p += sprintf(p, " %02X", d[i]); strcpy(p, " \r"); return; }
    p += sprintf(p, "%s %02X %02X", rx, 0x10 | n >> 8, n & 255); for (int i = 0; i < 6; i++) p += sprintf(p, " %02X", d[i]); p += sprintf(p, " \r"); k = 1;
    for (int i = 6, s = 1; i < n && k < most; i += 7, s = (s + 1) & 15, k++) { p += sprintf(p, "%s %02X", rx, 0x20 | s); for (int j = 0; j < 7; j++) p += sprintf(p, " %02X", i + j < n ? d[i + j] : 0xff); p += sprintf(p, " \r"); }
}
static bool after_long;
/* What can come between a look at the car and the question, and seldom does on a quiet bench: answers that get lost in a crowded radio (nothing comes, not even the '>'), an adapter that takes a setting only
 * after a few tries; and a driver who shifts to D 0.4 s after the first question to that computer and is gone when it is asked again */
typedef struct { char tx[9]; int lose, shy, jam; bool go; char slow[8]; int slow_ms; } odd_t;      /* slow: to this request it says "wait" (7F xx 78) first, and answers so many ms later. The adapter waits 0.2 s for more, or 1 s if it has been told so */      /* jam: once this address is set, the radio has no free buffer for so many ms, as while a long recording is sent to the phone */
int radio_full_ms;
static odd_t odd[8];
odd_t *car_odd(const char *tx) { odd_t *x = NULL; for (int i = 0; i < 8; i++) if (!strcmp(odd[i].tx, tx) || (!x && !odd[i].tx[0])) x = &odd[i]; if (!x) abort(); snprintf(x->tx, sizeof x->tx, "%s", tx); return x; }
void car_lose(const char *tx, int n) { car_odd(tx)->lose = n; } void car_shy(const char *tx, int n) { car_odd(tx)->shy = n; } void car_go(const char *tx) { car_odd(tx)->go = true; } void car_jam(const char *tx, int ms) { car_odd(tx)->jam = ms; }
void car_slow(const char *tx, const char *req, int ms) { odd_t *x = car_odd(tx); snprintf(x->slow, sizeof x->slow, "%s", req); x->slow_ms = ms; }
static int slowly(const char *tx, const char *req) { for (int i = 0; i < 8; i++) if (odd[i].slow_ms && !strcmp(odd[i].tx, tx) && !strcmp(odd[i].slow, req)) return odd[i].slow_ms; return 0; }
static void leaves(void *a) {
    (void)a; static const struct { int ms; double kmh; } V[] = {{600, 4}, {1000, 12}, {1000, 22}, {1000, 32}, {1000, 40}};
    vTaskDelay(400); gear_force = 'D';
    for (int i = 0; i < 5; i++) { vTaskDelay((TickType_t)V[i].ms); speed_force = V[i].kmh; shake_force = 0.03; }
}
static bool oddly(const char *tx, bool setting) {        /* true: it happens now */
    odd_t *x = NULL; for (int i = 0; i < 8; i++) if (odd[i].tx[0] && !strcmp(odd[i].tx + (strlen(odd[i].tx) == 8 && strlen(tx) == 6 ? 2 : 0), tx)) x = &odd[i];
    if (!x) return false;
    int *n = setting ? &x->shy : &x->lose;
    if (x->go && (*n > 0 || !setting || x->jam)) { x->go = false; sim_spawn(leaves, "leaves", NULL, 9); }
    if (setting && x->jam) { radio_full_ms = x->jam; x->jam = 0; }
    return *n > 0 && (*n)--;
}
static void adapter(const char *c) {
    const char *clone29;
    int64_t t = sim_us + lat_ms * 500;       /* on its way */
    rep[0] = 0;
    if (!strncmp(c, "AT", 2)) {
        n_at++;
        static int garbled; if (after_long && ++garbled) { after_long = false; send_out(getenv("GARBLE") && atoi(getenv("GARBLE")) > 1 ? "?\r\r>" : "793 2F 00 00\r\r>", t + lat_ms * 500 + 8000); return; }     /* one odd line to the first setting after a long answer (the charger's on 26 December 2026; here the cells', too, which are read more often) */
        if (!strncmp(c, "ATSH", 4) && oddly(c + 4, true)) { send_out("?\r\r>", t + lat_ms * 500 + 8000); return; }
        if (!strcmp(c, "ATWS")) { strcpy(sh, "7DF"); wide = false; slow_st = false; strcpy(rep, "\r\rELM327 v1.5\r\r>"); t += 300000; }
        else if (getenv("REFUSE_AT") && !strcmp(c, getenv("REFUSE_AT"))) sprintf(rep, "%s\r\r>", getenv("REFUSE_WITH") ? getenv("REFUSE_WITH") : "?");      /* an adapter that never takes this setting */
        else if (!strcmp(c, "ATI")) strcpy(rep, "ELM327 v1.5\r\r>"); else if (!strcmp(c, "ATDPN")) sprintf(rep, "%d\r\r>", 6 + wide + slow * 2); else if (!strcmp(c, "ATRV")) sprintf(rep, "%.1fV\r\r>", car_volts > 0 ? car_volts : true_of("volts", 1290) / 100.0);
        else if ((clone29 = getenv("CLONE29")) && ((!strncmp(c, "ATSH", 4) && strlen(c) > 10) || (!strncmp(c, "ATFCSH", 6) && strlen(c) > 9 && atoi(clone29)))) strcpy(rep, "?\r\r>");      /* an adapter that refuses headers of 8 digits */
        else { if (!strncmp(c, "ATSP", 4)) { wide = c[4] == '7' || c[4] == '9'; slow = c[4] >= '8'; n_wrong_speed_moving += slow != (car_kbit == 250) && slow && car_speed() > 0; } if (!strncmp(c, "ATSH", 4)) { if (strlen(c + 4) == 6) sprintf(sh, "18%s", c + 4); else strcpy(sh, c + 4); } if (!strcmp(c, "ATSTFF")) slow_st = true; if (!strcmp(c, "ATST32")) slow_st = false; strcpy(rep, "OK\r\r>"); }
        send_out(rep, t + lat_ms * 500 + 8000); return;
    }
    n_obd++;
    char q[16]; int most = 999; strcpy(q, c); size_t n = strlen(q);
    static const char *clone; if (!clone) { clone = getenv("CLONE"); if (!clone) clone = ""; }
    if (n % 2 && !strcmp(clone, "hang")) return;                      /* never answers a request with an odd number of digits */
    if (n % 2 && !strcmp(clone, "ignore")) { q[n - 1] = 0; n--; }       /* ignores the reply count */
    if (n % 2 && !strcmp(clone, "ask")) { send_out("?\r\r>", t + lat_ms * 500 + 8000); return; } if (n % 2) { most = (int)strtol(q + n - 1, NULL, 16); q[n - 1] = 0; }
    if (nasked == casked) asked = realloc(asked, (size_t)(casked = casked * 2 + 4096) * sizeof(*asked));
    asked[nasked] = (asked_t){.ms = sim_ms(), .gear = car_gear(), .kmh = car_speed()}; strcpy(asked[nasked].tx, sh); strcpy(asked[nasked].req, q); nasked++;
    if (oddly(sh, false)) return;
    int64_t extra = 0; const char *rx = rx_of(sh); const uint8_t *d; int k;
    if (getenv("GARBLE") && ((!strcmp(sh, "792") && !strcmp(q, "2103")) || (!strcmp(sh, "79B") && !strcmp(q, "2102")))) after_long = true;
    if (!car_awake()) { strcpy(rep, "CAN ERROR\r\r>"); t += 200000; }
    else if (slow != (car_kbit == 250)) { strcpy(rep, "CAN ERROR\r\r>"); t += 200000; n_wrong_speed++; n_wrong_speed_moving += car_speed() > 0; }
    else if ((strlen(sh) == 8) != wide) { strcpy(rep, "NO DATA\r\r>"); t += 200000; }
    else if (car_hook && (k = car_hook(sh, q, rep, &extra)) > 0) { t += extra * 1000; }
    else if (!rx) { strcpy(rep, "NO DATA\r\r>"); t += slow_st ? 1020000 : 200000; }
    else if ((k = illness(sh, q))) { if (k == 'o') { car_on = usb_power = false; strcpy(rep, "CAN ERROR\r\r>"); t += 200000; } else if (k == 's') { strcpy(rep, "NO DATA\r\r>"); t += 200000; } else { uint8_t no[3] = {0x7f, (uint8_t)strtoul((char[]){q[0], q[1], 0}, NULL, 16), k == 'b' ? 0x21 : 0x23}; frames_to(rep, rx, no, 3, 1); strcat(rep, "\r>"); t += 45000; } }
    else if (speed_force >= 0 && !strcmp(q, "010D") && raw_answer(sh, q, &d) == 3) { uint8_t now[3] = {0x41, 0x0d, (uint8_t)speed_force}; frames_to(rep, rx, now, 3, 1); strcat(rep, "\r>"); t += 15000; }
    else if (gear_force && !strcmp(sh, "797") && !strcmp(q, "221156")) { sprintf(rep, "79A 04 62 11 56 %02X \r\r>", gear_force == 'P' ? 1 : gear_force == 'R' ? 2 : 4); t += 15000; }
    else if (speed_force >= 0 && !strcmp(sh, "797") && !strcmp(q, "22121A")) { int s = (int)(speed_force * 10); sprintf(rep, "79A 05 62 12 1A %02X %02X \r\r>", s >> 8, s & 255); t += 15000; }
    else if (slowly(sh, q) && (k = raw_answer(sh, q, &d)) >= 0) { uint8_t wait[3] = {0x7f, (uint8_t)strtoul((char[]){q[0], q[1], 0}, NULL, 16), 0x78}; int ms = slowly(sh, q), more = slow_st ? 1020 : 200; frames_to(rep, rx, wait, 3, 1); if (most > 1 && ms <= more) { frames_to(rep, rx, d, k, most); t += ms * 1000; } t += most > 1 ? more * 1000 : 15000; strcat(rep, "\r>"); }
    else if ((k = raw_answer(sh, q, &d)) >= 0) { frames_to(rep, rx, d, k, most); int f = k <= 7 ? 1 : k / 7 + 1; t += (f < most ? f : most) * 5000 + 10000 + (f <= most && most < 999 ? 0 : slow_st ? 1020000 : 30000); strcat(rep, "\r>"); }
    else if (!strncmp(q, "01", 2) && true_of("mute01", 0)) { strcpy(rep, "NO DATA\r\r>"); t += slow_st ? 1020000 : 200000; }
    else { uint8_t no[3] = {0x7f, (uint8_t)strtoul((char[]){q[0], q[1], 0}, NULL, 16), (uint8_t)refuse_code}; frames_to(rep, rx, no, 3, 1); strcat(rep, "\r>"); t += 15000 + (most == 1 ? 0 : slow_st ? 1020000 : 30000); }
    send_out(rep, t + lat_ms * 500);
}
static int garble;
static int io_write(void *c, const char *d, size_t n, int64_t before) {
    (void)c; if (!conn || !link_up) { conn = false; return -1; }
    for (; radio_full_ms > 0 && n > 1; radio_full_ms -= 5) { if (before && sim_ms() >= before) return 0; vTaskDelay(5); }
    if (before && sim_ms() >= before) return 0;
    for (size_t i = 0; i < n; i++) { if (d[i] != '\r') { if (d[i] != ' ' && inn < 60) inb[inn++] = d[i]; continue; } inb[inn] = 0; inn = 0; adapter(inb); }
    return 1;
}
static int io_read(void *c, char *b, size_t cap, int ms) {
    (void)c; int64_t end = sim_us + (int64_t)ms * 1000;
    for (;;) {
        if (!link_up) conn = false;
        if (qh < qn && Q[qh].at <= sim_us) { chunk_t *k = &Q[qh]; int n = k->n < (int)cap ? k->n : (int)cap; memcpy(b, k->b, (size_t)n); if (n < k->n) { memmove(k->b, k->b + n, (size_t)(k->n - n)); k->n -= n; } else qh++; return n; }
        if (!conn) return -1;
        if (sim_us >= end) return 0;
        int64_t w = qh < qn && Q[qh].at < end ? Q[qh].at : end; if (w > sim_us + 200000) w = sim_us + 200000;
        block(w, NULL);
    }
}
static int64_t io_now(void *c) { (void)c; return sim_ms(); }
static void io_sleep(void *c, int ms) { (void)c; vTaskDelay((TickType_t)ms); }
bool thinking;
static void io_yield(void *c) { (void)c; for (int i = 0; talking && !thinking && i < 900 && conn; i++) vTaskDelay(100); }
hana_elm_io_t hana_ble_io(void) { return (hana_elm_io_t){.write = io_write, .read = io_read, .now_ms = io_now, .sleep_ms = io_sleep, .yield = io_yield}; }
static bool known; static char who[8] = "A"; char adapter_id[8] = "A";
int hana_ble_interval_ms(void) { return conn ? 15 : 0; } bool hana_ble_start(void) { return true; } bool hana_ble_ready(void) { return true; } static int64_t lost_us; static int need; void hana_ble_need(bool on) { need += on ? 1 : -1; }
bool hana_ble_connected(void) { if (!link_up) { if (conn) { hana_event("adapter link lost (0x208) after 100 s"); lost_us = sim_us; } conn = false; } return conn; }
bool hana_ble_connect(void) { vTaskDelay(1500); if ((talking && !(thinking && (need > 0 || (lost_us && sim_us - lost_us < 120000000)))) || !link_up) { vTaskDelay(4000); return false; } conn = true; qn = qh = inn = 0; return true; }
void hana_ble_disconnect(void) { conn = false; } void hana_ble_forget(void) { known = false; }
void hana_ble_remember(void) { known = true; strcpy(who, adapter_id); }
void hana_ble_talk_drop(bool on) { (void)on; } bool hana_ble_talking(void) { return talking; }

/* ---- the rest of the gadget ---- */
void canvas_reserve(size_t n) { (void)n; } void button_set_reader(bool (*f)(bool *)) { (void)f; } int restarts; void (*restart_hook)(void); void esp_restart(void) { restarts++; if (restart_hook) restart_hook(); exit(9); } hana_talk_t hana_talk_state(int *level) { *level = 0; return talking ? HANA_TALK_LISTENING : HANA_TALK_IDLE; } int muse_bootguard_mode(void) { return 0; }
bool mg_ble_connected(void) { return true; } void noise_ctrl_task_hold(int a, int b) { (void)a; (void)b; } bool wifi_mgr_is_connected(void) { return false; } bool wifi_known_remember(const char *a, const char *b, int c, int d) { (void)a; (void)b; (void)c; (void)d; return false; }
bool hana_board_init(void) { return true; } bool usb_power = true; int powered_off;
void hana_board_power(bool *u, int *b) { *u = car_usb(); *b = 90; }
void nv_save(void) { FILE *f = fopen("nv.bin", "w"); fwrite(&nnv, sizeof nnv, 1, f); fwrite(NV, sizeof NV, 1, f); fclose(f); }
void nv_load(void) { FILE *f = fopen("nv.bin", "r"); if (!f) return; if (fread(&nnv, sizeof nnv, 1, f)) if (fread(NV, sizeof NV, 1, f)) {} fclose(f); }
void (*off_hook)(void);
void hana_board_off(void) { if (off_hook) off_hook(); powered_off++; fprintf(stderr, "%9.2f POWER OFF\n", sim_us / 1e6); for (;;) vTaskDelay(100000); }
void hana_clock_load(void) {} void hana_clock_save(void) {} bool hana_touch(int *x, int *y) { (void)x; (void)y; return false; }
const hana_hw_t *hana_hw(void) { static hana_hw_t h = {.imu = HANA_IMU_MPU6886, .touch_at = 0x38, .a = {32, 33}, .b = {36, 26}, .c = {13, 14}}; return &h; }
bool bump;                                          /* somebody shook the gadget: a door */
static void ui(void *x) { (void)x; static hana_snap_t s; for (;;) { vTaskDelay(200); if (bump || (car_on && car_gear() != 'P' && car_speed() > 0)) { bump = false; hana_shake(); } hana_gps_tick(); static int k; if (++k % 5) continue; hana_get(&s); hana_collect_motion(s.trip[0] && s.state == HANA_DRIVE); } }

/* ---- a satellite receiver on the socket: drives along with the car, north-east, over hills 100 m high and 9 km apart ---- */
int gps_pin = -1, gps_baud = 9600; bool gps_sky = true; double gps_lat = 35.6812362, gps_lon = 139.7671248, gps_km;
static int gps_rx = -1, gps_at; static char gps_text[400]; static int gps_n, gps_k; static int64_t gps_next;
double gps_height(void) { return 150 - 100 * cos(gps_km * 0.698); }
static int gps_say(char *o, const char *body) { unsigned c = 0; for (const char *p = body; *p; p++) c ^= (unsigned char)*p; return sprintf(o, "$%s*%02X\r\n", body, c); }
static void gps_second(void) {
    double v = car_speed() / 3600, up = 0.70710678;
    if (car_gear() == 'P') v = 0;
    gps_km += v; gps_lat += v * up / 111.2; gps_lon += v * up / 111.2 / cos(gps_lat * 0.0174533);
    time_t t = (time_t)(sim_epoch0 + sim_us / 1000000); struct tm u; gmtime_r(&t, &u);
    char b[160]; double la = (gps_lat - floor(gps_lat)) * 60, lo = (gps_lon - floor(gps_lon)) * 60;
    gps_n = gps_k = 0;
    if (!gps_sky) { gps_n += gps_say(gps_text, "GNRMC,,V,,,,,,,,,,N"); gps_n += gps_say(gps_text + gps_n, "GNGGA,,,,,,0,00,25.5,,,,,,"); return; }
    sprintf(b, "GNRMC,%02d%02d%02d.000,A,%02d%08.5f,N,%03d%08.5f,E,%.3f,%s,%02d%02d%02d,,,A", u.tm_hour, u.tm_min, u.tm_sec, (int)gps_lat, la, (int)gps_lon, lo, v * 3600 / 1.852, v > 0 ? "45.0" : "", u.tm_mday, u.tm_mon + 1, u.tm_year % 100);
    gps_n += gps_say(gps_text, b);
    sprintf(b, "GNGGA,%02d%02d%02d.000,%02d%08.5f,N,%03d%08.5f,E,1,12,0.9,%.1f,M,38.2,M,,", u.tm_hour, u.tm_min, u.tm_sec, (int)gps_lat, la, (int)gps_lon, lo, gps_height() + 4 * sin(sim_us / 9e7));
    gps_n += gps_say(gps_text + gps_n, b);
}
bool hana_gps_open(int rx, int baud, int bits) { gps_rx = rx; gps_at = baud + (bits == 7); return true; }
void hana_gps_keep(void) {} void hana_gps_close(void) { gps_rx = -1; }
int hana_gps_read(uint8_t *o, size_t cap) {
    if (gps_rx < 0) return -1;
    if (gps_pin >= 0) while (sim_us >= gps_next) { gps_next = (gps_next ? gps_next : sim_us) + 1000000; gps_second(); }
    if (gps_pin < 0 || gps_rx != gps_pin) return 0;
    int n = gps_n - gps_k < (int)cap ? gps_n - gps_k : (int)cap;
    for (int i = 0; i < n; i++) o[i] = gps_at == gps_baud ? (uint8_t)gps_text[gps_k + i] : (uint8_t)(rand() | 0x80);      /* the wrong speed: rubbish */
    gps_k += n;
    return n;
}
int hana_motion_mean(float a[3], float w[3], float *shake) {
    const uint8_t *d;
    if (raw_answer("GADGET", "motion", &d) == 14) {       /* what the real gadget felt on that drive */
        for (int i = 0; i < 3; i++) { a[i] = (float)(int16_t)(d[i * 2] << 8 | d[i * 2 + 1]) / 8192; w[i] = (float)(int16_t)(d[6 + i * 2] << 8 | d[7 + i * 2]) / 64; }
        *shake = shake_force >= 0 ? (float)shake_force : (float)(int16_t)(d[12] << 8 | d[13]) / 8192;
        return 16;
    }
    a[0] = 0; a[1] = 0.5f; a[2] = 0.866f; w[0] = 8; w[1] = -13; w[2] = 1; *shake = shake_force >= 0 ? (float)shake_force : car_speed() > 0 ? 0.03f : 0.004f; return 16; }
void hana_ui_start(void) { sim_spawn(ui, "ui", NULL, 4); } bool hana_ui_on_info(void) { return false; } bool hana_ui_confirming(void) { return false; } void hana_ui_shot(void) {} void hana_ui_tap(void) {} void hana_ui_link_state(int s) { (void)s; }
void hana_voice_start(void) {} void hana_beep(void) {} void hana_vibrate(int ms) { (void)ms; } void hana_quiet(bool on) { (void)on; } bool hana_voice_usb(const char *l) { (void)l; return false; } void hana_talk_test_audio(const char *h) { (void)h; } void hana_talk_press(void) {}
bool hana_voice_speaker(const int16_t *p, size_t n) { (void)p; (void)n; return true; } uint32_t hana_voice_depth_us(void) { return 0; } void hana_voice_assistant(uint8_t s) { (void)s; }
void hana_tune_start(void) {} void hana_tune_tick(void) {} bool hana_vm_usb(const char *l) { (void)l; return false; }
bool hana_prog_start(void) { return true; } bool hana_prog_clerk(int w) { (void)w; return false; } void hana_prog_nudge(void) {} void hana_prog_flush(void) {} bool hana_prog_usb(const char *l) { (void)l; return false; } void hana_prog_status(cJSON *o) { (void)o; }
bool hana_prog_command(const char *n, const cJSON *p, noise_ctrl_session_generation_t g, const char *i) { (void)n; (void)p; (void)g; (void)i; return false; }
void (*raw_hook)(void *ctx, int id, const uint8_t *d, int n, const char *why);
void raw_hook_set(void (*f)(void *, int, const uint8_t *, int, const char *)) { raw_hook = f; }
void hana_prog_raw_done(void *ctx, int id, const uint8_t *d, int n, const char *why) { if (raw_hook) raw_hook(ctx, id, d, n, why); }
const char *hana_fetch(const char *path, size_t max, int ms_, char **out, size_t *len) {      /* a file on Muse's computer: here simply a file */
    (void)ms_; FILE *f = fopen(path, "r"); if (!f) return "no such file on the VM";
    *out = calloc(1, max + 2); *len = fread(*out, 1, max + 1, f); fclose(f); vTaskDelay(500);
    if (*len > max) { free(*out); *out = NULL; return "larger than 98304 bytes"; } return NULL; }
int muse_way = 1;                                   /* the way to Muse's computer: 0 closed (the phone sleeps), 1 open, 2 what is sent gets no answer (test/car/muse) */
int syncs; void hana_sync_start(void) {} void hana_sync_now(void) { syncs++; } static int64_t offset(void) { const char *o = getenv("OFFSET"); return o ? atoll(o) : 0; }      /* the journey has begun so long before this start */
void hana_sync_ask(const char *t) { FILE *f = fopen("muse.txt", "a"); if (f) { fprintf(f, "%lld %s\n", (long long)(sim_ms() + offset()), t); fclose(f); } }
uint32_t hana_sync_ask_parked(const char *t) { static uint32_t no; hana_sync_ask(t); return ++no; } int hana_sync_told(uint32_t no) { (void)no; return 1; }      /* the real ones: test/car/muse */
void __real_mg_ble_init(const mg_ble_platform_t *p) { (void)p; } bool __real_muse_bootguard_console_word(const char *l, char *o, size_t c) { (void)l; (void)o; (void)c; return false; }
bool hana_ui_pressed(void) { return false; }
void flip(const char *tx, const char *req, int byte, int mask) {      /* a switch changes: bit(s) in the answer (byte after the echo) */
    const uint8_t *d; int n = raw_answer(tx, req, &d); if (n < 0) { fprintf(stderr, "flip: no %s %s\n", tx, req); return; }
    uint8_t c[700]; memcpy(c, d, (size_t)n); int at = (int)strlen(req) / 2 + byte; c[at] ^= (uint8_t)mask;
    char h[1500]; for (int i = 0; i < n; i++) sprintf(h + i * 2, "%02x", c[i]); car_set(tx, req, h);
}
