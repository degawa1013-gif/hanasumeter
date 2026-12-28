/* SPDX-License-Identifier: MIT
 * 記録の書式。ハードに依存しない。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "hana_decode.h"

#define HANA_CSV_HEADER                                                                                     \
    "time,trip,t_s,state,soc_pct,power_kw,pack_v,current_a,speed_kmh,gear,bat_t1_c,bat_t2_c,bat_t4_c,"      \
    "v12,a12,cell_min_mv,cell_max_mv,soh_pct,ahr,odo_km,range_km,soc_dash_pct,plug,charge_mode,obc_kw,lat,lon,"      \
    "motor_rpm,motor_nm,aux_kw,ac_kw,heater_kw,outside_c,note,height_m,coolant_c,oil_c,fuel_pct\n"

/* 車の様子。 */
typedef enum { HANA_DRIVE, HANA_STOPPED, HANA_CHARGING } hana_state_t;
const char *hana_state_name(hana_state_t s);
/* P で、車が充電中と答えるか、電池へ 0.8 kW より多く入っていれば充電中。A car whose gear nobody can read: v->standing takes the place of P */
hana_state_t hana_state_of(const hana_values_t *v);

bool hana_time_valid(time_t t);
/* 2026-12-22T08:15:03+09:00。時計が合っていなければ空。 */
void hana_time_iso(char *out, size_t cap, time_t t);

/* 今回読んだ値（fresh の印）だけを書いた 1 行。長さを返す。 */
int hana_csv_row(char *out, size_t cap, time_t t, const char *trip, uint32_t t_s, const hana_values_t *v, uint32_t fresh, const char *note);
/* CSV に入れてよい字だけにする（, " 改行 → 空白）。UTF-8 の途中では切らない。 */
void hana_note_clean(char *out, size_t cap, const char *in);

/* 前に降りたときと今の値から、その間の充電を見つける。kWh は電池に入った量の概算。full_volts: the battery's nominal voltage */
typedef struct {
    int64_t at;      /* 時刻。0: 分からない */
    double soc;
    int odo_km;
    int qc_count, ac_count;
} hana_last_t;
bool hana_charge_between(const hana_last_t *last, const hana_values_t *now, double full_volts, double *kwh, const char **kind);
