/* SPDX-License-Identifier: MIT */
#include "hana_car.h"
#include "hana_all.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TEMPS (HANA_HAS_TEMP1 | HANA_HAS_TEMP2 | HANA_HAS_TEMP3 | HANA_HAS_TEMP4)
/* 並び: 下の表と同じ */
enum { SOC, DASH, POWER, SPEED, TEMP, RANGE, V12, SOH, ODO, VOLTS, AMPS, CELLS, CELL_MIN, CELL_MAX, RPM, TORQUE, AUX, AC, HEATER, OUTSIDE, COOLANT, OIL, FUEL, A12, HX, AHR, PLUG, CHARGE_KW, QUICK, NORMAL, AGE,
       GEAR, STATE, LIVE, DEMO, DRIVING, CHARGING, FIELDS };
const cjs_field_t HANA_CAR_FIELDS[] = {
    [SOC] = {"soc", CJS_NUMBER, "battery charge, %"}, [DASH] = {"dash", CJS_NUMBER, "charge shown on the car's own meter, %"},
    [POWER] = {"power", CJS_NUMBER, "battery power, kW: + using, - regen or charging"}, [SPEED] = {"speed", CJS_NUMBER, "km/h"},
    [TEMP] = {"temp", CJS_NUMBER, "hottest battery sensor, C"}, [RANGE] = {"range", CJS_NUMBER, "range on the car's meter, km"}, [V12] = {"v12", CJS_NUMBER, "12 V battery, V"},
    [SOH] = {"soh", CJS_NUMBER, "battery health, %"}, [ODO] = {"odo", CJS_NUMBER, "odometer, km"}, [VOLTS] = {"volts", CJS_NUMBER, "pack voltage, V"},
    [AMPS] = {"amps", CJS_NUMBER, "pack current, A: + using"}, [CELLS] = {"cells", CJS_NUMBER, "highest minus lowest cell, mV"}, [CELL_MIN] = {"cellMin", CJS_NUMBER, "lowest cell, mV"},
    [CELL_MAX] = {"cellMax", CJS_NUMBER, "highest cell, mV"}, [RPM] = {"rpm", CJS_NUMBER, "motor speed"}, [TORQUE] = {"torque", CJS_NUMBER, "motor torque, Nm: - regen"},
    [AUX] = {"aux", CJS_NUMBER, "accessories, kW"}, [AC] = {"ac", CJS_NUMBER, "climate incl. heater, kW"}, [HEATER] = {"heater", CJS_NUMBER, "heater, kW"},
    [OUTSIDE] = {"outside", CJS_NUMBER, "outside, C"}, [COOLANT] = {"coolant", CJS_NUMBER, "engine coolant, C"}, [OIL] = {"oil", CJS_NUMBER, "engine oil, C"}, [FUEL] = {"fuel", CJS_NUMBER, "fuel in the tank, %"}, [A12] = {"a12", CJS_NUMBER, "12 V current, A: + charging"}, [HX] = {"hx", CJS_NUMBER, "Hx, %"}, [AHR] = {"ahr", CJS_NUMBER, "capacity, Ah"},
    [PLUG] = {"plug", CJS_NUMBER, "0 none, 1 half, 2 plugged in"}, [CHARGE_KW] = {"chargeKw", CJS_NUMBER, "on-board charger, kW"}, [QUICK] = {"quickCharges", CJS_NUMBER, "count"},
    [NORMAL] = {"normalCharges", CJS_NUMBER, "count"}, [AGE] = {"age", CJS_NUMBER, "seconds since the last reading"}, [GEAR] = {"gear", CJS_TEXT, "P R N D B, or empty"},
    [STATE] = {"state", CJS_TEXT, "driving stopped charging off searching waiting"}, [LIVE] = {"live", CJS_FLAG, "being read right now"}, [DEMO] = {"demo", CJS_FLAG, "sample values"},
    [DRIVING] = {"driving", CJS_FLAG, ""}, [CHARGING] = {"charging", CJS_FLAG, ""},
};
const int HANA_CAR_FIELD_COUNT = FIELDS;
const char *const HANA_CAR_LISTS[] = {"temps", "cellMv", NULL};
const ctry_limit_t HANA_ACT_LIMITS[] = {{"ask", 1, 8000}, {"notify", 1, 5000}, {"talk", 1, 60000}, {"sync", 1, 60000}, {"record", 3, 20000},
    {"alert", 8, 5000}, {"configure", 4, 5000}, {"mark", 3, 5000}, {"show", 4, 700}, {NULL, 0, 0}};

