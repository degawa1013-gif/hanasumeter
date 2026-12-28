/* SPDX-License-Identifier: MIT
 * Car files through the gadget's own reader (hana_pack.c), for test_carfile.py. One line of output for every file: "ok ..." or "no <reason>". "-gate": words from stdin through the last gate before the adapter */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hana_pack.h"
#include "hana_raw.h"

static void one(const char *path) {
    FILE *f = fopen(path, "rb");
    static char t[1 << 20];
    size_t n = f ? fread(t, 1, sizeof(t), f) : 0;
    if (f) fclose(f);
    char *exact = malloc(n ? n : 1);                     /* so that reading a byte too far is noticed */
    memcpy(exact, t, n);
    const char *why = NULL;
    hana_pack_t *p = hana_pack_read(exact, n, &why);
    free(exact);
    if (!p) { printf("no %s\n", why); return; }
    printf("ok %s|%s|%s|%d", p->id, p->words, p->kind, p->kbit);
    for (int i = 0; i < p->ecus; i++) printf("|%s %s %s %d", p->ecu[i].name, p->ecu[i].tx, p->ecu[i].rx, p->ecu[i].rule);
    for (int i = 0; i < p->knowns; i++) printf("|%s %s", p->known[i].ecu->tx, p->known[i].req);
    for (int i = 0; i < p->sigs; i++) if (strcmp(p->sig[i].ecu, "GADGET")) {
        uint8_t d[64];
        double v[4];
        for (int k = 0; k < 64; k++) d[k] = (uint8_t)(k * 37 + 200);
        int k = hana_sig_decode(&p->sig[i], d, 64, v, 4);
        printf("|%s %d", p->sig[i].name, k);
        for (int j = 0; j < k && j < 4; j++) printf(" %.6g", v[j]);
    }
    printf("|speed %s\n", p->role[ROLE_SPEED] ? p->role[ROLE_SPEED]->name : "-");
    hana_pack_free(p);
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "-gate")) {         /* lines "tx<TAB>rx<TAB>request": what would be sent */
        static char l[4096];
        while (fgets(l, sizeof(l), stdin)) {
            l[strcspn(l, "\n")] = 0;
            char *a = l, *b = strchr(a, '\t'), *c = b ? strchr(b + 1, '\t') : NULL;
            if (!c) continue;
            *b++ = 0; *c++ = 0;
            hana_wire_t w;
            if (hana_wire(&(hana_req_t){a, b, c}, &w)) printf(w.wide ? "%08X %0*X\n" : "%03X %0*X\n", (unsigned)w.tx, w.digits, (unsigned)w.number); else puts("-");
        }
        return 0;
    }
    char path[4096];
    for (int i = 1; i < argc; i++) one(argv[i]);
    while (argc == 1 && fgets(path, sizeof(path), stdin)) { path[strcspn(path, "\n")] = 0; one(path); }
    return 0;
}
