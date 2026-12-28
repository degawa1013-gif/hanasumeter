/* SPDX-License-Identifier: MIT
 * The slope and the height climbed, worked out while driving, without GPS or a barometer (the exact version for afterwards is `hanadata.py route`).
 * Two witnesses: what the motor pushes against how the car speeds up, and what the gadget's own motion sensor feels along the car against how the car speeds up.
 * A Kalman filter once a second. No hardware in here: test/test_hill.py runs it on a PC. */
#pragma once

#include <stdbool.h>

enum { HANA_HILL_FIRST = 31 };          /* one height every ten seconds: five minutes */
enum { HANA_HILL_N = 6 };               /* speed (m/s), slope, offset of the motion sensor (m/s2), height (m), what the tyres need more than expected, the height at the last torque before a pause (m) */
typedef struct {
    float x[HANA_HILL_N], p[HANA_HILL_N][HANA_HILL_N];
    bool on;                            /* a drive is going on */
    float v, nm, brake;                 /* the newest readings: m/s, Nm, N */
    float v_age, nm_age, brake_age;     /* seconds since each */
    bool v_new;
    float last_v, last_nm;
    float base;                         /* metres above the sea where the drive began, once a satellite receiver has said so. NAN: not known */
    float first[HANA_HILL_FIRST];       /* what it said at first, in order of size: the middle one becomes base. A receiver that has just woken up can be 50 m off for a minute */
    int firsts;
    /* how the gadget sits in the car */
    float up[3], size, slow[3], ahead[3], q, drift;     /* drift: what the turn sensor shows around "up" while standing still (degrees a second) */
    int still, seen, away;
    /* the battery's charge counter runs on while nobody reads the car: it tells afterwards what the motor did */
    float ah, open_v, load, b_age;      /* newest answer: Ah left, volts without current, lamps and climate (W), seconds since */
    struct {                            /* since the last torque */
        bool on;
        float n, t;                     /* seconds, and seconds since the battery's answer before it */
        float v, ah, open_v;            /* as they were then */
        float seen, at, low;            /* the newest speed and its second, and the lowest one */
        float d, air, still, doubt;     /* metres, work against the air (J), seconds standing, how wrong the way may be (as metres of height, squared) */
    } gap;
} hana_hill_t;

void hana_hill_start(hana_hill_t *h);               /* a new drive: height 0. What is known about the gadget's place stays */
void hana_hill_speed(hana_hill_t *h, float kmh);    /* readings, whenever they come. Reversing is negative */
void hana_hill_torque(hana_hill_t *h, float nm);
void hana_hill_brake(hana_hill_t *h, float newton);
void hana_hill_battery(hana_hill_t *h, float ah, float volts, float amps);      /* every answer of the battery: what is left in it (to 0.001 Ah or so), amps + = using */
void hana_hill_load(hana_hill_t *h, float watts);                               /* lamps, computers, climate */
/* a height above the sea from somewhere else, give or take error (m): pulls the height climbed back when it has drifted */
void hana_hill_level(hana_hill_t *h, float metres, float error);
/* once a second for as long as the drive goes on, whether the car is read or not. When it isn't called (parked), gap.on = false. a (g) and w (degrees a second): means of that second, NULL without a motion sensor */
void hana_hill_step(hana_hill_t *h, const float a[3], const float w[3]);
float hana_hill_slope(const hana_hill_t *h);        /* 0.05 = 5 % up */
float hana_hill_height(const hana_hill_t *h, float *error);
