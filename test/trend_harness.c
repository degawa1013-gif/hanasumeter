#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "hana_trend.h"
int main(void) {
    hana_trend_t *t = calloc(1, hana_trend_bytes(HANA_TREND_ROWS));
    t->cap = HANA_TREND_ROWS;
    hana_values_t v = {0};
    hana_point_t p[400];
    size_t n;
    hana_fields(&n);
    printf("cols %d\n", n == HANA_TREND_COLS);
    /* 60 km/h・10 kW で 6 分 → 6 km・1 kWh、そのあと回生 -20 kW で 1 分 */
    v.has = HANA_HAS_POWER | HANA_HAS_SPEED | HANA_HAS_SHIFT | HANA_HAS_SOC; v.shift = 'D'; v.speed_kmh = 60; v.power_kw = 10; v.soc = 80;
    int64_t ms = 1000;
    for (int i = 0; i <= 90; i++, ms += 4000) hana_trend_add(t, ms, &v, v.has);
    printf("%.2f km %.3f kWh %.0f s\n", t->trip.km, t->trip.used_kwh, t->trip.seconds);
    v.power_kw = -20;
    ms += 60000;   /* 1 分の空きは積分しない */
    for (int i = 0; i <= 15; i++, ms += 4000) hana_trend_add(t, ms, &v, v.has);
    printf("%.2f km used %.3f regen %.3f max %.0f min %.0f\n", t->trip.km, t->trip.used_kwh, t->trip.regen_kwh, t->trip.max_kw, t->trip.min_kw);
    ms -= 4000;
    size_t k = hana_trend_get(t, "power", 3600, p, 400);
    printf("%d first %.0f last %.0f %.0f\n", (int)k, p[0].v, p[k - 1].v, p[k - 1].t);
    k = hana_trend_get(t, "power", 3600, p, 40);
    int bad = 0;
    for (size_t i = 1; i < k; i++) bad += p[i].t <= p[i - 1].t || p[i].lo > p[i].v || p[i].hi < p[i].v;
    printf("%d %d\n", k > 0 && k <= 40, bad);
    printf("%d %d\n", (int)hana_trend_get(t, "temp", 3600, p, 40), (int)hana_trend_get(t, "nope", 3600, p, 40));
    hana_trend_new_trip(t);
    printf("%.1f %d\n", t->trip.km, (int)hana_trend_get(t, "power", 3600, p, 400) > 0);
    /* 長く足しても壊れない */
    for (int i = 0; i < 9000; i++) hana_trend_add(t, ms += 1000, &v, v.has);
    printf("%d %d\n", t->count, (int)hana_trend_get(t, "soc", 1e9, p, 400) <= 400);
    /* 見本は現実の範囲に収まり、かみ合う */
    hana_values_t d;
    double top = 0, pmax = 0, pmin = 0;
    for (double s = 0; s < 1200; s += 0.5) {
        hana_demo_values(&d, HANA_DEMO_DRIVE, s);
        top = fmax(top, d.speed_kmh); pmax = fmax(pmax, d.power_kw); pmin = fmin(pmin, d.power_kw);
        if (fabs(d.pack_v * d.current_a / 1000 - d.power_kw) > 1.5 || d.cell_min_mv < 3000 || d.cell_max_mv > 4200) bad++;
    }
    printf("%d %d %d %d\n", top > 70 && top < 95, pmax > 25 && pmax < 90, pmin < -10 && pmin > -50, bad);
    hana_demo_fill(t, HANA_DEMO_DRIVE, 5000000, 1800, 1800, ~0u);
    printf("%d %d %d\n", (int)hana_trend_get(t, "speed", 1800, p, 300) > 250, t->trip.km > 10 && t->trip.km < 40, t->trip.regen_kwh > 0.2);
    hana_demo_values(&d, HANA_DEMO_CHARGE, 100);
    printf("%s\n", hana_state_name(hana_state_of(&d)));
    /* 値は 16 ビットに詰めてある: 大きな値・小さな値・負の値・距離計・読んでいない値が、きざみの中で元に戻る */
    hana_trend_clear(t);
    hana_values_t w = {.soc = 78.437, .soc_dash = 71, .power_kw = -46.38, .speed_kmh = 137.52, .pack_v = 391.24, .current_a = -118.54, .soh = 88.04, .odo_km = 61203, .range_km = 243, .v12 = 12.613, .motor_rpm = 9120, .motor_nm = -118.4, .aux_kw = 0.317, .outside_c = -11.5, .a12 = -4.3, .shift = 'D'};
    w.has = ~0u & ~HANA_HAS_RANGE; w.temp_c[0] = 31.25; w.temp_c[1] = w.temp_c[2] = w.temp_c[3] = 20; w.cell_max_mv = 4012; w.cell_min_mv = 3987;
    hana_trend_add(t, 7000000000LL, &w, w.has);          /* 81 日動き続けた時刻でも */
    w.odo_km = 61209;
    hana_trend_add(t, 7000004000LL, &w, w.has);
    const struct { const char *key; double v, tol; } C[] = {{"soc", 78.437, 0.004}, {"dash", 71, 0.01}, {"power", -46.38, 0.011}, {"speed", 137.52, 0.011}, {"volts", 391.24, 0.02}, {"amps", -118.54, 0.021}, {"soh", 88.04, 0.004}, {"odo", 61209, 0.01}, {"v12", 12.613, 0.0011}, {"rpm", 9120, 0.6}, {"torque", -118.4, 0.013}, {"aux", 0.317, 0.0011}, {"outside", -11.5, 0.011}, {"a12", -4.3, 0.011}, {"temp", 31.25, 0.011}, {"cells", 25, 0.1}};
    bad = 0;
    for (size_t i = 0; i < sizeof(C) / sizeof(C[0]); i++) { k = hana_trend_get(t, C[i].key, 60, p, 10); if (k != 2 || fabs(p[1].v - C[i].v) > C[i].tol || p[0].t != -4 || p[1].t != 0) { bad++; fprintf(stderr, "%s %d %f\n", C[i].key, (int)k, k ? (double)p[k - 1].v : 0); } }
    printf("%d %d %.0f\n", bad, (int)hana_trend_get(t, "range", 60, p, 10), hana_trend_get(t, "odo", 60, p, 10) == 2 ? (double)p[0].v : 0);
    free(t);
}
