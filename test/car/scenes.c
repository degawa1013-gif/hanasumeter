/* SPDX-License-Identifier: MIT
 * Situations a driver gets into, played with the real reading code (sim.c). Usage: car <answers> <scene> [log level]. The last line is JSON for test_car.py. */
#define _GNU_SOURCE
#include "sim.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hana.h"
#include "hana_all.h"
#include "hana_collect.h"
#include "hana_garage.h"
#include "hana_gps.h"
#include "hana_prog.h"
#include "mg_ble.h"
#include "nvs.h"

extern bool thinking;
extern int powered_off;
extern int (*car_hook)(const char *, const char *, char *, int64_t *);

static char **s_argv;
static cJSON *R;                                    /* what the scene found out */
static void tell(const char *k, double v) { cJSON_AddNumberToObject(R, k, v); }
static cJSON *cmd(const char *json) { cJSON *a = cJSON_Parse(json), *r = hana_collect_command(a); cJSON_Delete(a); return r; }
static void tell_cmd(const char *k, const char *json) {
    int64_t t = sim_ms();
    cJSON *r = cmd(json);
    cJSON_AddNumberToObject(r, "took_s", (double)(sim_ms() - t) / 1000);
    cJSON_AddItemToObject(R, k, r);
}
static void at(int64_t ms) { if (ms > sim_ms()) vTaskDelay((TickType_t)(ms - sim_ms())); }
static void nothing(void *a) { (void)a; }
static double env(const char *k, double d) { const char *v = getenv(k); return v ? atof(v) : d; }

/* brakes, steering, shifter, airbag, driver assistance: never asked unless the car stands in P */
static const char STRICT[] = "740 742 70E 79D 752 707 70C";
static void strict_after(void) {
    int bad = 0, codes = 0, all = 0;
    int64_t left = -1;
    for (int i = 0; i < nasked; i++) {
        const asked_t *q = &asked[i];
        if (q->gear == 'P' && q->kmh == 0) left = -1; else if (left < 0) left = q->ms;
        if (!strstr(STRICT, q->tx)) continue;
        all++;
        if (left < 0 || q->ms - left < 500) continue;       /* a hand on the shifter in the half second after the check can't be foreseen */
        if (strncmp(q->req, "19", 2) == 0) codes++; else bad++;
        fprintf(stderr, "%.1f s: %s %s in %c at %.0f km/h\n", (double)q->ms / 1000, q->tx, q->req, q->gear, q->kmh);
    }
    tell("strict", all); tell("strict_on_the_road", bad); tell("codes_on_the_road", codes);
}

static void parked(void) { rec_run = false; gear_force = 'P'; speed_force = 0; lat_ms = (int)env("LAT", 60); }
static void driving(void) { rec_run = true; lat_ms = (int)env("LAT", 60); }

/* the first start ever; drives off while the gadget is still finding out what the car answers */
static void learn_desk(void *a) { (void)a; at(30000); gear_force = 'D'; speed_force = 5; vTaskDelay(2000); speed_force = 40; }
static void learn_after(void) {
    static char seen[900][16];
    int n = 0, late = 0;
    int64_t left = 0;
    for (int i = 0; i < nasked; i++) {
        char k[16];
        snprintf(k, sizeof(k), "%s%s", asked[i].tx, asked[i].req);
        int j = 0;
        while (j < n && strcmp(seen[j], k)) j++;
        if (asked[i].gear != 'P' && !left) left = asked[i].ms;
        if (j < n) continue;
        strcpy(seen[n++], k);
        const hana_ecu_t *e = hana_ecu(asked[i].tx);
        if (left && asked[i].ms - left > 1000 && !(e && hana_raw_usual(e, asked[i].req))) late++;
    }
    tell("known", n); tell("tried_on_the_road", late);
    strict_after();
}
static void all_desk(void *a) { (void)a; at(200000); tell_cmd("summary", "{}"); }

/* fault codes, while the driver talks with Muse and then drives off */
static void mover(void *a) { (void)a; at(60000 + (int64_t)(env("DRIVE", 1e6) * 1000)); gear_force = 'D'; speed_force = 5; vTaskDelay(2000); speed_force = 40; }
static void talker(void *a) { (void)a; if (env("TALK", 0) <= 0) return; at(61000); talking = true; vTaskDelay((TickType_t)(env("TALK", 0) * 1000)); talking = false; }
static void codes_desk(void *a) { (void)a; sim_spawn(mover, "mover", NULL, 9); sim_spawn(talker, "talker", NULL, 9); at(60000); tell_cmd("codes", "{\"action\":\"codes\"}"); }
/* the same by voice: Muse is thinking, and wants something from the car */
static void think_desk(void *a) { (void)a; at(100000); thinking = talking = true; tell_cmd("codes", "{\"action\":\"codes\"}"); tell_cmd("read", "{\"names\":\"motorTemp, soc\"}"); thinking = talking = false; }
/* some computers say "wait" (7F xx 78) before the answer */
static int wait_hook(const char *tx, const char *req, char *out, int64_t *extra) {
    if (!strcmp(tx, "784") && !strcmp(req, "221121")) { strcpy(out, "78C 03 7F 22 78 \r78C 04 62 11 21 41 \r\r>"); *extra = 300; return 1; }
    if (!strcmp(tx, "752") && !strncmp(req, "19", 2)) { strcpy(out, "772 03 7F 19 78 \r772 07 59 02 09 90 20 12 08 \r\r>"); *extra = 700; return 1; }
    return 0;
}
static void wait_before(void) { parked(); car_hook = wait_hook; }
static void wait_desk(void *a) { (void)a; at(200000); tell_cmd("read", "{\"names\":\"motorTemp\"}"); tell_cmd("codes", "{\"action\":\"codes\"}"); }

