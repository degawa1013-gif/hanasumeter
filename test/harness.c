/* 偽の ELM327 で hana_elm・hana_decode を通しで動かす。引数: 記録のテキスト 場面 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hana_elm.h"

typedef struct { char tx[4], rx[4], req[8], lines[4096]; } rec_t;
static rec_t recs[40]; static int nrec;
static char out[8192]; static size_t on, op;
static char cmd[64]; static size_t cn;
static int64_t clk = 1000; static const char *mode; static int obd_count, inits, atsp, wide;
static char sh[4], fch[4]; static int fcsh, fcsd;     /* fch: 長い答えの続きを求める宛先。違うと、車は 1 枠めしか送らない */
static bool echo;     /* 起動し直したアダプタ: 送った文字をそのまま返し、宛先は初期値（7DF = 全部のコンピュータ） */

static int counted, leaked, pass;      /* 枠の数を付けた要求 / 余計な 1 桁が車に届いた 21 の要求 */
static char spill[4096]; static int64_t spill_at;     /* 数を少なく言われて、あとから流れてくる枠 */

static bool late;     /* 次に読まれるとき、起動の名乗りが先に出てくる */
static void put(const char *s) { while (*s) out[on++] = *s++; }
static int w(void *c, const char *d, size_t n, int64_t before) {
    (void)c;
    if (before && clk >= before) return 0;
    for (size_t i = 0; i < n; i++) {
        if (d[i] != '\r') { if (d[i] != ' ' && cn < 63) cmd[cn++] = d[i]; continue; }
        cmd[cn] = 0; cn = 0; on = op = 0;
        printf("> %s\n", cmd);
        if (echo) { put(cmd); put("\r"); }
        if (!strncmp(cmd, "AT", 2)) {
            if (!strcmp(cmd, "ATE0")) echo = false;
            if (!strcmp(cmd, "ATWS")) { inits++; fcsh = fcsd = 0; sh[0] = 0; put("\r\rELM327 v1.5\r\r>"); }
            else if (!strcmp(cmd, "ATDPN")) put(!strcmp(mode, "proto") ? "A0\r\r>" : "6\r\r>");
            else if (!strcmp(cmd, "ATRV")) put("12.9V\r\r>");
            else if (!strcmp(cmd, "ATI")) put("ELM327 v1.5\r\r>");
            else if (!strcmp(mode, "narrow") && (!strcmp(cmd, "ATCM700") || !strcmp(cmd, "ATCF700"))) put("?\r\r>");
            else if (!strcmp(cmd, "ATFCSM1") && !(fcsh && fcsd)) put("?\r\r>");   /* 実機と同じ */
            else { fcsh |= !strncmp(cmd, "ATFCSH", 6); fcsd |= !strncmp(cmd, "ATFCSD", 6); if (!strncmp(cmd, "ATSP", 4)) atsp++; if (!strncmp(cmd, "ATSH", 4)) snprintf(sh, 4, "%s", cmd + 4); if (!strncmp(cmd, "ATFCSH", 6)) snprintf(fch, 4, "%s", cmd + 6); put("OK\r\r>"); }
            continue;
        }
        obd_count++;
        if (!sh[0]) wide++;
        if (!strcmp(mode, "hang") && obd_count == 2) { put("79A 04 62"); continue; }   /* 途中で途切れ、> が来ない */
        if (!strcmp(mode, "silent")) { put("NO DATA\r\r>"); continue; }
        if (!strcmp(mode, "lvreset") && obd_count == 2) { put("LV RESET\r\r>"); continue; }
        if (!strcmp(mode, "stopped") && obd_count == 2) { put("STOPPED\r\r>"); continue; }
        int want = 0;                                   /* 枠の数（奇数桁の最後の 1 桁） */
        if (strlen(cmd) % 2) {
            counted++;
            if (!strcmp(mode, "resets") && counted == 1) { sh[0] = 0; fcsh = fcsd = 0; echo = true; put("\r\rELM327 v1.5\r\r>"); continue; }      /* it starts afresh just now */
            if (!strcmp(mode, "resetslate") && counted == 1) { sh[0] = 0; fcsh = fcsd = 0; echo = true; late = true; continue; }                /* ... and says so only after we have given up waiting */
            if (!strncmp(mode, "old", 3)) { put("?\r\r>"); continue; }
            if (!strcmp(mode, "deaf")) continue;                       /* 何も返さず、> も出さない */
            if (!strcmp(mode, "hush")) { if (cmd[1] == '1') leaked++; put("NO DATA\r\r>"); continue; }     /* 1 桁も車へ送り、車は黙る */
            if (!strcmp(mode, "answers") || !strcmp(mode, "ignores")) { if (cmd[1] == '1') leaked++; cmd[strlen(cmd) - 1] = 0; goto full; }      /* 1 桁も車へ送るが、車は気にせず答える / 1 桁を捨てる */
            if (!strcmp(mode, "pads")) { if (cmd[1] == '1') leaked++; for (int k = 0; k < nrec; k++) if (!strcmp(recs[k].tx, sh)) { put(recs[k].rx); break; } put(" 03 7F 22 13 \r\r>"); continue; }
            want = (int)strtol(cmd + strlen(cmd) - 1, NULL, 16);
            cmd[strlen(cmd) - 1] = 0;
        }
    full:
        if (spill[0]) { if (clk - spill_at < 100) put(spill); spill[0] = 0; }
        if (strstr(mode, "grow") && pass < 2 && !strcmp(cmd, "2104")) { put("7BB 03 61 04 00 \r\r>"); continue; }
        rec_t *r = NULL;
        for (int k = 0; k < nrec; k++) if (!strcmp(recs[k].req, cmd) && !strcmp(recs[k].tx, sh)) r = &recs[k];
        if (!r) { put("NO DATA\r\r>"); continue; }
        int line = 0;
        for (char *p = r->lines; *p; line++) {
            size_t k = strcspn(p, "\n");
            if (line && strcmp(fch, sh)) break;
            if (want && line >= want) { memcpy(spill + strlen(spill), p, k); strcat(spill, " \r"); spill_at = clk; p += k + 1; continue; }
            bool drop = (!strcmp(mode, "drop") && line == 1 && !strcmp(cmd, "2104") && obd_count % 2 == 0) ||
                        (!strcmp(mode, "dropall") && line == 1 && !strcmp(cmd, "2104"));
            if (!drop) { memcpy(out + on, p, k); on += k; if (!strcmp(mode, "nul")) out[on++] = 0; put(" \r"); }
            p += k + 1;
        }
        put("\r>");
        /* 返事のあと、誰も聞いていないときに起動し直す（電圧の落ち込みなど）。banner: 名乗りが届く / mute: 届かない */
        if (obd_count == 2 && (!strcmp(mode, "banner") || !strcmp(mode, "mute"))) { sh[0] = 0; fcsh = fcsd = 0; echo = true; if (mode[0] == 'b') late = true; }
    }
    return 1;
}
static int r(void *c, char *b, size_t cap, int ms) {
    (void)c;
    if (op >= on && late) { late = false; put("\r\rELM327 v1.5\r\r>"); }
    if (op >= on) { clk += ms ? ms : 0; return 0; }
    size_t n = on - op; if (n > 17) n = 17; if (n > cap) n = cap;   /* BLE のように小分けで届く */
    memcpy(b, out + op, n); op += n; clk += 5; return (int)n;
}
static int64_t now(void *c) { (void)c; return clk; }
static void slp(void *c, int ms) { (void)c; clk += ms; }

