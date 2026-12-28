/* SPDX-License-Identifier: MIT */
#include "hana_csv.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const char *hana_state_name(hana_state_t s) {
    return s == HANA_CHARGING ? "charging" : s == HANA_STOPPED ? "stopped" : "driving";
}

hana_state_t hana_state_of(const hana_values_t *v) {
    if ((v->has & HANA_HAS_SPEED) && v->speed_kmh > 0) return HANA_DRIVE;
    if ((v->has & HANA_HAS_SHIFT) && v->shift != '?' ? v->shift != 'P' : !v->standing) return HANA_DRIVE;
    if ((v->has & HANA_HAS_CHARGE_MODE) && v->charge_mode > 0) return HANA_CHARGING;
    return (v->has & HANA_HAS_POWER) && v->power_kw < -0.8 && !v->own_charge ? HANA_CHARGING : HANA_STOPPED;
}

bool hana_time_valid(time_t t) { return t > 1767225600; }   /* 2026-01-01 */

void hana_time_iso(char *out, size_t cap, time_t t) {
    out[0] = 0;
    if (!hana_time_valid(t)) return;
    struct tm tm;
    localtime_r(&t, &tm);
    char zone[8];
    strftime(zone, sizeof(zone), "%z", &tm);   /* +0900 */
    size_t n = strftime(out, cap, "%Y-%m-%dT%H:%M:%S", &tm);
    if (n && strlen(zone) == 5) snprintf(out + n, cap - n, "%.3s:%.2s", zone, zone + 3);
}

typedef struct { char *p; size_t left; int n; } out_t;

static void add(out_t *o, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(o->p, o->left, fmt, ap);
    va_end(ap);
    if (k < 0) return;
    size_t w = (size_t)k < o->left ? (size_t)k : (o->left ? o->left - 1 : 0);
    o->p += w;
    o->left -= w;
    o->n += (int)w;
}

int hana_csv_row(char *out, size_t cap, time_t t, const char *trip, uint32_t t_s, const hana_values_t *v, uint32_t fresh, const char *note) {
    out_t o = {out, cap, 0};
    char iso[32];
    hana_time_iso(iso, sizeof(iso), t);
    uint32_t h = v->has & fresh;
    add(&o, "%s,%s,%lu,%s,", iso, trip, (unsigned long)t_s, hana_state_name(hana_state_of(v)));
#define F(bit, fmt, val) do { if (h & (bit)) add(&o, fmt, val); add(&o, ","); } while (0)
    F(HANA_HAS_SOC, "%.2f", v->soc);
    F(HANA_HAS_POWER, "%.2f", v->power_kw);
    F(HANA_HAS_POWER, "%.1f", v->pack_v);
    F(HANA_HAS_POWER, "%.2f", v->current_a);
    F(HANA_HAS_SPEED, "%.1f", v->speed_kmh);
    F(HANA_HAS_SHIFT, "%c", v->shift);
    F(HANA_HAS_TEMP1, "%.1f", v->temp_c[0]);
    F(HANA_HAS_TEMP2, "%.1f", v->temp_c[1]);
    F(HANA_HAS_TEMP4, "%.1f", v->temp_c[3]);
    F(HANA_HAS_V12, "%.2f", v->v12);
    F(HANA_HAS_A12, "%.2f", v->a12);
    F(HANA_HAS_CELLS, "%d", v->cell_min_mv);
    F(HANA_HAS_CELLS, "%d", v->cell_max_mv);
    F(HANA_HAS_SOH, "%.2f", v->soh);
    F((h & HANA_HAS_SOH) ? HANA_HAS_SOC : 0, "%.2f", v->ahr);
    F(HANA_HAS_ODO, "%d", v->odo_km);
    F(HANA_HAS_RANGE, "%d", v->range_km);
    F(HANA_HAS_DASH, "%d", v->soc_dash);
    F(HANA_HAS_PLUG, "%d", v->plug);
    F(HANA_HAS_CHARGE_MODE, "%d", v->charge_mode);
    F(HANA_HAS_OBC, "%.1f", v->obc_kw);
    F(HANA_HAS_PLACE, "%.6f", v->lat);
    F(HANA_HAS_PLACE, "%.6f", v->lon);
    F(HANA_HAS_RPM, "%d", v->motor_rpm);
    F(HANA_HAS_TORQUE, "%.1f", v->motor_nm);
    F(HANA_HAS_AUX, "%.1f", v->aux_kw);
    F(HANA_HAS_AC_KW, "%.2f", v->ac_kw);
    F(HANA_HAS_HEATER, "%.2f", v->heater_kw);
    F(HANA_HAS_OUTSIDE, "%.1f", v->outside_c);
    add(&o, "%s,", note ? note : "");
    if ((h & HANA_HAS_PLACE) && !isnan(v->height_m)) add(&o, "%.0f", v->height_m);
    add(&o, ",");
    F(HANA_HAS_COOLANT, "%.0f", v->coolant_c);
    F(HANA_HAS_OIL, "%.0f", v->oil_c);
    if (h & HANA_HAS_FUEL) add(&o, "%.1f", v->fuel_pct);
    add(&o, "\n");
#undef F
    return o.n;
}

void hana_note_clean(char *out, size_t cap, const char *in) {
    size_t n = 0;
    while (*in && n + 1 < cap) {
        unsigned char c = (unsigned char)*in;
        size_t k = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!k) { in++; continue; }
        for (size_t i = 1; i < k; i++) if (((unsigned char)in[i] & 0xc0) != 0x80) { k = 0; break; }
        if (!k) { in++; continue; }
        if (n + k >= cap) break;
        if (k == 1) out[n++] = c < 0x20 || c == ',' || c == '"' || c == 0x7f ? ' ' : (char)c;
        else { memcpy(out + n, in, k); n += k; }
        in += k;
    }
    out[n] = 0;
}

bool hana_charge_between(const hana_last_t *last, const hana_values_t *now, double full_volts, double *kwh, const char **kind) {
    if (!(now->has & HANA_HAS_SOC) || last->soc <= 0 || now->soc - last->soc < 1.0) return false;
    /* 動いた距離があるなら、間に記録のない走行がある（回生の下り坂もありうる）が、増えた分は残す */
    *kwh = (now->soc - last->soc) / 100.0 * now->ahr * full_volts / 1000.0;
    bool qc = (now->has & HANA_HAS_QC) && last->qc_count > 0 && now->qc_count > last->qc_count;
    bool ac = (now->has & HANA_HAS_AC) && last->ac_count > 0 && now->ac_count > last->ac_count;
    *kind = qc && ac ? "both" : qc ? "quick" : ac ? "normal" : "unknown";
    return true;
}
