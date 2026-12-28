// Runs two typical screens through the canvas component, then sends the counters of an instrumented engine over the serial line.
// g_mark: measuring windows for the cache simulator (spike/plugin); harmless without it.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "canvas_js.h"
#include "canvas2d.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
volatile uint32_t g_mark;
#ifndef NO_PROFILE
#include <gcov.h>
// constructors of instrumented files call this; keep the pointers and stream the counters at the end
static const struct gcov_info *infos[8]; static int ninfo;
void __wrap___gcov_init(struct gcov_info *p) { if (ninfo < 8) infos[ninfo++] = p; }

static unsigned total; static uint8_t line_[32]; static int fill;
static void out(void) { if (!fill) return; printf("GCDA "); for (int i = 0; i < fill; i++) printf("%02x", line_[i]); printf("\n"); fill = 0; }
static void g_file(const char *n, void *a) { out(); printf("GCDAFILE %s\n", n); }
static void g_dump(const void *d, unsigned n, void *a) { const uint8_t *p = d; total += n; while (n--) { line_[fill++] = *p++; if (fill == 32) out(); } }
static void *g_alloc(unsigned n, void *a) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM); }
static void dump_profile(void) { for (int i = 0; i < ninfo; i++) { __gcov_info_to_gcda(infos[i], g_file, g_dump, g_alloc, NULL); out(); } printf("GCDAEND %u bytes %d files\n", total, ninfo); }
#else
static void dump_profile(void) {}
#endif

#define T(n) extern const char n##_s[] asm("_binary_" #n "_start"), n##_e[] asm("_binary_" #n "_end")
T(lab2_js); T(cute2_js);
static int64_t clk = 1000; static int64_t now_(void *a) { return clk; } static int64_t real_(void *a) { return esp_timer_get_time() / 1000; }
static double number(void *a, int f) { return 1; } static const char *text(void *a, int f) { return ""; }
static int list(void *a, const char *k, double *o, int n) { return -1; } static int history(void *a, const char *k, double s, cjs_point_t *o, int n) { return -1; }
static const char *const NOKEYS[] = { NULL }; static int trip(void *a, const char *const **k, double *o, int n) { *k = NOKEYS; return 0; }
static char *data(void *a) { return NULL; } static void act(void *a, const char *n, const char *j) {} static void logs(void *a, const char *l, const char *t) { printf("[%s] %.200s\n", l, t); }
static char *load(void *a) { return NULL; } static void save(void *a, const char *j) {} static int file_(void *a, const char *n, bool i) { return 0; }
static int raw(void *a, const char *e, const char *r, double s, const char **w) { *w = "no"; return 0; } static void raw_stop(void *a, int i) {}
static int sget(void *a, const char *k, double *n, char **t) { return 0; } static bool sset(void *a, const char *k, int kd, double n, const char *t) { return false; } static int skey(void *a, int i, char *o, int c) { return 0; } static double device(void *a, const char *k) { return 0; }
static const cjs_field_t F[] = { { "soc", CJS_NUMBER, "" } }; static uint16_t *fb;
static size_t psfree(void) { return heap_caps_get_free_size(MALLOC_CAP_SPIRAM); }
static void screen(const char *name, const char *s, size_t n)
{
    cjs_host_t h = { .now_ms = now_, .real_ms = real_, .fields = F, .field_count = 1, .number = number, .text = text, .list = list, .lists = NOKEYS, .history = history, .trip = trip, .data = data, .act = act, .log = logs, .load = load, .save = save, .file = file_, .raw = raw, .raw_stop = raw_stop, .shared_get = sget, .shared_set = sset, .shared_key = skey, .device = device };
    size_t f0 = psfree(); g_mark = 0x20000; g_mark = 1; cjs_t *j = cjs_new(&h, 320, 240, 1024 * 1024); g_mark = 1 << 1; if (!j) { printf("no vm\n"); return; }
    size_t f1 = psfree(); cjs_error_t e = { 0 }; g_mark = 0x20000; g_mark = 1; bool ok = cjs_load(j, s, n, &e); g_mark = 2 << 1; if (!ok) { printf("%s: %s line %d\n", name, e.text, e.line); return; }
    size_t f2 = psfree(); int next; size_t low = f2;
    for (int f = 0; f < 30; f++) {
        clk += 100; if (f == 29) { g_mark = 0x20000; g_mark = 1; } ok = cjs_tick(j, true, &next, &e); if (f == 29) g_mark = 3 << 1; if (!ok) { printf("%s: %s line %d\n", name, e.text, e.line); return; }
        c2d_box_t b[C2D_BOXES]; if (f == 29) { g_mark = 0x20000; g_mark = 1; } int k = c2d_commit(cjs_canvas(j), b); for (int i = 0; i < k; i++) c2d_paint(cjs_canvas(j), b[i], fb, 320); if (f == 29) g_mark = 4 << 1;
        if (psfree() < low) low = psfree();
    }
    printf("%s: VM %u KB, loaded %u KB, after 30 frames %u KB, cjs_memory %u KB, stack left %u\n", name, (unsigned)((f0 - f1) / 1024), (unsigned)((f0 - f2) / 1024), (unsigned)((f0 - psfree()) / 1024), (unsigned)(cjs_memory(j) / 1024), (unsigned)uxTaskGetStackHighWaterMark(NULL));
    cjs_free(j);
}
static void task(void *a) { screen("lab", lab2_js_s, lab2_js_e - lab2_js_s - 1); screen("cute", cute2_js_s, cute2_js_e - cute2_js_s - 1); dump_profile(); printf("DONE\n"); vTaskDelay(50); esp_restart(); }
void app_main(void) { fb = heap_caps_calloc(320 * 240, 2, MALLOC_CAP_SPIRAM); xTaskCreatePinnedToCoreWithCaps(task, "js", 48 * 1024, NULL, 1, NULL, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
