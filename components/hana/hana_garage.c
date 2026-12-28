/* SPDX-License-Identifier: MIT */
#include "hana_garage.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "hana.h"
#include "hana_vm.h"
#include "nvs.h"

static const char *TAG = "hana.garage";
/* a name for each: "auto", the built-in ones, and two places in the flash */
static const char *const BUILT[HANA_BUILTS] = {"leaf", "standard", "standard29"};
typedef struct { char now[12], was[12], found[12]; } choice_t;      /* found: what "auto" has found this car to be. A new gadget knows nothing: it begins with the official numbers, which any car may be asked */
static choice_t s = {"auto", "", "standard"};
static char s_used[12];                             /* what this start really runs with */
static HANA_FAR char s_trouble[160];                         /* what was wrong with the one that should have been used */

static uint32_t hash(const char *t, size_t n) { uint32_t h = 2166136261u; while (n--) h = (h ^ (uint8_t)*t++) * 16777619u; return h; }
static bool stored(const char *what) { return strcmp(what, "a") == 0 || strcmp(what, "b") == 0; }
static void file_of(char out[16], const char *what) { snprintf(out, 16, "car-%.1s.tsv", what); }

static bool known(const char *what) {
    for (int i = 0; i < HANA_BUILTS; i++) if (strcmp(what, BUILT[i]) == 0) return true;
    return stored(what) || strcmp(what, "auto") == 0;
}
static void load_choice(void) {
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READONLY, &h) != ESP_OK) return;
    const struct { const char *key; char *to; } K[] = {{"car_now", s.now}, {"car_was", s.was}, {"car_found", s.found}};
    for (int i = 0; i < 3; i++) { char t[12]; size_t n = sizeof(t); if (nvs_get_str(h, K[i].key, t, &n) == ESP_OK && (known(t) || (i == 1 && !t[0]))) snprintf(K[i].to, 12, "%s", t); }
    /* Nothing has been found yet, but the last values of a Leaf lie there: 0.5.0 left them, which knew no other car and didn't say which one it was in. Such a gadget isn't new: it goes on in its Leaf, without the
     * questions to an unknown car and the restart after them, and its programs find the computers they know */
    char t[12];
    uint8_t last[64];
    size_t n = sizeof(t), k = sizeof(last);
    if (nvs_get_str(h, "car_found", t, &n) != ESP_OK && nvs_get_blob(h, "last", last, &k) == ESP_OK) snprintf(s.found, sizeof(s.found), "leaf");
    nvs_close(h);
    if (stored(s.found) || strcmp(s.found, "auto") == 0) snprintf(s.found, sizeof(s.found), "standard");
}
static void save_choice(const choice_t *c, const char *slot, uint32_t sum) {
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_str(h, "car_now", c->now);
    nvs_set_str(h, "car_was", c->was);
    nvs_set_str(h, "car_found", c->found);
    if (slot) { char k[8]; snprintf(k, sizeof(k), "car_%.1s", slot); nvs_set_u32(h, k, sum); snprintf(k, sizeof(k), "home_%.1s", slot); nvs_erase_key(h, k); }
    nvs_commit(h);
    nvs_close(h);
    s = *c;
}
static char *stored_text(const char *what, size_t *n, const char **why) {
    char f[16], k[8];
    uint32_t sum = 0;
    nvs_handle_t h;
    file_of(f, what);
    snprintf(k, sizeof(k), "car_%.1s", what);
    if (nvs_open(HANA_NVS, NVS_READONLY, &h) == ESP_OK) { nvs_get_u32(h, k, &sum); nvs_close(h); }
    char *t = hana_file_read(f, n);
    if (!t) *why = "it is gone from the storage";
    else if (hash(t, *n) != sum) { *why = "it was damaged in the storage"; free(t); t = NULL; }
    return t;
}
static hana_pack_t *open_car(const char *what, const char **why) {
    if (strcmp(what, "auto") == 0) what = s.found;
    for (int i = 0; i < HANA_BUILTS; i++) if (strcmp(what, BUILT[i]) == 0) { *why = "out of memory"; return hana_pack_built((hana_built_t)i); }
    size_t n = 0;
    char *t = stored_text(what, &n, why);
    hana_pack_t *p = t ? hana_pack_read(t, n, why) : NULL;
    free(t);
    return p;
}

/* ---- the make ---- */

