/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>
#include "hana_rules.h"

static hana_rule_t r[HANA_RULES];
static hana_rule_state_t st[HANA_RULES];
static hana_values_t v;
static bool changed;
static const char *set(const char *field, char op, double limit, const char *say, bool ask) { return hana_rule_set(r, st, field, op, limit, say, ask, false, &changed); }
static void soc(double x) { v.soc = x; v.has |= HANA_HAS_SOC; printf("%d ", hana_rule_check(r, st, &v, HANA_HAS_SOC)); }
static void kw(double x) { v.power_kw = x; v.has |= HANA_HAS_POWER; printf("%d ", hana_rule_check(r, st, &v, HANA_HAS_POWER)); }

int main(void) {
    char b[80];
    set("soc", '<', 20, "", false);
    set("power", '>', 60, "踏みすぎ", true);
    soc(21); soc(19.9); soc(19.8); soc(20.5); soc(19.9); soc(21.2); soc(19); puts("once, and silent until it has really recovered");
    kw(70); kw(50); kw(70); kw(71); kw(72); puts("a moment above the limit doesn't count");
    printf("%d nothing was read, nothing is judged\n", hana_rule_check(r, st, &v, 0));
    hana_rule_text(b, sizeof(b), &r[0], st[0].x);
    printf("%s, to be told: %d\n", b, st[0].tell == HANA_TELL_ALERT);

    /* a program sets its alert again and again: neither that alert nor another begins anew, and nothing is written to the flash */
    set("speed", '>', 120, "slow down", false); printf("%d ", changed);
    set("speed", '>', 120, "slow down", false); printf("%d ", changed);
    set("soc", '<', 20, "", false); printf("%d ", changed);
    soc(18); kw(73); puts("the same once more changes nothing");
    set("soc", '<', 20, "low", false); printf("%d ", changed);
    soc(17.5); puts("only other words: they are stored, and it isn't told again");
    set("soc", '<', 10, "low", false); printf("%d ", changed);
    soc(17); soc(9.9); kw(74); printf("another limit: %.0f %s\n", r[0].limit, r[3].field[0] ? "twice" : "once");

    printf("%s\n", set("foo", '<', 1, "", false));
    for (int i = 0; i < 5; i++) { const char *k[] = {"temp", "v12", "range", "rpm", "aux"}; set(k[i], '>', 1, "", false); }
    printf("%s\n", set("heater", '>', 1, "", false));
    int one = hana_rule_remove(r, st, "soc", false), all = hana_rule_remove(r, st, "all", false);
    printf("%d %d %d\n", one, all, st[0].fired || st[0].tell || st[1].fired);

    /* a program's alerts stand beside the person's. It can neither loosen nor remove theirs */
    set("temp", '>', 45, "mine", false);
    hana_rule_set(r, st, "temp", '>', 99, "", false, true, &changed); printf("%.0f %.0f ", r[0].limit, r[1].limit);
    printf("%d ", hana_rule_remove(r, st, "temp", true)); printf("%d ", hana_rule_remove(r, st, "all", true)); printf("%s\n", r[0].say);
    /* programs have taken all places: the person still gets one */
    const char *k[] = {"v12", "range", "rpm", "aux", "soc", "speed", "power", "ac"}; int full = 0;
    for (int i = 0; i < 8; i++) full += hana_rule_set(r, st, k[i], '>', 1, "", false, true, &changed) != NULL;
    static const double JUMPS[] = {12, 9.4, 13.7, 9.8, 9, 14.1, 8.6, 9.4, 13.3, 8.2, 7.8, 12.9, 7, 7.4, 30, 9, 8.6}; int told = 0;      /* the tank on a winding road, then it is filled up, and runs low again */
    hana_rule_t one_[HANA_RULES] = {0}; hana_rule_state_t so[HANA_RULES] = {0};
    hana_rule_set(one_, so, "fuel", '<', 10, "", false, false, &changed);
    for (size_t i = 0; i < sizeof(JUMPS) / sizeof(JUMPS[0]); i++) { v.fuel_pct = JUMPS[i]; v.has |= HANA_HAS_FUEL; int hit = hana_rule_check(one_, so, &v, HANA_HAS_FUEL) >= 0; told += hit; if (hit) printf("%.1f ", JUMPS[i]); }
    printf("fuel that moves about is told %d times\n", told);
    printf("%d ", full); printf("%s ", set("heater", '>', 1, "", false) ? "refused" : "taken"); int mine = 0; for (int i = 0; i < HANA_RULES; i++) mine += r[i].by != HANA_BY_PROGRAM; printf("%d\n", mine);
}
