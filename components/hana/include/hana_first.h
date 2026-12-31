/* SPDX-License-Identifier: MIT
 * Pure display policy. No delay, BLE calls, changes to the reader or vehicle requests. */
#pragma once
#include "hana.h"

static inline hana_first_t hana_first_stage(const hana_snap_t *s, int64_t now, bool connecting,
                                           bool chose, bool proven, bool parked_by_hand) {
    if (s->trip[0] && s->state == HANA_DRIVE) return HANA_FIRST_OFF;
    switch (s->link) {
    case HANA_LINK_SEARCH: return connecting ? HANA_FIRST_CONNECT : HANA_FIRST_SEARCH;
    case HANA_LINK_WAIT: return HANA_FIRST_CHECK;
    case HANA_LINK_CAR_OFF: return HANA_FIRST_CAR_OFF;
    case HANA_LINK_UNSUPPORTED: return HANA_FIRST_UNSUPPORTED;
    case HANA_LINK_READING:
        if (chose || s->state == HANA_DRIVE || !s->read_ms || now < s->read_ms || now - s->read_ms > 20000) return HANA_FIRST_OFF;
        if ((s->v.has & HANA_HAS_SPEED) && s->v.speed_kmh != 0) return HANA_FIRST_OFF;
        if ((s->v.has & HANA_HAS_SHIFT) && s->v.shift != 'P') return HANA_FIRST_OFF;
        if (proven) {
            unsigned required = HANA_HAS_SPEED | HANA_HAS_SHIFT;
            if ((s->v.has & required) != required) return HANA_FIRST_OFF;
        } else if (!parked_by_hand) return HANA_FIRST_OFF;
        return HANA_FIRST_READY;
    }
    return HANA_FIRST_OFF;
}
