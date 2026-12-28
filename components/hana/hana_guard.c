/* SPDX-License-Identifier: MIT
 * What programs (hw.i2c) and the extra writes at start-up (boot in hana.hardware) may send to the gadget's own parts. No hardware in here (test/test_guard.py).
 * A wrong value in the power chip destroys the gadget or keeps it from starting. What may be written there stands in a list, everything else is refused. */
#include "hana_hw.h"

#include <stdio.h>

typedef struct { uint8_t reg, min, max, bits; } allow_t;   /* bits: いまの値から変えてよいビット。0xff なら値ごと（min〜max） */

/* Core2 v1.1: BLDO1 = 画面の明かり、DLDO1 = 振動。どちらも 3.3 V（28）まで */
static const allow_t CORE2_2101[] = {{0x96, 0, 28, 0xff}, {0x99, 0, 28, 0xff}, {0x90, 0, 0xff, 0x90}, {0x69, 0, 0xff, 0xff}, {0x30, 0, 0xff, 0xff}, {0x68, 0, 0xff, 0x01}, {0}};
/* CoreS3: DLDO1 = 画面の明かり */
static const allow_t CORES3_2101[] = {{0x99, 0, 28, 0xff}, {0x90, 0, 0xff, 0x80}, {0x69, 0, 0xff, 0xff}, {0x30, 0, 0xff, 0xff}, {0x68, 0, 0xff, 0x01}, {0}};
/* Core2 v1.0・v1.3・for AWS・Tough: DCDC3 = 画面の明かり（2.4〜3.3 V）、LDO3 = 振動、GPIO1 = 緑の光、GPIO2 = アンプ */
static const allow_t AXP192[] = {{0x27, 68, 104, 0xff}, {0x28, 0, 0xff, 0x0f}, {0x12, 0, 0xff, 0x0a}, {0x94, 0, 0xff, 0x06}, {0x82, 0, 0xff, 0xff}, {0x83, 0, 0xff, 0xff}, {0}};

const char *hana_i2c_refuse(hana_pmu_t pmu, bool s3, int bus, uint8_t address, const uint8_t *tx, size_t n, uint8_t (*now)(uint8_t reg)) {
    static char why[200];
    if (bus != HANA_BUS_INSIDE || n < 2) return NULL;         /* what is plugged in is free. One byte only says where to read */
    if (address == 0x34) {
        const allow_t *a = pmu == HANA_PMU_AXP192 ? AXP192 : pmu == HANA_PMU_AXP2101 ? s3 ? CORES3_2101 : CORE2_2101 : NULL;
        for (; a && a->reg; a++) {
            if (a->reg != tx[0] || n != 2) continue;
            if (a->bits == 0xff) {
                if (tx[1] >= a->min && tx[1] <= a->max) return NULL;
                snprintf(why, sizeof(why), "register 0x%02x of the power chip may only be %d to %d", tx[0], a->min, a->max);
                return why;
            }
            uint8_t changed = (uint8_t)(tx[1] ^ now(tx[0]));
            if (!(changed & ~a->bits)) return NULL;
            snprintf(why, sizeof(why), "in register 0x%02x of the power chip only the bits 0x%02x may change (you would change 0x%02x): the others feed the gadget itself", tx[0], a->bits, changed);
            return why;
        }
        return "that register of the power chip can damage the gadget or stop it from starting: only the screen light, the vibration motor, the lamp and the measuring registers may be written";
    }
    if (address == 0x68 || address == 0x69 || address == 0x38 || address == 0x2E) return "the motion sensor and the touch chip can only be read: by them the gadget knows that the car stands and that a finger is on the glass. device.accel and device.motion() give the motion; hana.hardware corrects axes and touch";
    if (address == 0x51) return "the clock is kept by the gadget itself: read it with Date";
    if (s3 && address == 0x58) return "this chip switches the power of the gadget's parts: it can only be read";
    if (s3 && address == 0x36) return "wrong values here can burn the speaker: use hana.hardware's speaker setting";
    return NULL;
}
