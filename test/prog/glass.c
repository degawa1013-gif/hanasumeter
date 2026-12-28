/* SPDX-License-Identifier: MIT
 * What stands on the glass during a whole evening, second by second: the whole gadget of whole.c (its screen, touch, programs and reading code are the real ones), moved from car to car. For test_evening.py.
 * Usage: glass <recording>, with the environment
 *   PLAN="0 ready;180 off;320 swap rav4.txt;..."   every word happens at its second:
 *     drive [s]        this car's recording plays, from its second s        ready     READY, standing in P (the Leaf)
 *     off              switched off: its computers and its socket           silent    only the computers      answers  they are awake
 *     link0 link1      the adapter's link                                   usb0 usb1 the gadget's USB plug is out, is in
 *     swap FILE        the gadget is in another car                         tap [X Y] a finger on the glass, short
 *     page NAME FILE   Muse sends a page                                    cmd hana.xyz {...}   Muse sends a command
 *     shot NAME        the page that is seen, as NAME.565 (320 x 240, two bytes for a dot)
 *   SECONDS, EPOCH (time on the clock at second 0), KEEP=1 (with the flash of the run before), FOUND=leaf, ZONE (minutes, as the phone has told: 540 is Japan), PHONE=1 (the phone is there, and Muse behind it)
 * Leaves glass.txt: "ms what a person sees", a line for every change; and muse.txt with the answers. When the gadget starts itself again, the evening goes on */
#define main whole_main
#include "whole.c"
#undef main

#include <unistd.h>

static double env(const char *k, double d) { const char *v = getenv(k); return v ? atof(v) : d; }
static char **s_argv;
static char *s_rest;                                /* the words that are still to come */
static double s_from;                               /* how much of the evening is over, in ms, before this start of the gadget */

