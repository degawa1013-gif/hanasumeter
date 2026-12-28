/* SPDX-License-Identifier: MIT
 * What the recorder itself needs from a car (charge, power, speed, gear ...), and the only place where a request to a car is put together.
 * Which number holds which value stands in the car file (hana_pack.h). No hardware in here: test/test_elm.py runs it on a PC. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define HANA_FAR EXT_RAM_BSS_ATTR       /* a table or a text that may be slow: into the external RAM. The internal one is nearly used up while somebody talks */
#else
#define HANA_FAR
#endif

typedef struct {
    const char *tx;   /* the computer's address: 79B, or 18DA10F1 (29 bits) */
    const char *rx;   /* the address it answers from: 7BB, 18DAF110 */
    const char *req;  /* 01xx, 21xx or 22xxxx */
} hana_req_t;

/* The gate. Text from a car file, from Muse or from a program never goes to the adapter: it is read into numbers here, and only these numbers are written out again (hana_elm.c).
 * false: this is not a question the gadget may ask: another service, a malformed address, all computers at once (7DF), a chassis number ... */
/* the fixed ways to read trouble codes. Only hana_elm_codes() asks them */
#define HANA_CODES 0x1902FF                       /* what most computers of newer cars know */
#define HANA_CODES_LAW 0x03                       /* what the law asks of every engine, at the official addresses alone: the confirmed ones */
#define HANA_CODES_SOON 0x07                      /* ... and those that were seen but aren't confirmed yet */
typedef struct { uint32_t tx, rx, number; uint8_t digits; bool wide; } hana_wire_t;      /* number: 0x2101 with 4 digits, 0x22121A with 6. wide: 29-bit addresses */
bool hana_wire(const hana_req_t *q, hana_wire_t *w);
bool hana_address(const char *tx, const char *rx, hana_wire_t *w);                         /* only the two addresses */
/* why nobody may ever ask for this number, whoever the file says the computer is. NULL: open. tx 0: any computer */
const char *hana_closed(uint32_t tx, uint32_t number, int digits);
/* the data of a line "7BB 10 35 ..." or "18 DA F1 10 03 41 ...", if it came from rx; otherwise NULL */
const char *hana_frame(const char *line, size_t n, const char *rx);

typedef enum {
    HANA_GROUP_FAST, HANA_GROUP_SLOW, HANA_GROUP_ONCE, HANA_GROUP_CHARGE,
    /* 頼まれたときに細かく読む組（hana.record） */
    HANA_GROUP_TEMPS, HANA_GROUP_CELLS, HANA_GROUP_BATT12, HANA_GROUP_RANGE, HANA_GROUP_CLIMATE, HANA_GROUP_ENGINE, HANA_GROUP_MOTOR,
} hana_group_t;

/* the requests of a group for the car in use: worked out from the roles in its file, in an order that changes the address as rarely as possible */
const hana_req_t *hana_group(hana_group_t group, size_t *count);
/* a request that only reads: 01xx, 21xx, 22xxxx, in capitals and of exactly that length */
bool hana_req_read_only(const char *req);

/* 値ごとの「分かっている」印。 */
enum {
    HANA_HAS_SOC = 1 << 0,
    HANA_HAS_POWER = 1 << 1,   /* power_kw・pack_v・current_a */
    HANA_HAS_SOH = 1 << 2,
    HANA_HAS_TEMP1 = 1 << 3,
    HANA_HAS_TEMP2 = 1 << 4,
    HANA_HAS_TEMP3 = 1 << 5,
    HANA_HAS_TEMP4 = 1 << 6,
    HANA_HAS_CELLS = 1 << 7,
    HANA_HAS_SHIFT = 1 << 8,
    HANA_HAS_SPEED = 1 << 9,
    HANA_HAS_V12 = 1 << 10,
    HANA_HAS_A12 = 1 << 11,
    HANA_HAS_QC = 1 << 12,
    HANA_HAS_AC = 1 << 13,
    HANA_HAS_ODO = 1 << 14,
    HANA_HAS_RANGE = 1 << 15,
    HANA_HAS_PLUG = 1 << 16,
    HANA_HAS_CHARGE_MODE = 1 << 17,
    HANA_HAS_OBC = 1 << 18,
    HANA_HAS_DASH = 1 << 19,
    HANA_HAS_RPM = 1 << 20,
    HANA_HAS_TORQUE = 1 << 21,
    HANA_HAS_AUX = 1 << 22,
    HANA_HAS_AC_KW = 1 << 23,
    HANA_HAS_HEATER = 1 << 24,
    HANA_HAS_OUTSIDE = 1 << 25,
    HANA_HAS_PLACE = 1 << 26,  /* 車ではなく、差し込み口の GPS から */
    HANA_HAS_VOLTS = 1 << 27, HANA_HAS_AMPS = 1 << 28,      /* one of the two alone. Both together: HANA_HAS_POWER */
    HANA_HAS_COOLANT = 1 << 29, HANA_HAS_FUEL = 1 << 30,
};
#define HANA_HAS_OIL (1u << 31)            /* the last bit */

typedef struct {
    uint32_t has;
    double soc, hx, ahr, soh;
    double pack_v, current_a, power_kw;   /* プラス = 電池から使っている、マイナス = 回生・充電 */
    double temp_c[4];
    int cell_min_mv, cell_max_mv;
    uint16_t cell_mv[96];                 /* 1 組ずつの電圧（HANA_HAS_CELLS） */
    char shift;                           /* P R N D B、知らない値は ? */
    double speed_kmh;
    double v12, a12;
    int qc_count, ac_count;
    int odo_km, range_km;
    /* 換算は公開資料の値（OBDb・LeafSpy の解析）。 */
    int motor_rpm;
    double motor_nm;               /* マイナス = 回生 */
    double aux_kw, ac_kw, heater_kw;
    double outside_c;
    double coolant_c, oil_c, fuel_pct;     /* an engine's */
    int plug;          /* 0 未接続・1 半接続・2 接続 */
    int charge_mode;   /* 0 非充電・1 100V・2 200V・3 急速。200V の 2 だけ実車で確認 */
    int soc_dash;      /* メーターの表示（%）。電池の値（soc）より低い */
    double obc_kw;     /* 車載充電器の出力 */
    double lat, lon, height_m;     /* 位置と標高（m。分からなければ NAN） */
    bool standing;     /* a car whose gear can't be read: it has stood for two minutes, or the driver says it is parked (hana_main.c) */
    bool own_charge;   /* a car without a plug: power into its battery comes from its own engine and is no charge */
} hana_values_t;

/* ATH1 ATS1 で表示した行（改行区切り）から ISO-TP の中身を組み立て、肯定応答の頭を外す。
 * 長さを返す。枠の欠け・順番違い・要求違いは -1。 */
int hana_payload(const char *req, const char *rx, const char *lines, uint8_t *out, size_t cap);
/* ... or this: it holds a chassis number, known by its form. Nothing of it is in out. A maker may keep it in any number of its own lists, so closing the known numbers isn't enough */
#define HANA_PRIVATE (-2)
uint32_t hana_can(void);          /* the HANA_HAS_* bits the car in use can give at all */
/* 1 つの要求の中身を値に足す。 */
void hana_decode(hana_values_t *v, const hana_req_t *q, const uint8_t *d, size_t len);
