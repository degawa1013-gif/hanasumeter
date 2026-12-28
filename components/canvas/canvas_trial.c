/* SPDX-License-Identifier: MIT */
#include "canvas_trial.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>

#include "canvas2d_priv.h"
#include "canvas_font.h"
#include "canvas_shared.h"

typedef struct { char *s; size_t n, cap; int lines; } text_t;
static void add(text_t *t, const char *fmt, ...) {   /* 1 行足す。同じ行は足さない */
    char b[260];
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(b, sizeof(b) - 1, fmt, ap);
    va_end(ap);
    if (k < 0) return;
    if (k > (int)sizeof(b) - 2) {   /* 長すぎれば、文字の途中で切らないように縮める */
        k = (int)sizeof(b) - 2;
        while (k > 0 && ((unsigned char)b[k] & 0xc0) == 0x80) k--;
    }
    for (int i = 0; i < k; i++) if (b[i] == '\n' || b[i] == '\r') b[i] = ' ';
    b[k] = 0;
    for (const char *had = t->s; had && *had && k; had += strcspn(had, "\n") + 1) if (strncmp(had, b, (size_t)k) == 0 && had[k] == '\n') return;
    if (t->lines == 30) { snprintf(b, sizeof(b), "… (more lines were left out)"); k = (int)strlen(b); }
    if (t->lines > 30) return;
    if (t->n + (size_t)k + 2 > t->cap) {
        size_t cap = t->cap + 1024;
        char *s = c2d_realloc(t->s, cap);
        if (!s) return;
        t->s = s; t->cap = cap;
    }
    memcpy(t->s + t->n, b, (size_t)k);
    t->n += (size_t)k;
    t->s[t->n++] = '\n';
    t->s[t->n] = 0;
    t->lines++;
}

#define RAWS 24
#define FILES 24
typedef struct {
    const ctry_in_t *in;
    int scene;
    int64_t ms;                 /* 早回しの時計 */
    char *kept;                 /* localStorage */
    int64_t wall;               /* その場面の始まりの時刻 */
    text_t notes, said, did, wanted, absent;
    struct { char name[16]; int n; } act[12];                /* この場面でしようとした操作の数 */
    char known[200];                                         /* 前の場面までに見せた操作の名前（空白で区切る） */
    csh_t *shared;
    struct { int id; int64_t at, every; char ecu[12], req[16]; } raw[RAWS];
    int raws;
    struct { int id; bool image; char name[96]; } file[FILES];
    int files, seq;
    int64_t motion;             /* 細かい加速度を使い始めた時刻。-1: まだ */
    int budget;                 /* 2 つ目からの場面を動かす、本当の時間（ms） */
    uint8_t held[16];           /* one bit per I2C address: something was to be written there (t_i2c) */
    bool hears;                 /* the rehearsal has opened the serial port, to listen */
} run_t;

/* 1 つ目の場面のほかで気づいたことには、場面の名前を付ける。1 つ目と同じことなら、もう言わない */
static void add_here(run_t *r, text_t *t, const char *text) {
    if (!r->scene) { add(t, "%s", text); return; }
    char b[250];
    snprintf(b, sizeof(b), "%.240s", text);
    if (!t->s || !strstr(t->s, b)) add(t, "[%s] %s", r->in->scenes[r->scene], text);
}

