/* SPDX-License-Identifier: MIT */
#include "hana_decode.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "hana_pack.h"

/* ---- the values the recorder itself uses: which role of the car file gives which, and in which group it is read ---- */

enum { NOTHING, DOUBLE, INT, TEMP, GEAR, CELLS };
static const struct { uint32_t has; uint8_t kind; uint16_t at; } NEED[ROLES] = {
#define V(role, bit, kind, field) [ROLE_##role] = {HANA_HAS_##bit, kind, offsetof(hana_values_t, field)}
    [ROLE_HX] = {0, DOUBLE, offsetof(hana_values_t, hx)}, [ROLE_AHR] = {0, DOUBLE, offsetof(hana_values_t, ahr)},      /* go with the charge */
    V(SOC, SOC, DOUBLE, soc), V(VOLTS, VOLTS, DOUBLE, pack_v), V(AMPS, AMPS, DOUBLE, current_a), V(GEAR, SHIFT, GEAR, shift), V(SPEED, SPEED, DOUBLE, speed_kmh),
    V(TEMP1, TEMP1, TEMP, temp_c[0]), V(TEMP2, TEMP2, TEMP, temp_c[1]), V(TEMP3, TEMP3, TEMP, temp_c[2]), V(TEMP4, TEMP4, TEMP, temp_c[3]), V(CELLS, CELLS, CELLS, cell_mv), V(V12, V12, DOUBLE, v12), V(A12, A12, DOUBLE, a12),
    V(ODO, ODO, INT, odo_km), V(RANGE, RANGE, INT, range_km), V(DASH, DASH, INT, soc_dash), V(SOH, SOH, DOUBLE, soh), V(QC, QC, INT, qc_count), V(NC, AC, INT, ac_count), V(PLUG, PLUG, INT, plug), V(CHARGE_KIND, CHARGE_MODE, INT, charge_mode),
    V(CHARGE_KW, OBC, DOUBLE, obc_kw), V(AUX, AUX, DOUBLE, aux_kw), V(AC, AC_KW, DOUBLE, ac_kw), V(HEATER, HEATER, DOUBLE, heater_kw), V(OUTSIDE, OUTSIDE, DOUBLE, outside_c), V(TORQUE, TORQUE, DOUBLE, motor_nm), V(RPM, RPM, INT, motor_rpm),
    V(COOLANT, COOLANT, DOUBLE, coolant_c), V(OIL, OIL, DOUBLE, oil_c), V(FUEL, FUEL, DOUBLE, fuel_pct),
#undef V
};
enum { MOST = 14 };
static const uint8_t GROUP[HANA_GROUP_MOTOR + 1][MOST] = {       /* ends at ROLES */
    [HANA_GROUP_FAST] = {ROLE_SOC, ROLE_HX, ROLE_AHR, ROLE_VOLTS, ROLE_AMPS, ROLE_GEAR, ROLE_SPEED, ROLE_RPM, ROLES},         /* the last one only in other cars: with an engine it belongs to every screen */
    [HANA_GROUP_SLOW] = {ROLE_TEMP1, ROLE_TEMP2, ROLE_TEMP3, ROLE_TEMP4, ROLE_CELLS, ROLE_V12, ROLE_A12, ROLE_ODO, ROLE_RANGE, ROLE_DASH, ROLE_COOLANT, ROLE_OIL, ROLE_FUEL, ROLES},
    [HANA_GROUP_ONCE] = {ROLE_SOH, ROLE_QC, ROLE_NC, ROLES},
    [HANA_GROUP_CHARGE] = {ROLE_PLUG, ROLE_CHARGE_KIND, ROLE_CHARGE_KW, ROLES},
    [HANA_GROUP_TEMPS] = {ROLE_TEMP1, ROLE_TEMP2, ROLE_TEMP3, ROLE_TEMP4, ROLES},
    [HANA_GROUP_CELLS] = {ROLE_CELLS, ROLES},
    [HANA_GROUP_BATT12] = {ROLE_V12, ROLE_A12, ROLES},
    [HANA_GROUP_RANGE] = {ROLE_DASH, ROLE_RANGE, ROLES},
    [HANA_GROUP_CLIMATE] = {ROLE_AUX, ROLE_AC, ROLE_HEATER, ROLE_OUTSIDE, ROLES},
    [HANA_GROUP_ENGINE] = {ROLE_COOLANT, ROLE_OIL, ROLE_FUEL, ROLES},
    [HANA_GROUP_MOTOR] = {ROLE_RPM, ROLE_TORQUE, ROLES},
};
const hana_req_t *hana_group(hana_group_t group, size_t *count) {
    static HANA_FAR hana_req_t R[HANA_GROUP_MOTOR + 1][MOST];
    static uint8_t n[HANA_GROUP_MOTOR + 1];
    static const hana_pack_t *of;                       /* the car file is chosen once, before any task starts; only the tests change it */
    const hana_pack_t *p = hana_pack();
    if (of != p) {
        memset(n, 0, sizeof(n));
        for (int g = 0; g <= HANA_GROUP_MOTOR; g++) for (int i = 0; i < MOST && GROUP[g][i] != ROLES; i++) {
            const hana_sig_t *s = p->role[GROUP[g][i]];
            const hana_ecu_t *e = s ? hana_ecu(s->ecu) : NULL;
            if (!e || e->rule != HANA_ECU_FREE) continue;            /* what may be asked only while parked is no part of the round */
            if (p->proven && g == HANA_GROUP_FAST && GROUP[g][i] == ROLE_RPM) continue;
            int k = 0, to;
            while (k < n[g] && (strcmp(R[g][k].tx, s->ecu) || strcmp(R[g][k].req, s->req))) k++;
            if (k < n[g]) continue;
            for (to = n[g]; to > 0 && strcmp(R[g][to - 1].tx, s->ecu) != 0; to--) {}      /* next to the others of the same computer */
            if (!to) to = n[g];
            memmove(&R[g][to + 1], &R[g][to], sizeof(R[0][0]) * (size_t)(n[g] - to));
            R[g][to] = (hana_req_t){e->tx, e->rx, s->req};
            n[g]++;
        }
        of = p;
    }
    *count = n[group];
    return R[group];
}

