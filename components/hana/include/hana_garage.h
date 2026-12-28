/* SPDX-License-Identifier: MIT
 * Which car file is in use (hana_pack.h): one of the built-in ones, chosen by itself or by Muse, or a loaded one, kept in the flash with the one before it.
 * It is decided once, when the gadget starts. A change starts the gadget again (ten seconds), so that no task ever holds a pointer into a table that is gone. */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "hana_pack.h"

typedef struct cJSON cJSON;

void hana_garage_start(void);                       /* once the storage is there and before the tasks that read the car */
/* Muse: a file in the workspace, or one of the words leaf, standard, auto. NULL: done, the gadget is about to start again. Otherwise the reason ("line 12: ..."), and nothing has changed */
const char *hana_garage_load(const char *what);
const char *hana_garage_back(void);                 /* the one before */
void hana_garage_tell(cJSON *o);                    /* for hana.car: which one, chosen by whom, the one before, what was wrong with a damaged one */
bool hana_garage_loaded(void);                      /* a file from the workspace is in use, not a built-in one */
bool hana_garage_auto(void);                        /* nobody has chosen: the gadget may look for itself whether this is the other kind of car */
/* A loaded file belongs to one car. When the gadget comes back to it from another one, it knows it by one question and how that was answered: the car's official list (0100), or else a list or a number of its own at an
 * address that is harmless in every make, so that any car may be asked. Kept beside the file: nobody has to think of it */
typedef struct { char tx[9], rx[9], req[8]; uint8_t n; uint32_t sum; } hana_home_t;      /* n: the length of the answer; sum: of a list, what stands in it. 0: anything */
bool hana_garage_home(int i, hana_home_t *h);       /* i 0: the loaded file used last, 1: the other place. false: there is none, or it is the one in use. i -1: the one in use */
void hana_garage_home_is(const hana_home_t *h);     /* the car of the loaded file in use has answered. Only the first one after the file was loaded counts */
bool hana_garage_home_again(int i);                 /* ... and here it is again: starts anew with it. false: that file can't be used any more */
void hana_garage_home_off(void);                    /* Muse has put the loaded file in use aside, in its own car: the gadget must not take it up again there by itself */
void hana_garage_found(hana_built_t which);         /* ... and it is */
/* the text of the file in use, for Muse's workspace (free it) */
char *hana_garage_text(size_t *n);
/* CAR.md for the car in use: the list of its names goes in at <!-- names -->, and what stands between <!-- leaf --> and <!-- /leaf --> stays only for the Leaf's built-in file (free it) */
char *hana_garage_manual(const char *doc, size_t *n);
/* The make decides who may be asked, and a loaded file says itself which one it is. The question "is it parked?" shows it large, above the file's own words ("TOYOTA", "Golf (2019)"); whoever touches the button has
 * confirmed it. That is remembered for every file of this make */
void hana_garage_name(char *out, size_t cap);
void hana_garage_make_sure(void);
void hana_garage_make_back(void);                   /* the gadget is back in the car of its list: what the driver had confirmed there holds again */
void hana_garage_numbers(char out[32], bool before);      /* the file with the numbers this car has answered: one per car file, and one for the car that had the gadget before this one (before) */