/* every number that somebody might hand to hana_elm_codes(), at many addresses, in a car that stands and in one that doesn't: what reaches the wire is printed ("> ...") */
static bool still, looked;
static bool stand(hana_elm_t *e, hana_elm_result_t *r) { (void)e; *r = HANA_ELM_OK; looked = true; return still; }
static int codes(void) {
    static hana_elm_t e;
    hana_elm_io_t io = {w, r, now, slp, NULL, NULL};
    static const char *const AT[][2] = {{"7E0", "7E8"}, {"7E3", "7EB"}, {"7E7", "7EF"}, {"7E8", "7E0"}, {"7DF", "7E8"}, {"79B", "7BB"}, {"752", "772"}, {"18DA10F1", "18DAF110"}, {"18DA28F1", "18DAF128"}, {"18DB33F1", "18DAF110"}, {"7e0", "7E8"}, {"7E0\r04", "7E8"}, {"7E0", "7E8\r04"}, {"", ""}};
    for (int k = 0; k < 2; k++) {
        still = k; looked = false; inits = 0; sh[0] = 0;
        hana_elm_begin(&e, &io);
        e.stands = stand;
        for (size_t i = 0; i < sizeof(AT) / sizeof(AT[0]); i++) for (uint32_t how = 0; how < 0x200; how++) hana_elm_codes(&e, AT[i][0], AT[i][1], how);
        for (size_t i = 0; i < sizeof(AT) / sizeof(AT[0]); i++) for (int j = 0; j < 7; j++) hana_elm_codes(&e, AT[i][0], AT[i][1], (const uint32_t[]){0x1902FF, 0x14FFFFFF, 0x1902F0, 0x1901FF, 0x40000003, 0x0300, 0x0A}[j]);
        printf("= standing %d, looked %d\n", k, looked);
    }
    e.stands = NULL;                                        /* nobody can say whether it stands */
    printf("= nobody knows %d\n", hana_elm_codes(&e, "7E0", "7E8", HANA_CODES_LAW) == HANA_ELM_KEPT);
    return 0;
}

