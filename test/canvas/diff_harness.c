/* SPDX-License-Identifier: MIT
 * Random drawings: is what was painted piece by piece the same as painted anew? Arguments: fonts, seed, frames, share of frames that don't clear */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "canvas_font.h"
#include "canvas_js.h"
#include "canvas_png.h"
static int64_t clk;
static int64_t now(void *a) { (void)a; return clk; }
static int64_t real(void *a) { struct timespec t; (void)a; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }
static double number(void *a, int f) { (void)a; (void)f; return 1; }
static const char *text(void *a, int f) { (void)a; (void)f; return ""; }
static int trip(void *a, const char *const **k, double *o, int n) { (void)a; (void)k; (void)o; (void)n; return 0; }
static void act(void *a, const char *n, const char *j) { (void)a; (void)n; (void)j; }
static void logs(void *a, const char *l, const char *s) { (void)a; fprintf(stderr, "[%s] %s\n", l, s); }
static char *none(void *a) { (void)a; return NULL; }
static void save(void *a, const char *s) { (void)a; (void)s; }
static double dev(void *a, const char *k) { (void)a; (void)k; return 0; }
int main(int argc, char **argv) {
    (void)argc;
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    uint8_t *p = malloc((size_t)n);
    if (fread(p, 1, (size_t)n, f) != (size_t)n || !font_init(p, (size_t)n)) return 2;
    fclose(f);
    f = fopen("fuzz_draw.js", "rb");
    static char src[65536];
    size_t len = fread(src, 1, sizeof(src) - 200, f);
    len += (size_t)snprintf(src + len, 200, "\nsetup(%s, %s);\n", argv[2], argv[4]);
    cjs_host_t h = {.now_ms = now, .real_ms = real, .number = number, .text = text, .trip = trip, .act = act, .log = logs, .load = none, .data = none, .save = save, .device = dev};
    cjs_t *j = cjs_new(&h, 320, 240, 8 << 20);
    cjs_error_t e;
    static uint16_t a[320 * 240], b[320 * 240];
    cjs_screen(j, a, 320);
    if (!cjs_load(j, src, len, &e)) { printf("error %s line %d %s\n", e.text, e.line, e.code); return 1; }
    long part = 0, frames = atol(argv[3]), bad = 0, worst = 0;
    for (long k = 0; k < frames; k++) {
        c2d_box_t box[C2D_BOXES];
        c2d_t *c = cjs_canvas(j);
        int m = c2d_commit(c, box);
        for (int i = 0; i < m; i++) { c2d_paint(c, box[i], a, 320); part += (box[i].x1 - box[i].x0) * (box[i].y1 - box[i].y0); }
        c2d_dirty(c);
        m = c2d_commit(c, box);
        if (m != 1 || box[0].x1 - box[0].x0 != 320 || box[0].y1 - box[0].y0 != 240) { printf("redo gave %d boxes\n", m); return 1; }
        c2d_paint(c, box[0], b, 320);
        int off = 0, big = 0;
        for (int i = 0; i < 320 * 240; i++) {
            int d0 = abs((a[i] >> 11) - (b[i] >> 11)), d1 = abs((a[i] >> 5 & 63) - (b[i] >> 5 & 63)), d2 = abs((a[i] & 31) - (b[i] & 31)), d = d0 > d2 ? d0 : d2;
            if (d1 / 2 > d) d = d1 / 2;
            if (d) off++;
            if (d > 2) big++;
            if (d > worst) worst = d;
        }
        if (big) { bad++; if (bad == 1) { size_t s; uint8_t *q = canvas_png(a, 320, 240, 320, &s, realloc); f = fopen("/tmp/diff_a.png", "wb"); fwrite(q, 1, s, f); fclose(f); free(q); q = canvas_png(b, 320, 240, 320, &s, realloc); f = fopen("/tmp/diff_b.png", "wb"); fwrite(q, 1, s, f); fclose(f); free(q); printf("seed %s frame %ld: %d px differ, %d badly\n", argv[2], k, off, big); } }
        memcpy(a, b, sizeof(a));
        clk += 50;
        if (!cjs_tick(j, true, NULL, &e)) { printf("error %s line %d %s\n", e.text, e.line, e.code); return 1; }
    }
    printf("seed %s: %ld frames, painted %.0f%% on average, worst step %ld, bad %ld%s\n", argv[2], frames, 100.0 * (double)part / (double)frames / 76800, worst, bad, c2d_overflow(cjs_canvas(j)) ? ", overflow" : "");
    cjs_free(j);
    return bad != 0;
}