bool hana_car_has(const char *name) {
    const hana_pack_t *p = hana_pack();
    int field = hana_pack_has(p, name);
    const hana_sig_t *s = hana_sig(name);
    if (field > 0) return true;
    if (s) return strcmp(s->req, "road") != 0 || (p->mass > 0 && p->motor > 0 && p->tyres > 0 && p->role[ROLE_SPEED] && p->role[ROLE_TORQUE]);      /* slope and climb are worked out from the car's weight and its motor */
    if (field == 0) return false;
    for (int i = 0; i < FIELDS; i++) if (strcmp(HANA_CAR_FIELDS[i].key, name) == 0) return true;      /* state, age ...: every car */
    return strcmp(name, "trip") == 0;
}
double hana_car_number(const hana_car_t *c, int f) {
    const hana_values_t *v = &c->v;
    uint32_t has = v->has;
    if (!c->live) has &= ~(uint32_t)(HANA_HAS_POWER | HANA_HAS_SPEED | HANA_HAS_RPM | HANA_HAS_TORQUE | HANA_HAS_A12 | HANA_HAS_AUX | HANA_HAS_AC_KW | HANA_HAS_HEATER | HANA_HAS_OBC);   /* 今でないと意味のない値 */
#define V(bit, x) (has & (bit) ? (double)(x) : NAN)
    double t = NAN;
    switch (f) {
    case SOC: return V(HANA_HAS_SOC, v->soc);
    case DASH: return V(HANA_HAS_DASH, v->soc_dash);
    case POWER: return V(HANA_HAS_POWER, v->power_kw);
    case SPEED: return V(HANA_HAS_SPEED, v->speed_kmh);
    case TEMP: return hana_value(v, "temp", &t) ? t : NAN;
    case RANGE: return V(HANA_HAS_RANGE, v->range_km);
    case V12: return V(HANA_HAS_V12, v->v12);
    case SOH: return V(HANA_HAS_SOH, v->soh);
    case ODO: return V(HANA_HAS_ODO, v->odo_km);
    case VOLTS: return V(HANA_HAS_POWER, v->pack_v);
    case AMPS: return V(HANA_HAS_POWER, v->current_a);
    case CELLS: return V(HANA_HAS_CELLS, v->cell_max_mv - v->cell_min_mv);
    case CELL_MIN: return V(HANA_HAS_CELLS, v->cell_min_mv);
    case CELL_MAX: return V(HANA_HAS_CELLS, v->cell_max_mv);
    case RPM: return V(HANA_HAS_RPM, v->motor_rpm);
    case TORQUE: return V(HANA_HAS_TORQUE, v->motor_nm);
    case AUX: return V(HANA_HAS_AUX, v->aux_kw);
    case AC: return V(HANA_HAS_AC_KW, v->ac_kw);
    case HEATER: return V(HANA_HAS_HEATER, v->heater_kw);
    case OUTSIDE: return V(HANA_HAS_OUTSIDE, v->outside_c);
    case COOLANT: return V(HANA_HAS_COOLANT, v->coolant_c);
    case OIL: return V(HANA_HAS_OIL, v->oil_c);
    case FUEL: return V(HANA_HAS_FUEL, v->fuel_pct);
    case A12: return V(HANA_HAS_A12, v->a12);
    case HX: return has & HANA_HAS_SOC && v->hx > 0 ? v->hx : NAN;
    case AHR: return has & HANA_HAS_SOC && v->ahr > 0 ? v->ahr : NAN;
    case PLUG: return V(HANA_HAS_PLUG, v->plug);
    case CHARGE_KW: return strcmp(c->state, "driving") == 0 ? NAN : V(HANA_HAS_OBC, v->obc_kw);   /* 走行中は読まないので、充電していたときの値が残っている */
    case QUICK: return V(HANA_HAS_QC, v->qc_count);
    case NORMAL: return V(HANA_HAS_AC, v->ac_count);
    case AGE: return c->age_s >= 0 ? c->age_s : NAN;
    case LIVE: return c->live;
    case DEMO: return c->demo;
    case DRIVING: return strcmp(c->state, "driving") == 0;
    case CHARGING: return strcmp(c->state, "charging") == 0;
    default: return NAN;
    }
#undef V
}
const char *hana_car_text(const hana_car_t *c, int f) {
    static char g[2];
    if (f == STATE) return c->state;
    g[0] = c->live && (c->v.has & HANA_HAS_SHIFT) && c->v.shift != '?' ? c->v.shift : 0;
    return g;
}
int hana_car_list(const hana_car_t *c, const char *key, double *out, int cap) {
    int n = 0;
    if (strcmp(key, "temps") == 0) {
        for (int i = 0; i < 4 && n < cap; i++) if (c->v.has & (HANA_HAS_TEMP1 << i)) out[n++] = c->v.temp_c[i];
        return n;
    }
    if (strcmp(key, "cellMv") == 0) {
        for (int i = 0; i < 96 && n < cap && (c->v.has & HANA_HAS_CELLS) && c->v.cell_mv[0]; i++) out[n++] = c->v.cell_mv[i];
        return n;
    }
    return -1;
}
int hana_car_trip(const hana_car_t *c, const char *const **keys, double *out, int cap) {
    static const char *const K[] = {"km", "used", "regen", "charged", "net", "kmPerKwh", "minutes", "movingMinutes", "avgSpeed", "maxSpeed", "maxPower", "maxRegen", "socStart", "socUsed", "tempStart", "tempMax", "start"};
    hana_totals_t none = {0};
    const hana_totals_t *t = c->trip ? c->trip : &none;
    /* no current, no voltage: then 0 kWh would be a claim */
    const double kw = hana_can() & HANA_HAS_POWER ? 1 : NAN, net = (t->used_kwh - t->regen_kwh) * kw;
    const double V[] = {t->km, t->used_kwh * kw, t->regen_kwh * kw, t->charged_kwh * kw, net, t->km >= 0.5 && net > 0.05 ? t->km / net : NAN, t->seconds / 60, t->moving_s / 60,
                        t->moving_s > 10 ? t->km / (t->moving_s / 3600) : NAN, t->max_kmh, t->max_kw * kw, -t->min_kw * kw, t->has_soc ? t->soc_start : NAN,
                        t->has_soc && (c->v.has & HANA_HAS_SOC) ? t->soc_start - c->v.soc : NAN, t->has_temp ? t->temp_start : NAN, t->has_temp ? t->temp_max : NAN, t->started > 0 ? t->started * 1000 : NAN};
    int n = (int)(sizeof(V) / sizeof(V[0]));
    *keys = K;
    for (int i = 0; i < n && i < cap; i++) out[i] = V[i];
    return n < cap ? n : cap;
}

