/* SPDX-License-Identifier: MIT */
#include "hana_trend.h"

#include <math.h>
#include <string.h>
#include <time.h>

void hana_trend_clear(hana_trend_t *t) { int cap = t->cap; memset(t, 0, sizeof(*t)); t->cap = cap; }

/* 値は 16 ビットの整数で持つ（小数のまま持つと倍の場所が要る）。きざみは、画面に出す桁より細かい: 残量 0.003%、出力 0.01 kW、電流 0.02 A … */
#define NONE INT16_MIN
static float s_per[HANA_TREND_COLS], s_step[HANA_TREND_COLS];   /* 1 あたりの数と、その逆数。列の順。0: まだ用意していない */
static int s_odo = -1;
static void scales(void) {
    static const struct { const char *key; float per; } P[] = {{"soc", 300}, {"soh", 300}, {"volts", 60}, {"amps", 50}, {"range", 10}, {"cells", 10}, {"rpm", 2}, {"torque", 80}, {"v12", 1000}, {"aux", 1000}, {"ac", 1000}, {"heater", 1000}, {"odo", 1}};   /* ほかは 100（±327 まで） */
    size_t n;
    const hana_field_t *f = hana_fields(&n);
    for (size_t i = 0; i < HANA_TREND_COLS; i++) {
        s_per[i] = 100;
        for (size_t k = 0; i < n && k < sizeof(P) / sizeof(P[0]); k++) if (strcmp(f[i].key, P[k].key) == 0) s_per[i] = P[k].per;
        s_step[i] = 1 / s_per[i];
        if (i < n && strcmp(f[i].key, "odo") == 0) s_odo = (int)i;
    }
}
static inline int16_t *row_of(const hana_trend_t *t, int i) { return (int16_t *)(uintptr_t)(t->room + t->cap) + i * HANA_TREND_COLS; }
static inline float value_of(const hana_trend_t *t, int i, size_t col) {
    int16_t x = row_of(t, i)[col];
    return x == NONE ? NAN : (float)x * s_step[col] + ((int)col == s_odo ? (float)t->odo : 0);
}
static inline int64_t time_of(const hana_trend_t *t, int i) { return t->newest - (int64_t)(uint32_t)((uint32_t)t->newest - t->room[i]); }

void hana_trend_new_trip(hana_trend_t *t) {
    memset(&t->trip, 0, sizeof(t->trip));
    t->trip.started = (double)time(NULL);
    t->last_ms = 0;
    t->last_kw_ok = t->last_kmh_ok = false;
}

static void integrate(hana_trend_t *t, int64_t ms, const hana_values_t *v, uint32_t fresh) {
    hana_totals_t *s = &t->trip;
    bool kw_ok = fresh & v->has & HANA_HAS_POWER, kmh_ok = fresh & v->has & HANA_HAS_SPEED;
    double kw = kw_ok ? v->power_kw : 0, kmh = kmh_ok ? v->speed_kmh : 0, temp;
    int64_t gap = t->last_ms ? ms - t->last_ms : -1;
    hana_state_t state = hana_state_of(v);
    if (gap > 0 && gap <= HANA_GAP_MS) {
        double h = (double)gap / 3600000.0;
        s->seconds += (double)gap / 1000.0;
        if (kmh_ok && t->last_kmh_ok) {
            double mean = (kmh + t->last_kmh) / 2;
            s->km += mean * h;
            if (mean > 0.5) s->moving_s += (double)gap / 1000.0;
        }
        if (kw_ok && t->last_kw_ok) {
            double e = (kw + t->last_kw) / 2 * h;
            if (e >= 0) s->used_kwh += e;
            else if (state == HANA_CHARGING && t->last_state == HANA_CHARGING) s->charged_kwh -= e;
            else s->regen_kwh -= e;
        }
    }
    if (kw_ok) {
        if (kw > s->max_kw) s->max_kw = kw;
        if (kw < s->min_kw) s->min_kw = kw;
    }
    if (kmh_ok && kmh > s->max_kmh) s->max_kmh = kmh;
    if ((fresh & HANA_HAS_SOC) && (v->has & HANA_HAS_SOC) && !s->has_soc) { s->has_soc = true; s->soc_start = v->soc; }
    if (hana_value(v, "temp", &temp)) {
        if (!s->has_temp) { s->has_temp = true; s->temp_start = s->temp_max = temp; }
        if (temp > s->temp_max) s->temp_max = temp;
    }
    t->last_ms = ms;
    t->last_kw = kw;
    t->last_kmh = kmh;
    t->last_kw_ok = kw_ok;
    t->last_kmh_ok = kmh_ok;
    t->last_state = state;
}

