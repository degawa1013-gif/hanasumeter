/* SPDX-License-Identifier: MIT
 * Understands a satellite receiver (GPS, GLONASS, Galileo, BeiDou, QZSS): NMEA 0183, the sentences RMC and GGA from any talker.
 * No hardware in here: test/test_gps.py runs it on a PC. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool fix;               /* the receiver knows where it is */
    int64_t utc;            /* seconds since 1970. 0: not known */
    double lat, lon;        /* degrees, + north and east */
    float height;           /* metres above the sea. NAN: not known */
    float kmh, heading;     /* heading: degrees clockwise from north. NAN: not known (many receivers leave it out while standing) */
    float hdop;             /* how well the satellites are spread: 1 good, over 3 poor. NAN: not known */
    int satellites;         /* used for this position */
} hana_fix_t;

typedef struct {
    char line[100];
    int n;                  /* -1: waiting for the next $ */
    uint32_t bytes, good, bad;      /* received; sentences with the right and with a wrong checksum */
    int time, have;         /* the moment being put together (ms of the day, -1: none) and what came for it: 1 RMC, 2 GGA, 4 handed out */
    hana_fix_t now, last;
} hana_nmea_t;

void hana_nmea_start(hana_nmea_t *g);
/* One byte. true: g->last is new (a position, or that there is none) */
bool hana_nmea_byte(hana_nmea_t *g, char c);