uint32_t hana_can(void) {
    uint32_t b = 0;
    if (!hana_pack()->ecus) return ~0u;                   /* the first moments after the start: no car file yet */
    for (int r = 0; r < ROLES; r++) if (hana_pack()->role[r]) b |= NEED[r].has;
    return (b & HANA_HAS_VOLTS) && (b & HANA_HAS_AMPS) ? b | HANA_HAS_POWER : b;
}

/* ---- the gate ---- */

static int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
/* exactly so many digits and nothing else */
static bool digits(const char *s, int n, uint32_t *v) {
    uint32_t x = 0;
    if (!s) return false;
    for (int i = 0; i < n; i++) { int h = hex(s[i]); if (h < 0) return false; x = x << 4 | (uint32_t)h; }
    if (s[n]) return false;
    *v = x;
    return true;
}
bool hana_address(const char *tx, const char *rx, hana_wire_t *w) {
    if (digits(tx, 3, &w->tx) && digits(rx, 3, &w->rx)) {         /* 700 to 7FF is where cars keep their diagnosis; lower ones are the car's own messages. 7DF: all computers at once. 7E8 to 7EF: answers */
        w->wide = false;
        return w->tx >> 8 == 7 && w->rx >> 8 == 7 && w->tx != 0x7DF && w->rx != 0x7DF && w->tx != w->rx && (w->tx < 0x7E8 || w->tx > 0x7EF);
    }
    if (!digits(tx, 8, &w->tx) || !digits(rx, 8, &w->rx)) return false;
    w->wide = true;
    return (w->tx & 0xFFFF00FF) == 0x18DA00F1 && w->rx == (0x18DAF100 | (w->tx >> 8 & 255));      /* one computer (DA), never all (DB); F1 is the tester */
}
bool hana_req_read_only(const char *req) {
    /* 01xx, 21xx か 22xxxx のちょうど。21 に 3 バイト目を付けると「くり返し送り続けて」の意味になる方式があるので、長さも見る */
    uint32_t v;
    return (digits(req, 4, &v) && (v >> 8 == 0x01 || v >> 8 == 0x21)) || (digits(req, 6, &v) && v >> 16 == 0x22);
}
const char *hana_closed(uint32_t tx, uint32_t number, int digits_) {
    static const char SERIAL[] = "serial numbers, also the car's own (VIN), are private: this gadget doesn't read them", OWN[] = "keys, theft protection and the log of doors and starts are private: this gadget doesn't read them";
    uint32_t v = number & (digits_ == 4 ? 0xFF : 0xFFFF);
    if (digits_ == 4 && number >> 8 == 0x21) {
        if (v == 0x81 || v == 0x83 || v == 0x84 || v == 0x90) return SERIAL;      /* 車台番号・部品の個体番号 */
        if (tx == 0x745 && (v == 0x21 || v == 0x03 || v == 0x04 || v == 0x0B)) return OWN;
        /* 2191 を送ると、充電器の診断が「忙しい」と言い続け、車が眠るまで戻らない（2026-12-24 に実車で。充電と走行には影響なし） */
        if (tx == 0x792 && v >> 4 == 9) return "this range leaves the charger's diagnosis busy until the car has slept: never ask for it";
    } else if (digits_ == 6) {
        if (v == 0xF802 || (v >= 0xF80C && v <= 0xF80F) || (v >= 0xF100 && v <= 0xF3FF)) return SERIAL;            /* identification, by ISO 14229; in the newer kind of standard OBD F802 is the chassis number, F80D the engine's serial number */
        if ((v >= 0xF500 && v <= 0xF7FF) || v >= 0xF900) return "this range belongs to the makers and to airbags: this gadget doesn't read it";
        if (tx == 0x797 && v == 0x125C) return OWN;
    }
    return NULL;
}
bool hana_wire(const hana_req_t *q, hana_wire_t *w) {
    if (!hana_req_read_only(q->req) || !hana_address(q->tx, q->rx, w)) return false;
    w->digits = (uint8_t)strlen(q->req);
    return digits(q->req, w->digits, &w->number) && !hana_closed(w->tx, w->number, w->digits);
}