static int64_t t_now(void *a) { return ((run_t *)a)->ms; }
static int64_t t_wall(void *a) { return ((run_t *)a)->wall + ((run_t *)a)->ms; }
static int64_t t_real(void *a) { const cjs_host_t *h = &((run_t *)a)->in->host; return h->real_ms(h->arg); }
#define H(a) const cjs_host_t *h = &((run_t *)a)->in->host
static double t_number(void *a, int f) { H(a); return h->number(h->arg, f); }
static const char *t_text(void *a, int f) { H(a); return h->text(h->arg, f); }
static int t_list(void *a, const char *k, double *o, int n) { H(a); return h->list(h->arg, k, o, n); }
static int t_history(void *a, const char *k, double s, cjs_point_t *o, int n) {
    H(a);
    int r = h->history(h->arg, k, s, o, n);      /* 車の値が先。同じ名前の shared に、置き換えられないように */
    return r >= 0 ? r : csh_history(((run_t *)a)->shared, k, s, o, n);
}
static int t_trip(void *a, const char *const **k, double *o, int n) { H(a); return h->trip(h->arg, k, o, n); }
static int t_signal(void *a, const char *k, double age, double *o, int n, const char **why) { H(a); if (!h->signal) { *why = "car.get isn't available here"; return -1; } return h->signal(h->arg, k, age, o, n, why); }
static char *t_data(void *a) { H(a); return h->data(h->arg); }
static void t_act(void *a, const char *n, const char *j) {
    run_t *r = a;
    int i = 0;
    while (i < 11 && r->act[i].name[0] && strcmp(r->act[i].name, n) != 0) i++;
    snprintf(r->act[i].name, sizeof(r->act[i].name), "%s", n);
    if (++r->act[i].n > (r->scene ? 1 : 2)) return;          /* 同じ操作は 2 つまで見せ、あとは数だけ（acts_end） */
    char b[230];
    snprintf(b, sizeof(b), " %.15s ", n);
    /* 2 つ目からの場面では、はじめて出た操作と、場面ごとに言葉が変わるものだけ */
    if (r->scene && strstr(r->known, b) && strcmp(n, "notify") != 0 && strcmp(n, "ask") != 0 && strcmp(n, "mark") != 0) return;
    char when[24] = "";
    if (r->in->background || r->in->with) snprintf(when, sizeof(when), " at %.1f s", (double)r->ms / 1000);
    snprintf(b, sizeof(b), "%s%s %.190s%s", strncmp(n, "hw.", 3) == 0 ? "" : "hana.", n, j, when);
    add_here(r, &r->did, b);
}
static void acts_check(run_t *r) {
    for (const ctry_limit_t *l = r->in->limits; l && l->name; l++) for (int i = 0; i < 12; i++) {   /* 本体では断られる回数 */
        if (strcmp(r->act[i].name, l->name) != 0 || r->act[i].n <= l->burst + (int)(r->ms / l->every_ms)) continue;
        char b[230];
        snprintf(b, sizeof(b), "hana.%s was called %d times in %.1f s. The gadget allows it %d time%s, then once every %g s, and ignores the rest: call it when something changes, not on every update", l->name, r->act[i].n, (double)r->ms / 1000, l->burst, l->burst > 1 ? "s" : "", l->every_ms / 1000.0);
        add_here(r, &r->notes, b);
    }
}
static void acts_end(run_t *r) {
    for (int i = 0; i < 12; i++) {
        if (!r->act[i].name[0]) continue;
        if (r->act[i].n > 2 && !r->scene) add(&r->did, "%s%s: %d times in all", strncmp(r->act[i].name, "hw.", 3) == 0 ? "" : "hana.", r->act[i].name, r->act[i].n);
        char b[20];
        snprintf(b, sizeof(b), " %s ", r->act[i].name);
        if (!strstr(r->known, b) && strlen(r->known) + strlen(b) < sizeof(r->known)) strcat(r->known, b);
    }
    memset(r->act, 0, sizeof(r->act));
}
static void t_log(void *a, const char *level, const char *s) {
    run_t *r = a;
    char b[400];                                                    /* console.warn is the program's own voice, not a warning of the gadget: Muse takes those seriously */
    if (strncmp(level, "console.", 8) == 0) { snprintf(b, sizeof(b), "[%s] %.380s", level + 8, s); add_here(r, &r->said, c2d_whole(b)); return; }
    add_here(r, strcmp(level, "log") == 0 ? &r->said : &r->notes, s);
}
static char *t_load(void *a) { run_t *r = a; if (!r->kept) return NULL; size_t n = strlen(r->kept) + 1; char *s = c2d_malloc(n); if (s) memcpy(s, r->kept, n); return s; }
static void t_save(void *a, const char *s) { run_t *r = a; c2d_free_mem(r->kept); size_t n = strlen(s) + 1; r->kept = c2d_malloc(n); if (r->kept) memcpy(r->kept, s, n); }
static int t_file(void *a, const char *name, bool image) {
    run_t *r = a;
    if (r->files >= FILES) return ++r->seq;
    r->file[r->files].id = ++r->seq;
    r->file[r->files].image = image;
    snprintf(r->file[r->files++].name, sizeof(r->file[0].name), "%s", name);
    return r->seq;
}
static int t_raw(void *a, const char *ecu, const char *req, double every, const char **why) {
    run_t *r = a;
    uint8_t d[512];
    if (!r->in->raw || r->in->raw(r->in->host.arg, ecu, req, d, sizeof(d), why) == -2) return 0;
    if (r->raws >= RAWS) { *why = "too many raw reads at the same time: 24 at most"; return 0; }
    r->raw[r->raws].id = ++r->seq;
    r->raw[r->raws].at = r->ms + 120;
    r->raw[r->raws].every = (int64_t)(every * 1000);
    snprintf(r->raw[r->raws].ecu, sizeof(r->raw[0].ecu), "%s", ecu);
    snprintf(r->raw[r->raws++].req, sizeof(r->raw[0].req), "%s", req);
    return r->seq;
}
static void t_raw_stop(void *a, int id) { run_t *r = a; for (int i = 0; i < r->raws; i++) if (r->raw[i].id == id) { r->raw[i] = r->raw[--r->raws]; return; } }
static int t_sget(void *a, const char *k, double *n, char **t) {
    run_t *r = a;
    int kind = csh_get(r->shared, k, n, t);
    if (!kind && !r->in->background && r->absent.lines < 12) add(&r->absent, "%s", k);
    return kind;
}
static bool t_sset(void *a, const char *k, int kind, double n, const char *t) { return csh_set(((run_t *)a)->shared, k, kind, n, t, ((run_t *)a)->ms); }
static int t_skey(void *a, int i, char *o, int c) { return csh_key(((run_t *)a)->shared, i, o, c); }
static double t_device(void *a, const char *k) { H(a); return h->device(h->arg, k); }
/* A rehearsal reads the parts, but writes to none: what is plugged in may be a relay, and what is inside belongs to the gadget. Whether the writing would be refused, or nobody is there, is told all the same */
static int t_i2c(run_t *r, bool write, int bus, int at, int count, const uint8_t *in, size_t n, uint8_t *out, size_t cap, const char **why) {
    H(r);
    uint8_t *held = &r->held[at >> 3 & 15], bit = (uint8_t)(1 << (at & 7));
    int k = h->hw(h->arg, write ? "may" : *held & bit ? "peek" : "read", bus, at, count, in, n, out, cap, why);
    if (write && k >= 0) {
        char b[90];
        int e = snprintf(b, sizeof(b), "{\"address\":\"0x%02x\",\"bytes\":[", at);
        for (size_t i = 0; i < n && i < 12; i++) e += snprintf(b + e, sizeof(b) - (size_t)e, "%s%u", i ? "," : "", in[i]);
        snprintf(b + e, sizeof(b) - (size_t)e, n > 12 ? "...]}" : "]}");
        t_act(r, "hw.write", b);
        *held |= bit;
    } else if (!write && k < 0 && *held & bit && count > 0 && (size_t)count <= cap) {      /* many sensors answer only after they have been told to measure */
        add(&r->notes, "hw: a rehearsal writes to no part, so 0x%02x wasn't told to measure, and its answers here are zeros. To rehearse with values: \"with\": {\"i2c\": {\"0x%02x\": ...}}, see HARDWARE.md", at, at);
        memset(out, 0, (size_t)count);
        return count;
    }
    return k;
}
static int t_hw(void *a, const char *op, int x, int y, int z, const uint8_t *in, size_t n, uint8_t *out, size_t cap, const char **why) {
    H(a);
    run_t *r = a;
    bool mode = strcmp(op, "mode") == 0, drives = mode && y > 2;    /* the pin becomes an output */
    if (h->hw && (strcmp(op, "write") == 0 || strcmp(op, "read") == 0)) return t_i2c(a, op[0] == 'w', x, y, z, in, n, out, cap, why);
    if (h->hw && strcmp(op, "open") == 0) {                         /* the serial port: it listens, but sends nothing */
        int k = h->hw(h->arg, "hear", x, y, z, in, n, out, cap, why);
        if (k < 0) return k;
        char b[60];
        snprintf(b, sizeof(b), "{\"rx\":%d,\"tx\":%d,\"baud\":%d}", x, y, z);
        t_act(a, "hw.open", b);
        if (k == 2) add(&r->notes, "hw.serial: a running program has the port open, so this rehearsal hears nothing");
        r->hears = k == 1;
        return 0;
    }
    if (strcmp(op, "take") == 0 || strcmp(op, "close") == 0) { if (!r->hears) return 0; r->hears = op[0] == 't'; }
    static const char *const ACTS[] = {"set", "pwm", "leds", "send", "give", NULL};
    for (int i = 0; ACTS[i]; i++) if (drives || strcmp(op, ACTS[i]) == 0) {   /* what works outside: not done, only listed */
        char b[90];
        if (h->hw && strcmp(op, "send") != 0 && h->hw(h->arg, "allowed", x, y, z, strcmp(op, "give") == 0 ? in : NULL, strcmp(op, "give") == 0 ? n : 0, out, cap, why) < 0) return -1;
        if (drives) snprintf(b, sizeof(b), "{\"pin\":%d,\"mode\":\"%s\"}", x, y == 3 ? "out" : "open");
        else if (strcmp(op, "give") == 0) snprintf(b, sizeof(b), "{\"%.*s\":[%d,%d,%d]}", (int)(n < 12 ? n : 12), in ? (const char *)in : "", x, y, z);
        else if (strcmp(op, "send") == 0) snprintf(b, sizeof(b), "{\"bytes\":%u}", (unsigned)n);
        else if (strcmp(op, "leds") == 0) snprintf(b, sizeof(b), "{\"pin\":%d,\"count\":%u}", x, (unsigned)(n / 3));
        else snprintf(b, sizeof(b), op[0] == 'p' ? "{\"pin\":%d,\"hz\":%d,\"per_mille\":%d}" : "{\"pin\":%d,\"level\":%d}", x, y, z);
        char name[16];
        snprintf(name, sizeof(name), "hw.%s", op);
        t_act(a, name, b);
        return 0;
    }
    return h->hw ? h->hw(h->arg, mode ? "try" : op, x, y, z, in, n, out, cap, why) : -1;
}
static bool t_page(void *a, int i, char *out, size_t cap) { H(a); return h->page && h->page(h->arg, i, out, cap); }
/* 細かい加速度の見本: 走っているような揺れ。11.2 Hz（80 km/h のタイヤ 1 回転）と、道の細かい揺れ */
static int t_motion(void *a, int n, float *x, float *y, float *z, double *hz) {
    run_t *r_ = a;
    int64_t at = r_->ms / 10;
    *hz = 100;
    if (r_->motion < 0) r_->motion = r_->ms;     /* 本体と同じに、始めは空で、使っている間にたまる */
    if (n > (r_->ms - r_->motion) / 10) n = (int)((r_->ms - r_->motion) / 10);
    for (int i = 0; i < n; i++) {
        double t = (double)(at - n + 1 + i) / 100, w = 6.2831853 * 11.2 * t;
        uint32_t r = (uint32_t)(at + i) * 2654435761u;
        double e = (double)(r >> 16 & 1023) / 512 - 1, f = (double)(r >> 5 & 1023) / 512 - 1;
        x[i] = (float)(0.020 * sin(w) + 0.006 * e + 0.05 * sin(t * 1.7));
        y[i] = (float)(0.35 + 0.012 * sin(2 * w + 1) + 0.006 * f);
        z[i] = (float)(0.93 + 0.010 * sin(w + 0.5) + 0.008 * e * f);
    }
    return n;
}