void hana_trend_add(hana_trend_t *t, int64_t ms, const hana_values_t *v, uint32_t fresh) {
    size_t n;
    const hana_field_t *f = hana_fields(&n);
    if (!s_per[0]) scales();
    int16_t *row = row_of(t, t->head);
    t->room[t->head] = (uint32_t)ms;
    t->newest = ms;
    for (size_t i = 0; i < HANA_TREND_COLS; i++) {
        double x;
        row[i] = NONE;
        if (i >= n || !(fresh & f[i].has) || !hana_value(v, f[i].key, &x) || isnan(x)) continue;
        if ((int)i == s_odo) {
            if (!t->odo || fabs(x - t->odo) > 32000) { t->odo = x; for (int k = 0; k < t->count; k++) row_of(t, k)[i] = NONE; }   /* 始めか、車が替わった */
            x -= t->odo;
        }
        double k = round(x * (double)s_per[i]);
        row[i] = (int16_t)(k > 32767 ? 32767 : k < -32767 ? -32767 : k);
    }
    t->head = (t->head + 1) % t->cap;
    if (t->count < t->cap) t->count++;
    integrate(t, ms, v, fresh);
}

size_t hana_trend_get(const hana_trend_t *t, const char *key, double seconds, hana_point_t *out, size_t cap) {
    size_t n, col = 0;
    const hana_field_t *f = hana_fields(&n);
    while (col < n && strcmp(f[col].key, key) != 0) col++;
    if (col >= n || col >= HANA_TREND_COLS || !cap || !(seconds > 0) || !t->count) return 0;
    int64_t now_ms = t->newest, from = now_ms - (int64_t)(seconds * 1000);
    int first = (t->head - t->count + t->cap) % t->cap;
    int lo = 0, hi = t->count;   /* 時刻は古い順なので、始まりを二分探索 */
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (time_of(t, (first + mid) % t->cap) < from) lo = mid + 1; else hi = mid;
    }
    size_t have = 0;
    for (int i = lo; i < t->count; i++) if (row_of(t, (first + i) % t->cap)[col] != NONE) have++;
    bool each = have <= cap;     /* 少なければそのまま */
    double step = seconds * 1000 / (double)cap;
    size_t k = 0;
    long bucket = -1;
    double sum_t = 0, sum_v = 0;
    int c = 0;
    hana_point_t p = {0};
    for (int i = lo; i < t->count; i++) {
        int at = (first + i) % t->cap;
        float x = value_of(t, at, col);
        if (isnan(x)) continue;
        double age = (double)(time_of(t, at) - now_ms) / 1000.0;
        if (each) { out[k++] = (hana_point_t){(float)age, x, x, x}; continue; }
        long b = (long)((double)(time_of(t, at) - from) / step);
        if (b >= (long)cap) b = (long)cap - 1;     /* いちばん新しい 1 つは、最後の束に入れる */
        if (b != bucket && c) {
            p.t = (float)(sum_t / c); p.v = (float)(sum_v / c);
            if (k < cap) out[k++] = p;
            c = 0;
        }
        if (!c) { bucket = b; sum_t = sum_v = 0; p.lo = p.hi = x; }
        sum_t += age; sum_v += x; c++;
        if (x < p.lo) p.lo = x;
        if (x > p.hi) p.hi = x;
    }
    if (c && k < cap) {          /* 最後の束: 線の右端が、いまの値になるように */
        int at = (first + t->count - 1) % t->cap;
        bool now = !isnan(value_of(t, at, col));
        p.t = now ? 0 : (float)(sum_t / c);
        p.v = now ? value_of(t, at, col) : (float)(sum_v / c);
        out[k++] = p;
    }
    return k;
}

