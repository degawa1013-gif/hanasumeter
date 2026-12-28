/* SPDX-License-Identifier: MIT
 * 解析に使う計算（sci.◯◯）。JavaScript で書くと遅いものだけを C にしてある。値が NaN の要素は飛ばす。 */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "canvas_port.h"
#include "quickjs.h"

#define MAX_N 8192
#define FN(name) static JSValue name(JSContext *cx, JSValueConst self, int argc, JSValueConst *argv)

/* 数の配列を double に写す。だめなら NULL（例外を投げてある）。 */
static double *numbers(JSContext *cx, JSValueConst a, int *n) {
    int32_t k = 0;
    if (!JS_IsObject(a)) { JS_ThrowTypeError(cx, "sci: the argument must be an array of numbers"); return NULL; }
    JSValue len = JS_GetPropertyStr(cx, a, "length");
    JS_ToInt32(cx, &k, len);
    JS_FreeValue(cx, len);
    if (k < 0 || k > MAX_N) { JS_ThrowRangeError(cx, "sci: at most %d values", MAX_N); return NULL; }
    double *d = c2d_malloc((size_t)(k ? k : 1) * sizeof(double));
    if (!d) { JS_ThrowOutOfMemory(cx); return NULL; }
    for (int i = 0; i < k; i++) {
        JSValue v = JS_GetPropertyUint32(cx, a, (uint32_t)i);
        if (JS_IsUndefined(v) || JS_IsNull(v) || JS_ToFloat64(cx, &d[i], v)) { d[i] = NAN; if (JS_HasException(cx)) JS_FreeValue(cx, JS_GetException(cx)); }
        JS_FreeValue(cx, v);
    }
    *n = k;
    return d;
}
static JSValue array(JSContext *cx, const double *d, int n) {
    JSValue a = JS_NewArray(cx);
    for (int i = 0; i < n; i++) JS_SetPropertyUint32(cx, a, (uint32_t)i, JS_NewFloat64(cx, d[i]));
    return a;
}
static double arg_num(JSContext *cx, int argc, JSValueConst *argv, int i, double other) {
    double v;
    return i < argc && !JS_IsUndefined(argv[i]) && !JS_ToFloat64(cx, &v, argv[i]) && isfinite(v) ? v : other;
}
static int keep_finite(double *d, int n) { int k = 0; for (int i = 0; i < n; i++) if (isfinite(d[i])) d[k++] = d[i]; return k; }
static int by_value(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static double quantile(const double *sorted, int n, double q) {
    if (!n) return NAN;
    double p = q * (n - 1);
    int i = (int)p;
    return i + 1 < n ? sorted[i] + (sorted[i + 1] - sorted[i]) * (p - i) : sorted[n - 1];
}

FN(s_stats) {   /* {n, mean, std, min, max, median, p10, p90, sum, rms, first, last} */
    (void)self;
    int n;
    double *d = numbers(cx, argc > 0 ? argv[0] : JS_UNDEFINED, &n);
    if (!d) return JS_EXCEPTION;
    n = keep_finite(d, n);
    double first = n ? d[0] : NAN, last = n ? d[n - 1] : NAN, sum = 0, sq = 0, dev = 0;
    for (int i = 0; i < n; i++) { sum += d[i]; sq += d[i] * d[i]; }
    double mean = n ? sum / n : NAN;
    for (int i = 0; i < n; i++) dev += (d[i] - mean) * (d[i] - mean);
    qsort(d, (size_t)n, sizeof(double), by_value);
    const struct { const char *k; double v; } R[] = {{"n", n}, {"mean", mean}, {"std", n > 1 ? sqrt(dev / (n - 1)) : NAN}, {"min", n ? d[0] : NAN}, {"max", n ? d[n - 1] : NAN}, {"median", quantile(d, n, .5)},
        {"p10", quantile(d, n, .1)}, {"p90", quantile(d, n, .9)}, {"sum", sum}, {"rms", n ? sqrt(sq / n) : NAN}, {"first", first}, {"last", last}};
    JSValue o = JS_NewObject(cx);
    for (size_t i = 0; i < sizeof(R) / sizeof(R[0]); i++) JS_SetPropertyStr(cx, o, R[i].k, JS_NewFloat64(cx, R[i].v));
    c2d_free_mem(d);
    return o;
}
FN(s_percentile) {
    (void)self;
    int n;
    double *d = numbers(cx, argc > 0 ? argv[0] : JS_UNDEFINED, &n), p = arg_num(cx, argc, argv, 1, 50);
    if (!d) return JS_EXCEPTION;
    n = keep_finite(d, n);
    qsort(d, (size_t)n, sizeof(double), by_value);
    double r = quantile(d, n, p < 0 ? 0 : p > 100 ? 1 : p / 100);
    c2d_free_mem(d);
    return JS_NewFloat64(cx, r);
}
/* 多項式のあてはめ（最小二乗、6 次まで）。x の範囲を -1〜1 に直してから解く（桁落ちを防ぐ） */
FN(s_polyfit) {   /* (x, y, degree) → {c: [定数, 1 次, …], r2, slope, intercept} */
    (void)self;
    int n, m, deg = (int)arg_num(cx, argc, argv, 2, 1);
    double *x = numbers(cx, argc > 0 ? argv[0] : JS_UNDEFINED, &n), *y = x ? numbers(cx, argc > 1 ? argv[1] : JS_UNDEFINED, &m) : NULL;
    if (!y) { c2d_free_mem(x); return JS_EXCEPTION; }
    if (deg < 0) deg = 0;
    if (deg > 6) deg = 6;
    if (m < n) n = m;
    int k = 0;
    double lo = INFINITY, hi = -INFINITY;
    for (int i = 0; i < n; i++) if (isfinite(x[i]) && isfinite(y[i])) { x[k] = x[i]; y[k] = y[i]; lo = fmin(lo, x[k]); hi = fmax(hi, x[k]); k++; }
    n = k;
    double c[7] = {0}, mid = (lo + hi) / 2, half = (hi - lo) / 2, A[7][8] = {{0}};
    bool ok = n > deg && half > 0;
    if (ok) {
        for (int i = 0; i < n; i++) {
            double t = (x[i] - mid) / half, p[13];
            p[0] = 1;
            for (int j = 1; j <= 2 * deg; j++) p[j] = p[j - 1] * t;
            for (int r = 0; r <= deg; r++) { for (int q = 0; q <= deg; q++) A[r][q] += p[r + q]; A[r][deg + 1] += p[r] * y[i]; }
        }
        for (int i = 0; i <= deg && ok; i++) {   /* 掃き出し */
            int b = i;
            for (int r = i + 1; r <= deg; r++) if (fabs(A[r][i]) > fabs(A[b][i])) b = r;
            if (fabs(A[b][i]) < 1e-12) { ok = false; break; }
            for (int q = 0; q <= deg + 1; q++) { double t = A[i][q]; A[i][q] = A[b][q]; A[b][q] = t; }
            for (int r = 0; r <= deg; r++) if (r != i) { double f = A[r][i] / A[i][i]; for (int q = i; q <= deg + 1; q++) A[r][q] -= f * A[i][q]; }
        }
        double s[7] = {0};
        for (int i = 0; i <= deg && ok; i++) s[i] = A[i][deg + 1] / A[i][i];
        /* t の式を x の式に戻す: ((x - mid) / half)^j を展開して足す */
        double pw[7] = {1};
        for (int j = 0; j <= deg && ok; j++) {
            for (int i = 0; i <= j; i++) c[i] += s[j] * pw[i];
            for (int i = j + 1; i > 0 && i < 7; i--) pw[i] = pw[i - 1] / half - pw[i] * mid / half;
            pw[0] *= -mid / half;
        }
    }
    double mean = 0, tot = 0, res = 0;
    for (int i = 0; i < n; i++) mean += y[i] / n;
    for (int i = 0; i < n; i++) { double v = 0; for (int j = deg; j >= 0; j--) v = v * x[i] + c[j]; res += (y[i] - v) * (y[i] - v); tot += (y[i] - mean) * (y[i] - mean); }
    c2d_free_mem(x);
    c2d_free_mem(y);
    if (!ok) for (int i = 0; i < 7; i++) c[i] = NAN;
    JSValue o = JS_NewObject(cx);
    JS_SetPropertyStr(cx, o, "c", array(cx, c, deg + 1));
    JS_SetPropertyStr(cx, o, "intercept", JS_NewFloat64(cx, c[0]));
    JS_SetPropertyStr(cx, o, "slope", JS_NewFloat64(cx, deg >= 1 ? c[1] : 0));
    JS_SetPropertyStr(cx, o, "r2", JS_NewFloat64(cx, ok ? (tot > 0 ? 1 - res / tot : 1) : NAN));
    JS_SetPropertyStr(cx, o, "n", JS_NewInt32(cx, n));
    return o;
}
/* 周波数の強さ。長さは 2 のべきに切り詰める（後ろを使う）。(values, sampleHz) → {hz: [...], mag: [...]} */
FN(s_fft) {
    (void)self;
    int n, k = 1;
    double *d = numbers(cx, argc > 0 ? argv[0] : JS_UNDEFINED, &n), hz = arg_num(cx, argc, argv, 1, 1);
    if (!d) return JS_EXCEPTION;
    if (n < 4) {                       /* まだたまっていない（device.motion() は空から始まる）: 空の答え */
        JSValue o = JS_NewObject(cx);
        JS_SetPropertyStr(cx, o, "mag", JS_NewArray(cx));
        JS_SetPropertyStr(cx, o, "hz", JS_NewArray(cx));
        JS_SetPropertyStr(cx, o, "n", JS_NewInt32(cx, 0));
        c2d_free_mem(d);
        return o;
    }
    while (k * 2 <= n && k < 2048) k *= 2;
    float *re = c2d_malloc((size_t)k * sizeof(float)), *im = c2d_calloc((size_t)k, sizeof(float));
    if (!re || !im) { c2d_free_mem(re); c2d_free_mem(im); c2d_free_mem(d); return JS_ThrowOutOfMemory(cx); }
    double mean = 0, last = 0;
    int have = 0;
    for (int i = n - k; i < n; i++) if (isfinite(d[i])) { mean += d[i]; have++; }
    mean = have ? mean / have : 0;
    last = mean;
    double win = 0;
    for (int i = 0; i < k; i++) {
        double v = d[n - k + i], w = 0.5 - 0.5 * cos(2 * M_PI * i / (k - 1));   /* 端をなめらかに（Hann 窓） */
        if (!isfinite(v)) v = last;
        last = v;
        re[i] = (float)((v - mean) * w);
        win += w;
    }
    for (int i = 1, j = 0; i < k; i++) {
        int bit = k >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; }
    }
    for (int len = 2; len <= k; len <<= 1) {
        float ang = -2 * (float)M_PI / (float)len, wr = cosf(ang), wi = sinf(ang);
        for (int i = 0; i < k; i += len) {
            float cr = 1, ci = 0;
            for (int j = 0; j < len / 2; j++) {
                int a = i + j, b = a + len / 2;
                float tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr, t;
                re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
                t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
            }
        }
    }
    int half = k / 2;
    for (int i = 0; i < half; i++) d[i] = 2 * hypot(re[i], im[i]) / (win > 0 ? win : 1);
    JSValue o = JS_NewObject(cx);
    JS_SetPropertyStr(cx, o, "mag", array(cx, d, half));
    for (int i = 0; i < half; i++) d[i] = i * hz / k;
    JS_SetPropertyStr(cx, o, "hz", array(cx, d, half));
    JS_SetPropertyStr(cx, o, "n", JS_NewInt32(cx, k));
    c2d_free_mem(re); c2d_free_mem(im); c2d_free_mem(d);
    return o;
}
FN(s_hist) {   /* (values, bins, min, max) → {count: [...], edge: [...]} */
    (void)self;
    int n, bins = (int)arg_num(cx, argc, argv, 1, 10);
    double *d = numbers(cx, argc > 0 ? argv[0] : JS_UNDEFINED, &n);
    if (!d) return JS_EXCEPTION;
    bins = bins < 1 ? 1 : bins > 200 ? 200 : bins;
    n = keep_finite(d, n);
    double lo = INFINITY, hi = -INFINITY, c[201] = {0};
    for (int i = 0; i < n; i++) { lo = fmin(lo, d[i]); hi = fmax(hi, d[i]); }
    lo = arg_num(cx, argc, argv, 2, n ? lo : 0);
    hi = arg_num(cx, argc, argv, 3, n ? hi : 1);
    if (!(hi > lo)) hi = lo + 1;
    for (int i = 0; i < n; i++) { int k = (int)((d[i] - lo) / (hi - lo) * bins); if (d[i] == hi) k = bins - 1; if (k >= 0 && k < bins && d[i] >= lo) c[k]++; }
    JSValue o = JS_NewObject(cx);
    JS_SetPropertyStr(cx, o, "count", array(cx, c, bins));
    for (int i = 0; i <= bins; i++) c[i] = lo + (hi - lo) * i / bins;
    JS_SetPropertyStr(cx, o, "edge", array(cx, c, bins + 1));
    c2d_free_mem(d);
    return o;
}
FN(s_smooth) {   /* 移動平均（前後 n 個ぶんの窓）。長さは変わらない */
    (void)self;
    int n, w = (int)arg_num(cx, argc, argv, 1, 5);
    double *d = numbers(cx, argc > 0 ? argv[0] : JS_UNDEFINED, &n), *o = d ? c2d_malloc((size_t)(n ? n : 1) * sizeof(double)) : NULL;
    if (!o) { c2d_free_mem(d); return d ? JS_ThrowOutOfMemory(cx) : JS_EXCEPTION; }
    int h = w < 1 ? 0 : w / 2;
    for (int i = 0; i < n; i++) {
        double s = 0;
        int k = 0;
        for (int j = i - h < 0 ? 0 : i - h; j <= i + h && j < n; j++) if (isfinite(d[j])) { s += d[j]; k++; }
        o[i] = k ? s / k : NAN;
    }
    JSValue r = array(cx, o, n);
    c2d_free_mem(d);
    c2d_free_mem(o);
    return r;
}
FN(s_corr) {
    (void)self;
    int n, m, k = 0;
    double *x = numbers(cx, argc > 0 ? argv[0] : JS_UNDEFINED, &n), *y = x ? numbers(cx, argc > 1 ? argv[1] : JS_UNDEFINED, &m) : NULL;
    if (!y) { c2d_free_mem(x); return JS_EXCEPTION; }
    double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
    for (int i = 0; i < n && i < m; i++) if (isfinite(x[i]) && isfinite(y[i])) { sx += x[i]; sy += y[i]; k++; }
    double mx = k ? sx / k : 0, my = k ? sy / k : 0;
    for (int i = 0; i < n && i < m; i++) if (isfinite(x[i]) && isfinite(y[i])) { double a = x[i] - mx, b = y[i] - my; sxx += a * a; syy += b * b; sxy += a * b; }
    c2d_free_mem(x);
    c2d_free_mem(y);
    return JS_NewFloat64(cx, k > 1 && sxx > 0 && syy > 0 ? sxy / sqrt(sxx * syy) : NAN);
}
/* 重回帰: ([x1, x2, …], y) → {c: [定数, x1 の係数, …], r2, std, n}。列は 6 本まで。平均と幅でそろえてから解く */
FN(s_linfit) {
    (void)self;
#define COLS 6
    double *x[COLS] = {0}, *y = NULL, mid[COLS] = {0}, wide[COLS] = {0}, A[COLS + 1][COLS + 2] = {{0}}, c[COLS + 1] = {0};
    int32_t k = 0;
    int n = 0, m = 0;
    if (argc < 2 || !JS_IsArray(argv[0])) return JS_ThrowTypeError(cx, "sci.linfit([x1, x2, ...], y): the first argument is a list of columns");
    JSValue len = JS_GetPropertyStr(cx, argv[0], "length");
    JS_ToInt32(cx, &k, len);
    JS_FreeValue(cx, len);
    if (k < 1 || k > COLS) return JS_ThrowRangeError(cx, "sci.linfit takes 1 to %d columns", COLS);
    bool ok = (y = numbers(cx, argv[1], &n)) != NULL;
    for (int i = 0; ok && i < k; i++) {
        JSValue v = JS_GetPropertyUint32(cx, argv[0], (uint32_t)i);
        ok = (x[i] = numbers(cx, v, &m)) != NULL;
        JS_FreeValue(cx, v);
        if (ok && m < n) n = m;
    }
    if (!ok) { c2d_free_mem(y); for (int i = 0; i < k; i++) c2d_free_mem(x[i]); return JS_EXCEPTION; }
    int rows = 0;
    for (int i = 0; i < n; i++) {        /* どれかが欠けている行は使わない */
        bool full = isfinite(y[i]);
        for (int j = 0; j < k; j++) full = full && isfinite(x[j][i]);
        if (!full) continue;
        for (int j = 0; j < k; j++) x[j][rows] = x[j][i];
        y[rows++] = y[i];
    }
    n = rows;
    for (int j = 0; j < k; j++) {
        for (int i = 0; i < n; i++) mid[j] += x[j][i] / n;
        for (int i = 0; i < n; i++) wide[j] = fmax(wide[j], fabs(x[j][i] - mid[j]));
        ok = ok && wide[j] > 0;
    }
    ok = ok && n > k + 1;
    for (int i = 0; ok && i < n; i++) {
        double v[COLS + 1] = {1};
        for (int j = 0; j < k; j++) v[j + 1] = (x[j][i] - mid[j]) / wide[j];
        for (int r = 0; r <= k; r++) { for (int q = 0; q <= k; q++) A[r][q] += v[r] * v[q]; A[r][k + 1] += v[r] * y[i]; }
    }
    for (int i = 0; ok && i <= k; i++) {
        int b = i;
        for (int r = i + 1; r <= k; r++) if (fabs(A[r][i]) > fabs(A[b][i])) b = r;
        if (fabs(A[b][i]) < 1e-9 * n) { ok = false; break; }
        for (int q = 0; q <= k + 1; q++) { double t = A[i][q]; A[i][q] = A[b][q]; A[b][q] = t; }
        for (int r = 0; r <= k; r++) if (r != i) { double f = A[r][i] / A[i][i]; for (int q = i; q <= k + 1; q++) A[r][q] -= f * A[i][q]; }
    }
    double mean = 0, tot = 0, res = 0;
    if (ok) {
        c[0] = A[0][k + 1] / A[0][0];
        for (int j = 0; j < k; j++) { c[j + 1] = A[j + 1][k + 1] / A[j + 1][j + 1] / wide[j]; c[0] -= c[j + 1] * mid[j]; }
        for (int i = 0; i < n; i++) mean += y[i] / n;
        for (int i = 0; i < n; i++) { double v = c[0]; for (int j = 0; j < k; j++) v += c[j + 1] * x[j][i]; res += (y[i] - v) * (y[i] - v); tot += (y[i] - mean) * (y[i] - mean); }
    } else for (int j = 0; j <= k; j++) c[j] = NAN;
    JSValue o = JS_NewObject(cx);
    JS_SetPropertyStr(cx, o, "c", array(cx, c, k + 1));
    JS_SetPropertyStr(cx, o, "r2", JS_NewFloat64(cx, ok && tot > 0 ? 1 - res / tot : NAN));
    JS_SetPropertyStr(cx, o, "std", JS_NewFloat64(cx, ok ? sqrt(res / (n - k - 1)) : NAN));
    JS_SetPropertyStr(cx, o, "n", JS_NewInt32(cx, n));
    c2d_free_mem(y);
    for (int i = 0; i < k; i++) c2d_free_mem(x[i]);
    return o;
#undef COLS
}
/* グラフの目盛り: きりのよい数で、min〜max の中に入るもの (min, max, およその個数) */
FN(s_ticks) {
    (void)self;
    double lo = arg_num(cx, argc, argv, 0, 0), hi = arg_num(cx, argc, argv, 1, 1), want = arg_num(cx, argc, argv, 2, 5), v[64];
    if (hi < lo) { double t = lo; lo = hi; hi = t; }
    if (hi == lo) hi = lo + 1;
    if (want < 1) want = 1;
    double raw = (hi - lo) / want, mag = pow(10, floor(log10(raw))), f = raw / mag, step = (f < 1.5 ? 1 : f < 3 ? 2 : f < 7 ? 5 : 10) * mag;
    int n = 0;
    for (double k = ceil(lo / step - 1e-9); k * step <= hi + step * 1e-9 && n < 64; k++) { v[n] = k * step; if (fabs(v[n]) < step * 1e-9) v[n] = 0; char b[32]; snprintf(b, sizeof(b), "%.10g", v[n]); v[n] = strtod(b, NULL); n++; }   /* 0.30000000000000004 のような端数を落とす */
    return array(cx, v, n);
}
FN(s_interp) {   /* (x, y, at) → at の所の y。x は小さい順 */
    (void)self;
    int n, m;
    double at = arg_num(cx, argc, argv, 2, NAN), *x = numbers(cx, argc > 0 ? argv[0] : JS_UNDEFINED, &n), *y = x ? numbers(cx, argc > 1 ? argv[1] : JS_UNDEFINED, &m) : NULL, r = NAN;
    if (!y) { c2d_free_mem(x); return JS_EXCEPTION; }
    if (m < n) n = m;
    int full = 0;
    for (int i = 0; i < n; i++) if (isfinite(x[i]) && isfinite(y[i])) { x[full] = x[i]; y[full++] = y[i]; }   /* 欠けている組は使わない */
    n = full;
    if (n && isfinite(at)) {
        if (at <= x[0]) r = y[0];
        else if (at >= x[n - 1]) r = y[n - 1];
        else for (int i = 1; i < n; i++) if (at <= x[i]) { r = x[i] > x[i - 1] ? y[i - 1] + (y[i] - y[i - 1]) * (at - x[i - 1]) / (x[i] - x[i - 1]) : y[i]; break; }
    }
    c2d_free_mem(x);
    c2d_free_mem(y);
    return JS_NewFloat64(cx, r);
}

static const JSCFunctionListEntry SCI[] = {
    JS_CFUNC_DEF("stats", 1, s_stats), JS_CFUNC_DEF("percentile", 2, s_percentile), JS_CFUNC_DEF("polyfit", 3, s_polyfit), JS_CFUNC_DEF("fft", 2, s_fft), JS_CFUNC_DEF("histogram", 2, s_hist),
    JS_CFUNC_DEF("smooth", 2, s_smooth), JS_CFUNC_DEF("corr", 2, s_corr), JS_CFUNC_DEF("linfit", 2, s_linfit), JS_CFUNC_DEF("ticks", 3, s_ticks), JS_CFUNC_DEF("interp", 3, s_interp),
};
void canvas_sci(JSContext *cx, JSValue to) {
    JSValue o = JS_NewObject(cx);
    JS_SetPropertyFunctionList(cx, o, SCI, sizeof(SCI) / sizeof(SCI[0]));
    JS_SetPropertyStr(cx, to, "sci", o);
}
