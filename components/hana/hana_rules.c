/* SPDX-License-Identifier: MIT */
#include "hana_rules.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define TEMPS (HANA_HAS_TEMP1 | HANA_HAS_TEMP2 | HANA_HAS_TEMP3 | HANA_HAS_TEMP4)
static const hana_field_t F[] = {
    {"soc", "残量", "Charge", "%", HANA_HAS_SOC, 1},            {"power", "出力", "Power", "kW", HANA_HAS_POWER, 1},
    {"speed", "車速", "Speed", "km/h", HANA_HAS_SPEED, 0},      {"temp", "電池温度", "Battery", "C", TEMPS, 1},
    {"range", "走れる", "Range", "km", HANA_HAS_RANGE, 0},      {"v12", "12V", "12 V", "V", HANA_HAS_V12, 1},
    {"soh", "劣化 SOH", "Health", "%", HANA_HAS_SOH, 1},        {"odo", "総距離", "Odometer", "km", HANA_HAS_ODO, 0},
    {"volts", "電圧", "Voltage", "V", HANA_HAS_POWER, 0},       {"amps", "電流", "Current", "A", HANA_HAS_POWER, 0},
    {"cells", "セル差", "Cells", "mV", HANA_HAS_CELLS, 0},      {"dash", "メーター", "Gauge", "%", HANA_HAS_DASH, 0},
    {"rpm", "回転数", "Revs", "rpm", HANA_HAS_RPM, 0},         {"torque", "トルク", "Torque", "Nm", HANA_HAS_TORQUE, 0},
    {"aux", "補機", "Aux", "kW", HANA_HAS_AUX, 1},              {"ac", "空調", "Climate", "kW", HANA_HAS_AC_KW, 1},
    {"heater", "ヒーター", "Heater", "kW", HANA_HAS_HEATER, 1}, {"outside", "外気温", "Outside", "C", HANA_HAS_OUTSIDE, 0},
    {"a12", "12V電流", "12 V", "A", HANA_HAS_A12, 1},          {"coolant", "水温", "Coolant", "C", HANA_HAS_COOLANT, 0},
    {"oil", "油温", "Oil", "C", HANA_HAS_OIL, 0},               {"fuel", "燃料", "Fuel", "%", HANA_HAS_FUEL, 0},
};
static hana_taste_t s_taste = {.ja = true};
void hana_taste_set(hana_taste_t t) { s_taste = t; }
hana_taste_t hana_taste(void) { return s_taste; }
double hana_shown(const hana_field_t *f, double x, const char **unit) {
    *unit = f->unit;
    if (strcmp(f->unit, "C") == 0) { if (!s_taste.fahrenheit) return x; *unit = "F"; return x * 1.8 + 32; }
    if (!s_taste.miles || strncmp(f->unit, "km", 2) != 0) return x;
    *unit = f->unit[2] ? "mph" : "mi";
    return x / 1.609344;
}

const hana_field_t *hana_fields(size_t *count) { *count = sizeof(F) / sizeof(F[0]); return F; }
const hana_field_t *hana_field(const char *key) {
    for (size_t i = 0; i < sizeof(F) / sizeof(F[0]); i++) if (strcmp(F[i].key, key) == 0) return &F[i];
    return NULL;
}

bool hana_value(const hana_values_t *v, const char *key, double *out) {
    const hana_field_t *f = hana_field(key);
    if (!f || !(v->has & f->has)) return false;
#define K(s) (strcmp(key, s) == 0)
    if (K("temp")) {   /* いちばん熱い所 */
        *out = -99;
        for (int i = 0; i < 4; i++) if ((v->has & (HANA_HAS_TEMP1 << i)) && v->temp_c[i] > *out) *out = v->temp_c[i];
        return true;
    }
    *out = K("soc") ? v->soc : K("power") ? v->power_kw : K("speed") ? v->speed_kmh : K("range") ? v->range_km : K("v12") ? v->v12
         : K("soh") ? v->soh : K("odo") ? v->odo_km : K("volts") ? v->pack_v : K("amps") ? v->current_a
         : K("cells") ? v->cell_max_mv - v->cell_min_mv : K("dash") ? v->soc_dash : K("rpm") ? v->motor_rpm
         : K("torque") ? v->motor_nm : K("aux") ? v->aux_kw : K("ac") ? v->ac_kw : K("heater") ? v->heater_kw : K("a12") ? v->a12
         : K("coolant") ? v->coolant_c : K("oil") ? v->oil_c : K("fuel") ? v->fuel_pct : v->outside_c;
    return true;
}

_Static_assert(sizeof(hana_rule_t) == 96, "it lies in the flash of gadgets in use");
const char *hana_rule_set(hana_rule_t r[HANA_RULES], hana_rule_state_t st[HANA_RULES], const char *field, char op, double limit, const char *say, bool ask, bool program, bool *changed) {
    *changed = false;
    if (!hana_field(field)) return "unknown value";
    if ((op != '<' && op != '>') || !isfinite(limit)) return "give above or below as a number";
    int at = -1;
    if (!program) for (int i = 0; i < HANA_RULES; i++) if (r[i].by == HANA_BY_PROGRAM) at = i;      /* only if nothing better comes */
    for (int i = HANA_RULES - 1; i >= 0; i--) if (!r[i].field[0]) at = i;
    for (int i = 0; i < HANA_RULES; i++) if (strcmp(r[i].field, field) == 0 && r[i].op == op && (r[i].by == HANA_BY_PROGRAM) == program) at = i;
    if (program) for (int i = 0; i < HANA_RULES; i++) if (strcmp(r[i].field, field) == 0 && r[i].op == op && r[i].limit == limit && r[i].by != HANA_BY_PROGRAM) return NULL;
    if (at < 0) return "8 alerts at most: remove one first";
    hana_rule_t n;
    memset(&n, 0, sizeof(n));          /* the gaps, too: it is stored as it lies there */
    snprintf(n.field, sizeof(n.field), "%s", field);
    snprintf(n.say, sizeof(n.say), "%s", say ? say : "");
    n.op = op;
    n.limit = limit;
    n.ask = ask;
    n.by = program ? HANA_BY_PROGRAM : 0;
    bool same = strcmp(r[at].field, field) == 0 && r[at].op == op && r[at].limit == limit && (r[at].by == HANA_BY_PROGRAM) == program;
    if (same && r[at].ask == ask && strcmp(r[at].say, n.say) == 0) return NULL;
    if (!same) st[at] = (hana_rule_state_t){0};
    memcpy(&r[at], &n, sizeof(n));
    *changed = true;
    return NULL;
}

