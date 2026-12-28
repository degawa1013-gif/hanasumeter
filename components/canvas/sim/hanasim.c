/* SPDX-License-Identifier: MIT
 * Tries a program on a PC, with the same C code as on the gadget.
 *   hanasim [--picture out.png] [--sheet all.png] [--data data.json] [--background] screen.js     in every situation, as when the gadget receives it
 *   hanasim --scene charging [--with '{"power":-40,"hour":21,"taps":[[160,120]]}'] [--seconds 2] [--frames 8 --every 100 --sheet strip.png] [--picture out.png] screen.js
 *                                                                                                 in one situation; values, time and touches as you say
 *   --car my.car.tsv   with this car file (docs/CARFILE.md) instead of the sample car, a Leaf
 *   --taste en,mi,F    another language and other units            --zone LOC5   another time zone, as in TZ: LOC5 is New York in winter, LOC-1 Berlin. Without it: Japan's
 * The result is JSON on standard output. Pictures and files are read from the folder of the program. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "canvas_font.h"
#include "canvas_image.h"
#include "canvas_png.h"
#include "canvas_port.h"
#include "canvas_shared.h"
#include "canvas_trial.h"
#include "hana_car.h"
#include "hana_pack.h"
#include "hana_raw.h"
#include "hana_rules.h"

static hana_sample_t *S;
static char *s_data;
static int64_t real_ms(void *a) { struct timespec t; (void)a; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }
static double number(void *a, int f) { (void)a; return hana_car_number(&S->car, f); }
static const char *text(void *a, int f) { (void)a; return hana_car_text(&S->car, f); }
static int list(void *a, const char *k, double *o, int n) { (void)a; return hana_car_list(&S->car, k, o, n); }
static int history(void *a, const char *k, double s, cjs_point_t *o, int n);
static int trip(void *a, const char *const **k, double *o, int n) { (void)a; return hana_car_trip(&S->car, k, o, n); }
static int signal_(void *a, const char *k, double age, double *o, int n, const char **why) { (void)a; return hana_sample_signal(S, k, age, o, n, why); }
static bool has(void *a, const char *k) { (void)a; return hana_car_has(k); }
static const char *info(void *a, int i) {
    (void)a;
    const hana_pack_t *p = hana_pack();
    hana_taste_t t = hana_taste();
    return i == 0 ? p->id : i == 1 ? p->words : i == 2 ? p->kind : i == 3 ? t.ja ? "ja" : "en" : i == 4 ? t.miles ? "mi" : "km" : t.fahrenheit ? "F" : "C";
}
static char *dup(const char *s) { return s ? strcpy(malloc(strlen(s) + 1), s) : NULL; }
static char *data(void *a) { (void)a; return dup(s_data); }
static double device(void *a, const char *k) {
    (void)a;
    double t = (double)S->ms / 1000;
    return strcmp(k, "ax") == 0 ? 0.12 * sin(t * 1.7) : strcmp(k, "ay") == 0 ? 0.18 * sin(t * 0.9) : strcmp(k, "az") == 0 ? 1 : strcmp(k, "battery") == 0 ? 87 : strcmp(k, "usb") == 0 || strcmp(k, "phone") == 0 ? 1
         : strcmp(k, "volume") == 0 ? 100 : strcmp(k, "brightness") == 0 ? 80 : t;
}
/* programs may ask only for numbers that stand in the car file (or, on the gadget, on a list of the car itself) */
static bool listed(const char *ecu, const char *req) { const hana_ecu_t *e = hana_ecu(ecu); for (int i = 0; i < hana_pack()->knowns; i++) if (hana_pack()->known[i].ecu == e && strcmp(hana_pack()->known[i].req, req) == 0) return true; return false; }
static int t_raw(void *a, const char *ecu, const char *req, uint8_t *o, int cap, const char **why) {
    (void)a;
    *why = hana_raw_refuse(ecu, req, true, true);
    if (!*why && !listed(ecu, req)) *why = "neither the car file nor a list of the car's computers names this request, and programs can't try numbers. hanadata.py raw lists what can be asked";
    return *why ? -2 : hana_raw_sample(ecu, req, o, cap);
}
static int history(void *a, const char *k, double s, cjs_point_t *o, int n) { (void)a; return hana_car_history(&S->trend, k, s, o, n); }
static c2d_image_t *decode(const uint8_t *d, size_t n) { return canvas_decode(d, n, 640, 480); }
static void scene(void *a, int i, int64_t ms) { (void)a; hana_sample_set(S, i, ms); }
static int64_t wall(void *a, int i) { (void)a; return hana_scene_wall(i); }

