/* SPDX-License-Identifier: MIT
 * A car file: what is known about one model of car, as text (docs/CARFILE.md): its computers, the numbers they answer, what the numbers mean, and which of them are the speed, the charge ...
 * Two are built in: one for any car with the official numbers of OBD-II, with which every new gadget begins, and one with everything that is known about one model, the Nissan Leaf ZE1. More are loaded from Muse's workspace (hana_garage.h).
 * A file holds meanings only. What may be asked, and when, is decided in hana_raw.c and hana_decode.c, by address and number; a file can make that stricter, never looser.
 * No hardware in here: test/test_carfile.py. */
#pragma once

#include "hana_all.h"

typedef enum { ROLE_SOC, ROLE_HX, ROLE_AHR, ROLE_AMPS, ROLE_VOLTS, ROLE_GEAR, ROLE_SPEED, ROLE_TEMP1, ROLE_TEMP2, ROLE_TEMP3, ROLE_TEMP4, ROLE_CELLS, ROLE_V12, ROLE_A12, ROLE_ODO, ROLE_RANGE, ROLE_DASH,
               ROLE_SOH, ROLE_QC, ROLE_NC, ROLE_PLUG, ROLE_CHARGE_KIND, ROLE_CHARGE_KW, ROLE_AUX, ROLE_AC, ROLE_HEATER, ROLE_OUTSIDE, ROLE_TORQUE, ROLE_RPM, ROLE_ON, ROLE_BRAKE, ROLE_WHEEL_L, ROLE_WHEEL_R, ROLE_COOLANT, ROLE_OIL, ROLE_FUEL, ROLES } hana_role_t;
typedef struct { const hana_ecu_t *ecu; const char *req; uint32_t least_s; bool still, keep; } hana_known_t;
typedef struct { const char *tx, *rx, *name; } hana_codes_t;
typedef struct {
    const char *id, *words, *kind;                  /* kind: electric, plugin, hybrid, petrol, diesel or other */
    bool proven;                                    /* "a proven car": built in, and its numbers have been tried on a real one for days. So far that is the Nissan Leaf ZE1. Every other car proves itself first */
    bool standard;                                  /* the built-in file for any car */
    hana_ecu_t *ecu; hana_known_t *known; hana_sig_t *sig; hana_codes_t *codes;
    int ecus, knowns, sigs, code_count, named;      /* named: how many of the names come from the file. The rest are the gadget's own values */
    int kbit;                                       /* 500 or 250 */
    const hana_sig_t *role[ROLES];
    const char *gears;                              /* "1P2R3N4D7B" */
    double mass, air, tyres, motor, rpm_kmh, full_volts, ohms, idle, road, odo;      /* 0: not known */
    size_t bytes;                                   /* of memory */
} hana_pack_t;

#define HANA_PACK_BYTES (96 * 1024)                 /* a file is at most this long. The site, hanadata.py and docs/CARFILE.md say the same */
/* Reads a file. NULL: it can't be used, and *why says so ("line 12: ..."; until the next call). The text is copied */
hana_pack_t *hana_pack_read(const char *text, size_t n, const char **why);
void hana_pack_free(hana_pack_t *p);

/* the car in use. It is chosen once, before the tasks start, and stays until the next start: everybody may keep pointers into it */
const hana_pack_t *hana_pack(void);
void hana_pack_use(hana_pack_t *p);
/* the files that came with the firmware */
typedef enum { HANA_BUILT_LEAF, HANA_BUILT_STANDARD, HANA_BUILT_STANDARD_29, HANA_BUILTS } hana_built_t;
const char *hana_pack_built_text(hana_built_t which);
hana_pack_t *hana_pack_built(hana_built_t which);

/* is this one of the places where this computer keeps a list of the numbers it supports? */
bool hana_pack_is_map(const hana_ecu_t *e, const char *req);
/* the built-in Leaf's own answers have a known length; an older Leaf answers 2101 with fewer bytes, and there the names would show nonsense */
bool hana_pack_fits(const hana_req_t *q, int n);
char hana_pack_gear(const hana_pack_t *p, double code);          /* P R N D B ..., ? when the file doesn't say */
/* a name this car doesn't have. 0: nobody knows it (a slip of the pen) / 1: another built-in car or the standard has it / 2: the same, and it is a list there */
int hana_pack_elsewhere(const char *name);
/* one of the values of car.<name> that a car file can lack: "power", "speed" ... Is it there? -1: no such value */
int hana_pack_has(const hana_pack_t *p, const char *field);
const hana_sig_t *hana_pack_role(const hana_pack_t *p, const char *name);        /* the value that has this role: "coolant". NULL: none */
/* The names of this car as a list for people and for Muse (CAR.md). Returns the length, also when it doesn't fit */
size_t hana_pack_words(const hana_pack_t *p, char *out, size_t cap);