/* 届くはずのものを届ける。 */
static bool deliver(run_t *r, cjs_t *j, cjs_error_t *e) {
    bool ok = true;
    for (int i = 0; ok && i < r->raws; i++) {
        if (r->raw[i].at > r->ms) continue;
        uint8_t d[512];
        const char *why = "no answer from the car";
        int id = r->raw[i].id, n = r->in->raw(r->in->host.arg, r->raw[i].ecu, r->raw[i].req, d, sizeof(d), &why);
        if (n < 0) add(&r->notes, "car.read(\"%s\", \"%s\"): there is no sample answer for this request, so the trial run reported a failure. Only the real car can show what it returns", r->raw[i].ecu, r->raw[i].req);
        if (r->raw[i].every) r->raw[i].at = r->ms + r->raw[i].every; else r->raw[i] = r->raw[--r->raws], i--;
        ok = cjs_raw(j, id, d, n < 0 ? -1 : n, "no answer (trial run)", e);
    }
    while (ok && r->files) {
        int id = r->file[0].id;
        bool image = r->file[0].image, found = false;
        char name[96];
        memcpy(name, r->file[0].name, sizeof(name));
        memmove(r->file, r->file + 1, (size_t)--r->files * sizeof(r->file[0]));
        for (int i = 0; ok && i < r->in->asset_count && !found; i++) {
            const ctry_asset_t *a = &r->in->assets[i];
            if (strcmp(a->name, name) != 0) continue;
            found = true;
            if (!a->data) add(&r->notes, "%s \"%s\" couldn't be read: %s", image ? "image" : "file", name, a->why ? a->why : "?");
            if (!image) { ok = cjs_file(j, id, (const char *)a->data, a->len, a->why, e); continue; }
            c2d_image_t *im = a->data && r->in->decode ? r->in->decode(a->data, a->len) : NULL;
            if (a->data && !im) add(&r->notes, "image \"%s\" isn't a PNG or JPEG this gadget can show (at most 640x480)", name);
            ok = cjs_image(j, id, im, e);
            c2d_image_unref(im);
        }
        if (!found) { add(&r->wanted, "%s", name); if (ok) ok = image ? cjs_image(j, id, NULL, e) : cjs_file(j, id, NULL, 0, "not fetched yet", e); }
    }
    return ok;
}

/* ---- 読みやすさ ---- */