/* before and after, as CAR.md tells Muse to do it. The user holds the brake and switches the high beam on */
extern void flip(const char *tx, const char *req, int byte, int mask);
static void ba_desk(void *a) {
    (void)a; at(240000);
    tell_cmd("before", "{\"action\":\"before\"}");
    flip("797", "221305", 0, 0x04); flip("797", "22132A", 0, 0x20);
    vTaskDelay(3000);
    tell_cmd("after", "{\"action\":\"after\"}");
}
static void baoff_desk(void *a) { (void)a; at(200000); car_on = false; at(260000); tell_cmd("before", "{\"action\":\"before\"}"); tell_cmd("read", "{\"names\":\"motorTemp\"}"); }

/* a mark for "this moment" while parked: how long until its row is written */
static bool marked(const char *w) { char c[200]; snprintf(c, sizeof(c), "grep -q '%s' fs/q/* 2>/dev/null", w); return system(c) == 0; }
static void mark_desk(void *a) {
    (void)a;
    double sum = 0, worst = 0;
    for (int i = 0; i < 10; i++) {
        at(260000 + i * 23700);
        char q[64], w[24];
        snprintf(w, sizeof(w), "mark%02d", i); snprintf(q, sizeof(q), "{\"text\":\"%s\"}", w);
        int64_t t = sim_ms();
        free(hana_command("hana.mark", q));
        while (!marked(w) && sim_ms() - t < 60000) vTaskDelay(100);
        double d = (double)(sim_ms() - t) / 1000;
        sum += d; worst = d > worst ? d : worst;
    }
    tell("mean_s", sum / 10); tell("worst_s", worst);
}

/* the driver switches the car off and leaves; its computers would still answer */
static void leave_desk(void *a) {
    (void)a; at(300000);
    car_set("797", "221304", "62130400fe");
    long n = n_obd;
    at(400000); tell("first_100_s", (double)(n_obd - n)); n = n_obd;
    at(700000); tell("next_5_min", (double)(n_obd - n)); n = n_obd;
    hana_wake(); vTaskDelay(90000); tell("after_a_touch", (double)(n_obd - n)); n = n_obd;
    for (int k = 0; k < 20; k++) { free(hana_command("hana.mark", "{\"text\":\"x\"}")); vTaskDelay(15000); }
    tell("after_20_marks", (double)(n_obd - n)); n = n_obd;
    car_set("797", "221304", NULL); usb_power = false; vTaskDelay(5000); usb_power = true; vTaskDelay(60000);
    tell("switched_on_again", (double)(n_obd - n));
}
/* beside a sleeping car, where the radio comes and goes */
static void asleep_desk(void *a) {
    (void)a; at(200000); car_on = false; at(300000);
    long n = n_obd;
    for (int k = 0; k < 60; k++) { link_up = false; vTaskDelay(3000); link_up = true; vTaskDelay(57000); }
    tell("requests_in_an_hour", (double)(n_obd - n));
}
/* adapters that treat the announced reply count in other ways (CLONE=hang, ask, ignore) */
static void rows_after(void) { int rows = -1; FILE *f = popen("cat fs/q/2*.csv fs/q/2*.tmp 2>/dev/null | grep -c '^20'", "r"); if (fscanf(f, "%d", &rows) != 1) rows = -1; pclose(f); tell("rows", rows); tell("requests", (double)n_obd); }
static void clone_before(void) { driving(); gear_force = 'D'; speed_force = 40; }

/* a drive, a stop with the car off, another drive: the second recording must not begin with the values of the first */
static void stop_desk(void *a) {
    (void)a; at(300000); car_on = false; usb_power = false;
    at(300000 + 8 * 60000); rec_run = false;
    car_set("79B", "210B", "610b0000000000000000002006000000000000000000000000000000000000000000000000000");     /* 20.99 kWh now */
    gear_force = 'P'; speed_force = 0; usb_power = true; car_on = true; hana_wake();
    at(sim_ms() + 90000); car_on = false;
}

/* a satellite receiver on one of the sockets: found by itself, a tunnel, pulled out and plugged in again */
static void gps_before(void) { driving(); gps_pin = (int)env("GPSPIN", 33); gps_baud = (int)env("GPSBAUD", 9600); }
static void gps_tell(const char *k) { char w[240]; hana_gps_words(w, sizeof(w)); cJSON_AddStringToObject(R, k, w); }
static void gps_desk(void *a) {
    (void)a;
    at(30000); gps_tell("found");
    at(300000);
    tell("true_lat", gps_lat); tell("true_lon", gps_lon); tell("true_height", gps_height());
    tell_cmd("read", "{\"names\":\"lat,lon,altitude,heading,satellites,climb\"}");
    char *st = hana_command("hana.status", "{}"); cJSON_AddItemToObject(R, "status", cJSON_Parse(st)); free(st);
    gps_sky = false; vTaskDelay(60000); gps_tell("tunnel"); gps_sky = true; vTaskDelay(60000); gps_tell("after_the_tunnel");
    int pin = gps_pin; gps_pin = -1; vTaskDelay(20000); gps_tell("pulled_out");
    tell_cmd("read_without", "{\"names\":\"lat\"}");
    gps_pin = pin; vTaskDelay(60000); gps_tell("back");
}

