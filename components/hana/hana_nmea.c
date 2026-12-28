/* SPDX-License-Identifier: MIT */
#include "hana_nmea.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const hana_fix_t NOTHING = {.height = NAN, .kmh = NAN, .heading = NAN, .hdop = NAN};

void hana_nmea_start(hana_nmea_t *g) {
    memset(g, 0, sizeof(*g));
    g->n = -1;
    g->time = -1;
    g->now = g->last = NOTHING;
}

/* a number, or NAN for an empty or broken field */
static double number(const char *s) {
    char *end;
    if (!((*s >= '0' && *s <= '9') || *s == '-' || *s == '.')) return NAN;
    double x = strtod(s, &end);
    return *end ? NAN : x;
}
/* "3540.8742","N" -> 35.68124 */
static double angle(const char *s, char side) {
    double x = number(s);
    if (isnan(x) || x < 0) return NAN;
    double deg = floor(x / 100);
    x = deg + (x - deg * 100) / 60;
    return side == 'S' || side == 'W' ? -x : side == 'N' || side == 'E' ? x : NAN;
}
static int two(const char *s) { return s[0] >= '0' && s[0] <= '9' && s[1] >= '0' && s[1] <= '9' ? (s[0] - '0') * 10 + s[1] - '0' : -1; }
/* "ddmmyy" and "hhmmss" -> seconds since 1970. Old receivers count the weeks from the wrong year: such a date is worth nothing */
static int64_t moment(const char *date, int ms) {
    if (strlen(date) != 6 || ms < 0) return 0;
    int d = two(date), m = two(date + 2), y = two(date + 4);
    if (d < 1 || d > 31 || m < 1 || m > 12 || y < 26 || y > 79) return 0;
    y += 2000 - (m <= 2);
    int era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int64_t days = era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    return days * 86400 + ms / 1000;
}

static bool hand_out(hana_nmea_t *g) {
    g->last = g->now;
    if (g->last.fix && (isnan(g->last.lat) || isnan(g->last.lon) || fabs(g->last.lat) > 90 || fabs(g->last.lon) > 180 || (g->last.lat == 0 && g->last.lon == 0))) g->last.fix = false;
    g->have |= 4;
    return true;
}

static bool sentence(hana_nmea_t *g) {
    char *star = strchr(g->line, '*'), *f[24];
    if (!star || strlen(star) < 3) return false;
    uint8_t sum = 0;
    for (const char *p = g->line; p < star; p++) sum ^= (uint8_t)*p;
    char *end;
    if (strtol(star + 1, &end, 16) != sum || end != star + 3) { g->bad++; return false; }
    g->good++;
    *star = 0;
    int n = 0;
    f[n++] = g->line;
    for (char *p = g->line; *p && n < 24; p++) if (*p == ',') { *p = 0; f[n++] = p + 1; }
    if (strlen(f[0]) != 5 || n < 10) return false;
    int what = strcmp(f[0] + 2, "RMC") == 0 ? 1 : strcmp(f[0] + 2, "GGA") == 0 ? 2 : 0;
    if (!what) return false;
    double t = number(f[1]);
    int ms = strlen(f[1]) >= 6 && !isnan(t) ? (two(f[1]) * 3600 + two(f[1] + 2) * 60) * 1000 + (int)lround((t - floor(t / 100) * 100) * 1000) : -1;
    bool out = false;
    if (ms != g->time || ms < 0) {                        /* the next moment. The one before, if a half of it never came, goes out now */
        if (g->have && !(g->have & 4)) out = hand_out(g);
        g->time = ms;
        g->have = 0;
        g->now = NOTHING;
    }
    if (g->have & what) return out;
    g->have |= what;
    if (what == 1) {
        g->now.utc = moment(f[9], ms);
        if (f[2][0] == 'A') {
            g->now.fix = true;
            g->now.lat = angle(f[3], f[4][0]);
            g->now.lon = angle(f[5], f[6][0]);
            g->now.kmh = (float)(number(f[7]) * 1.852);
            g->now.heading = (float)number(f[8]);
        }
    } else if (number(f[6]) >= 1) {
        g->now.fix = true;
        g->now.lat = angle(f[2], f[3][0]);
        g->now.lon = angle(f[4], f[5][0]);
        g->now.satellites = isnan(number(f[7])) ? 0 : (int)number(f[7]);
        g->now.hdop = (float)number(f[8]);
        g->now.height = (float)number(f[9]);
    }
    if (out) return true;                                 /* one at a time: this one goes out when it is complete */
    return (g->have & 3) == 3 && !(g->have & 4) ? hand_out(g) : false;
}

bool hana_nmea_byte(hana_nmea_t *g, char c) {
    g->bytes++;
    if (c == '$') { g->n = 0; return false; }
    if (g->n < 0) return false;
    if (c == '\r' || c == '\n') {
        g->line[g->n] = 0;
        g->n = -1;
        return sentence(g);
    }
    if (c < 32 || c > 126 || g->n >= (int)sizeof(g->line) - 1) { g->n = -1; return false; }      /* noise, or the wrong speed */
    g->line[g->n++] = c;
    return false;
}