typedef struct { float size; uint32_t argb; c2d_box_t raw, box; const char *s; int n; bool missing; int at; } said_t;
static float light(uint32_t rgb) {   /* 相対輝度（WCAG）。画素ごとに呼ぶので、曲線は表にしておく */
    static float curve[256];
    if (curve[255] == 0) for (int i = 0; i < 256; i++) { float c = (float)i / 255; curve[i] = c <= 0.04f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
    return 0.2126f * curve[rgb >> 16 & 255] + 0.7152f * curve[rgb >> 8 & 255] + 0.0722f * curve[rgb & 255];
}
static uint32_t rgb_of(uint16_t p) { uint32_t r = p >> 11, g = p >> 5 & 63, b = p & 31; return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2); }

/* 文字の色の画素（インク）と、それ以外の画素を、できあがった絵の上で比べる。縁取りや影で浮き上がっていれば読める。
 * 上から塗られてインクが見つからない字は、見えていないので何も言わない。読みにくければ say に書いて false */
static bool contrast(const said_t *k, const uint16_t *fb, int w, int h, char *say, size_t cap) {
    int x0 = k->box.x0 - 1, y0 = k->box.y0 - 1, x1 = k->box.x1 + 1, y1 = k->box.y1 + 1, ink = 0, rest = 0;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (x1 - x0 < 3 || y1 - y0 < 3) return true;
    int hist[64] = {0}, r0 = k->argb >> 16 & 255, g0 = k->argb >> 8 & 255, b0 = k->argb & 255, a = (int)(k->argb >> 24), step = (x1 - x0) * (y1 - y0) > 20000 ? 2 : 1;
    if (a < 230) {       /* 透けた文字: 下の色と混ざった色を、四角のふちの平均から見積もる */
        uint32_t sum[3] = {0};
        int m = 0;
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x += y == y0 || y == y1 - 1 ? 1 : x1 - x0 - 1) { uint32_t p = rgb_of(fb[y * w + x]); sum[0] += p >> 16; sum[1] += p >> 8 & 255; sum[2] += p & 255; m++; }
        r0 = (r0 * a + (int)(sum[0] / (uint32_t)m) * (255 - a)) / 255; g0 = (g0 * a + (int)(sum[1] / (uint32_t)m) * (255 - a)) / 255; b0 = (b0 * a + (int)(sum[2] / (uint32_t)m) * (255 - a)) / 255;
    }
    float f = light((uint32_t)(r0 << 16 | g0 << 8 | b0)) + 0.05f;
    for (int y = y0; y < y1; y += step) for (int x = x0; x < x1; x += step) {
        uint32_t p = rgb_of(fb[y * w + x]);
        int d = abs((int)(p >> 16) - r0) + abs((int)(p >> 8 & 255) - g0) + abs((int)(p & 255) - b0);
        if (d < 30) { ink++; continue; }
        float g = light(p) + 0.05f, q = g > f ? g / f : f / g;
        int i = (int)((q - 1) * 6);          /* 1.0 から 1/6 刻み */
        hist[i < 63 ? i : 63]++;
        rest++;
    }
    if (rest < 8) { snprintf(say, cap, "text \"%.*s\" can't be seen: it has the same colour as what is behind it", k->n, k->s); return ink == 0; }
    if (ink * 60 < ink + rest) return true;
    int i = 63, seen = 0;                    /* 差の大きいほうから 1/4 の所。ふちのぼけた画素や、離れた所の色に引っ張られない */
    while (i > 0 && (seen += hist[i]) * 4 < rest) i--;
    float ratio = 1 + (float)i / 6;
    if (ratio >= (k->size < 24 ? 3.2f : 2.4f)) return true;
    snprintf(say, cap, "text \"%.*s\" is hard to see: its colour is too close to what is behind it (contrast %.1f, aim for 4.5 or more)", k->n, k->s, (double)ratio);
    return false;
}

