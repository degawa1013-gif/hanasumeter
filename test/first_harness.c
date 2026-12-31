/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include "hana_first.h"
int main(void) {
    hana_snap_t s = {0};
    #define stage() hana_first_stage(&s, 100000, false, false, true, false)
    assert(stage() == HANA_FIRST_SEARCH);
    assert(hana_first_stage(&s, 100000, true, false, true, false) == HANA_FIRST_CONNECT);
    s.link = HANA_LINK_WAIT;
    assert(stage() == HANA_FIRST_CHECK);
    s.link = HANA_LINK_CAR_OFF;
    assert(stage() == HANA_FIRST_CAR_OFF);
    s.link = HANA_LINK_UNSUPPORTED;
    assert(stage() == HANA_FIRST_UNSUPPORTED);
    s.link = HANA_LINK_READING;
    s.state = HANA_STOPPED;
    assert(stage() == HANA_FIRST_OFF);
    s.read_ms = 99900;
    assert(stage() == HANA_FIRST_OFF);
    s.v.has = HANA_HAS_SPEED | HANA_HAS_SHIFT;
    s.v.shift = 'P';
    assert(stage() == HANA_FIRST_READY);
    assert(hana_first_stage(&s, 100000, false, true, true, false) == HANA_FIRST_OFF);
    /* A stopped Leaf is polled every ten seconds. Allow normal scheduling jitter. */
    assert(hana_first_stage(&s, 110000, false, false, true, false) == HANA_FIRST_READY);
    assert(hana_first_stage(&s, 120000, false, false, true, false) == HANA_FIRST_OFF);
    s.v.shift = 'D';
    assert(stage() == HANA_FIRST_OFF);
    s.v.shift = 'P';
    s.v.speed_kmh = 1;
    assert(stage() == HANA_FIRST_OFF);
    s.v.speed_kmh = 0;
    s.state = HANA_CHARGING;
    assert(stage() == HANA_FIRST_READY);
    s.v.has = HANA_HAS_SPEED;
    assert(hana_first_stage(&s, 100000, false, false, false, false) == HANA_FIRST_OFF);
    assert(hana_first_stage(&s, 100000, false, false, false, true) == HANA_FIRST_READY);
    s.state = HANA_DRIVE;
    s.trip[0] = '1';
    s.link = HANA_LINK_SEARCH;
    assert(stage() == HANA_FIRST_OFF);
}