static char *maybe(const char *f, size_t *n) {
    struct stat st;
    FILE *i = stat(f, &st) == 0 && S_ISREG(st.st_mode) ? fopen(f, "rb") : NULL;
    if (!i) return NULL;
    fseek(i, 0, SEEK_END);
    long k = ftell(i);
    rewind(i);
    char *b = malloc((size_t)k + 1);
    if (fread(b, 1, (size_t)k, i) != (size_t)k) exit(2);
    b[k] = 0;
    fclose(i);
    if (n) *n = (size_t)k;
    return b;
}
static char *slurp(const char *f, size_t *n) { char *b = maybe(f, n); if (!b) { fprintf(stderr, "%s: 開けない\n", f); exit(2); } return b; }
static char s_dir[400];
static char *beside(const char *name, size_t *n) { char p[700]; snprintf(p, sizeof(p), "%s%s", s_dir, name); return maybe(p, n); }
static void quote(const char *s) {
    putchar('"');
    for (; *s; s++) {
        if (*s == '"' || *s == '\\') { putchar('\\'); putchar(*s); }
        else if (*s == '\n') printf("\\n");
        else if ((unsigned char)*s < 32) putchar(' ');
        else putchar(*s);
    }
    putchar('"');
}
static void lines(const char *key, const char *s) {
    printf(",\n  \"%s\": [", key);
    for (int i = 0; s && *s; i++) {
        const char *e = strchr(s, '\n');
        size_t n = e ? (size_t)(e - s) : strlen(s);
        char *b = malloc(n + 1);
        memcpy(b, s, n); b[n] = 0;
        printf("%s\n    ", i ? "," : ""); quote(b);
        free(b);
        s = e ? e + 1 : s + n;
    }
    printf("]");
}
static void picture(const char *f, ctry_t *t, bool all) {
    size_t n = 0;
    uint8_t *p = ctry_png(t, all, &n, realloc);
    FILE *o = fopen(f, "wb");
    if (!p || !o || fwrite(p, 1, n, o) != n) { fprintf(stderr, "%s: 書けない\n", f); exit(2); }
    fclose(o);
    free(p);
}