/* ---- answers ---- */

const char *hana_frame(const char *s, size_t n, const char *rx) {
    while (n && (*s == ' ' || *s == '\t')) s++, n--;
    size_t k = strlen(rx), at = 0;
    for (size_t i = 0; i < k; i++) {                    /* 29 bits come in pairs: 18 DA F1 10 */
        if (k == 8 && i && i % 2 == 0) { if (at >= n || s[at] != ' ') return NULL; at++; }
        if (at >= n || s[at++] != rx[i]) return NULL;
    }
    return at < n && s[at] == ' ' ? s + at + 1 : NULL;
}
/* "7BB 10 35 …" の 1 行を読む。枠でない行は 0。 */
static int parse_frame(const char *s, size_t n, const char *rx, uint8_t out[8]) {
    const char *end = s + n, *p = hana_frame(s, n, rx);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t')) end--;
    if (!p) return 0;
    int k = 0;
    while (p < end) {
        while (p < end && *p == ' ') p++;
        if (end - p < 2 || k == 8) return 0;
        int hi = hex(p[0]), lo = hex(p[1]);
        if (hi < 0 || lo < 0 || (p + 2 < end && p[2] != ' ')) return 0;
        out[k++] = (uint8_t)(hi << 4 | lo);
        p += 2;
    }
    return k;
}

static int isotp(const char *rx, const char *lines, uint8_t *out, size_t cap) {
    int total = -1, sn = 0;
    size_t len = 0;
    for (const char *p = lines; *p;) {
        size_t n = strcspn(p, "\r\n");
        uint8_t f[8];
        int k = parse_frame(p, n, rx, f);
        p += n;
        p += strspn(p, "\r\n");
        if (!k) continue;
        int kind = f[0] >> 4;
        if (kind == 0) {
            int m = f[0] & 0x0f;
            if (m < 1 || 1 + m > k || (size_t)m > cap) return -1;
            if (m == 3 && f[1] == 0x7f && f[3] == 0x78) continue;      /* 「待って」。本当の答えは、このあと */
            memcpy(out, f + 1, m);
            return m;
        }
        if (kind == 1) {
            if (k < 3) return -1;
            total = (f[0] & 0x0f) << 8 | f[1];
            if ((size_t)total > cap) return -1;
            len = k - 2;
            if (len > cap) return -1;
            memcpy(out, f + 2, len);
            sn = 1;
        } else if (kind == 2 && total >= 0) {
            if ((f[0] & 0x0f) != sn) return -1;
            sn = (sn + 1) & 0x0f;
            for (int i = 1; i < k && len < (size_t)total; i++) out[len++] = f[i];
        }
    }
    return total >= 0 && len >= (size_t)total ? total : -1;
}

