/* SPDX-License-Identifier: MIT
 * Draws on and on without clearing and writes every tenth picture to stdout. base.sh compares the list of shapes with painting straight into the screen's memory. Arguments: fonts, program, seed, frames, share of frames that don't clear */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "canvas_font.h"
#include "canvas_js.h"
static int64_t clk;
static int64_t now(void *a) { (void)a; return clk; }
static int64_t real(void *a) { (void)a; return 0; }      /* the slow way may take as long as it likes */
static double number(void *a, int f) { (void)a; (void)f; return 1; }
static const char *text(void *a, int f) { (void)a; (void)f; return ""; }
static int trip(void *a, const char *const **k, double *o, int n) { (void)a; (void)k; (void)o; (void)n; return 0; }
static void act(void *a, const char *n, const char *j) { (void)a; (void)n; (void)j; }
static void logs(void *a, const char *l, const char *s) { (void)a; (void)l; (void)s; }
static char *none(void *a) { (void)a; return NULL; }
static void save(void *a, const char *s) { (void)a; (void)s; }
static double dev(void *a, const char *k) { (void)a; (void)k; return 0; }
static char *slurp(const char *f, size_t *n) { FILE *i = fopen(f, "rb"); if (!i) exit(2); fseek(i, 0, SEEK_END); *n = (size_t)ftell(i); rewind(i); char *b = malloc(*n + 300); if (fread(b, 1, *n, i) != *n) exit(2); b[*n] = 0; fclose(i); return b; }
int main(int argc, char **argv) {
    (void)argc;
    size_t n;
    const char *fonts = slurp(argv[1], &n);      /* first n, then what uses it */
    if (!font_init((const uint8_t *)fonts, n)) return 2;
    char *src = slurp(argv[2], &n);
    n += (size_t)snprintf(src + n, 200, "\nif (typeof setup === 'function') setup(%s, %s);\n", argv[3], argv[5]);
    cjs_host_t h = {.now_ms = now, .real_ms = real, .number = number, .text = text, .trip = trip, .act = act, .log = logs, .load = none, .data = none, .save = save, .device = dev};
    cjs_t *j = cjs_new(&h, 320, 240, 8 << 20);
    cjs_error_t e;
    static uint16_t fb[320 * 240];
    cjs_screen(j, fb, 320);
    if (!cjs_load(j, src, n, &e)) { fprintf(stderr, "%s line %d\n", e.text, e.line); return 1; }
    for (long k = 1; k <= atol(argv[4]); k++) {
        c2d_box_t b[C2D_BOXES];
        int m = c2d_commit(cjs_canvas(j), b);
        while (m--) c2d_paint(cjs_canvas(j), b[m], fb, 320);
        if (k % 10 == 0) fwrite(fb, 2, 320 * 240, stdout);
        clk += 50;
        if (!cjs_tick(j, true, NULL, &e)) { fprintf(stderr, "%s line %d\n", e.text, e.line); return 1; }
    }
    cjs_free(j);
    free(src);
    return 0;
}