static bool s_make_sure;
static void make_of(char out[16]) { snprintf(out, 16, "%.*s", (int)strcspn(hana_pack()->id, "-"), hana_pack()->id); }
/* every make the driver has confirmed, not only the last one: a family with a Toyota and a Volkswagen changes the file again and again */
static bool make_there(const char *all, const char *m) {
    size_t k = strlen(m);
    for (const char *p = all; *p; p += strcspn(p, " "), p += *p == ' ') if (strcspn(p, " ") == k && memcmp(p, m, k) == 0) return true;
    return false;
}
static void make_load(void) {
    char m[16], t[128] = "";
    size_t n = sizeof(t);
    nvs_handle_t h;
    if (nvs_open(HANA_NVS, NVS_READONLY, &h) != ESP_OK) return;
    if (nvs_get_str(h, "make", t, &n) != ESP_OK) t[0] = 0;
    nvs_close(h);
    make_of(m);
    s_make_sure = make_there(t, m);
    hana_make_known(s_make_sure);
}
void hana_garage_make_back(void) { hana_make_known(s_make_sure); }
void hana_garage_make_sure(void) {
    char m[16], t[128] = "";
    size_t n = sizeof(t);
    nvs_handle_t h;
    hana_make_known(true);
    if (s_make_sure || !stored(s_used)) return;
    s_make_sure = true;
    make_of(m);
    hana_event("the driver says the make is %s", m);
    if (nvs_open(HANA_NVS, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_get_str(h, "make", t, &n) != ESP_OK) t[0] = 0;
    if (strlen(t) + strlen(m) + 2 > sizeof(t)) t[0] = 0;
    snprintf(t + strlen(t), sizeof(t) - strlen(t), "%s%s", t[0] ? " " : "", m);
    nvs_set_str(h, "make", t);
    nvs_commit(h);
    nvs_close(h);
}
void hana_garage_name(char *out, size_t cap) {
    char make[16] = "", words[64];
    const char *w = hana_pack()->standard ? HANA_T("Any car with standard OBD", "標準の OBD に答える車") : hana_pack()->words;
    if (stored(s_used)) {
        make_of(make);
        size_t k = strlen(make);
        if (strncasecmp(w, make, k) == 0 && w[k] == ' ') w += k + 1;                 /* not twice */
        for (char *c = make; *c; c++) *c = (char)toupper((unsigned char)*c);
    }
    hana_note_clean(words, sizeof(words), w);        /* cut between two letters */
    snprintf(out, cap, "%s%s%s", make, make[0] ? "\n" : "", words);
}

void hana_garage_start(void) {
    load_choice();
    const char *why = "";
    const char *const TRY[] = {s.now, s.was[0] ? s.was : "auto", "auto", "standard"};
    for (int i = 0; i < 4; i++) {
        hana_pack_t *p = open_car(TRY[i], &why);
        if (!p) {
            if (i == 0) { snprintf(s_trouble, sizeof(s_trouble), "the car file that was in use can't be read any more: %.100s", why); hana_event("the car file can't be used: %.45s", why); }
            continue;
        }
        hana_pack_use(p);
        snprintf(s_used, sizeof(s_used), "%s", TRY[i]);
        break;
    }
    make_load();
    hana_pack_elsewhere("");                        /* makes its list now, while nobody else is running */
    ESP_LOGI(TAG, "car: %s (%s), %d computers, %d numbers, %d names, %u KB", hana_pack()->id, s_used, hana_pack()->ecus, hana_pack()->knowns, hana_pack()->named, (unsigned)(hana_pack()->bytes / 1024));
}
bool hana_garage_auto(void) { return strcmp(s_used, "auto") == 0; }
bool hana_garage_loaded(void) { return stored(s_used); }

static const char *change(choice_t c, const char *slot, uint32_t sum) {
    if (strcmp(c.now, s.now) != 0) snprintf(c.was, sizeof(c.was), "%s", s.now);
    save_choice(&c, slot, sum);
    hana_restart("another car file");
    return NULL;
}
const char *hana_garage_load(const char *what) {
    static HANA_FAR char why[200];
    choice_t c = s;
    if (!what || !*what) return "which one? text: the path of a car file in the workspace, or leaf, standard (any car with standard OBD) or auto (the gadget finds out by itself)";
    if (!stored(what) && known(what)) {
        if (strcmp(what, s_used) == 0) return "this one is in use already";
        snprintf(c.now, sizeof(c.now), "%s", what);
        return change(c, NULL, 0);
    }
    char *t = NULL;
    size_t n = 0;
    const char *err = hana_fetch(what, HANA_PACK_BYTES, 40000, &t, &n);
    hana_pack_t *p = err ? NULL : hana_pack_read(t, n, &err);
    if (!p) { snprintf(why, sizeof(why), "%s", err); heap_caps_free(t); return why; }
    /* The file of a car that is built in: the built-in one knows more (what this car has answered before, its trouble codes), so nothing is loaded over it. A changed one can be tried under an id of its own */
    const char *own = strcmp(p->id, "nissan-leaf-ze1") == 0 ? "leaf" : strcmp(p->id, "standard-obd") == 0 ? "standard" : NULL;
    hana_pack_free(p);
    if (own) {
        heap_caps_free(t);
        if (!stored(s_used) && strcmp(hana_pack()->id, *own == 'l' ? "nissan-leaf-ze1" : "standard-obd") == 0) return "this car is built in and in use: there is nothing to load. To try a changed file, give it an id of its own in its car line";
        snprintf(c.now, sizeof(c.now), "%s", own);
        return change(c, NULL, 0);
    }
    uint32_t sum = hash(t, n);
    size_t have = 0;
    const char *slot = strcmp(s.now, "a") == 0 || (strcmp(s.now, "b") != 0 && strcmp(s.was, "a") == 0) ? "b" : "a";      /* the one in use and the one before it stay */
    char *old = stored(s_used) ? stored_text(s_used, &have, &err) : NULL, f[16];
    bool same = old && have == n && memcmp(old, t, n) == 0;
    free(old);
    file_of(f, slot);
    bool ok = same || hana_file_write(f, t, n);
    heap_caps_free(t);
    if (same) return "this file is in use already";
    if (!ok) return "the gadget could not store the file";
    snprintf(c.now, sizeof(c.now), "%s", slot);
    return change(c, slot, sum);
}
const char *hana_garage_back(void) {
    if (!s.was[0]) return "there is no car file before this one";
    const char *why;
    hana_pack_t *p = open_car(s.was, &why);
    if (!p) { static HANA_FAR char t[160]; snprintf(t, sizeof(t), "the one before can't be used: %.120s", why); return t; }
    hana_pack_free(p);
    choice_t c = s;
    snprintf(c.now, sizeof(c.now), "%s", s.was);
    return change(c, NULL, 0);
}
static void to_the_pc(const char *which) { if (hana_rehearsal()) { printf("@hana_fake the car on the PC is another one (%s): starting again with its file. Then send hana_fake=1 once more\n", which); fflush(stdout); } }
void hana_garage_found(hana_built_t which) {
    choice_t c = s;
    if (strcmp(s.now, "auto") == 0 && strcmp(s.found, BUILT[which]) == 0) return;
    if (strcmp(s.now, "auto") != 0) { snprintf(c.was, sizeof(c.was), "%s", s.now); snprintf(c.now, sizeof(c.now), "auto"); }      /* the loaded file's car isn't here. It is found again when the gadget comes back to it */
    snprintf(c.found, sizeof(c.found), "%s", BUILT[which]);
    hana_event("this is another kind of car: %s", BUILT[which]);
    to_the_pc(BUILT[which]);
    save_choice(&c, NULL, 0);
    hana_restart("another kind of car");
}

/* ---- the car of a loaded file, when the gadget comes back to it ---- */
static const char *place(int i) { const char *first = stored(s.now) ? s.now : stored(s.was) ? s.was : "a"; return !i ? first : *first == 'a' ? "b" : "a"; }
static size_t home_read(const char *slot, hana_home_t *h) {
    char k[8];
    size_t n = sizeof(*h);
    nvs_handle_t f;
    snprintf(k, sizeof(k), "home_%.1s", slot);
    if (nvs_open(HANA_NVS, NVS_READONLY, &f) != ESP_OK) return 0;
    if (nvs_get_blob(f, k, h, &n) != ESP_OK || n != sizeof(*h) || memchr(h->tx, 0, sizeof(h->tx)) == NULL || memchr(h->rx, 0, sizeof(h->rx)) == NULL || memchr(h->req, 0, sizeof(h->req)) == NULL) n = 0;
    nvs_close(f);
    return n;
}
bool hana_garage_home(int i, hana_home_t *h) { return i < 0 ? stored(s_used) && home_read(s_used, h) : i < 2 && strcmp(place(i), s_used) != 0 && home_read(place(i), h); }
void hana_garage_home_off(void) {
    char k[8];
    nvs_handle_t f;
    snprintf(k, sizeof(k), "home_%.1s", s_used);
    if (!stored(s_used) || nvs_open(HANA_NVS, NVS_READWRITE, &f) != ESP_OK) return;
    nvs_erase_key(f, k);
    nvs_commit(f);
    nvs_close(f);
}
void hana_garage_home_is(const hana_home_t *h) {
    hana_home_t was;
    char k[8];
    nvs_handle_t f;
    if (hana_rehearsal() || !stored(s_used) || home_read(s_used, &was)) return;      /* the first car after it was loaded. In a second one of the same kind the file may stay in use, too: that doesn't make it the second one's */
    snprintf(k, sizeof(k), "home_%.1s", s_used);
    if (nvs_open(HANA_NVS, NVS_READWRITE, &f) != ESP_OK) return;
    nvs_set_blob(f, k, h, sizeof(*h));
    nvs_commit(f);
    nvs_close(f);
}
bool hana_garage_home_again(int i) {
    choice_t c = s;
    const char *why = "";
    hana_pack_t *p = open_car(place(i), &why);
    if (!p) return false;                                /* the file is gone or damaged: the official numbers will do */
    to_the_pc(p->id);
    hana_pack_free(p);
    snprintf(c.now, sizeof(c.now), "%s", place(i));
    hana_event("this is the car of the loaded file again");
    change(c, NULL, 0);
    return true;
}

char *hana_garage_text(size_t *n) {
    const char *why, *what = strcmp(s_used, "auto") == 0 ? s.found : s_used;
    for (int i = 0; i < HANA_BUILTS; i++) if (strcmp(what, BUILT[i]) == 0) {
        const char *t = hana_pack_built_text((hana_built_t)i);
        *n = strlen(t);
        char *o = heap_caps_malloc(*n + 1, MALLOC_CAP_SPIRAM);
        return o ? memcpy(o, t, *n + 1) : NULL;
    }
    return stored_text(what, n, &why);
}
char *hana_garage_manual(const char *doc, size_t *n) {
    static const char HERE[] = "<!-- names -->\n", FROM[] = "<!-- leaf -->\n", TO[] = "<!-- /leaf -->\n";
    const char *at = strstr(doc, HERE), *a = strstr(doc, FROM), *b = a ? strstr(a, TO) : NULL;
    size_t cap = strlen(doc) + 60 * 1024, k = 0;
    char *o = heap_caps_malloc(cap, MALLOC_CAP_SPIRAM);
    if (!o || !at) { heap_caps_free(o); return NULL; }
    at += sizeof(HERE) - 1;
    memcpy(o, doc, k = (size_t)(at - doc));
    k += hana_pack_words(hana_pack(), o + k, cap - k - strlen(at) - 1);
    if (!a || !b || a < at || hana_pack()->proven) { strcpy(o + k, at); k += strlen(at); }
    else {
        memcpy(o + k, at, (size_t)(a - at));
        k += (size_t)(a - at);
        strcpy(o + k, b + sizeof(TO) - 1);
        k += strlen(o + k);
    }
    *n = k;
    return o;
}
void hana_garage_numbers(char out[32], bool before) {
    const char *id = hana_pack()->id, *which = before ? "-1" : "";
    if (hana_pack()->proven) snprintf(out, 32, "numbers%s.txt", which);
    else snprintf(out, 32, "num-%08" PRIx32 "%s.txt", hash(id, strlen(id)), which);
}
void hana_garage_tell(cJSON *o) {
    const hana_pack_t *p = hana_pack();
    cJSON *c = cJSON_AddObjectToObject(o, "car");
    cJSON_AddStringToObject(c, "id", p->id);
    cJSON_AddStringToObject(c, "words", p->words);
    cJSON_AddStringToObject(c, "kind", p->kind);
    cJSON_AddStringToObject(c, "file", stored(s_used) ? "loaded" : strcmp(s_used, "auto") == 0 ? "built in, chosen by the gadget itself" : "built in");
    if (stored(s_used)) {
        char f[64];
        snprintf(f, sizeof(f), "cars/%.40s.car.tsv", p->id);
        cJSON_AddStringToObject(c, "hanadata_reads_the_record_with", f);     /* it goes by the id: that may be another file than the one loaded */
    }
    if (s_trouble[0]) cJSON_AddStringToObject(c, "trouble", s_trouble);
    if (s.was[0]) cJSON_AddStringToObject(c, "before_this", stored(s.was) ? "another loaded file (action back)" : s.was);
}