static const char *all_of_it(void) {               /* what a person sees, and the small label over a page */
    static char o[1000];
    snprintf(o, sizeof(o), "%s", sees());
    if (s_light && u.web && !u.web->hidden && u.tag && !u.tag->hidden) snprintf(o + strlen(o), sizeof(o) - strlen(o), " [label: %s]", u.tag_text->text);
    return o;
}
static void watcher(void *x) {
    (void)x;
    static char was[1000];
    FILE *f = fopen("glass.txt", "a");
    for (;; vTaskDelay(100)) {
        const char *is = all_of_it();
        if (strcmp(is, was) == 0) continue;
        snprintf(was, sizeof(was), "%s", is);
        fprintf(f, "%.0f ", s_from + (double)sim_ms());
        for (const char *p = is; *p; p++) fputc(*p == '\n' ? '/' : *p, f);
        fputc('\n', f);
        fflush(f);
    }
}
static void word(char *w) {
    char *a = strchr(w, ' ');
    if (a) *a++ = 0;
#define IS(x) (strcmp(w, x) == 0)
    if (IS("drive")) { car_on = usb_power = true; drive(a ? atof(a) : 0); rec_loop = env("LOOP", 0); }
    else if (IS("ready")) { car_on = usb_power = true; rec_run = false; ready(); car_set("797", "221304", NULL); }
    else if (IS("off")) car_on = usb_power = false;
    else if (IS("silent") || IS("answers")) car_on = IS("answers");
    else if (IS("usb0") || IS("usb1")) usb_power = IS("usb1");
    else if (IS("link0") || IS("link1")) link_up = IS("link1");
    else if (IS("switchoff")) { ready(); car_set("797", "221304", "62130400fe"); usb_power = false; }
    else if (IS("swap")) { car_swap(a); s_argv[1] = strdup(a); rec_t = 0; car_clock(); }
    else if (IS("tap")) { int px = 100, py = 100; if (a) sscanf(a, "%d %d", &px, &py); tap(px, py); }
    else if (IS("cmd") || IS("page")) {
        FILE *f = fopen("muse.txt", "a");
        char *b = a ? strchr(a, ' ') : NULL;
        if (b) *b++ = 0;
        s_answer[0] = 0;
        if (IS("page")) {
            FILE *g = fopen(b, "r");
            static char code[60000];
            if (!g) { perror(b); exit(3); }
            code[fread(code, 1, sizeof(code) - 1, g)] = 0;
            fclose(g);
            program(SCREEN, a, code);
        } else {
            cJSON *p = cJSON_Parse(b ? b : "{}");
            if (hana_prog_command(a, p, 1, "x")) answered(100); else snprintf(s_answer, sizeof(s_answer), "%s", muse(a, b ? b : "{}"));
            cJSON_Delete(p);
        }
        fprintf(f, "%.0f %s => %s\n", s_from + (double)sim_ms(), a, s_answer);
        fclose(f);
    }
    else if (IS("shot")) { char n[200]; snprintf(n, sizeof(n), "%s.565", a); FILE *f = fopen(n, "wb"); fwrite(hana_prog_pixels(), 2, HANA_W * HANA_H, f); fclose(f); }
    else if (IS("as")) { char g = 0; double s = -1, t = 0; int run = 1, on = 1, usb = 1, link = 1; sscanf(a, "%c %lf %lf %d %d %d %d", &g, &s, &t, &run, &on, &usb, &link); gear_force = g == '-' ? 0 : g; speed_force = s; rec_t = t; rec_run = run; car_on = on; usb_power = usb; link_up = link; }
    else { fprintf(stderr, "what is %s?\n", w); exit(3); }
#undef IS
}
static void phone_here(hana_snap_t *s, const void *a) { (void)a; s->muse = true; }
static void player(void *x) {
    (void)x;
    hana_start();
    if (env("PHONE", 0)) hana_update(phone_here, NULL);
    sim_spawn(watcher, "watcher", NULL, 0);
    char *p = strdup(getenv("PLAN") ? getenv("PLAN") : ""), *s = NULL;
    for (char *w = strtok_r(p, ";", &s); w; w = strtok_r(NULL, ";", &s)) {
        char *e;
        double t = strtod(w, &e) - s_from / 1000;
        while (*e == ' ') e++;
        s_rest = w;
        w[strlen(w)] = s && *s ? ';' : 0;               /* whole again, in case the gadget starts itself again meanwhile */
        at(t);
        if (s && *s) s[-1] = 0;
        s_rest = s;
        char *one = strdup(e);
        word(one);
        free(one);
    }
    for (;;) pass(1000);
}
static void again(void) {                               /* this process becomes the next start of the gadget, in the same moment of the same evening */
    static char say[60000], off[40], epoch[40];
    double now = (double)sim_ms();
    car_clock();
    nv_save();
    snprintf(say, sizeof(say), "0 as %c %.3f %.3f %d %d %d %d;%s", gear_force ? gear_force : '-', speed_force, rec_t, rec_run, car_on, usb_power, link_up, s_rest ? s_rest : "");
    snprintf(off, sizeof(off), "%.0f", s_from + now);
    snprintf(epoch, sizeof(epoch), "%lld", (long long)(sim_epoch0 + (int64_t)now / 1000));
    setenv("PLAN", say, 1); setenv("OFFSET", off, 1); setenv("EPOCH", epoch, 1); setenv("KEEP", "1", 1);
    fflush(NULL);
    extern char **environ;
    execve("/proc/self/exe", s_argv, environ);
    abort();
}
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    s_argv = argv;
    s_from = env("OFFSET", 0);
    sim_epoch0 = (int64_t)env("EPOCH", (double)sim_epoch0);
    if (!env("KEEP", 0) && system("rm -rf fs nv.bin glass.txt muse.txt && mkdir -p fs")) return 1;
    if (env("KEEP", 0)) nv_load();
    if (getenv("FOUND") && *getenv("FOUND") && !env("KEEP", 0)) nvs_set_str(1, "car_found", getenv("FOUND"));
    if (getenv("ZONE")) nvs_set_str(1, "zone", getenv("ZONE"));
    car_load(argv[1]);
    ready();
    rec_run = false;
    lat_ms = (int)env("LAT", 60);
    flash_total = 64u << 20;
    restart_hook = again;
    sim_spawn(player, "player", NULL, 3);
    sim_run((int64_t)(env("SECONDS", 60) * 1000 - s_from));
    nv_save();
    printf("ok\n");
    fflush(NULL);
    _Exit(0);
}
