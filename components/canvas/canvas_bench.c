/* SPDX-License-Identifier: MIT
 * 速さの測定（USB の >hana_bench）。決まった絵を部品ごとに描き、記録と塗りにかかった時間を出す。 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "canvas2d_priv.h"
#include "canvas_bench.h"
#include "canvas_font.h"

void c2d_paint_parts(int64_t (*us)(void), uint16_t *fb, double ms[4]);
static uint32_t col(const char *s) { uint32_t v = 0; c2d_color(s, &v); return v; }
static void rect(c2d_t *c, const char *k, float x, float y, float w, float h) { c2d_state(c)->fill = col(k); c2d_fill_rect(c, x, y, w, h); }
static void arc(c2d_t *c, float x, float y, float r, float a, float b) { c2d_begin(c); c2d_verb(c, C2D_V_ARC, (float[]){x, y, r, a, b, 0}, 6); }
static void text(c2d_t *c, const char *f, const char *k, const char *t, float x, float y) { font_parse(f, &c2d_state(c)->font, NULL, 0); c2d_state(c)->fill = col(k); c2d_text(c, t, x, y, 0, false); }
static void grad(c2d_t *c, c2d_kind_t kind, const float p[6]) {
    c2d_state_t *s = c2d_state(c);
    c2d_grad_t *g = c2d_grad_new(kind, p);
    c2d_grad_stop(g, 0, col("#123a5a")); c2d_grad_stop(g, 0.5f, col("#3fd0c0")); c2d_grad_stop(g, 1, col("#08101a"));
    c2d_grad_unref(s->fill_grad); s->fill_grad = g;
}
static void ring(c2d_t *c, float end, float blur) {
    c2d_state_t *s = c2d_state(c);
    s->stroke = col("#00e5ff"); s->width = 12; s->cap = C2D_ROUND; s->shadow = blur > 0 ? col("#00e5ff") : 0; s->blur = blur;
    arc(c, 160, 120, 90, 2.35f, end); c2d_stroke(c, NULL);
    s->shadow = 0; s->blur = 0;
}
static void chart(c2d_t *c, int k) {
    c2d_state_t *s = c2d_state(c);
    s->stroke = col("#ffb454"); s->width = 1.5f; s->join = C2D_JOIN_ROUND;
    c2d_begin(c);
    for (int i = 0; i < 200; i++) c2d_verb(c, i ? C2D_V_LINE : C2D_V_MOVE, (float[]){10 + (float)i * 1.5f, 120 + 40 * sinf((float)(i + k) * .2f) + 15 * sinf((float)i * 1.7f)}, 2);
    c2d_stroke(c, NULL);
}
static void dial(c2d_t *c, int k) {
    char b[16];
    rect(c, "#0b0f14", 0, 0, 320, 240);
    ring(c, 7, 0);
    c2d_state_t *s = c2d_state(c);
    s->stroke = col("#8aa0b4"); s->cap = C2D_BUTT; s->width = 2;
    for (int i = 0; i <= 40; i++) { float a = 2.35f + 4.7f * (float)i / 40; c2d_begin(c); c2d_verb(c, C2D_V_MOVE, (float[]){160 + 78 * cosf(a), 120 + 78 * sinf(a)}, 2); c2d_verb(c, C2D_V_LINE, (float[]){160 + 70 * cosf(a), 120 + 70 * sinf(a)}, 2); c2d_stroke(c, NULL); }
    for (int i = 0; i < 10; i++) { snprintf(b, sizeof(b), "%d", i * 10); text(c, "13px sans-serif", "#c7d5e0", b, 20 + (float)i * 28, 230); }
    text(c, "14px sans-serif", "#8aa0b4", "電池温度 24.6℃ 走れる距離 199km", 20, 20);
    float a = 3 + (float)k * 0.05f;
    s->stroke = col("#ff6a4d"); s->width = 4; s->cap = C2D_ROUND; c2d_begin(c); c2d_verb(c, C2D_V_MOVE, (float[]){160, 120}, 2); c2d_verb(c, C2D_V_LINE, (float[]){160 + 66 * cosf(a), 120 + 66 * sinf(a)}, 2); c2d_stroke(c, NULL);
}
static void one(c2d_t *c, int what, int k) {
    char b[16];
    c2d_reset(c);
    if (what < 9 && what != 1 && what != 2 && what != 3) rect(c, "#101418", 0, 0, 320, 240);
    switch (what) {
    case 1: grad(c, C2D_LINEAR, (float[]){0, 0, 0, 240, 0, 0}); c2d_fill_rect(c, 0, 0, 320, 240); break;
    case 2: grad(c, C2D_LINEAR, (float[]){0, 0, 320, 100, 0, 0}); c2d_fill_rect(c, 0, 0, 320, 240); break;
    case 3: grad(c, C2D_RADIAL, (float[]){160, 120, 0, 160, 120, 200}); c2d_fill_rect(c, 0, 0, 320, 240); break;
    case 4: ring(c, 6.5f, 0); break;
    case 5: ring(c, 5 + (float)k * 0.1f, 20); break;
    case 6: for (int i = 0; i < 8; i++) text(c, "16px sans-serif", "#fff", "電池温度 24.6℃ 出力 12.3kW", 10, 24 + (float)i * 26); break;
    case 7: snprintf(b, sizeof(b), "%d", 40 + k); text(c, "bold 90px sans-serif", "#fff", b, 90, 150); break;
    case 8: chart(c, k); break;
    case 9: case 10: dial(c, k); break;
    default: break;
    }
}
/* メモリの置き場所ごとの速さ（1 画面ぶん = 76,800 画素あたりの ms） */
static void memory(int64_t (*us)(void), uint16_t *fb) {
    uint32_t *a = c2d_fast32(10240), *b = c2d_fast(10240);
    uint16_t *h = c2d_fast(5120);
    if (!a || !b || !h) { printf("@bench memory: no room\n"); return; }
    volatile uint32_t sink = 0;
    int64_t t[9];
    t[0] = us();
    for (int k = 0; k < 30; k++) for (int i = 0; i < 2560; i++) a[i] = (uint32_t)k;
    t[1] = us();
    for (int k = 0; k < 30; k++) for (int i = 0; i < 2560; i++) b[i] = (uint32_t)k;
    t[2] = us();
    for (int k = 0; k < 30; k++) for (int i = 0; i < 2560; i++) sink += a[i];
    t[3] = us();
    for (int k = 0; k < 30; k++) for (int i = 0; i < 2560; i++) sink += b[i];
    t[4] = us();
    for (int k = 0; k < 30; k++) for (int i = 0; i < 2560; i++) fb[k * 2560 + i] = (uint16_t)i;
    t[5] = us();
    for (int k = 0; k < 30; k++) for (int i = 0; i < 1280; i++) ((uint32_t *)(void *)fb)[k * 1280 + i] = (uint32_t)i;
    t[6] = us();
    for (int k = 0; k < 30; k++) memcpy(fb + k * 2560, h, 5120);
    t[7] = us();
    printf("@bench memory: iram32 %p write %.2f read %.2f | dram write %.2f read %.2f | psram 16 bit %.2f 32 bit %.2f memcpy %.2f ms per screen\n", (void *)a, (double)(t[1] - t[0]) / 1000, (double)(t[3] - t[2]) / 1000,
           (double)(t[2] - t[1]) / 1000, (double)(t[4] - t[3]) / 1000, (double)(t[5] - t[4]) / 1000, (double)(t[6] - t[5]) / 1000, (double)(t[7] - t[6]) / 1000);
    c2d_free_mem(a); c2d_free_mem(b); c2d_free_mem(h);
}
void canvas_bench(int64_t (*us)(void), void (*breathe)(void)) {
    static const char *const NAME[] = {"flat full screen", "vertical gradient", "slanted gradient", "radial gradient", "ring", "glowing ring (changing)", "8 lines of Japanese text", "big number (changing)", "200-point chart (changing)", "dial, all of it", "dial, needle only"};
    uint16_t *fb = c2d_malloc(320 * 240 * 2);
    c2d_t *c = c2d_new(320, 240);
    if (fb) {
        double m[4] = {0};
        memory(us, fb);
        c2d_paint_parts(us, fb, m);
        printf("@bench parts: fill %.2f | convert into near memory %.2f, into the frame %.2f, with dither %.2f ms per screen\n", m[0], m[1], m[2], m[3]);
    }
    for (int w = 0; fb && c && w < 11; w++) {
        int64_t list = 0, paint = 0;
        long area = 0;
        for (int k = 0; k < 10; k++) {
            c2d_box_t b[C2D_BOXES];
            int64_t t = us();
            one(c, w, k);
            if (w != 5 && w != 7 && w != 8 && w != 10) c2d_dirty(c);
            int n = c2d_commit(c, b);
            int64_t t1 = us();
            for (int i = 0; i < n; i++) { c2d_paint(c, b[i], fb, 320); if (k > 1) area += (b[i].x1 - b[i].x0) * (b[i].y1 - b[i].y0); }
            if (k > 1) { list += t1 - t; paint += us() - t1; }
            breathe();
        }
        printf("@bench %-28s list %6.2f ms  paint %6.2f ms  area %3ld%%\n", NAME[w], (double)list / 8000, (double)paint / 8000, area / 8 * 100 / 76800);
    }
    c2d_free(c);
    c2d_free_mem(fb);
    printf("@bench end\n");
    fflush(stdout);
}
