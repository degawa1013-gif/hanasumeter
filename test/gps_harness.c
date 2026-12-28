/* Reads NMEA from stdin, prints every position handed out. Built by test_gps.py */
#include <stdio.h>
#include "hana_nmea.h"
int main(void) {
    hana_nmea_t g;
    hana_nmea_start(&g);
    for (int c; (c = getchar()) != EOF;) if (hana_nmea_byte(&g, (char)c)) {
        hana_fix_t *f = &g.last;
        printf("%d %lld %.7f %.7f %.1f %.2f %.1f %.1f %d\n", f->fix, (long long)f->utc, f->lat, f->lon, f->height, f->kmh, f->heading, f->hdop, f->satellites);
    }
    printf("end %u %u %u\n", g.bytes, g.good, g.bad);
    return 0;
}