static void look(run_t *r, c2d_t *c, const uint16_t *fb, int w, int h, ctry_t *o) {
    char say[250];
    const c2d_list_t *l = &c->shown;
    said_t *t = c2d_calloc(96, sizeof(*t));
    int n = 0;
    if (!t) return;
    for (int i = 0; i < l->count && n < 96; i++) {
        const uint32_t *op = l->w + l->at[i];
        if (op[1] >> 24 != C2D_OP_NOTE) continue;
        said_t *k = &t[n++];
        const uint32_t *b = op + C2D_HEAD;
        memcpy(&k->size, b, 4);
        k->argb = b[1];
        k->raw = (c2d_box_t){(int16_t)b[2], (int16_t)(b[2] >> 16), (int16_t)b[3], (int16_t)(b[3] >> 16)};
        k->box = (c2d_box_t){(int16_t)op[2], (int16_t)(op[2] >> 16), (int16_t)op[3], (int16_t)(op[3] >> 16)};
        k->n = (int)(b[4] >> 1);
        k->missing = b[4] & 1;
        k->s = (const char *)(b + 5);
        k->at = i;
        for (int j = i + 1; j < l->count; j++) {   /* あとで塗りつぶされていれば、見えていない */
            const uint32_t *q = l->w + l->at[j];
            if ((q[5] >> 16 & C2D_F_COVER) && (int16_t)q[2] <= k->box.x0 && (int16_t)(q[2] >> 16) <= k->box.y0 && (int16_t)q[3] >= k->box.x1 && (int16_t)(q[3] >> 16) >= k->box.y1) { n--; break; }
        }
    }
    int tiny = 0;
    for (int i = 0; i < n; i++) {
        const said_t *k = &t[i];
        int cut_r = k->raw.x1 - w, cut_l = -k->raw.x0, cut_t = -k->raw.y0, cut_b = k->raw.y1 - h, tw = k->raw.x1 - k->raw.x0;
        if (tw < 1 || k->raw.y1 <= k->raw.y0) continue;
        if (k->missing) {
            bool ascii = true;     /* 英数字だけなのに無い: アイコンの名前 */
            for (int q = 0; q < k->n; q++) if ((unsigned char)k->s[q] >= 0x80) ascii = false;
            snprintf(say, sizeof(say), ascii ? "there is no icon called \"%.*s\": see workspace/hana-log/ICONS.md" : "text \"%.*s\" has a character that no font here contains", k->n, k->s);
            add_here(r, &r->notes, say);
        }
        if (k->raw.x0 >= w || k->raw.y0 >= h || k->raw.x1 <= 0 || k->raw.y1 <= 0) { snprintf(say, sizeof(say), "text \"%.*s\" is completely outside the screen (x %d to %d, y %d to %d)", k->n, k->s, k->raw.x0, k->raw.x1, k->raw.y0, k->raw.y1); add_here(r, &r->notes, say); }
        else if (cut_r > 1) { snprintf(say, sizeof(say), "text \"%.*s\" is cut off at the right edge by %d px (it is %d px wide at size %.0f)", k->n, k->s, cut_r, tw, (double)k->size); add_here(r, &r->notes, say); }
        else if (cut_l > 1) { snprintf(say, sizeof(say), "text \"%.*s\" is cut off at the left edge by %d px", k->n, k->s, cut_l); add_here(r, &r->notes, say); }
        else if (cut_t > 1) { snprintf(say, sizeof(say), "text \"%.*s\" is cut off at the top by %d px", k->n, k->s, cut_t); add_here(r, &r->notes, say); }
        else if (cut_b > 1) { snprintf(say, sizeof(say), "text \"%.*s\" is cut off at the bottom by %d px", k->n, k->s, cut_b); add_here(r, &r->notes, say); }
        else {   /* clip() で切れている */
            int seen = (k->box.x1 - k->box.x0) * (k->box.y1 - k->box.y0), all = tw * (k->raw.y1 - k->raw.y0);
            for (int j = 0; j < n && seen; j++) if (j != i && t[j].n == k->n && memcmp(t[j].s, k->s, (size_t)k->n) == 0 && memcmp(&t[j].raw, &k->raw, sizeof(k->raw)) == 0) seen = 0;   /* 切り抜きを変えて 2 度描く技（水面の上と下で色を変えるなど） */
            if (seen > 0 && seen * 10 < all * 8) { snprintf(say, sizeof(say), "text \"%.*s\" is partly hidden by clip()", k->n, k->s); add_here(r, &r->notes, say); }
        }
        if (k->size < 11) tiny++;
        if (!r->scene && (o->text_min == 0 || k->size < o->text_min)) o->text_min = k->size;
        if (!r->scene && k->size > o->text_max) o->text_max = k->size;
        bool under = false;            /* 上に別の文字を重ねた下地（7 セグの消えた「8」、影、縁取り…） */
        for (int j = i + 1; j < n; j++) {
            const said_t *m = &t[j];
            int x0 = k->raw.x0 > m->raw.x0 ? k->raw.x0 : m->raw.x0, x1 = k->raw.x1 < m->raw.x1 ? k->raw.x1 : m->raw.x1;
            int y0 = k->raw.y0 > m->raw.y0 ? k->raw.y0 : m->raw.y0, y1 = k->raw.y1 < m->raw.y1 ? k->raw.y1 : m->raw.y1;
            if (x1 - x0 < 2 || y1 - y0 < 2) continue;
            int a = tw * (k->raw.y1 - k->raw.y0), b = (m->raw.x1 - m->raw.x0) * (m->raw.y1 - m->raw.y0), both = (x1 - x0) * (y1 - y0);
            bool ghost = k->n > 0;     /* 「88.8」のような、消えている桁の見せかけ */
            for (int q = 0; q < k->n && ghost; q++) ghost = strchr("8.:-~ ", k->s[q]) != NULL;
            if ((k->n == m->n && memcmp(k->s, m->s, (size_t)k->n) == 0) || (ghost && both * 100 > b * 60)) { under = under || both * 100 > a * 40; continue; }
            int hk = k->raw.y1 - k->raw.y0, hm = m->raw.y1 - m->raw.y0;
            if (both * 100 > (a < b ? a : b) * 12 || (x1 - x0 > 4 && (y1 - y0) * 10 > (hk < hm ? hk : hm) * 7)) {   /* 面積で 1 割あまりか、同じ行で端どうしがぶつかっている */ snprintf(say, sizeof(say), "texts \"%.*s\" and \"%.*s\" overlap around (%d, %d)", k->n, k->s, m->n, m->s, (x0 + x1) / 2, (y0 + y1) / 2); add_here(r, &r->notes, say); }
        }
        if (!under && !contrast(k, fb, w, h, say, sizeof(say))) add_here(r, &r->notes, say);
    }
    if (tiny) { snprintf(say, sizeof(say), "%d text(s) are smaller than 11 px: hard to read on this 2-inch screen", tiny); add_here(r, &r->notes, say); }
    bool same = true;
    for (int i = 1; i < w * h && same; i++) same = fb[i] == fb[0];
    if (same) { snprintf(say, sizeof(say), "the screen is empty: one flat colour"); add_here(r, &r->notes, say); }
    c2d_free_mem(t);
}

/* ---- 動かす ---- */

static int64_t show(cjs_t *j, uint16_t *fb, int w, int64_t (*real)(void *), void *arg) {   /* 塗る。かかった ms */
    c2d_box_t b[C2D_BOXES];
    int64_t t = real(arg);
    int n = c2d_commit(cjs_canvas(j), b);
    while (n--) c2d_paint(cjs_canvas(j), b[n], fb, w);
    return real(arg) - t;
}

