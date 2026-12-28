/* SPDX-License-Identifier: MIT */
#include "hana_hill.h"
#include "hana_pack.h"

#include <math.h>
#include <string.h>

/* the car, with one person in it: the const lines of its file. The same numbers as in hanadata.py */
#define G 9.80665f
#define MASS ((float)hana_pack()->mass)
#define TURNING 1.05f                   /* wheels and motor have to be spun up, too */
#define AIR ((float)hana_pack()->air)   /* half the air's density x drag x front area */
#define TYRES ((float)hana_pack()->tyres)
#define MOTOR ((float)hana_pack()->motor)                   /* radians of the motor per metre */
#define OHMS ((float)hana_pack()->ohms) /* the whole battery */
#define IDLE ((float)hana_pack()->idle) /* W that motor and inverter take while turning; on top of that 6 % of what they give */
#define TYRES_SD 0.003f                 /* how far wind, cold, wet and lorries ahead shift the tyre term... */
#define TYRES_FAR 40000.0f              /* ... and over how many metres that changes: from 511 km with the true heights beside them */
enum { V, S, B, H, C, A, N = HANA_HILL_N };

static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross(const float a[3], const float b[3], float o[3]) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static float unit(float a[3]) { float n = sqrtf(dot(a, a)); if (n > 0) for (int i = 0; i < 3; i++) a[i] /= n; return n; }

void hana_hill_start(hana_hill_t *h) {
    memset(h->x, 0, sizeof(h->x));
    memset(h->p, 0, sizeof(h->p));
    h->p[V][V] = 1; h->p[S][S] = 0.03f * 0.03f; h->p[B][B] = 1; h->p[C][C] = TYRES_SD * TYRES_SD;
    h->on = MASS > 0 && MOTOR > 0 && TYRES > 0;      /* a car nobody has weighed: no slope */
    h->v_age = h->nm_age = h->brake_age = 99;
    h->v_new = false;
    h->base = NAN;
    h->b_age = 1e4f; h->gap.on = false;
    if (h->load < 100) h->load = 300;
    h->firsts = 0;
}
/* What no car does is left out, as if it hadn't been read: one wrong factor in somebody's car file would send the height to the moon */
static bool can(float x, float most) { return fabsf(x) <= most; }
void hana_hill_speed(hana_hill_t *h, float kmh) { if (can(kmh, 400)) { h->v = kmh / 3.6f; h->v_age = 0; h->v_new = true; } }
void hana_hill_torque(hana_hill_t *h, float nm) { if (can(nm, 1500)) { h->nm = nm; h->nm_age = 0; } }
void hana_hill_brake(hana_hill_t *h, float n) { if (can(n, 50000)) { h->brake = n; h->brake_age = 0; } }
void hana_hill_battery(hana_hill_t *h, float ah, float volts, float amps) { if (OHMS > 0 && IDLE > 0 && can(ah, 1000) && can(volts, 1000) && can(amps, 1500)) { h->ah = ah; h->open_v = volts + amps * OHMS; h->b_age = 0; } }
void hana_hill_load(hana_hill_t *h, float w) { if (can(w, 30000)) h->load = w; }

/* one reading z = k . x, with variance r. false: it can't be right, nothing has changed */
static bool learn(hana_hill_t *h, const float k[N], float z, float r) {
    float pk[N], s = r, y = z;
    for (int i = 0; i < N; i++) { pk[i] = 0; for (int j = 0; j < N; j++) pk[i] += h->p[i][j] * k[j]; }
    for (int i = 0; i < N; i++) { s += k[i] * pk[i]; y -= k[i] * h->x[i]; }
    if (y * y > 16 * s) return false;
    for (int i = 0; i < N; i++) {
        h->x[i] += pk[i] / s * y;
        for (int j = 0; j < N; j++) h->p[i][j] -= pk[i] * pk[j] / s;
    }
    return true;
}