uint32_t hana_car_needs(uint64_t used, uint32_t lists) {
    static const uint32_t N[FIELDS] = {
        [SOC] = HANA_HAS_SOC, [DASH] = HANA_HAS_DASH, [POWER] = HANA_HAS_POWER, [SPEED] = HANA_HAS_SPEED, [TEMP] = TEMPS, [RANGE] = HANA_HAS_RANGE, [V12] = HANA_HAS_V12, [SOH] = HANA_HAS_SOH,
        [ODO] = HANA_HAS_ODO, [VOLTS] = HANA_HAS_POWER, [AMPS] = HANA_HAS_POWER, [CELLS] = HANA_HAS_CELLS, [CELL_MIN] = HANA_HAS_CELLS, [CELL_MAX] = HANA_HAS_CELLS, [RPM] = HANA_HAS_RPM,
        [TORQUE] = HANA_HAS_TORQUE, [AUX] = HANA_HAS_AUX, [AC] = HANA_HAS_AC_KW, [HEATER] = HANA_HAS_HEATER, [OUTSIDE] = HANA_HAS_OUTSIDE, [COOLANT] = HANA_HAS_COOLANT, [OIL] = HANA_HAS_OIL, [FUEL] = HANA_HAS_FUEL, [A12] = HANA_HAS_A12, [CHARGE_KW] = HANA_HAS_OBC,
    };
    uint32_t n = (lists & 1 ? TEMPS : 0) | (lists & 2 ? HANA_HAS_CELLS : 0);
    for (int i = 0; i < FIELDS; i++) if (used >> i & 1) n |= N[i];
    return n;
}