int main(int argc, char **argv) {
    (void)argc; mode = argv[2];
    if (!strcmp(mode, "codes")) return codes();
    FILE *f = fopen(argv[1], "r"); char l[256]; rec_t *cur = NULL;
    while (fgets(l, sizeof l, f)) {
        if (l[0] == '#') { cur = &recs[nrec++]; sscanf(l, "# %3s %3s %7s", cur->tx, cur->rx, cur->req); }
        else strcat(cur->lines, l);
    }
    hana_elm_t e; hana_elm_io_t io = {w, r, now, slp, NULL, NULL}; hana_elm_begin(&e, &io);
    hana_values_t v = {0};
    hana_poll_t a = hana_elm_poll(&e, HANA_GROUP_FAST, true, &v), b = {0}, c = {0};
    double volts = 0;
    if (!a.silent) { b = hana_elm_poll(&e, HANA_GROUP_SLOW, false, &v); c = hana_elm_poll(&e, HANA_GROUP_ONCE, false, &v); if (strcmp(mode, "silent")) hana_elm_poll(&e, HANA_GROUP_CHARGE, false, &v); }
    for (pass = 1; pass < 3 && !a.silent && strcmp(mode, "silent"); pass++) {           /* もう 2 周。1 桁を付ける聞き方を試し、使えるなら、覚えた枠の数を付けて聞く */
        hana_values_t again = {0};
        int n = hana_elm_poll(&e, HANA_GROUP_FAST, true, &again).answered + hana_elm_poll(&e, HANA_GROUP_SLOW, false, &again).answered + hana_elm_poll(&e, HANA_GROUP_ONCE, false, &again).answered;
        hana_elm_poll(&e, HANA_GROUP_CHARGE, false, &again);
        if (n != a.answered + b.answered + c.answered) printf("another number of answers: %d\n", n);
        v = again;
    }
    hana_elm_voltage(&e, &volts);
    /* 読むだけの、決まった長さのものしか送らない（210104 は「くり返し送り続けて」の意味になる方式がある） */
    static const char *const BAD[] = {"2E0101", "210104", "2211", "3E00", "22121", "2101 ", "21g1", ""};
    int refused = 1;
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++) if (hana_elm_ask(&e, &(hana_req_t){"79B", "7BB", BAD[i]}) != HANA_ELM_KEPT) refused = 0;
    printf("= {\"counted\":%d,\"leaked\":%d,\"count\":%d,\"wide\":%d,\"silent\":%d,\"answered\":%d,\"obd\":%d,\"inits\":%d,\"atsp\":%d,\"refused\":%d,\"volts\":%.1f,\"has\":%u,"
           "\"soc\":%.4f,\"hx\":%.4f,\"ahr\":%.4f,\"soh\":%.4f,\"pack_v\":%.4f,\"current_a\":%.4f,\"power_kw\":%.4f,"
           "\"t\":[%.4f,%.4f,%.4f,%.4f],\"cmin\":%d,\"cmax\":%d,\"shift\":\"%c\",\"speed\":%.2f,\"v12\":%.4f,\"a12\":%.4f,"
           "\"qc\":%d,\"ac\":%d,\"odo\":%d,\"range\":%d,\"plug\":%d,\"mode\":%d,\"obc\":%.1f}\n",
           counted, leaked, e.count, wide, a.silent, a.answered + b.answered + c.answered, obd_count, inits, atsp, refused, volts, (unsigned)v.has, v.soc, v.hx, v.ahr, v.soh,
           v.pack_v, v.current_a, v.power_kw, v.temp_c[0], v.temp_c[1], v.temp_c[2], v.temp_c[3], v.cell_min_mv, v.cell_max_mv,
           v.shift ? v.shift : '-', v.speed_kmh, v.v12, v.a12, v.qc_count, v.ac_count, v.odo_km, v.range_km, v.plug, v.charge_mode, v.obc_kw);
    return 0;
}