/* a long journey: motorway, fast charges, short stops with the car off, the adapter's link lost now and then. HOURS=8 */
static void trip_link(void *a) { (void)a; srand(5); for (;;) { vTaskDelay(600000 + (unsigned)(rand() % 1200000)); link_up = false; vTaskDelay(2000 + (unsigned)(rand() % 6000)); link_up = true; } }
static void trip_talk(void *a) { (void)a; for (;;) { vTaskDelay(900000); talking = true; vTaskDelay(12000); thinking = true; vTaskDelay(15000); thinking = false; vTaskDelay(8000); talking = false; } }
/* a fast charger: 43 kW at first, less from 55 % on; the charge and the voltage rise */
static void charger(int seconds) {
    uint8_t d[60];
    int n = car_get("79B", "2101", d, sizeof(d));
    double soc = n > 35 ? (d[33] << 16 | d[34] << 8 | d[35]) / 1e4 : 0;
    for (int t = 0; t < seconds; t += 2, vTaskDelay(2000)) {
        double volts = 366 + (soc - 40) * 0.7, amps = soc < 55 ? 118 : fmax(20, 118 - (soc - 55) * 2.8);
        soc += volts * amps * 2 / 3.6e6 / 34 * 100;
        long s = lround(soc * 1e4), a = lround(amps * 1000), v = lround(volts * 100);
        char h[128] = "";
        for (int i = 0; i < 4; i++) d[8 + i] = (uint8_t)(a >> (24 - i * 8));
        for (int i = 0; i < 3; i++) d[33 + i] = (uint8_t)(s >> (16 - i * 8));
        d[20] = (uint8_t)(v >> 8); d[21] = (uint8_t)v;
        for (int i = 0; i < n; i++) sprintf(h + i * 2, "%02x", d[i]);
        if (n > 35) car_set("79B", "2101", h);
    }
}
static int64_t trip_stop;
static void trip_desk(void *a) {
    (void)a;
    sim_spawn(trip_link, "link", NULL, 9); sim_spawn(trip_talk, "talk", NULL, 9);
    trip_stop = (int64_t)(env("HOURS", 8) * 3600000);
    while (sim_ms() < trip_stop - 6000000) {
        gear_force = 0; speed_force = -1; rec_run = true;
        for (int k = 0; k < 6; k++) { rec_t = env("FROM", 60); vTaskDelay((unsigned)(env("LAP", 900) * 1000)); }                                      /* an hour and a half on the road */
        rec_run = false; gear_force = 'P'; speed_force = 0;
        vTaskDelay(60000);
        car_set("797", "22114E", "62114e03"); car_set("797", "221234", "62123402");                            /* half an hour at a fast charger, car on */
        charger(1800);
        car_set("797", "22114E", NULL); car_set("797", "221234", NULL); car_set("79B", "2101", NULL);
        vTaskDelay(30000);
        car_on = false; usb_power = false; vTaskDelay(300000); car_on = true; usb_power = true; hana_wake();
        vTaskDelay(20000);
    }
}
static void files_after(void) {
    tell("powered_off", powered_off);
    int raw = 0, csv = 0;
    DIR *d = opendir("fs/q");
    for (struct dirent *e; d && (e = readdir(d));) { raw += strncmp(e->d_name, "log-raw", 7) == 0; csv += strncmp(e->d_name, "20", 2) == 0; }
    if (d) closedir(d);
    tell("raw_files", raw); tell("csv_files", csv);
    strict_after();
}