/* 並べた絵の 1 コマ */
#define CELL_W 160
#define CELL_H 120
#define GAP 4
#define NAME_H 15
#define CELL_ALL (CELL_H + NAME_H + GAP)
#define PAPER 0x4a69
static void sheet_new(ctry_t *o, int n, int columns) {
    o->cell = c2d_calloc((size_t)n, sizeof(*o->cell));
    o->cells = n;
    o->columns = columns;
}
/* となりか上と 1 段しか違わない画素は、同じ色にする。見た目は変わらず、グラデーションの点々が消えて、ずっと小さく詰まる */
static uint16_t steady(const uint16_t *px, int x, int y, int r, int g, int b) {
    for (int k = 0; k < 2; k++) {
        if (k ? !y : !x) continue;
        uint16_t p = px[(y - k) * CELL_W + x - (1 - k)];
        if (abs((p >> 11) - r) <= 1 && abs((p >> 5 & 63) - g) <= 1 && abs((p & 31) - b) <= 1) return p;
    }
    return (uint16_t)(r << 11 | g << 5 | b);
}
static void sheet_put(ctry_t *o, int at, const uint16_t *fb, int w, int h, const char *name) {   /* 縮めて置き、下に名前を書く */
    uint16_t *px = o->cell && at < o->cells ? c2d_malloc(CELL_W * CELL_ALL * 2) : NULL;
    if (!px) return;
    for (int i = 0; i < CELL_W * CELL_ALL; i++) px[i] = PAPER;
    /* 枠に入るまで縮める（320x240 なら、ちょうど半分）。余りは左右か上下に空ける */
    float s = fmaxf(fmaxf((float)w / CELL_W, (float)h / CELL_H), 1);
    int cw = (int)((float)w / s), ch = (int)((float)h / s), left = (CELL_W - cw) / 2, top = (CELL_H - ch) / 2;
    for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) {
        int x0 = (int)((float)x * s), y0 = (int)((float)y * s), x1 = (int)((float)(x + 1) * s), y1 = (int)((float)(y + 1) * s), n = (x1 - x0) * (y1 - y0);
        uint32_t red = (uint32_t)n / 2, green = red, blue = red;
        for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) { uint16_t v = fb[j * w + i]; red += v >> 11; green += v >> 5 & 63; blue += v & 31; }
        px[(top + y) * CELL_W + left + x] = steady(px, left + x, top + y, (int)red / n, (int)green / n, (int)blue / n);
    }
    c2d_font_t f;
    font_run_t run;
    font_glyph_t g;
    if (font_parse("500 12px sans-serif", &f, NULL, 0)) for (font_run_begin(&run, &f, name, 0); font_run_next(&run, &g);) {
        const font_mask_t *m = font_mask(g.id, font_look(&f), f.f.px, 0);
        for (int y = 0; m && y < m->h; y++) for (int x = 0; x < m->w; x++) {
            int X = (int)g.x + m->x + x, Y = CELL_H + 12 + m->y + y, v = m->a[y * m->w + x];
            if (X < 0 || Y < 0 || X >= CELL_W || Y >= CELL_ALL || v < 40) continue;
            uint32_t t = (uint32_t)(v >> 3);
            px[Y * CELL_W + X] = (uint16_t)((9 + (22 * t >> 5)) << 11 | (19 + (44 * t >> 5)) << 5 | (9 + (22 * t >> 5)));
        }
    }
    c2d_free_mem(o->cell[at]);
    o->cell[at] = cpic_new(px, CELL_W, CELL_ALL, CELL_W);
    c2d_free_mem(px);
}
static void picture_row(const void *arg, int y, uint16_t *out) { cpic_row(((const ctry_t *)arg)->picture, y, out); }
static void sheet_row(const void *arg, int y, uint16_t *out) {
    const ctry_t *t = arg;
    for (int i = 0, w = t->columns * (CELL_W + GAP) + GAP; i < w; i++) out[i] = PAPER;
    for (int i = 0; i < t->columns; i++) {
        int k = y / CELL_ALL * t->columns + i;
        if (k < t->cells && t->cell[k]) cpic_row(t->cell[k], y % CELL_ALL, out + GAP + i * (CELL_W + GAP));
    }
}
uint8_t *ctry_png(ctry_t *t, bool sheet, size_t *len, void *(*re)(void *, size_t)) {
    if (!sheet && t->png) { uint8_t *p = t->png; *len = t->png_len; t->png = NULL; return p; }
    if (sheet) return t->cell ? canvas_png_rows(sheet_row, t, t->columns * (CELL_W + GAP) + GAP, (t->cells + t->columns - 1) / t->columns * CELL_ALL, len, re) : NULL;
    return t->picture ? canvas_png_rows(picture_row, t, t->picture->w, t->picture->h, len, re) : NULL;
}
static void all_again(cjs_t *j, uint16_t *fb, int w) {   /* 途中を塗っていなくても、今の絵を丸ごと塗る */
    c2d_box_t b[C2D_BOXES];
    c2d_dirty(cjs_canvas(j));
    int n = c2d_commit(cjs_canvas(j), b);
    while (n--) c2d_paint(cjs_canvas(j), b[n], fb, w);
}

#define COLD 3                             /* 始めの何コマかは、字の型や別紙を作るので遅い。速さには数えない */
#define TIMES 40
typedef struct { cjs_t *j; uint16_t *fb; ctry_t *o; int w, data, worst, total, frames, quick; bool paint; uint16_t js[TIMES], px[TIMES]; } play_t;   /* total: JavaScript の ms の合計、quick: すぐ次を頼んだコマの数、js・px: 1 コマごとの ms */
static int middle(const uint16_t *a, int n) {   /* まん中の値。ほかの仕事に割り込まれたコマに引きずられない */
    uint16_t v[TIMES];
    memcpy(v, a, (size_t)n * sizeof(*v));
    for (int i = 1; i < n; i++) for (int k = i; k > 0 && v[k] < v[k - 1]; k--) { uint16_t t = v[k]; v[k] = v[k - 1]; v[k - 1] = t; }
    return n ? v[n / 2] : 0;
}
/* 早回しの時計で end まで動かす */
static bool play(run_t *r, play_t *p, int end, int step, int64_t stop_at) {
    const ctry_in_t *in = r->in;
    while (r->ms < end) {
        int next = -1;
        int64_t a = t_real(r);
        bool fresh = r->ms >= p->data;
        if (fresh) p->data += 1000;
        if (!deliver(r, p->j, &p->o->err) || !cjs_tick(p->j, fresh, &next, &p->o->err)) return false;
        int64_t took = t_real(r) - a;
        if (next >= 0 && next <= 250) p->quick++;
        if (p->paint) {
            if (in->us && p->frames == COLD) c2d_cost(in->us);
            int64_t t = show(p->j, p->fb, p->w, t_real, r);
            int k = p->frames - COLD;
            if (k >= 0 && k < TIMES) { p->js[k] = (uint16_t)(took < 60000 ? took : 60000); p->px[k] = (uint16_t)t; }
        }
        else { c2d_box_t b[C2D_BOXES]; c2d_commit(cjs_canvas(p->j), b); }
        if (took > p->worst) p->worst = (int)took;
        p->total += (int)took;
        p->frames++;
        if (t_real(r) > stop_at) {          /* 重い画面で、待たせすぎない */
            if (!r->scene && end - r->ms > 300) add(&r->notes, "this program is slow, so the trial stopped after %.1f of %.1f seconds: what happens later wasn't seen. On the gadget a frame takes about %d ms", (double)r->ms / 1000, (double)end / 1000, p->frames ? p->total / p->frames : 0);
            break;
        }
        int64_t to = next >= 0 && next < 1000 ? r->ms + (next < step ? step : next) : r->ms + 1000;
        for (int i = 0; i < r->raws; i++) if (r->raw[i].at < to) to = r->raw[i].at > r->ms ? r->raw[i].at : r->ms + 1;
        if (r->files) to = r->ms + 1;
        if (to > p->data) to = p->data;
        r->ms = to > end ? end : to;
        in->scene(in->host.arg, in->first + r->scene, r->ms);
    }
    return true;
}

