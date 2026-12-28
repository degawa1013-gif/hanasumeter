/* SPDX-License-Identifier: MIT
 * hana_hill.c with the rows of a raw record on stdin ("12.3,797,22121A,0190"), as hana_collect.c feeds it. Prints second, slope %, height, error, speed (m/s)
 * With a number as argument: so many random drives, in which one reading in fifty is one that no car can give. Prints the highest height */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hana_hill.h"

/* a filter whose doubts have become negative, or that is surer of a sum than of its parts, learns nonsense from the next reading */
static void sound(const hana_hill_t *h) {
    for (int i = 0; i < HANA_HILL_N; i++) for (int j = 0; j < HANA_HILL_N; j++) {
        float c = h->p[i][j], ii = h->p[i][i], jj = h->p[j][j];
        if (!(ii >= -1e-6f) || !(c * c <= ii * jj * 1.01f + 1e-3f)) { fprintf(stderr, "unsound: p[%d][%d] = %g beside %g and %g\n", i, j, c, ii, jj); exit(3); }
    }
}

static float any(double a, double b) { return (float)(a + (b - a) * (rand() / (double)RAND_MAX)); }
static float odd(double most, float x) { return any(0, 1) < 0.02 ? any(-most, most) : x; }
static int wild(int drives) {
    float highest = 0;
    for (int k = 0; k < drives; k++) {
        static hana_hill_t h;
        memset(&h, 0, sizeof(h));
        srand((unsigned)k + 1);
        hana_hill_start(&h);
        float v = 0, ah = 80, tilt = any(-1.5, 1.5);
        for (int s = 0, silent = 0; s < 4000; s++) {
            if (any(0, 1) < 0.01) silent = (int)any(1, 400);
            v = fminf(fmaxf(v + any(-3, 3), 0), 45);
            ah -= v * 0.0005f;
            if (silent) silent--;
            else {
                if (any(0, 1) < 0.9) hana_hill_speed(&h, odd(6553, v * 3.6f));
                if (any(0, 1) < 0.5) hana_hill_torque(&h, odd(1e6, any(-200, 320)));
                if (any(0, 1) < 0.3) hana_hill_brake(&h, odd(1e9, any(0, 1) < 0.8 ? 0 : any(0, 10000)));
                if (any(0, 1) < 0.3) hana_hill_battery(&h, odd(6553, ah), odd(1e5, 350), odd(3e4, any(-120, 300)));
                if (any(0, 1) < 0.1) hana_hill_load(&h, odd(1e7, any(0, 9000)));
                if (any(0, 1) < 0.1) hana_hill_level(&h, odd(1e5, 130), 15);
            }
            const float a[3] = {any(-0.2, 0.2), sinf(tilt) + any(-0.3, 0.3), cosf(tilt) + any(-0.3, 0.3)}, w[3] = {any(-30, 30), any(-30, 30), any(-30, 30)};
            hana_hill_step(&h, a, w);
            sound(&h);
            highest = fmaxf(highest, fabsf(hana_hill_height(&h, NULL)));
        }
    }
    printf("%.0f\n", highest);
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1) return wild(atoi(argv[1]));
    static hana_hill_t h;
    hana_hill_start(&h);
    char l[200], who[8], req[8], x[64];
    float t;
    bool motion = false;
    int second = 0, still = 0;
    while (fgets(l, sizeof(l), stdin)) {
        if (sscanf(l, "%f,%7[^,],%7[^,],%63[0-9a-fA-F]", &t, who, req, x) != 4) continue;
        unsigned b[8] = {0};
        for (int i = 0; i < 8 && strlen(x) >= (size_t)(i * 4 + 4); i++) sscanf(x + i * 4, "%4x", &b[i]);
#define S16(i) ((float)(short)b[i])
        while (!motion && (int)t > second && strcmp(req, "motion")) { hana_hill_step(&h, NULL, NULL); sound(&h); second++; float e, m = hana_hill_height(&h, &e); printf("%d %.2f %.2f %.2f %.2f\n", second, hana_hill_slope(&h) * 100, m, e, h.x[0]); }
        if (!strcmp(who, "GADGET") && !strcmp(req, "motion")) {
            motion = true;
            float a[3], w[3], e;
            for (int i = 0; i < 3; i++) { a[i] = S16(i) / 8192; w[i] = S16(i + 3) / 64; }
            still = S16(6) / 8192 < 0.010f ? still + 1 : 0;
            if (still >= 3 && h.v_age > 3) hana_hill_speed(&h, 0);
            hana_hill_step(&h, a, w);
            sound(&h);
            float m = hana_hill_height(&h, &e);
            printf("%.0f %.2f %.2f %.2f %.2f\n", t, hana_hill_slope(&h) * 100, m, e, h.x[0]);
        } else if (!strcmp(who, "GADGET") && !strcmp(req, "gps")) {
            static float level = -99;
            if (t - level > 10) { level = t; hana_hill_level(&h, (float)b[4] / 10 - 1000, 15); }
        } else if (!strcmp(req, "22121A")) hana_hill_speed(&h, (float)b[0] / 10);
        else if (!strcmp(req, "221255") && b[0] != 0x3fff) hana_hill_speed(&h, S16(0) / 69.95f);
        else if (!strcmp(req, "221254")) hana_hill_torque(&h, S16(0) / 64);
        else if (!strcmp(req, "221119") && b[0] != 1023) hana_hill_brake(&h, (float)b[0] * 10);
        else if (!strcmp(req, "2101")) {
            unsigned soc = 0, full = 0, volts = 0, amps = 0;
            if (strlen(l) > 80 && sscanf(strrchr(l, ',') + 1 + 60, "%8x%8x", &soc, &full) == 2 && full && sscanf(strrchr(l, ',') + 1 + 12, "%8x", &amps) == 1 && sscanf(strrchr(l, ',') + 1 + 36, "%4x", &volts) == 1)
                hana_hill_battery(&h, (float)(soc / 1e6 * full / 1e4), (float)volts / 100, -(float)(int)amps / 1000);
        }
    }
    return 0;
}
