/* What may be written to the gadget's own parts: every register with every value of the power chip, and the other parts */
#include <stdio.h>
#include <string.h>
#include "hana_hw.h"
static uint8_t s_now;
static uint8_t now(uint8_t reg) { (void)reg; return s_now; }
static int bad;
static void ok(int fine, const char *what, int a, int b, int c) { if (!fine) { bad++; printf("NG %s %02x %02x %02x\n", what, a, b, c); } }
int main(void) {
    const struct { hana_pmu_t pmu; bool s3; const char *name; } C[] = {{HANA_PMU_AXP2101, false, "core2-v1.1"}, {HANA_PMU_AXP192, false, "core2-v1.0"}, {HANA_PMU_AXP2101, true, "cores3"}, {HANA_PMU_NONE, false, "unknown"}};
    for (int k = 0; k < 4; k++) {
        int open = 0;
        for (int reg = 0; reg < 256; reg++) for (int was = 0; was < 256; was += k == 3 ? 85 : 1) {
            s_now = (uint8_t)was;
            for (int v = 0; v < 256; v++) {
                const uint8_t tx[2] = {(uint8_t)reg, (uint8_t)v};
                bool free = !hana_i2c_refuse(C[k].pmu, C[k].s3, HANA_BUS_INSIDE, 0x34, tx, 2, now);
                int changed = v ^ was;
                open += free;
                if (!free) continue;
                /* 許したものが、本体を養う所に触っていないこと */
                if (k == 3) ok(0, "unknown chip written", reg, v, was);
                if (C[k].pmu == HANA_PMU_AXP2101) {
                    ok(reg != 0x80 && !(reg >= 0x82 && reg <= 0x86), "DCDC (chip, memory)", reg, v, was);        /* DCDC1〜5: 本体の電圧 */
                    ok(!(reg >= 0x61 && reg <= 0x64), "charging", reg, v, was);                                    /* 充電の電流と電圧 */
                    ok(reg != 0x90 || !(changed & (C[k].s3 ? 0x7f : 0x6f)), "LDO switch", reg, v, was);             /* 画面の電源など */
                    ok(!(reg >= 0x92 && reg <= 0x95) && reg != 0x97 && reg != 0x9a, "LDO voltage", reg, v, was);
                    ok((reg != 0x96 && reg != 0x99) || v <= 28, "over 3.3 V", reg, v, was);
                    ok(reg != 0x10 && reg != 0x12 && reg != 0x22 && reg != 0x24 && reg != 0x25 && reg != 0x26 && reg != 0x27, "power off", reg, v, was);
                } else if (C[k].pmu == HANA_PMU_AXP192) {
                    ok(reg != 0x26 && reg != 0x25 && reg != 0x23, "DCDC1/2", reg, v, was);                          /* DCDC1: 本体の 3.3 V */
                    ok(reg != 0x12 || !(changed & 0xf5), "power switch", reg, v, was);                              /* DCDC1・LDO2・EXTEN・DCDC2 */
                    ok(reg != 0x28 || !(changed & 0xf0), "LDO2 voltage", reg, v, was);                              /* 画面の電源 */
                    ok(reg != 0x27 || (v >= 68 && v <= 104), "backlight over 3.3 V", reg, v, was);
                    ok(reg != 0x32 && reg != 0x33 && reg != 0x34 && reg != 0x35 && reg != 0x30 && reg != 0x31, "power off, charging", reg, v, was);
                    ok(reg != 0x95 && reg != 0x96, "screen reset", reg, v, was);
                }
            }
        }
        printf("%s %s\n", C[k].name, k == 3 ? open ? "NG" : "closed" : open ? "ok" : "NG");
    }
    s_now = 0xbf;
    const uint8_t light[2] = {0x96, 24}, buzz[2] = {0x90, 0xbf ^ 0x80}, three[3] = {0x96, 24, 0}, reg[1] = {0x80}, any[2] = {0x10, 1};
    ok(!hana_i2c_refuse(HANA_PMU_AXP2101, false, HANA_BUS_INSIDE, 0x34, light, 2, now), "light", 0, 0, 0);
    ok(!hana_i2c_refuse(HANA_PMU_AXP2101, false, HANA_BUS_INSIDE, 0x34, buzz, 2, now), "vibration", 0, 0, 0);
    ok(!!hana_i2c_refuse(HANA_PMU_AXP2101, false, HANA_BUS_INSIDE, 0x34, three, 3, now), "several registers at once", 0, 0, 0);
    ok(!hana_i2c_refuse(HANA_PMU_AXP2101, false, HANA_BUS_INSIDE, 0x34, reg, 1, now), "reading", 0, 0, 0);
    ok(!hana_i2c_refuse(HANA_PMU_AXP2101, false, HANA_BUS_A, 0x34, any, 2, now), "the socket is free", 0, 0, 0);
    static const uint8_t OWN[] = {0x68, 0x69, 0x38, 0x2E};                       /* motion sensors and touch chips: what tells that the car stands and that a finger is on the glass */
    for (int i = 0; i < 4; i++) for (int s3 = 0; s3 < 2; s3++) for (int r = 0; r < 256; r++) for (int v = 0; v < 256; v++) {
        const uint8_t tx[3] = {(uint8_t)r, (uint8_t)v, 0};
        ok(hana_i2c_refuse(HANA_PMU_AXP2101, s3, HANA_BUS_INSIDE, OWN[i], tx, 2, now) && hana_i2c_refuse(HANA_PMU_AXP192, s3, HANA_BUS_INSIDE, OWN[i], tx, 3, now), "motion sensor or touch chip written", OWN[i], r, v);
        ok(!hana_i2c_refuse(HANA_PMU_AXP2101, s3, HANA_BUS_INSIDE, OWN[i], tx, 1, now) && !hana_i2c_refuse(HANA_PMU_AXP2101, s3, HANA_BUS_A, OWN[i], tx, 2, now), "reading them, or one on the socket", OWN[i], r, v);
    }
    ok(!!hana_i2c_refuse(HANA_PMU_AXP2101, false, HANA_BUS_INSIDE, 0x51, any, 2, now), "clock", 0, 0, 0);
    ok(!!hana_i2c_refuse(HANA_PMU_AXP2101, true, HANA_BUS_INSIDE, 0x58, any, 2, now) && !!hana_i2c_refuse(HANA_PMU_AXP2101, true, HANA_BUS_INSIDE, 0x36, any, 2, now), "CoreS3 switches and amplifier", 0, 0, 0);
    printf("bad %d\n", bad);
    return bad != 0;
}