/* ---- 見本 ---- */

/* 見本は 1 度に何百件も作るので、三角関数などは単精度で（この CPU の倍精度はソフトウェアで、10 倍近く遅い） */
#define sin(x) sinf((float)(x))
#define exp(x) expf((float)(x))
#define sqrt(x) sqrtf((float)(x))
#define fmod(x, y) fmodf((float)(x), (float)(y))

static double ease(double x) { x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
/* 2 分で 1 周: 止まる → 50 km/h → 80 km/h → 止まる */
static double demo_kmh(double t) {
    double s = fmod(t, 120), v = 0;
    if (s < 0) s += 120;
    v = 52 * ease((s - 8) / 14) + 30 * ease((s - 52) / 12) - 82 * ease((s - 96) / 18);
    if (s > 24 && s < 94) v += 2.2 * sin(s * 0.55) + 1.1 * sin(s * 1.7);
    return v < 0.4 ? 0 : v;
}

static bool s_engine;
void hana_demo_engine(bool on) { s_engine = on; }
static void demo_values(hana_values_t *v, hana_demo_t kind, double t, bool each_cell) {
    memset(v, 0, sizeof(*v));
    bool moving = kind == HANA_DEMO_DRIVE || kind == HANA_DEMO_LOW || kind == HANA_DEMO_COLD;
    double kmh = moving ? demo_kmh(t) : 0, ms = kmh / 3.6;
    double acc = moving ? (demo_kmh(t + 0.5) - demo_kmh(t - 0.5)) / 3.6 : 0;
    v->ac_kw = kind == HANA_DEMO_COLD ? 3.4 + 0.4 * sin(t / 47) : 0.75 + 0.25 * sin(t / 47);
    v->heater_kw = kind == HANA_DEMO_COLD ? v->ac_kw - 0.3 : 0;
    v->aux_kw = 0.3;
    double wheel = (1640 * acc * ms + 0.5 * 1.2 * 0.64 * ms * ms * ms + 0.009 * 1640 * 9.8 * ms) / 1000;
    double motor = wheel > 0 ? wheel / 0.88 : fmax(wheel * 0.66, -45);
    v->power_kw = motor + v->ac_kw + v->aux_kw;
    v->soc = 78.4 - fmod(t, 7200) / 3600 * 9.0;
    if (kind == HANA_DEMO_CHARGE) {
        v->soc = 52.0 + fmod(t, 14400) / 3600 * 7.4;
        v->power_kw = -2.8 + 0.03 * sin(t / 9);
        v->plug = 2; v->charge_mode = 2; v->obc_kw = 2.9;
    } else if (kind == HANA_DEMO_QUICK) {
        double m = fmod(t, 2400) / 60;                 /* 分。40 分で 30 → 80%、後半は絞られる */
        v->soc = 30.0 + 50 * (1 - exp(-m / 22)) / (1 - exp(-40 / 22.0));
        v->power_kw = -(m < 9 ? 44.5 : 44.5 * exp(-(m - 9) / 26)) + 0.3 * sin(t / 7);
        v->plug = 2; v->charge_mode = 3; v->obc_kw = 0;
    } else if (kind == HANA_DEMO_PARKED) {
        v->power_kw = v->ac_kw + v->aux_kw;
    } else if (kind == HANA_DEMO_LOW) v->soc = 12.4 - fmod(t, 3600) / 3600 * 6;
    else if (kind == HANA_DEMO_COLD) v->soc = 61 - fmod(t, 7200) / 3600 * 12;
    double ocv = 336 + v->soc * 0.66;
    const double r0 = 0.075;   /* 電池全体の抵抗。電圧と電流が出力と合うように解く */
    v->current_a = (ocv - sqrt(ocv * ocv - 4 * r0 * v->power_kw * 1000)) / (2 * r0);
    v->pack_v = ocv - v->current_a * r0;
    v->soc_dash = (int)lround(v->soc * 1.055 - 7.6);
    v->hx = 84; v->ahr = 101.6; v->soh = 88;
    v->temp_c[0] = kind == HANA_DEMO_COLD ? 1.2 + fmod(t, 7200) / 1200 : kind == HANA_DEMO_QUICK ? 27 + fmod(t, 2400) / 190 : 24.6 + 2.2 * sin(t / 900) + fmod(t, 7200) / 1500;
    v->temp_c[1] = v->temp_c[0] - 1.4;
    v->temp_c[3] = v->temp_c[0] - 0.8;
    int mn = 9999, mx = 0;
    float mean = (float)(ocv / 96 * 1000), amps = (float)v->current_a;
    for (int i = each_cell ? 0 : 27; i < (each_cell ? 96 : 28); i++) {
        float r = 0.00078f * (1 + 0.06f * sinf((float)i * 1.93f) + (i == 27 ? 0.55f : 0));   /* 28 番だけ少し弱い */
        int c = (int)lroundf(mean + 3 * sinf((float)i * 0.71f) + 2 * sinf((float)i * 2.9f) - amps * r * 1000);
        v->cell_mv[i] = (uint16_t)c;
        if (c < mn) mn = c;
        if (c > mx) mx = c;
    }
    if (!each_cell) mx = mn + (int)(8 + fabsf(amps) * 0.4f);   /* 履歴には最小と最大だけあればよい */
    v->cell_min_mv = mn; v->cell_max_mv = mx;
    v->shift = moving ? 'D' : 'P';
    v->speed_kmh = kmh;
    v->v12 = 13.9 + 0.1 * sin(t / 20); v->a12 = 4.2;
    v->qc_count = 41; v->ac_count = 873;
    v->odo_km = 68214 + (int)(t / 3600 * 42);
    v->range_km = (int)(v->soc * 2.55);
    v->motor_rpm = (int)lround(!s_engine ? kmh * 68.6 : kmh > 0 ? 1100 + kmh * 14 + fmax(0, acc) * 900 : 780);      /* an engine has a gearbox behind it, and it never stands still */
    v->motor_nm = !s_engine && v->motor_rpm > 60 ? motor * 9549 / v->motor_rpm : 0;
    v->outside_c = kind == HANA_DEMO_COLD ? -6 : 8.5;
    v->coolant_c = kind == HANA_DEMO_COLD ? fmin(88, fmax(-6, -4 + fmod(t, 7200) / 44)) : 88 + 2 * sin(t / 95);      /* on a freezing morning the engine is still getting warm */
    v->oil_c = kind == HANA_DEMO_COLD ? fmin(92, fmax(-6, -5 + fmod(t, 7200) / 66)) : 93 + 3 * sin(t / 170);
    v->fuel_pct = kind == HANA_DEMO_LOW ? 8.2 : 61.6 - fmod(t, 7200) / 3600 * 4;
    v->has = HANA_HAS_SOC | HANA_HAS_POWER | HANA_HAS_SOH | HANA_HAS_TEMP1 | HANA_HAS_TEMP2 | HANA_HAS_TEMP4 | HANA_HAS_CELLS | HANA_HAS_SHIFT |
             HANA_HAS_SPEED | HANA_HAS_V12 | HANA_HAS_A12 | HANA_HAS_QC | HANA_HAS_AC | HANA_HAS_ODO | HANA_HAS_RANGE | HANA_HAS_PLUG |
             HANA_HAS_CHARGE_MODE | HANA_HAS_OBC | HANA_HAS_DASH | HANA_HAS_RPM | HANA_HAS_TORQUE | HANA_HAS_AUX | HANA_HAS_AC_KW |
             HANA_HAS_HEATER | HANA_HAS_OUTSIDE | HANA_HAS_COOLANT | HANA_HAS_OIL | HANA_HAS_FUEL;
}

void hana_demo_values(hana_values_t *v, hana_demo_t kind, double t) { demo_values(v, kind, t, true); }

void hana_demo_fill(hana_trend_t *t, hana_demo_t kind, int64_t now_ms, double at, double seconds, uint32_t can) {
    hana_values_t v;
    hana_trend_clear(t);
    int step = seconds > 4 * t->cap ? (int)(seconds / t->cap) + 1 : 4;
    for (double s = -seconds; s <= 0; s += step) {
        demo_values(&v, kind, at + s, false);
        v.has &= can;
        hana_trend_add(t, now_ms + (int64_t)(s * 1000), &v, v.has);
    }
}