int hana_rule_remove(hana_rule_t r[HANA_RULES], hana_rule_state_t st[HANA_RULES], const char *field, bool program) {
    int n = 0;
    for (int i = 0; i < HANA_RULES; i++) {
        if (r[i].field[0] && (!program || r[i].by == HANA_BY_PROGRAM) && (strcmp(field, "all") == 0 || strcmp(field, r[i].field) == 0)) {
            memset(&r[i], 0, sizeof(r[i]));
            st[i] = (hana_rule_state_t){0};
            n++;
        }
    }
    return n;
}

static double margin(const char *key, double limit) {
    if (K("v12")) return 0.3;
    if (K("soc") || K("dash") || K("temp") || K("outside")) return 1;
    if (K("power") || K("speed") || K("range")) return 5;
    if (K("coolant") || K("oil")) return 3;
    if (K("fuel")) return 10;          /* it moves about in its tank: with 3, some gauges would tell it ten times on the last litres. Whoever fills up adds more */
    return fmax(fabs(limit) * 0.03, 0.2);
}
#undef K

/* The alert on the 12 V battery that the gadget comes with is about a battery that isn't charged although it should be. In a car with an engine, with the ignition on and the engine off, 11.8 V is what a sound one
 * shows, and less than 10 while the starter turns: no reason to cover the screen. Whoever sets an alert of their own is told in any case */
static const char *const ENGLISH[] = {"Less than 20% charge left", "The battery is hot", "The 12 V battery is low", "The engine is too hot", "Less than 10% fuel left"};
static bool engine_rests(const hana_rule_t *r, const hana_values_t *v) {
    return v->own_charge && (v->has & HANA_HAS_RPM) && v->motor_rpm < 400 && strcmp(r->field, "v12") == 0 && r->limit == HANA_RULES_FIRST[2].limit && (strcmp(r->say, HANA_RULES_FIRST[2].say) == 0 || strcmp(r->say, ENGLISH[2]) == 0);
}

int hana_rule_check(const hana_rule_t r[HANA_RULES], hana_rule_state_t st[HANA_RULES], const hana_values_t *v, uint32_t fresh) {
    int hit = -1;
    for (int i = 0; i < HANA_RULES; i++) {
        const hana_field_t *f = r[i].field[0] ? hana_field(r[i].field) : NULL;
        double x;
        if (!f) { st[i] = (hana_rule_state_t){0}; continue; }
        if (!(fresh & f->has) || !hana_value(v, f->key, &x) || engine_rests(&r[i], v)) continue;
        double over = r[i].op == '>' ? x - r[i].limit : r[i].limit - x;
        if (over > 0) {
            int need = f->has & (HANA_HAS_POWER | HANA_HAS_SPEED | HANA_HAS_FUEL) ? 2 : 1;
            if (st[i].run < need) st[i].run++;
            if (!st[i].fired && st[i].run >= need && hit < 0) {   /* 同時に当てはまったら 1 つずつ */
                st[i] = (hana_rule_state_t){.fired = true, .run = st[i].run, .tell = HANA_TELL_ALERT, .x = x};
                hit = i;
            }
        } else {
            st[i].run = 0;
            if (-over >= margin(f->key, r[i].limit)) st[i].fired = false;
        }
    }
    return hit;
}

void hana_rule_text(char *out, size_t cap, const hana_rule_t *r, double x) {
    const hana_field_t *f = hana_field(r->field);
    const char *unit;
    if (!f) { snprintf(out, cap, "?"); return; }
    x = hana_shown(f, x, &unit);
    if (s_taste.ja) snprintf(out, cap, "%s %.*f%s", f->ja, f->digits, x, strcmp(unit, "C") == 0 ? "度" : unit);
    else snprintf(out, cap, "%s %.*f %s", f->en, f->digits, x, unit);
}

const hana_rule_t HANA_RULES_FIRST[HANA_RULES] = {{"soc", '<', false, 0, 20, "残量が 20% を切った"}, {"temp", '>', false, 0, 45, "電池が熱い"}, {"v12", '<', false, 0, 12.0, "12V バッテリーが低い"},
    {"coolant", '>', false, 0, 115, "エンジンの水温が高い"}, {"fuel", '<', false, 0, 10, "燃料が 10% を切った"}};       /* what a car doesn't have is never told */
bool hana_rules_words(hana_rule_t r[HANA_RULES]) {
    bool changed = false;
    for (int i = 0; i < HANA_RULES; i++) for (size_t k = 0; k < sizeof(ENGLISH) / sizeof(ENGLISH[0]); k++) {
        const char *is = s_taste.ja ? HANA_RULES_FIRST[k].say : ENGLISH[k], *was = s_taste.ja ? ENGLISH[k] : HANA_RULES_FIRST[k].say;
        if (strcmp(r[i].say, was) != 0) continue;
        snprintf(r[i].say, sizeof(r[i].say), "%s", is);
        changed = true;
    }
    return changed;
}