int hana_car_history(const hana_trend_t *t, const char *key, double seconds, cjs_point_t *out, int cap) {
    if (!hana_field(key)) return -1;
    _Static_assert(sizeof(cjs_point_t) == sizeof(hana_point_t), "same layout");
    return t ? (int)hana_trend_get(t, key, seconds, (hana_point_t *)(void *)out, (size_t)cap) : 0;
}

/* ---- 見本 ---- */

/* 大事な順（重いプログラムでは、後ろのほうを飛ばすことがある） */
enum { S_DRIVING, S_POWER, S_REGEN, S_LIGHT, S_NONE, S_CHARGING, S_QUICK, S_PARKED, S_OFF, S_LOW, S_COLD, S_CLOCK };
const char *const HANA_SCENES[] = {"driving", "full power", "braking", "red light", "nothing read yet", "charging", "quick charging", "parked", "car off", "low battery", "cold morning", "day or night", NULL};
int hana_scene(const char *name) {
    static const char *const SHORT[] = {"driving", "power", "regen", "light", "none", "charging", "quick", "parked", "off", "low", "cold"};
    for (int i = 0; name && i < (int)(sizeof(SHORT) / sizeof(SHORT[0])); i++) if (strcmp(name, SHORT[i]) == 0 || strcmp(name, HANA_SCENES[i]) == 0) return i;
    return -1;
}
/* 場面で決まる値。ほかの値（car.◯◯、履歴）と食い違わないようにする。false: 場面によらない（表の「ふつうの値」でよい） */
static bool scene_value(const hana_sample_t *s, const char *name, double *x) {
    hana_car_t c = s->car;
    c.live = true;                      /* car.get は、車を切っても最後の値を返す */
    int k = s->scene;
    bool charging = k == S_CHARGING || k == S_QUICK, still = charging || k == S_PARKED || k == S_OFF, braking = k == S_REGEN || k == S_LIGHT;
    for (int f = 0; f < FIELDS; f++) if (HANA_CAR_FIELDS[f].kind == CJS_NUMBER && strcmp(name, HANA_CAR_FIELDS[f].key) == 0) { *x = hana_car_number(&c, f); if (isnan(*x) && f == CHARGE_KW) *x = 0; return true; }
    const hana_values_t *v = &c.v;
    double kwh = v->soc / 100 * 32.7, rpm = v->motor_rpm, nm = v->motor_nm, amps = v->current_a, volts = v->pack_v;
    const struct { const char *name; double x; } T[] = {
        {"gearCode", still ? 1 : 4}, {"brakePedal", braking}, {"stopLamp", braking}, {"brakeForce", k == S_REGEN ? 1400 : k == S_LIGHT ? 900 : 0}, {"brakeRegenAsk", k == S_REGEN ? 60 : 0},
        {"accelerator", still || braking ? 0 : k == S_POWER ? 100 : 17}, {"acceleratorUsed", still || braking ? 0 : k == S_POWER ? 100 : 14}, {"parkingBrake", still}, {"powerSwitch", k != S_OFF},
        {"ready", still && k != S_PARKED ? 0 : 2}, {"readyToDrive", !still || k == S_PARKED}, {"carMode", k == S_OFF ? 0 : k == S_CHARGING ? 60 : k == S_QUICK ? 90 : 30},
        {"chargeKind", k == S_CHARGING ? 2 : k == S_QUICK ? 3 : 0}, {"mainsType", k == S_CHARGING ? 2 : 0}, {"mainsVolts", k == S_CHARGING ? 200 : 0}, {"chargerOutAmps", k == S_CHARGING ? -amps : 0},
        {"chargerOutVolts", k == S_CHARGING ? volts : 0}, {"chargerCanKw", k == S_CHARGING ? 3.2 : 0}, {"chargerLimitKw", charging ? 38 : NAN},
        {"battAmps", amps}, {"battAmpsWide", amps}, {"battAmpsFast", amps}, {"battVoltsFast", volts}, {"cellSumVolts", volts}, {"inverterVolts", volts}, {"inverterVoltsBms", volts},
        {"socExact", v->soc}, {"dashExact", v->soc_dash}, {"kwhLeft", kwh}, {"gids", floor(kwh / 0.08)}, {"cellHighMv", v->cell_max_mv}, {"cellLowMv", v->cell_min_mv},
        {"battTemp1", v->temp_c[0]}, {"battTemp2", v->temp_c[1]}, {"battTemp4", v->temp_c[3]}, {"battTempLow", floor(v->temp_c[0])}, {"battTempMean", floor(v->temp_c[1])}, {"outsideMeter", v->outside_c}, {"outsideRaw", v->outside_c},
        {"motorRpmInv", rpm}, {"wheelRpmFL", rpm / 8.19}, {"wheelRpmFR", rpm / 8.19}, {"axleRpm", rpm / 8.19}, {"torqueWanted", nm}, {"torqueCommand", nm}, {"motorKw", nm > 0 ? nm * rpm / 9549 / 0.93 : 0}, {"meterSpeed", v->speed_kmh * 1.015},
        {"slope", still || k == S_LIGHT ? 0.3 : k == S_POWER ? 5.2 : k == S_REGEN ? -4.6 : 2.1}, {"sohModel", v->soh + 9.1}, {"capacityAh", v->ahr},
        {"coolantTemp", v->has & HANA_HAS_COOLANT ? v->coolant_c : NAN}, {"oilTemp", v->has & HANA_HAS_OIL ? v->oil_c : NAN}, {"fuelLevel", v->has & HANA_HAS_FUEL ? v->fuel_pct : NAN},
    };
    for (size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++) if (strcmp(name, T[i].name) == 0 && !(isnan(T[i].x) && strcmp(name, "chargerLimitKw") != 0)) { *x = T[i].x; return true; }      /* the Leaf has a coolantTemp, too, that is no engine's */
    return false;
}
int hana_sample_signal(const hana_sample_t *s, const char *name, double max_age_s, double *out, int cap, const char **why) {
    static const double MINUTES[16] = {0, 3, 22, 81, 0, 19, 112, 251, 0, 43, 174, 412, 0, 54, 528, 1078};
    const hana_sig_t *g = hana_sig(name);
    if (!g) { int other = hana_pack_elsewhere(name); *why = hana_sig_unknown(name); out[0] = NAN; return other == 2 ? -2 : other ? 0 : -1; }      /* this car doesn't have it: shown as such in the rehearsal, too */
    int none = g->count > 1 ? -2 : 0, k = s ? s->scene : 0;
    out[0] = NAN;
    if (!s || s->car.age_s < 0 || (max_age_s > 0 && s->car.age_s > max_age_s) || strcmp(name, "weakCellPairs") == 0) return none;
    const hana_ecu_t *e = hana_ecu(g->ecu);
    if (e && e->rule == HANA_ECU_PARKED && k != S_PARKED && k != S_CHARGING && k != S_QUICK) return none;       /* 制動・操舵は、P のときしか読めない */
    int n = g->count < cap ? g->count : cap;
    if (g->kind == HANA_SIG_TURNS) { for (int i = 0; i < n; i++) out[i] = MINUTES[i & 15]; return n; }
    if (strcmp(name, "cellVolts") == 0 && s->car.v.cell_mv[0]) { for (int i = 0; i < n; i++) out[i] = s->car.v.cell_mv[i] / 1000.0; return n; }
    if (n == 1 && scene_value(s, name, out)) return isnan(out[0]) ? 0 : 1;
    static const char *const MOVES[] = {"A", "kW", "W", "rpm", "Nm", "N", "km/h", "bar", "deg", NULL};
    double wave = 0;
    for (int i = 0; MOVES[i]; i++) if (strcmp(g->unit, MOVES[i]) == 0) wave = 0.04;
    bool whole = g->mul == 1 && g->add == floor(g->add);                     /* 回数・段階・スイッチ: 小数にしない */
    for (int i = 0; i < n; i++) {
        double x = g->typical * (1 + wave * sin((double)s->ms / 700 + i * 0.8)) * (n > 1 ? 1 + 0.02 * sin(i * 0.37) : 1);
        out[i] = whole ? round(x) : x;
    }
    return n;
}