static bool digit(uint8_t c) { return c >= '0' && c <= '9'; }
/* 17 capitals and digits without I, O and Q, the last four of them digits (ISO 3779), at least two letters: a list of temperatures can look like letters or like digits, but not like both. Or the Japanese kind, ZE1-123456 */
static bool chassis_number(const uint8_t *d, int n) {
    for (int i = 0, run = 0, letters = 0; i < n; i++) {
        bool letter = d[i] >= 'A' && d[i] <= 'Z';
        if (letter && d[i] != 'I' && d[i] != 'O' && d[i] != 'Q') run++, letters++; else if (digit(d[i])) run++; else run = letters = 0;
        if (run >= 17 && letters >= 2 && digit(d[i]) && digit(d[i - 1]) && digit(d[i - 2]) && digit(d[i - 3])) return true;
        int k = i, after = 0;
        while (d[i] == '-' && k > 0 && i - k < 6 && (digit(d[k - 1]) || (d[k - 1] >= 'A' && d[k - 1] <= 'Z'))) k--;
        while (i - k >= 2 && i + 1 + after < n && digit(d[i + 1 + after])) after++;
        if (after == 6 || after == 7) return true;
    }
    return false;
}
int hana_payload(const char *req, const char *rx, const char *lines, uint8_t *out, size_t cap) {
    int n = isotp(rx, lines, out, cap);
    int head = (int)strlen(req) / 2;
    if (n < head) return -1;
    for (int i = 0; i < head; i++) {
        int want = hex(req[i * 2]) << 4 | hex(req[i * 2 + 1]);
        if (i == 0) want += 0x40;
        if (out[i] != want) return -1;
    }
    if (chassis_number(out + head, n - head)) { memset(out, 0, (size_t)n); return HANA_PRIVATE; }
    memmove(out, out + head, n - head);
    return n - head;
}

void hana_decode(hana_values_t *v, const hana_req_t *q, const uint8_t *d, size_t len) {
    const hana_pack_t *p = hana_pack();
    if (!hana_pack_fits(q, (int)len)) return;           /* another generation of this car: the places mean something else there */
    for (int r = 0; r < ROLES; r++) {
        const hana_sig_t *s = p->role[r];
        if (!s || !NEED[r].kind || strcmp(s->req, q->req) != 0 || strcmp(s->ecu, q->tx) != 0) continue;
        void *at = (char *)v + NEED[r].at;
        double x[96];
        int n = hana_sig_decode(s, d, (int)len, x, 96);
        if (NEED[r].kind == CELLS) {
            int mn = 0xffff, mx = 0;
            if (n < s->count || isnan(x[n - 1])) continue;                          /* cut short */
            memset(v->cell_mv, 0, sizeof(v->cell_mv));
            for (int k = 0; k < n; k++) {
                int c = isnan(x[k]) || x[k] < 0 || x[k] > 65 ? 0 : (int)lround(x[k] * 1000);
                v->cell_mv[k] = (uint16_t)c;
                if (!c) continue;
                if (c < mn) mn = c;
                if (c > mx) mx = c;
            }
            if (!mx) continue;
            v->cell_min_mv = mn;
            v->cell_max_mv = mx;
        } else if (n < 1 || isnan(x[0]) || fabs(x[0]) > 1e9) {
            if (NEED[r].kind == TEMP) v->has &= ~NEED[r].has;                       /* センサー 3 は 2013 年以降ない */
            continue;
        } else if (r == ROLE_DASH && (x[0] > 100 || x[0] < 0)) continue;            /* 起きた直後は仮の 100 が返る。range と合わせて見る */
        else if (r == ROLE_OUTSIDE && (x[0] <= -40 || x[0] >= 60)) continue;
        else if ((r == ROLE_COOLANT || r == ROLE_OIL) && (x[0] <= -40 || x[0] >= 215)) continue;       /* 00 and FF: no sensor */
        else if (NEED[r].kind == GEAR) *(char *)at = hana_pack_gear(p, x[0]);
        else if (NEED[r].kind == INT) *(int *)at = (int)lround(x[0]);
        else *(double *)at = x[0];
        v->has |= NEED[r].has;
    }
    const uint32_t both = HANA_HAS_VOLTS | HANA_HAS_AMPS;
    if ((v->has & both) == both) { v->power_kw = v->current_a * v->pack_v / 1000.0; v->has |= HANA_HAS_POWER; }
}