/* These numbers have seven digits. After a run of wild readings a doubt can come out below zero, or a sum be surer than its parts, and from that the filter would learn nonsense */
static void hold(hana_hill_t *h) {
    for (int i = 0; i < N; i++) if (h->p[i][i] < 0) h->p[i][i] = 0;
    for (int i = 0; i < N; i++) for (int j = 0; j < i; j++) {
        float most = sqrtf(h->p[i][i] * h->p[j][j]);
        if (fabsf(h->p[i][j]) > most || fabsf(h->p[j][i]) > most) h->p[i][j] = h->p[j][i] = copysignf(most, h->p[i][j]);
    }
}

/* Where is up, where is forward, in the gadget's own axes? Up from standing still, forward from speeding up, braking and bends. Returns the pull along the car (m/s2), or NaN */
static float feel(hana_hill_t *h, const float a[3], const float w[3], float dv) {
    float g[3], side[3], turned[3];
    for (int i = 0; i < 3; i++) h->slow[i] += (a[i] - h->slow[i]) / (h->seen < 9 ? h->seen + 1 : 9);
    h->seen++;
    memcpy(g, h->slow, sizeof(g));
    unit(g);
    bool moved = h->size > 0 && h->seen > 9 && dot(g, h->up) < 0.9781f;       /* 12 degrees: somebody has moved it, or it has fallen over */
    h->away = moved ? h->away + 1 : 0;
    if (h->away > 5) { h->size = h->q = 0; memset(h->ahead, 0, sizeof(h->ahead)); h->still = h->away = 0; h->p[B][B] += 1; }
    bool stands = h->v == 0 && h->v_age < 12 && fabsf(h->last_v) < 0.05f;
    h->still = stands ? h->still + 1 : 0;
    if (h->still > 3 || (h->size == 0 && h->seen > 120)) {                    /* no stop yet for two minutes: the mean must do */
        float n = h->still > 3 ? 1.0f / (h->still < 20 ? h->still - 2 : 20) : 1;
        const float *from = h->still > 3 ? a : h->slow;
        for (int i = 0; i < 3; i++) g[i] = h->up[i] * h->size;
        if (h->size == 0) memcpy(g, from, sizeof(g));
        for (int i = 0; i < 3; i++) g[i] += (from[i] - g[i]) * n;
        h->size = unit(g);
        memcpy(h->up, g, sizeof(g));
        if (h->still > 3) h->drift = h->still == 4 && h->drift == 0 ? dot(w, h->up) : h->drift + (dot(w, h->up) - h->drift) * 0.1f;
    }
    if (h->size == 0) return NAN;
    float along = dv / G, rate = dot(w, h->up) - h->drift, level = dot(a, h->up);
    for (int i = 0; i < 3; i++) side[i] = (a[i] - level * h->up[i]) / h->size;
    cross(side, h->up, turned);
    static const float KEEP = 0.9993f;                                        /* forget over half an hour */
    float bend = h->drift != 0 && fabsf(rate) > 2 ? h->x[V] * rate * 0.0174533f / G : 0;      /* only real bends, and only once the sensor's drift is known */
    h->q = h->q * KEEP + along * along + bend * bend;
    for (int i = 0; i < 3; i++) h->ahead[i] = h->ahead[i] * KEEP + along * side[i] + bend * turned[i];
    float fwd[3], n = dot(h->ahead, h->up);
    for (int i = 0; i < 3; i++) fwd[i] = h->ahead[i] - n * h->up[i];
    n = unit(fwd);
    return h->q > 0.03f && n / h->q > 0.6f && h->away == 0 ? dot(a, fwd) / h->size * G : NAN;
}

/* The way since the last torque, at the speeds the car gave, and along a straight line from one to the next. The filter's own speed is no good for this: in a pause it is worked out from the
 * motion sensor with the slope from before, and runs away. From the speeds of 550 km: no other guess (up to the usual speed, along it, down again) came closer than the straight line, on the
 * motorway it is off by 1.5 m/s, elsewhere by up to 5, and between two stops the car did 3 m/s on average */