static bool one(run_t *r, const char *src, size_t len, int w, int h, uint16_t *fb, ctry_t *o) {
    const ctry_in_t *in = r->in;
    cjs_host_t host = in->host;
    host.arg = r;
    host.trial = true;
    host.background = in->background;
    host.with = in->with;
    host.now_ms = t_now; host.real_ms = t_real; host.wall_ms = t_wall; host.number = t_number; host.text = t_text; host.list = t_list; host.history = t_history; host.trip = t_trip; host.signal = t_signal;
    host.data = t_data; host.act = t_act; host.log = t_log; host.load = t_load; host.save = t_save; host.file = t_file; host.raw = t_raw; host.raw_stop = t_raw_stop;
    host.shared_get = t_sget; host.shared_set = t_sset; host.shared_key = t_skey; host.device = t_device; host.motion = t_motion; host.page = t_page; host.hw = t_hw;
    r->ms = 0;
    r->motion = -1;
    r->wall = in->wall ? in->wall(in->host.arg, in->first + r->scene) : 0;
    if (!r->wall) { struct timeval tv; gettimeofday(&tv, NULL); r->wall = (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000; }
    r->raws = r->files = 0;
    csh_free(r->shared);
    r->shared = csh_new();
    if (!r->shared) { snprintf(o->err.text, sizeof(o->err.text), "out of memory"); return false; }
    char k[48];
    for (int i = 0; in->shared && csh_key(in->shared, i, k, sizeof(k)); i++) {   /* 裏で動いているプログラムが、いま置いている値から始める */
        double v = 0;
        char *t = NULL;
        int kind = csh_get(in->shared, k, &v, &t);
        csh_set(r->shared, k, kind, v, t, 0);
        c2d_free_mem(t);
    }
    in->scene(in->host.arg, in->first + r->scene, 0);
    cjs_t *j = cjs_new(&host, w, h, in->memory);
    if (!j) { memset(&o->err, 0, sizeof(o->err)); snprintf(o->err.text, sizeof(o->err.text), "out of memory"); o->err.memory = true; return false; }
    memset(fb, 0, (size_t)(w * h) * 2);
    cjs_screen(j, fb, w);
    c2d_notes(cjs_canvas(j), true);
    int64_t t0 = t_real(r);
    bool ok = cjs_load(j, src, len, &o->err), first = r->scene == 0, draws = !in->background;
    if (ok && first && t_real(r) - t0 > 1200) { char b[160]; snprintf(b, sizeof(b), "it takes %.1f s to start, which the user sees on every page change: prepare less at top level, or spread it over the first frames", (double)(t_real(r) - t0) / 1000); add(&r->notes, "%s", b); }
    play_t p = {.j = j, .fb = fb, .o = o, .w = w, .paint = first && draws};
    if (ok) {
        int64_t took = p.paint ? show(j, fb, w, t_real, r) : 0;
        if (first) o->paint_ms = (int)took;
        int end = first && in->run_ms ? in->run_ms : in->background ? (first ? 12000 : 3000) : first ? 2200 : 1000;
        if (first && !in->run_ms && cjs_least(j) > end) end = cjs_least(j);
        ok = play(r, &p, end, 100, t_real(r) + (first ? end > 3000 ? 10000 : 5000 : r->budget));
        if (p.paint && in->us && p.frames > COLD) {
            char say[170];
            int k = p.frames - COLD < TIMES ? p.frames - COLD : TIMES, js = middle(p.js, k), paint = middle(p.px, k), all = js + paint < 50 ? 50 : js + paint;
            c2d_cost_say(p.frames - COLD, say, sizeof(say));
            c2d_cost(NULL);
            if (p.quick * 2 > p.frames) {
                snprintf(o->speed, sizeof(o->speed), "about %d frames a second: %d ms of JavaScript and %d ms of painting each%s%s%s", 1000 / all, js, paint, say[0] ? " (" : "", say, say[0] ? ")" : "");
                if (all > 160) add(&r->notes, "it moves at only %s. Keep what doesn't change on an OffscreenCanvas, change less of the screen per frame, or draw fewer and thinner lines", o->speed);
            }
        }
        for (int i = 0; ok && first && in->frames > 1 && i < in->frames; i++) {      /* 動きを、コマの並びで見せる */
            char name[24];
            int every = in->every_ms > 0 ? in->every_ms : 100;
            snprintf(name, sizeof(name), "%.2f s", (double)r->ms / 1000);
            sheet_put(o, i, fb, w, h, name);
            if (i + 1 < in->frames) ok = play(r, &p, (int)r->ms + every, every < 50 ? every : 50, t0 + 20000);
        }
    }
    if (ok && draws) {
        if (!first) all_again(j, fb, w);
        look(r, cjs_canvas(j), fb, w, h, o);
        if (in->all) sheet_put(o, r->scene, fb, w, h, in->scenes[r->scene]);
        if (first) o->picture = cpic_new(fb, w, h, w);       /* このあとの「押してみる」で変わらないうちに */
    }
    if (ok && first) {
        o->moves = cjs_moves(j);
        o->touch = cjs_wants_touch(j);
        o->draw_ms = p.frames ? p.total / p.frames : 0;
        o->ops = c2d_ops(cjs_canvas(j));
        o->bytes = cjs_memory(j);
        if (!o->moves) add(&r->notes, in->background ? "nothing will ever run again: put the work in function update(), or use setInterval / car.watch" : "nothing will ever be redrawn: put the drawing in function draw(), or use requestAnimationFrame / setInterval");
        text_t sh = {0};
        for (int i = 0; csh_key(r->shared, i, k, sizeof(k)); i++) {
            double v = 0;
            char *t = NULL;
            if (csh_get(r->shared, k, &v, &t) == 1) add(&sh, "%s = %.6g", k, v); else add(&sh, "%s = %.150s", k, t ? t : "?");
            c2d_free_mem(t);
        }
        o->shared = sh.s;
        if (p.worst > 400) add(&r->notes, "one frame took %d ms of JavaScript: do less per frame", p.worst);
        const char *what;
        int line, gone = cjs_undrawn(j, &what, &line);
        if (gone > 2) add(&r->notes, "%s in line %d got a coordinate that isn't a number (NaN or undefined), %d times in this run: nothing is drawn there. Usual reasons: an object used as a number (car.history gives {t, v}: use p.v), a misspelt name, or a value the car doesn't have in this situation", what, line, gone);
        char list[200] = "";
        for (const char *s = r->absent.s; s && *s; s += strcspn(s, "\n") + 1) {     /* 自分で置かないまま読んだ shared */
            snprintf(k, sizeof(k), "%.*s", (int)(strcspn(s, "\n") < 40 ? strcspn(s, "\n") : 40), s);
            double v;
            char *t = NULL;
            if (!csh_get(r->shared, k, &v, &t) && strlen(list) + strlen(k) + 12 < sizeof(list)) { strcat(list, list[0] ? ", shared." : "shared."); strcat(list, k); }
            c2d_free_mem(t);
        }
        if (list[0]) add(&r->notes, "%s had no value in this run (background programs don't run in it). To see the screen filled in, use look with \"with\": {\"shared\": {...}}", list);
    }
    int lost = ok ? c2d_overflow(cjs_canvas(j)) : 0;
    if (lost) add_here(r, &r->notes, lost == 2 ? "part of the drawing is missing: the gadget ran out of memory. Use fewer or smaller OffscreenCanvas layers and pictures (a full-screen one takes 150 KB)" : "part of the drawing is missing: one path can have at most 24,000 points");
    o->used |= cjs_used(j, &o->lists);
    acts_check(r);                     /* 下の「押してみる」は、続けざまに何度も押すので数えない */
    if (ok && first && o->touch && !in->with && !in->frames) {   /* 押してみる。間違いが出ないかだけを見る */
        for (int i = 0; ok && i < 20; i++) {
            int x = 32 + i % 5 * 64, y = 30 + i / 5 * 60, next;
            ok = cjs_touch(j, "down", x, y, NULL, &o->err) && cjs_touch(j, "up", x, y, NULL, &o->err) && cjs_touch(j, "tap", x, y, NULL, &o->err);
            r->ms += 120;
            ok = ok && deliver(r, j, &o->err) && cjs_tick(j, i % 4 == 0, &next, &o->err);
            c2d_box_t b[C2D_BOXES];
            c2d_commit(cjs_canvas(j), b);
            if (t_real(r) - t0 > 8000) break;
        }
        if (!ok) o->scene = "tapping the screen";
    }
    acts_end(r);
    cjs_free(j);
    if (r->hears) in->host.hw(in->host.arg, "close", 0, 0, 0, NULL, 0, NULL, 0, NULL);
    r->hears = false;
    return ok;
}

void ctry_run(const ctry_in_t *in, const char *src, size_t len, int w, int h, ctry_t *o) {
    run_t r = {.in = in};
    memset(o, 0, sizeof(*o));
    uint16_t *fb = c2d_malloc((size_t)(w * h) * 2);
    o->ok = fb;
    if (!o->ok) snprintf(o->err.text, sizeof(o->err.text), "out of memory");
    int count = 0;
    while (in->scenes[count]) count++;
    if (in->all && !in->background) sheet_new(o, count, 4);
    else if (in->frames > 1) sheet_new(o, in->frames, in->frames < 4 ? in->frames : 4);
    int64_t t0 = t_real(&r);
    for (int i = 0; o->ok && in->scenes[i]; i++) {
        int64_t took = t_real(&r) - t0, each = (16000 - took) / (count - i);     /* どんな画面でも、全部の場面を 16 秒ほどで見終わるように */
        if (i > 4 && took > 25000) { add(&r.notes, "it is so slow that only the first %d situations were tried, up to \"%s\"", i, in->scenes[i - 1]); break; }
        r.budget = each < 150 ? 150 : each > 800 ? 800 : (int)each;
        r.scene = i;
        c2d_free_mem(r.kept);
        r.kept = NULL;
        if (!i && in->kept) t_save(&r, in->kept);
        o->ok = one(&r, src, len, w, h, fb, o);
        if (!o->ok && !o->scene) o->scene = in->scenes[i];
        if (!i && o->picture && (o->png = canvas_png_rows(picture_row, o, o->picture->w, o->picture->h, &o->png_len, c2d_realloc))) {   /* 詰めて持つより 1/3 で済み、残りの場面のための場所が空く */
            uint8_t *p = c2d_realloc(o->png, o->png_len);
            if (p) o->png = p;
            c2d_free_mem(o->picture);
            o->picture = NULL;
        }
    }
    o->notes = r.notes.s;
    o->said = r.said.s;
    o->did = r.did.s;
    o->wanted = r.wanted.s;
    csh_free(r.shared);
    c2d_free_mem(fb);
    c2d_free_mem(r.kept);
    c2d_free_mem(r.absent.s);
}
void ctry_free(ctry_t *t) {
    for (int i = 0; t->cell && i < t->cells; i++) c2d_free_mem(t->cell[i]);
    c2d_free_mem(t->picture); c2d_free_mem(t->png); c2d_free_mem(t->cell); c2d_free_mem(t->notes); c2d_free_mem(t->said); c2d_free_mem(t->did); c2d_free_mem(t->wanted); c2d_free_mem(t->shared); memset(t, 0, sizeof(*t)); }