/* programs that ask the car for more than it can give. The recording must go on, and brakes and steering stay alone */
static long n_told, n_refused;
static void count_raw(void *ctx, int id, const uint8_t *d, int n, const char *why) { (void)ctx; (void)id; (void)d; (void)why; if (n < 0) n_refused++; else n_told++; }
static void watch(const char *ecu, const char *req, double s) { const char *why; if (!hana_raw_add(ecu, req, s, NULL, &why)) printf("watch %s %s: %s\n", ecu, req, why); }
static void busy_before(void) { driving(); raw_hook_set(count_raw); }
static void busy_desk(void *a) { (void)a; at(20000); for (int i = 0; i < 20; i++) watch("BMS", "2101", 0.2); }
static void refused_desk(void *a) { (void)a; at(40000); for (int i = 0; i < 16; i++) watch(i % 2 ? "ABS" : "EPS", "221208", 0.2); }
static void asked_after(void) { rows_after(); tell("told", (double)n_told); tell("refused", (double)n_refused); strict_after(); }
/* a request this car has never answered: on the road only after it has worked once in P. And one that stands on no list (221299 would answer): not at all */
static int count(const char *req) { int n = 0; for (int i = 0; i < nasked; i++) n += !strcmp(asked[i].req, req); return n; }
static void unproven_desk(void *a) {
    (void)a; gear_force = 'D'; speed_force = 40; at(30000);
    watch("VCM", "221171", 1); watch("VCM", "221299", 1);
    at(80000); tell("before_p", count("221171"));
    gear_force = 'P'; speed_force = 0; at(110000); int n = count("221171"); tell("in_p", n);
    gear_force = 'D'; speed_force = 40; at(150000); tell("afterwards", count("221171") - n); tell("on_no_list", count("221299"));
}
/* P, D, P, D while a screen watches the steering wheel; and once the shifter's own answer is missing */
static int mute_hook(const char *tx, const char *req, char *out, int64_t *extra) { if (gear_force != 'D' || strcmp(tx, "797") || strcmp(req, "221156")) return 0; strcpy(out, "NO DATA\r\r>"); *extra = 0; return 1; }
static void shift_desk(void *a) {
    (void)a; at(20000);
    watch("ABS", "221208", 1);
    if (env("MUTE", 0)) car_hook = mute_hook;
    for (int k = 0; k < 20; k++) { gear_force = 'P'; speed_force = 0; vTaskDelay(9000 + 370 * (unsigned)k); gear_force = 'D'; vTaskDelay(1500); speed_force = 30; vTaskDelay(11000); speed_force = 0; vTaskDelay(700); }
}
/* a screen that wants everything as fast as possible: the quiet numbers still get their turn. The longest wait of any number that was known before */
static void hurried_desk(void *a) {
    (void)a; gear_force = 'P'; speed_force = 0; at(180000);
    gear_force = 0; speed_force = -1; rec_run = true; rec_t = 60;
    static const char *const N[] = {"motorTemp", "inverterTemp", "coolantTemp", "brakePedal", "kwhLeft"};
    double v[4];
    const char *why;
    while (sim_ms() < 1080000) { hana_want(1u << 0 | 1u << 1 | 1u << 9 | 1u << 21, 500); for (int i = 0; i < 5; i++) hana_collect_signal(N[i], 500, 0, v, 4, &why); vTaskDelay(500); }
}
static void hurried_after(void) {
    static const char *const N[][2] = {{"784", "221121"}, {"797", "221305"}};
    double worst = 0, asked_worst = 0;
    long asked_n = 0;
    for (int i = 0; i < nasked; i++) {
        if (asked[i].ms < 60000 || asked[i].ms > 170000) continue;                                            /* every number read in P ... */
        int64_t last = asked[i].ms;
        if (strlen(asked[i].req) == 6 && !strncmp(asked[i].req + 4, "00", 2)) continue;
        bool twice = false;
        for (int k = i + 1; k < nasked; k++) if (!strcmp(asked[k].tx, asked[i].tx) && !strcmp(asked[k].req, asked[i].req)) {
            if (asked[k].ms < 200000) { last = asked[k].ms; continue; }
            if ((double)(asked[k].ms - last) / 1000 > worst) worst = (double)(asked[k].ms - last) / 1000;     /* ... comes again and again on the road */
            last = asked[k].ms; twice = true;
        }
        (void)twice;
    }
    for (int k = 0; k < 2; k++) { int64_t last = 0; for (int i = 0; i < nasked; i++) if (asked[i].ms > 200000 && !strcmp(asked[i].tx, N[k][0]) && !strcmp(asked[i].req, N[k][1])) { if (last && (double)(asked[i].ms - last) / 1000 > asked_worst) asked_worst = (double)(asked[i].ms - last) / 1000; last = asked[i].ms; asked_n++; } }
    tell("quiet_worst_s", worst); tell("asked_worst_s", asked_worst); tell("asked_every_s", 2 * 880.0 / (double)asked_n);
    rows_after();
}

/* everything at once: link, talks, gears, commands, pages, failing memory. SEED=1 */
static unsigned rs = 1;
static unsigned rnd(unsigned n) { rs = rs * 1103515245u + 12345u; return (rs >> 8) % n; }
static void chaos_link(void *a) { (void)a; for (;;) { vTaskDelay(5000 + rnd(200000)); link_up = false; vTaskDelay(300 + rnd(rnd(4) ? 5000 : 200000)); link_up = true; } }
static void chaos_talk(void *a) { (void)a; for (;;) { vTaskDelay(10000 + rnd(200000)); talking = true; vTaskDelay(2000 + rnd(80000)); talking = false; } }
static void chaos_car(void *a) {
    (void)a;
    for (;;) {
        gear_force = 'P'; speed_force = 0; car_on = true; vTaskDelay(5000 + rnd(90000));
        gear_force = 'D'; vTaskDelay(600);
        for (int i = 0, n = 1 + (int)rnd(20); i < n; i++) { speed_force = rnd(3) ? 5 + rnd(90) : 0; vTaskDelay(1000 + rnd(30000)); }
        speed_force = 0; vTaskDelay(1000);
        if (!rnd(4)) { gear_force = 'P'; vTaskDelay(2000); car_on = false; vTaskDelay(10000 + rnd(400000)); }
    }
}
static void chaos_mem(void *a) { (void)a; for (;;) { vTaskDelay(20000 + rnd(400000)); malloc_fail = true; vTaskDelay(100 + rnd(20000)); malloc_fail = false; } }
static void chaos_draw(void *a) {
    (void)a;
    double v[400];
    const char *why;
    for (;;) { vTaskDelay(45 + rnd(300)); const hana_sig_t *s = &HANA_SIGNALS[rnd(rnd(2) ? 12 : (unsigned)HANA_SIGNAL_COUNT)]; hana_collect_signal(rnd(200) ? s->name : "nonsense", rnd(3) ? 2000 : 200, rnd(2) ? 5 : 0, v, rnd(2) ? 4 : 400, &why); }
}
static void raw_done(void *ctx, int id, const uint8_t *d, int n, const char *why) { (void)ctx; (void)id; unsigned x = 0; for (int i = 0; i < n; i++) x += d[i]; if (n < 0 && !why) abort(); (void)x; }
static void chaos_raw(void *a) {
    (void)a;
    static const char *const Q[][2] = {{"BMS", "2101"}, {"ABS", "221208"}, {"VCM", "221254"}, {"EPS", "2101"}, {"METER", "220E2D"}, {"BMS", "2167"}, {"VCM", "221399"}, {"AIRBAG", "2101"}, {"BMS", "2190"}};
    int id[8] = {0};
    const char *why;
    for (;;) { vTaskDelay(500 + rnd(8000)); int k = (int)rnd(8); if (id[k]) { hana_raw_remove(id[k]); id[k] = 0; } else { const char *const *q = Q[rnd(9)]; id[k] = hana_raw_add(q[0], q[1], rnd(2) ? 0.2 : rnd(20), NULL, &why); } }
}
static void chaos_desk(void *a) {
    static const char *const C[] = {"{}", "{\"action\":\"before\"}", "{\"action\":\"after\"}", "{\"action\":\"codes\"}", "{\"names\":\"soc, motorTemp, cellVolts, steeringAngle, nope\"}", "{\"text\":\"motor temperature\"}"};
    sim_spawn(chaos_link, "link", NULL, 9); sim_spawn(chaos_talk, "talk", NULL, 9); sim_spawn(chaos_car, "car", NULL, 9); sim_spawn(chaos_mem, "mem", NULL, 9);
    sim_spawn(chaos_draw, "draw", NULL, 1); sim_spawn(chaos_raw, "raw", NULL, 1);
    (void)a;
    for (;;) { vTaskDelay(3000 + rnd(120000)); cJSON_Delete(cmd(C[rnd(6)])); }
}
static void chaos_before(void) { rs = (unsigned)env("SEED", 1) * 7919u + 1; lat_ms = 60; raw_hook_set(raw_done); }