int main(int argc, char **argv) {
    const char *file_name = NULL, *out = NULL, *sheet = NULL, *pack = getenv("HANASIM_FONTS"), *name = NULL, *with = NULL, *zone = "JST-9";
    bool back = false;
    int frames = 0, every = 100, wide = 320, high = 240;
    double seconds = 0;
    for (int i = 1; i < argc; i++) {
        const char *v = i + 1 < argc ? argv[i + 1] : "";
#define OPT(o) (strcmp(argv[i], o) == 0 && ++i)
        if (OPT("--picture")) out = v;
        else if (OPT("--sheet")) sheet = v;
        else if (OPT("--data")) s_data = slurp(v, NULL);
        else if (OPT("--fonts")) pack = v;
        else if (OPT("--zone")) zone = v;
        else if (OPT("--taste")) hana_taste_set((hana_taste_t){!strstr(v, "en"), strstr(v, "mi") != NULL, strstr(v, "F") != NULL});
        else if (OPT("--car")) { size_t k; const char *why; char *t = slurp(v, &k); hana_pack_t *p = hana_pack_read(t, k, &why); if (!p) { fprintf(stderr, "%s: %s\n", v, why); return 2; } hana_pack_use(p); free(t); }
        else if (OPT("--scene")) name = v;
        else if (OPT("--with")) with = v;
        else if (OPT("--seconds")) seconds = atof(v);
        else if (OPT("--frames")) frames = atoi(v);
        else if (OPT("--every")) every = atoi(v);
        else if (OPT("--size")) sscanf(v, "%dx%d", &wide, &high);
        else if (strcmp(argv[i], "--background") == 0) back = true;
        else file_name = argv[i];
#undef OPT
    }
    if (!file_name || !pack) { fprintf(stderr, "usage: HANASIM_FONTS=fonts.bin hanasim [--picture out.png] [--sheet all.png] screen.js\n"); return 2; }
    setenv("TZ", zone, 1);
    tzset();
    size_t n;
    const uint8_t *fonts = (const uint8_t *)slurp(pack, &n);
    if (!font_init(fonts, n)) { fprintf(stderr, "字の束が読めない\n"); return 2; }
    S = calloc(1, hana_sample_bytes());
    S->scene = -1;
    bool one = name || with || frames > 1 || seconds > 0;
    int at = 0;
    char *w = one ? hana_scene_with(name ? name : "driving", with, &at) : NULL;
    if (at < 0) { fprintf(stderr, "scene: " HANA_SCENE_NAMES "\n"); return 2; }
    const char *const only[2] = {HANA_SCENES[at], NULL};
    const char *sl = strrchr(file_name, '/');
    if (sl) snprintf(s_dir, sizeof(s_dir), "%.*s", (int)(sl - file_name + 1), file_name);
    char *src = slurp(file_name, &n);
    ctry_in_t in = {.host = {.real_ms = real_ms, .fields = HANA_CAR_FIELDS, .field_count = HANA_CAR_FIELD_COUNT, .number = number, .text = text, .list = list, .lists = HANA_CAR_LISTS,
                             .history = history, .trip = trip, .signal = signal_, .has = has, .info = info, .data = data, .device = device},
                    .scene = scene, .scenes = one ? only : HANA_SCENES, .first = at, .raw = t_raw, .decode = decode, .background = back, .memory = 1024 * 1024 * 2,
                    .run_ms = (int)(seconds * 1000), .wall = wall, .with = w, .all = !one, .frames = frames, .every_ms = every, .limits = HANA_ACT_LIMITS};
    ctry_t t;
    ctry_asset_t as[8];
    memset(&t, 0, sizeof(t));
    for (int round = 0; round < 3; round++) {   /* 足りない絵や文書があれば、足してもう 1 度（実機と同じ） */
        ctry_free(&t);
        in.assets = as;
        ctry_run(&in, src, n, wide, high, &t);
        int before = in.asset_count;
        for (const char *want = t.wanted; want && *want && in.asset_count < 8;) {
            size_t k = strcspn(want, "\n"), size = 0;
            char *nm = strndup(want, k), *b = beside(nm, &size);
            as[in.asset_count++] = (ctry_asset_t){nm, (const uint8_t *)b, size, b ? NULL : "no such file on the VM"};
            want += k + (want[k] != 0);
        }
        if (in.asset_count == before) break;
    }
    printf("{\n  \"ok\": %s", t.ok ? "true" : "false");
    if (!t.ok) {
        printf(",\n  \"error\": "); quote(t.err.text);
        printf(",\n  \"line\": %d,\n  \"column\": %d,\n  \"code\": ", t.err.line, t.err.column); quote(t.err.code);
        printf(",\n  \"happened_while\": "); quote(t.scene ? t.scene : "");
    }
    lines("notes", t.notes);
    lines("console", t.said);
    lines("actions_in_the_trial", t.did);
    lines("shared_after_the_trial", t.shared);
    printf(",\n  \"uses\": [");
    bool any = false;
    for (int i = 0; i < HANA_CAR_FIELD_COUNT; i++) if (t.used >> i & 1) { printf("%s\"%s\"", any ? ", " : "", HANA_CAR_FIELDS[i].key); any = true; }
    for (int i = 0; HANA_CAR_LISTS[i]; i++) if (t.lists >> i & 1) { printf("%s\"%s\"", any ? ", " : "", HANA_CAR_LISTS[i]); any = true; }
    if (t.text_max > 0) printf("],\n  \"text_sizes\": \"smallest %.0f px, largest %.0f px\"", (double)t.text_min, (double)t.text_max); else printf("]");
    printf(",\n  \"redraws\": %d, \"touch\": %s, \"shapes\": %d, \"js_ms\": %d, \"paint_ms\": %d, \"js_kb\": %zu\n}\n", t.moves, t.touch ? "true" : "false", t.ops, t.draw_ms, t.paint_ms, t.bytes / 1024);
    if (out && t.ok) picture(out, &t, false);
    if (sheet && t.ok && t.cell) picture(sheet, &t, true);
    bool ok = t.ok;
    ctry_free(&t);
    for (int i = 0; i < in.asset_count; i++) { free((void *)(uintptr_t)as[i].name); free((void *)(uintptr_t)as[i].data); }
    free(src); free(s_data); free(w);
    return ok ? 0 : 1;
}