static void way(hana_hill_t *h, float to) {
    float a = h->gap.seen, b = fabsf(to), s = h->gap.n - h->gap.at, most = a > b ? a : b;
    h->gap.seen = b; h->gap.at = h->gap.n;
    if (b < h->gap.low) h->gap.low = b;
    if (most == 0 && s < 10) { h->gap.still += s; return; }
    if (most == 0) a = b = most = 3;
    h->gap.d += s * (a + b) / 2;
    h->gap.air += AIR * s * (a * a * a + a * a * b + a * b * b + b * b * b) / 4;
    if (s > 3) { float off = s * (TYRES + AIR * most * most / MASS / G) * (a > 17 && b > 17 ? 1.5f : s < 60 ? 1 + s / 15 : 5); h->gap.doubt += off * off; }
}
/* For a while nobody read the car: somebody was talking, or the link was lost. What its battery gave in that time, less loads, air, tyres and speeding up, has gone into the height.
 * That is one more reading for the filter: the height won since the last torque, x[H] - x[A]. On the real drive the climb is then hardly worse after a pause (10 s to 3 minutes) than after the same time read as usual */
static void bridge(hana_hill_t *h, bool motor) {
    if (h->gap.on) {
        h->gap.t++; h->gap.n++;
        if (h->v_new) way(h, h->v);
        if (h->gap.t > 900) h->gap.on = false;
    }
    bool pause = h->gap.on && h->gap.n > 7;
    if (pause && motor && h->b_age < h->nm_age + 3 && h->v_age < 6) {
        way(h, h->v);
        float n = h->gap.n, t = h->gap.t - h->b_age, amps = (h->gap.ah - h->ah) * 3600 / (t > 1 ? t : 1), v0 = h->gap.v, v1 = h->v, d = h->gap.d;
        if (fabsf(amps) < 400) {                           /* else it was charged, or counts anew */
            float gave = (amps * ((h->gap.open_v + h->open_v) / 2 - amps * OHMS) - h->load) * n - IDLE * (n - h->gap.still);
            float work = gave > 0 ? gave / 1.06f * 0.965f : gave * 1.06f / 0.965f, moving = TURNING * (v1 * v1 - v0 * v0) / 2 / G, brakes = TURNING * (v0 * v0 - h->gap.low * h->gap.low) / 2 / G / 4;
            float z = (work - h->gap.air) / (MASS * G) - TYRES * d - moving, r = 4 + 4e-4f * n * n + brakes * brakes + h->gap.doubt;
            if (!learn(h, (const float[N]){[H] = 1, [A] = -1, [C] = d}, z, r)) {       /* the filter was sure of something else. The battery counts, the filter only guessed */
                float p[N];
                for (int i = 0; i < N; i++) p[i] = h->p[A][i] - d * h->p[C][i];
                h->x[H] = h->x[A] + z - d * h->x[C];
                for (int i = 0; i < N; i++) if (i != H) h->p[H][i] = h->p[i][H] = p[i];
                h->p[H][H] = p[A] - d * p[C] + r;
            }
        }
        h->gap.on = pause = false;
    }
    if (!pause && h->nm_age == 0) {                        /* a new torque: from here on, should the next one be long in coming */
        memset(&h->gap, 0, sizeof(h->gap));
        h->gap.on = h->v > 5 && h->v_age < 6 && h->b_age < 30;
        h->gap.t = h->b_age; h->gap.v = h->gap.seen = h->gap.low = h->v; h->gap.ah = h->ah; h->gap.open_v = h->open_v;
        h->x[A] = h->x[H];
        for (int i = 0; i < N; i++) h->p[A][i] = h->p[i][A] = h->p[H][i];
        h->p[A][A] = h->p[H][H];
    }
}