/* A journey in words: PLAN="0 drive;600 ready;605 switchoff;665 silent;1000 door;1009 ready;1030 drive". Every word happens at its second.
 *   drive [s]            the recorded drive, from second s of the recording        speed N, stand [G]   in D at N km/h; standing in gear G
 *   ready                READY, standing in P                                      charge S             a fast charge of S seconds, car on (after ready)
 *   switchoff            the driver switches off: USB power goes, the computers still answer; silent: now they sleep; answers: they are awake; off: all at once
 *   door                 somebody opens a door: the gadget shakes, the computers wake up
 *   usb0 usb1  link0 link1  talk0 talk1  mem0 mem1       USB power, the adapter's link, a talk with Muse, memory: off and on. think: the talk goes on, but Muse is only thinking
 *   soc N, odo N (from now on: the recording is played in a loop), bump, touch, noclock, clock S (the phone moves the clock by S seconds), cmd hana.xyz {...}
 *   for any car: yes S     whenever the gadget asks "is it parked?" in the next S seconds, the driver touches the button two seconds later (however the car moves)
 *                watchpark whenever "is it parked?" stands on the screen, the time and the name of the car go into park.txt
 *                watchsaid what the gadget itself writes large on the screen, with the time, goes into said.txt
 *                phone 1   Muse can be reached from now on (0: not any more). What it is told goes into muse.txt
 *                way N     the way to Muse's computer: 0 closed, 1 open, 2 nothing is answered (test/car/muse only). What Muse is told there goes into chat.txt
 *                volts V   the 12 V line from now on: 12.9 to begin with, about 14 with the engine running
 *                page a,b  the page on the screen shows these values (names as in hana.configure, show)
 *                zone M    the phone connects and tells the time and its time zone, M minutes east of Greenwich
 *                shake G   the motion sensor feels G g (negative: by itself, 0.004 standing and 0.03 moving)
 *                set TX REQ HEX   this answer from now on (without HEX: as recorded)      ill TX s|b|p|o [REQ], well TX   a computer goes silent, says "busy" or "not finished", o: the driver switches off (REQ: only once it has been asked that)
 *                ill TX w|W REQ   the computer is asleep until it is asked for REQ, or asked for it twice: that question it answers already, and everything after it
 *                lose TX N   the next N answers of this computer get lost in the radio        shy TX N   the adapter takes the address of this computer only after N tries
 *                jam TX MS   after the next setting of this address the radio has no room for so many ms
 *                slow TX REQ MS   to this request the computer says "wait" first and answers MS later
 *                adapter X   from now on another adapter is in the socket (test/car/radio only)
 *                go TX   the driver leaves right after the next question to this computer      loop S hana.xyz {...}   a background program calls this every S seconds
 *                scan TX 21   a page asks this computer for every number that begins so (21: 2100 to 21FF), all at once, as often as it can
 * When the gadget starts itself again (another car file), the journey goes on. KEEP=1 goes on with the files and settings of the run before, as after a restart. ON=0, USB=0: how it begins. FOUND=leaf: it has been in this car before (without it a gadget is new and has to find out). KBIT=250: the speed of the car's bus. WATCH=1: a screen that wants ten values all the time.
 * Leaves asked.txt (what the car was asked) and cmds.txt (what Muse was told). test_car.py: Journeys */
