/* SPDX-License-Identifier: MIT */
#include "canvas_shared.h"

#include <math.h>
#include <string.h>

#include "canvas_port.h"

#define KEYS 48
#define ROWS 1024
#define STEP_MS 200            /* これより細かい変化は、同じ 1 点にまとめる */
typedef struct { int64_t ms; float v; } dot_t;
typedef struct { char key[40]; int kind; double num; char *text; dot_t *dot; int head, count; } slot_t;
struct csh { slot_t slot[KEYS]; int count; int64_t newest; };   /* newest: いちばん新しく数が置かれた時刻。履歴はここから数える */

csh_t *csh_new(void) { return c2d_calloc(1, sizeof(csh_t)); }
static void empty(slot_t *k) { c2d_free_mem(k->text); c2d_free_mem(k->dot); memset(k, 0, sizeof(*k)); }
void csh_free(csh_t *s) { if (!s) return; for (int i = 0; i < s->count; i++) empty(&s->slot[i]); c2d_free_mem(s); }
static int find(const csh_t *s, const char *key) { for (int i = 0; i < s->count; i++) if (strcmp(s->slot[i].key, key) == 0) return i; return -1; }

int csh_get(const csh_t *s, const char *key, double *num, char **text) {
    int i = find(s, key);
    if (i < 0) return 0;
    *num = s->slot[i].num;
    if (s->slot[i].kind == 2) { size_t n = strlen(s->slot[i].text) + 1; *text = c2d_malloc(n); if (!*text) return 0; memcpy(*text, s->slot[i].text, n); }
    return s->slot[i].kind;
}
bool csh_set(csh_t *s, const char *key, int kind, double num, const char *text, int64_t now) {
    int i = find(s, key);
    if (!kind) {
        if (i < 0) return true;
        empty(&s->slot[i]);
        memmove(&s->slot[i], &s->slot[i + 1], (size_t)(s->count - i - 1) * sizeof(slot_t));
        memset(&s->slot[--s->count], 0, sizeof(slot_t));
        return true;
    }
    if (i < 0) {
        if (s->count >= KEYS || !*key || strlen(key) >= sizeof(s->slot[0].key)) return false;
        i = s->count++;
        strcpy(s->slot[i].key, key);
    }
    slot_t *k = &s->slot[i];
    char *t = NULL;
    if (kind == 2) { size_t n = strlen(text) + 1; t = c2d_malloc(n); if (!t) return false; memcpy(t, text, n); }
    c2d_free_mem(k->text);
    k->text = t;
    k->kind = kind;
    k->num = num;
    if (kind != 1) return true;
    if (now > s->newest) s->newest = now;
    if (!k->dot) { k->dot = c2d_malloc(ROWS * sizeof(dot_t)); k->head = k->count = 0; if (!k->dot) return true; }
    if (k->count && now - k->dot[(k->head + ROWS - 1) % ROWS].ms < STEP_MS) { k->dot[(k->head + ROWS - 1) % ROWS].v = (float)num; return true; }
    k->dot[k->head] = (dot_t){now, (float)num};
    k->head = (k->head + 1) % ROWS;
    if (k->count < ROWS) k->count++;
    return true;
}
int csh_key(const csh_t *s, int i, char *out, int cap) {
    if (i < 0 || i >= s->count) return 0;
    int n = (int)strlen(s->slot[i].key);
    if (n >= cap) n = cap - 1;
    memcpy(out, s->slot[i].key, (size_t)n);
    out[n] = 0;
    return n;
}
int csh_history(const csh_t *s, const char *key, double seconds, cjs_point_t *out, int cap) {
    int i = find(s, key);
    if (i < 0 || !s->slot[i].dot) return -1;
    const slot_t *k = &s->slot[i];
    int64_t now = s->newest, from = now - (int64_t)(seconds * 1000);
    int have = 0, n = 0, c = 0;
    for (int j = 0; j < k->count; j++) { const dot_t *d = &k->dot[(k->head - k->count + j + ROWS) % ROWS]; if (d->ms >= from && !isnan(d->v)) have++; }
    double step = seconds * 1000 / cap, st = 0, sv = 0;
    long bucket = -1;
    cjs_point_t p = {0};
    for (int j = 0; j < k->count; j++) {
        const dot_t *d = &k->dot[(k->head - k->count + j + ROWS) % ROWS];
        if (d->ms < from || isnan(d->v)) continue;
        double age = (double)(d->ms - now) / 1000;
        if (have <= cap) { out[n++] = (cjs_point_t){(float)age, d->v, d->v, d->v}; continue; }
        long b = (long)((double)(d->ms - from) / step);
        if (b >= cap) b = cap - 1;
        if (b != bucket && c) { p.t = (float)(st / c); p.v = (float)(sv / c); if (n < cap) out[n++] = p; c = 0; }
        if (!c) { bucket = b; st = sv = 0; p.lo = p.hi = d->v; }
        st += age; sv += d->v; c++;
        if (d->v < p.lo) p.lo = d->v;
        if (d->v > p.hi) p.hi = d->v;
    }
    if (c && n < cap) {                /* 最後の束: 線の右端が、いちばん新しい値になるように */
        const dot_t *d = &k->dot[(k->head + ROWS - 1) % ROWS];
        p.t = isnan(d->v) ? (float)(st / c) : (float)((double)(d->ms - now) / 1000);
        p.v = isnan(d->v) ? (float)(sv / c) : d->v;
        out[n++] = p;
    }
    return n;
}