void hana_hill_step(hana_hill_t *h, const float a[3], const float w[3]) {
    if (!h->on) return;
    float v = h->x[V], dv = v - h->last_v, jump = h->nm - h->last_nm;
    float pull = a && w ? feel(h, a, w, dv) : NAN;
    h->last_v = v;
    h->last_nm = h->nm;
    bool felt = !isnan(pull), motor = h->nm_age < 6, brakes = h->brake_age < 9 && h->brake > 60, stands = h->v == 0 && h->v_age < 12;
    float push = (h->nm * MOTOR * (h->nm > 0 ? 0.965f : 1 / 0.965f) - AIR * v * fabsf(v) - (fabsf(v) > 0.3f ? TYRES * MASS * G : 0)) / (MASS * TURNING);
    bridge(h, motor);
    if (stands) {                                          /* nothing moves, whatever the sensor says */
        h->x[V] = 0; h->p[V][V] = 0.01f;
        for (int i = 0; i < N; i++) if (i != V) h->p[V][i] = h->p[i][V] = 0;
    } else {
        /* one second on */
        const float k = 1 / TURNING;
        float f[N][N] = {{0}}, t[N][N], go = v;
        for (int i = 0; i < N; i++) f[i][i] = 1;
        if (felt) { h->x[V] += pull - h->x[B] - G * h->x[S]; f[V][S] = -G; f[V][B] = -1; }
        else if (motor && !brakes) { h->x[V] += push - G * k * (h->x[S] + h->x[C]); f[V][S] = f[V][C] = -G * k; }
        else for (int i = 0; i < N; i++) if (i != V) h->p[V][i] = h->p[i][V] = 0;      /* nobody knows how hard the brakes work: slowing down must not look like a climb */
        go = (go + h->x[V]) / 2;
        h->x[H] += h->x[S] * go;
        f[H][S] = go;
        for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) { t[i][j] = 0; for (int m = 0; m < N; m++) t[i][j] += f[i][m] * h->p[m][j]; }
        for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) { float s = 0; for (int m = 0; m < N; m++) s += t[i][m] * f[j][m]; h->p[i][j] = s; }
        float unsure = felt ? 0.08f : !motor || brakes ? 1.5f : 0.12f + 0.5f * fabsf(jump) * MOTOR / MASS;
        h->p[V][V] += unsure * unsure;
        h->p[S][S] += 1.0e-6f * fabsf(go) + 1e-9f;
        float back = expf(-fabsf(go) / TYRES_FAR);         /* the tyre term wanders, but not away */
        h->x[C] *= back;
        for (int i = 0; i < N; i++) { h->p[C][i] *= back; h->p[i][C] *= back; }
        h->p[C][C] += TYRES_SD * TYRES_SD * 2 * fabsf(go) / TYRES_FAR;
        h->p[B][B] += 4e-6f;
        if (felt && motor && !brakes && fabsf(v) > 3) {    /* both witnesses at once: the sensor's offset */
            float r = 0.15f + 0.4f * fabsf(jump) * MOTOR / MASS;
            learn(h, (const float[N]){0, G * (1 - k), 1, 0, -G * k}, pull - push, r * r);
        }
    }
    if (h->v_new) {
        float r = 0.06f + 0.4f * fabsf(dv) * (h->v_age + 0.5f);
        if (!learn(h, (const float[N]){1}, h->v, r * r)) {     /* the car knows its speed: what was worked out is wrong. Refused, it would be refused for minutes */
            h->x[V] = h->v; h->p[V][V] = r * r;
            for (int i = 0; i < N; i++) if (i != V) h->p[V][i] = h->p[i][V] = 0;
        }
        h->v_new = false;
    } else if (h->v_age > 9 && (int)h->v_age % 10 == 0) learn(h, (const float[N]){1}, h->v, 25);       /* nobody reads it: it won't be so very different (5 m/s) */
    hold(h);
    h->v_age++; h->nm_age++; h->brake_age++; h->b_age++;
}
void hana_hill_level(hana_hill_t *h, float metres, float error) {
    if (!h->on || !(metres > -500 && metres < 9000)) return;
    if (!isnan(h->base)) { learn(h, (const float[N]){[H] = 1}, metres - h->base, error * error); hold(h); return; }
    float b = metres - h->x[H];
    int i = h->firsts++;
    for (; i > 0 && h->first[i - 1] > b; i--) h->first[i] = h->first[i - 1];
    h->first[i] = b;
    if (h->firsts == HANA_HILL_FIRST) h->base = h->first[HANA_HILL_FIRST / 2];
}
float hana_hill_slope(const hana_hill_t *h) { return h->x[S]; }
float hana_hill_height(const hana_hill_t *h, float *error) { if (error) *error = sqrtf(h->p[H][H] > 0 ? h->p[H][H] : 0); return h->x[H]; }