static int64_t yes_until;
static int answered;                                /* how often the driver has touched "parked" */
static void plan_after(void) {
    FILE *f = fopen("asked.txt", "a");
    for (int i = 0; i < nasked; i++) fprintf(f, "%lld %s %s %c %.0f\n", (long long)(asked[i].ms + env("OFFSET", 0)), asked[i].tx, asked[i].req, asked[i].gear, asked[i].kmh);
    fclose(f);
    nv_save();                                      /* what NVS holds outlives a power cut */
    tell("requests", (double)n_obd); tell("powered_off", powered_off); tell("touched", answered); tell("refusals", (double)n_refused); tell("wrong_speed", (double)n_wrong_speed); tell("wrong_speed_moving", (double)n_wrong_speed_moving);
    strict_after();
}
static void plan_off(void) {                        /* the gadget has switched itself off: that is the end of this run */
    tell("off_at_s", (double)sim_ms() / 1000);
    powered_off++;
    plan_after(); nv_save();
    char *t = cJSON_PrintUnformatted(R);
    printf("%s\n", t);
    fflush(NULL); _exit(0);
}
static void cmd_task(void *a) {
    char *w = a, name[40], *r;
    int n = 0;
    sscanf(w, "%39s %n", name, &n);
    int64_t t = sim_ms();
    if (!strcmp(name, "hana.car")) { cJSON *o = cmd(w + n); r = cJSON_PrintUnformatted(o); cJSON_Delete(o); } else r = hana_command_of_muse(name, w + n);
    FILE *f = fopen("cmds.txt", "a");
    fprintf(f, "%lld %lld %s => %s\n", (long long)(t + env("OFFSET", 0)), (long long)(sim_ms() + env("OFFSET", 0)), w, r ? r : "nothing");
    fclose(f); free(r); free(w);
}
typedef struct { double every; char name[40]; char *json; } loop_t;
static void loop_task(void *a) { loop_t *l = a; for (;;) { free(hana_command(l->name, l->json)); vTaskDelay((TickType_t)(l->every * 1000)); } }
static void want_task(void *a) { const char *why; double v[200]; for (;; vTaskDelay(500)) hana_collect_signal(a, 500, 0, v, 200, &why); }      /* a page that shows this value */
static void charging_task(void *a) { charger((int)(intptr_t)a); }
static void as_it_is(void) { car_set("797", "221304", NULL); car_set("797", "22114E", NULL); car_set("797", "221234", NULL); car_set("79B", "2101", NULL); }
static void set_soc(double soc) {
    uint8_t d[60];
    char h[128] = "";
    int n = car_get("79B", "2101", d, sizeof(d));
    long v = lround(soc * 1e4);
    for (int i = 0; i < 3 && n > 35; i++) d[33 + i] = (uint8_t)(v >> (16 - i * 8));
    for (int i = 0; i < n; i++) sprintf(h + i * 2, "%02x", d[i]);
    car_set("79B", "2101", h);
}
static void driver_task(void *x) { (void)x; for (;; vTaskDelay(200)) if (sim_ms() < yes_until && hana_park_asked()) { vTaskDelay(2000); if (hana_park_asked()) { hana_park_yes(); answered++; } } }
static void watchpark_task(void *x) {
    (void)x;
    FILE *f = fopen("park.txt", "a");
    char name[80];
    for (;; vTaskDelay(500)) if (hana_park_asked()) {
        hana_garage_name(name, sizeof(name));
        for (char *c = name; *c; c++) if (*c == '\n') *c = '/';
        fprintf(f, "%lld %s\n", (long long)(sim_ms() + env("OFFSET", 0)), name); fflush(f);
    }
}
static void phone_is(hana_snap_t *s, const void *on) { s->muse = *(const bool *)on; }
static void watchsaid_task(void *x) {
    (void)x;
    FILE *f = fopen("said.txt", "a");
    hana_notice_t n;
    for (;; vTaskDelay(500)) if (hana_notice_next(&n)) { if (n.ms) fprintf(f, "%lld %s / %s\n", (long long)(sim_ms() + env("OFFSET", 0)), n.big, n.say); else fprintf(f, "%lld taken back\n", (long long)(sim_ms() + env("OFFSET", 0))); fflush(f); }
}
static char s_state[2000];                          /* the words that have to be said again after a restart */
static void scan_task(void *a) {
    char tx[12] = "", head[8] = "", req[12];
    const char *why;
    sscanf(a, "%11s %7s", tx, head);
    raw_hook_set(count_raw);
    for (int v = 0; v < 256; v++) { snprintf(req, sizeof(req), "%s%02X", head, v); while (!hana_raw_add(tx, req, 0, NULL, &why) && strstr(why, "too many")) vTaskDelay(100); if (why) n_refused++; }
}
static void word(char *w) {
    char *a = strchr(w, ' ');
    if (!strncmp(w, "set ", 4) || !strncmp(w, "odo ", 4) || (!strncmp(w, "ill ", 4) && !strstr(w, " w ") && !strstr(w, " W ")) || !strncmp(w, "well ", 5) || !strncmp(w, "volts ", 6) || !strncmp(w, "way ", 4) || !strncmp(w, "phone ", 6) || !strncmp(w, "watchsaid", 9)) { strcat(s_state, "0 "); strcat(s_state, w); strcat(s_state, ";"); }
    if (a) *a++ = 0;
#define IS(x) (strcmp(w, x) == 0)
    if (IS("drive")) { car_on = usb_power = rec_run = true; gear_force = 0; speed_force = -1; rec_t = a ? atof(a) : 60; as_it_is(); }
    else if (IS("ready")) { car_on = usb_power = rec_run = true; gear_force = 'P'; speed_force = 0; as_it_is(); }
    else if (IS("stand")) { car_on = usb_power = rec_run = true; gear_force = a ? *a : 'D'; speed_force = 0; }
    else if (IS("speed")) { gear_force = 'D'; speed_force = atof(a); }
    else if (IS("charge")) { car_set("797", "22114E", "62114e03"); car_set("797", "221234", "62123402"); sim_spawn(charging_task, "charger", (void *)(intptr_t)atoi(a), 9); }
    else if (IS("off")) car_on = usb_power = false;
    else if (IS("switchoff")) { gear_force = 'P'; speed_force = 0; car_set("797", "221304", "62130400fe"); usb_power = false; }
    else if (IS("door")) { car_on = bump = true; gear_force = 'P'; speed_force = 0; car_set("797", "221304", "62130400fe"); }
    else if (IS("silent") || IS("answers")) car_on = IS("answers");
    else if (IS("usb0") || IS("usb1")) usb_power = IS("usb1");
    else if (IS("link0") || IS("link1")) link_up = IS("link1");
    else if (IS("talk0") || IS("talk1")) talking = IS("talk1"), thinking = false;
    else if (IS("think")) talking = thinking = true;
    else if (IS("mem0") || IS("mem1")) malloc_fail = IS("mem0"), malloc_from = 0;
    else if (IS("bump")) bump = true;
    else if (IS("touch")) hana_wake();
    else if (IS("soc")) set_soc(atof(a));
    else if (IS("odo")) { char h[20]; snprintf(h, sizeof(h), "620e0100%04x", atoi(a)); car_set("743", "220E01", h); }
    else if (IS("yes")) yes_until = sim_ms() + (int64_t)(atof(a) * 1000);
    else if (IS("shake")) shake_force = atof(a);
    else if (IS("zone")) {
        static mg_ble_platform_t phone;
        extern void __wrap_mg_ble_init(const mg_ble_platform_t *p);
        if (!phone.clock_set) __wrap_mg_ble_init(&phone);
        phone.clock_set((sim_epoch0 + sim_ms() / 1000) * 1000, true, (int16_t)atoi(a), false, 0, true);
    }
    else if (IS("scan")) sim_spawn(scan_task, "scan", strdup(a), 1);
    else if (IS("set")) { char tx[12] = "", req[12] = "", h[700] = ""; sscanf(a, "%11s %11s %699s", tx, req, h); car_set(tx, req, h[0] ? h : NULL); }
    else if (IS("ill")) { char tx[12] = "", how = 's', req[12] = ""; sscanf(a, "%11s %c %11s", tx, &how, req); car_ill(tx, how, req); }
    else if (IS("well")) car_ill(a, 0, NULL);
    else if (IS("lose") || IS("shy") || IS("jam")) { char tx[12] = ""; int n = 1; sscanf(a, "%11s %d", tx, &n); if (IS("lose")) car_lose(tx, n); else if (IS("shy")) car_shy(tx, n); else car_jam(tx, n); }
    else if (IS("slow")) { char tx[12] = "", req[12] = ""; int ms = 0; sscanf(a, "%11s %11s %d", tx, req, &ms); car_slow(tx, req, ms); }
    else if (IS("go")) car_go(a);
    else if (IS("swap")) { car_swap(a); s_argv[1] = strdup(a); rec_t = 0; car_clock(); }      /* also when the gadget starts again */
    else if (IS("kbit")) car_kbit = atoi(a);
    else if (IS("volts")) car_volts = atof(a);
    else if (IS("way")) muse_way = atoi(a);
    else if (IS("page")) { uint32_t b = 0; for (char *f = strtok(a, ","); f; f = strtok(NULL, ",")) b |= hana_field(f)->has; hana_want(b, 0); }
    else if (IS("want")) sim_spawn(want_task, "want", strdup(a), 1);
    else if (IS("adapter")) snprintf(adapter_id, sizeof(adapter_id), "%s", a);
    else if (IS("watchpark")) sim_spawn(watchpark_task, "watchpark", NULL, 3);
    else if (IS("phone")) { bool on = atoi(a); hana_update(phone_is, &on); }
    else if (IS("watchsaid")) sim_spawn(watchsaid_task, "watchsaid", NULL, 3);
    else if (IS("loop")) { loop_t *l = calloc(1, sizeof(*l)); int n = 0; sscanf(a, "%lf %39s %n", &l->every, l->name, &n); l->json = strdup(a + n); sim_spawn(loop_task, "loop", l, 3); }
    else if (IS("as")) { char g = 0; double s = -1, t = 0; int run = 1, on = 1, usb = 1, link = 1; sscanf(a, "%c %lf %lf %d %d %d %d %lf", &g, &s, &t, &run, &on, &usb, &link, &shake_force); gear_force = g == '-' ? 0 : g; speed_force = s; rec_t = t; rec_run = run; car_on = on; usb_power = usb; link_up = link; }
    else if (IS("noclock")) clock_ok = false;
    else if (IS("clock")) { sim_epoch0 += atoll(a); clock_ok = true; }
    else if (IS("cmd")) sim_spawn(cmd_task, "cmd", strdup(a), 3);
    else { fprintf(stderr, "what is %s?\n", w); exit(3); }
#undef IS
}
static char *s_rest;                                /* the words that are still to come */
static void plan_desk(void *x) {
    (void)x;
    char *p = strdup(getenv("PLAN")), *s = NULL;
    for (char *w = strtok_r(p, ";", &s); w; w = strtok_r(NULL, ";", &s)) {
        char *e;
        double t = strtod(w, &e) - env("OFFSET", 0) / 1000;
        while (*e == ' ') e++;
        s_rest = w;
        w[strlen(w)] = s && *s ? ';' : 0;               /* whole again, in case the gadget starts itself again meanwhile */
        at((int64_t)(t * 1000));
        if (s && *s) s[-1] = 0;
        s_rest = s;
        char *one = strdup(e);
        word(one);
        free(one);
    }
}
static void plan_watch(void *x) {
    (void)x;
    static const char *const N[] = {"motorTemp", "inverterTemp", "coolantTemp", "brakePedal", "kwhLeft", "soc", "cellVolts", "steeringAngle", "slope", "climb"};
    const char *why;
    double v[200];
    for (;; vTaskDelay(500)) for (int i = 0; i < 10; i++) hana_collect_signal(N[i], 500, 0, v, 200, &why);
}
/* the gadget starts itself again: this process becomes the next start, with the same flash, in the same moment of the same journey */
static void plan_restart(void) {
    static char say[60000], off[40], epoch[40], hours[40];
    int64_t from = sim_ms();
    car_clock();
    plan_after(); nv_save();
    double yes = (double)(yes_until - from) / 1000;
    snprintf(say, sizeof(say), "0 as %c %.3f %.3f %d %d %d %d %.4f;%s0 yes %.1f;%s", gear_force ? gear_force : '-', speed_force, rec_t, rec_run, car_on, usb_power, link_up, shake_force, s_state, yes > 0 ? yes : 0, s_rest ? s_rest : "");
    snprintf(off, sizeof(off), "%lld", (long long)(env("OFFSET", 0) + from)); snprintf(epoch, sizeof(epoch), "%lld", (long long)(sim_epoch0 + from / 1000));
    snprintf(hours, sizeof(hours), "%.6f", env("HOURS", 8) - (double)from / 3.6e6);
    setenv("PLAN", say, 1); setenv("OFFSET", off, 1); setenv("EPOCH", epoch, 1); setenv("HOURS", hours, 1); setenv("KEEP", "1", 1);
    fflush(NULL);
    extern char **environ;
    execve("/proc/self/exe", s_argv, environ);
    abort();
}
static void plan_before(void) {
    off_hook = plan_off;
    restart_hook = plan_restart;
    rec_loop = env("LOOP", 1);
    sim_spawn(driver_task, "driver", NULL, 3);
    flash_total = 64u << 20;                        /* nothing takes the files away here */
    if (env("KEEP", 0)) nv_load();
    lat_ms = (int)env("LAT", 60);
    malloc_from = (size_t)env("SHORT", 0); malloc_fail = malloc_from > 0;      /* from the first moment on, until mem1 */
    gear_force = 'P'; speed_force = 0; rec_run = false;
    usb_power = env("USB", 1); car_on = env("ON", 1); car_kbit = (int)env("KBIT", 500);
    if (env("WATCH", 0)) sim_spawn(plan_watch, "watch", NULL, 1);
}

