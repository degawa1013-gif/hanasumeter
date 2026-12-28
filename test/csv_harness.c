#include <stdio.h>
#include <stdlib.h>
#include "hana_csv.h"
int main(void) {
    setenv("TZ", "JST-9", 1); tzset();
    char b[400];
    hana_values_t v = {.has = HANA_HAS_SOC | HANA_HAS_POWER | HANA_HAS_SPEED | HANA_HAS_SHIFT | HANA_HAS_TEMP1 | HANA_HAS_SOH,
        .soc = 78.251, .power_kw = 12.345, .pack_v = 380.12, .current_a = 32.47, .speed_kmh = 41.5, .shift = 'D', .temp_c = {21.04}, .soh = 88.02, .ahr = 101.6};
    v.lat = 35.681236; v.lon = 139.767125; v.height_m = 128.4; v.has |= HANA_HAS_PLACE;
    printf("%s", HANA_CSV_HEADER);
    hana_csv_row(b, sizeof b, 1797894903, "T", 4, &v, 0xffffffff, "峠"); printf("%s", b);
    hana_csv_row(b, sizeof b, 0, "T", 8, &v, HANA_HAS_SOC | HANA_HAS_POWER, NULL); printf("%s", b);
    v.shift = 'P'; v.speed_kmh = 0; v.power_kw = -3.1;
    hana_csv_row(b, sizeof b, 1797894903, "T", 9, &v, HANA_HAS_SOC, ""); printf("%s", b);
    printf("%d\n", hana_csv_row(b, 20, 1797894903, "T", 9, &v, 0xffffffff, NULL));
    hana_note_clean(b, 12, "a,\"b\n峠の道"); printf("%s|\n", b);
    hana_last_t l = {.soc = 50, .odo_km = 100, .qc_count = 60, .ac_count = 421};
    v.has |= HANA_HAS_QC | HANA_HAS_AC; v.qc_count = 60; v.ac_count = 422; double k; const char *kind;
    if (hana_charge_between(&l, &v, 355.2, &k, &kind)) printf("%.1f %s\n", k, kind);
    l.soc = 78; printf("%d\n", hana_charge_between(&l, &v, 355.2, &k, &kind));
}