static bool dark_hour(int h) { return h >= 18 || h < 6; }
int64_t hana_scene_wall(int scene) {
    if (scene != S_CLOCK) return 0;
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    bool night = dark_hour(tm.tm_hour);
    tm.tm_hour = night ? 12 : 21; tm.tm_min = night ? 0 : 30; tm.tm_sec = 0;
    return (int64_t)mktime(&tm) * 1000;
}
char *hana_scene_with(const char *name, const char *with, int *scene) {
    bool night = name && strcmp(name, "night") == 0, day = name && strcmp(name, "day") == 0;
    *scene = night || day ? 0 : hana_scene(name);
    const char *rest = with ? strchr(with, '{') : NULL;
    if (!night && !day) return with ? strdup(with) : NULL;
    if (rest) for (rest++; *rest == ' ' || *rest == '\n'; rest++) {}
    size_t n = (rest ? strlen(rest) : 0) + 24;
    char *b = malloc(n);
    if (b) snprintf(b, n, "{\"hour\":%s%s%s", night ? "21.5" : "12", rest && *rest != '}' ? "," : "", rest ? rest : "}");   /* with にも hour があれば、後ろのほうが効く */
    return b;
}
#define AT 1842                         /* 走り始めて 30 分、50 km/h あたり。絵を撮る 2 秒後に、ほどよく踏んでいる（電流の画面が、まっすぐな線にならないように） */
void hana_sample_set(hana_sample_t *s, int scene, int64_t ms) {
    static const hana_demo_t KIND[HANA_SCENE_COUNT] = {[S_CHARGING] = HANA_DEMO_CHARGE, [S_QUICK] = HANA_DEMO_QUICK, [S_PARKED] = HANA_DEMO_PARKED, [S_OFF] = HANA_DEMO_PARKED, [S_LOW] = HANA_DEMO_LOW, [S_COLD] = HANA_DEMO_COLD};   /* ほかは走行（0） */
    static const char *const STATE[HANA_SCENE_COUNT] = {[S_NONE] = "searching", [S_CHARGING] = "charging", [S_QUICK] = "charging", [S_PARKED] = "stopped", [S_OFF] = "off"};
    _Static_assert(HANA_DEMO_DRIVE == 0, "driving is the default");
    double t = AT + (double)ms / 1000;
    const uint32_t can = hana_can() & ~s->without;
    const char *kind = hana_pack()->kind;
    const bool engine = kind && strcmp(kind, "electric") != 0 && strcmp(kind, "plugin") != 0;
    hana_demo_engine(engine);
    s->trend.cap = HANA_SAMPLE_ROWS;
    if (s->scene != scene) {
        s->scene = scene;
        s->ms = 0;
        if (scene == S_NONE) hana_trend_clear(&s->trend);
        else { hana_demo_fill(&s->trend, KIND[scene], HANA_SAMPLE_EPOCH, AT, AT, can); int64_t w = hana_scene_wall(scene); s->trend.trip.started = (w ? (double)w / 1000 : (double)time(NULL)) - AT; }
    }
    memset(&s->car, 0, sizeof(s->car));
    s->car.state = STATE[scene] ? STATE[scene] : "driving";
    s->car.trip = &s->trend.trip;
    s->car.demo = true;
    s->car.age_s = -1;
    if (scene == S_NONE) return;
    hana_values_t *v = &s->car.v;
    hana_demo_values(v, KIND[scene], t);
    v->has &= can | HANA_HAS_PLACE;                    /* the sample car has what the real one has */
    if (!hana_pack()->role[ROLE_HX]) v->hx = 0;
    if (!hana_pack()->role[ROLE_AHR]) v->ahr = 0;
    s->car.live = scene != S_OFF;
    s->car.age_s = scene == S_OFF ? 25920 : 0.4;
    if (scene >= S_POWER && scene <= S_LIGHT) {        /* 踏み込み・回生・信号待ち */
        static const float P[] = {84, -31, 0.7f}, KMH[] = {71, 42, 0}, NM[] = {262, -118, 0};
        int k = scene - S_POWER;
        v->power_kw = P[k];
        v->speed_kmh = KMH[k];
        v->motor_nm = NM[k];
        v->motor_rpm = !engine ? (int)(KMH[k] * 68) : scene == S_POWER ? 5200 : scene == S_REGEN ? 1690 : 780;      /* an engine idles at the lights */
        v->pack_v -= P[k] * 0.22;
        v->current_a = P[k] * 1000 / v->pack_v;
    }
    if (ms >= s->ms + 500) { hana_trend_add(&s->trend, HANA_SAMPLE_EPOCH + ms, v, v->has); s->ms = ms; }
}