static const struct { const char *name; void (*before)(void); void (*desk)(void *); int seconds; void (*after)(void); } S[] = {
    {"learn", parked, learn_desk, 120, learn_after}, {"all", parked, all_desk, 210, NULL}, {"codes", parked, codes_desk, 260, strict_after}, {"think", parked, think_desk, 200, NULL}, {"wait", wait_before, wait_desk, 300, NULL},
    {"compare", parked, ba_desk, 420, NULL}, {"compare_off", parked, baoff_desk, 320, NULL}, {"mark", parked, mark_desk, 540, NULL}, {"leave", parked, leave_desk, 1200, NULL}, {"asleep", parked, asleep_desk, 4200, NULL},
    {"clone", clone_before, nothing, 605, rows_after}, {"stop", driving, stop_desk, 1000, NULL}, {"trip", driving, trip_desk, 0, files_after}, {"gps", gps_before, gps_desk, 700, files_after}, {"plan", plan_before, plan_desk, 0, plan_after}, {"chaos", chaos_before, chaos_desk, 3 * 3600, strict_after},
    {"busy", busy_before, busy_desk, 620, asked_after}, {"refused", busy_before, refused_desk, 640, asked_after}, {"unproven", parked, unproven_desk, 151, NULL}, {"shift", parked, shift_desk, 560, strict_after}, {"hurried", parked, hurried_desk, 1081, hurried_after},
};
int main(int argc, char **argv) {
    const char *m = argc > 2 ? argv[2] : "";
    s_argv = argv;
    verbose = argc > 3 ? atoi(argv[3]) : 0;
    sim_epoch0 = (int64_t)env("EPOCH", (double)sim_epoch0);
    if (!env("KEEP", 0) && system("rm -rf fs cmds.txt asked.txt park.txt said.txt muse.txt chat.txt nv.bin && mkdir -p fs")) return 1;
    if (!env("KEEP", 0) && getenv("FOUND") && *getenv("FOUND")) { nvs_handle_t h; nvs_open("", 1, &h); nvs_set_str(h, "car_found", getenv("FOUND")); nvs_close(h); }      /* not new: it has found its car on an earlier day */
    car_load(argv[1]);
    R = cJSON_CreateObject();
    for (size_t i = 0; i < sizeof(S) / sizeof(S[0]); i++) if (!strcmp(S[i].name, m)) {
        if (S[i].before) S[i].before();
        hana_start();
        sim_spawn(S[i].desk, "desk", NULL, 3);
        sim_run((int64_t)(S[i].seconds ? S[i].seconds : env("HOURS", 8) * 3600 + 60) * 1000);
        if (S[i].after) S[i].after();
        char *t = cJSON_PrintUnformatted(R);
        printf("%s\n", t);
        return 0;
    }
    fprintf(stderr, "no such scene\n");
    return 2;
}
