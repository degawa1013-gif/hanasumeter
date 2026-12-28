/* SPDX-License-Identifier: MIT
 * The simulated car (test/car/sim.c), but with the code that really sends to Muse: components/hana/hana_sync.c. Muse's computer is the folder ./workspace, and uploads.txt says what was written there: second, path, and
 * "over" if there had been a file. chat.txt: what came into the person's chat, with the second. test_car.py: Muse */
#define hana_sync_start sim_sync_start
#define hana_sync_now sim_sync_now
#define hana_sync_ask sim_sync_ask
#define hana_sync_ask_parked sim_sync_ask_parked
#define hana_sync_told sim_sync_told
#include "../sim.c"
#undef hana_sync_start
#undef hana_sync_now
#undef hana_sync_ask
#undef hana_sync_ask_parked
#undef hana_sync_told
#include "cJSON.h"
#include "config_store.h"
#include "noise_control.h"

static char *body;
static size_t body_n;
static noise_ctrl_body_cb_t on_body;
static void *body_ctx;
static bool chat;                           /* this one goes into the person's chat */
int64_t noise_ctrl_req_open_hdr(const char *verb, const char *path, const char *const *headers, bool end, noise_ctrl_body_cb_t b, noise_ctrl_header_cb_t h, void *ctx) {
    (void)verb; (void)headers; (void)end; (void)h;
    body_n = 0; on_body = b; body_ctx = ctx; chat = !strcmp(path, "/chat/stream");
    return 1;
}
int64_t noise_ctrl_req_open(const char *verb, const char *path, const char *const *headers, bool end, noise_ctrl_body_cb_t b, void *ctx) { return noise_ctrl_req_open_hdr(verb, path, headers, end, b, NULL, ctx); }
static void say(void) {
    cJSON *o = cJSON_Parse(body);
    const cJSON *t = cJSON_GetObjectItem(o, "message");
    FILE *f = fopen("chat.txt", "a");
    fprintf(f, "%lld %s\n", (long long)(sim_ms() + offset()), cJSON_IsString(t) ? t->valuestring : "?");
    fclose(f); cJSON_Delete(o);
}
/* the form that upload() writes: path, overwrite, create_parent, file */
static void store(void) {
    char *a = strstr(body, "name=\"path\"\r\n\r\n"), *f = strstr(body, "octet-stream\r\n\r\n"), path[300], cmd[400];
    size_t bound = strcspn(body, "\r");
    if (!a || !f) return;
    a += 15; f += 16;
    snprintf(path, sizeof(path), "%.*s", (int)strcspn(a, "\r"), a);
    snprintf(cmd, sizeof(cmd), "mkdir -p \"$(dirname '%s')\"", path);
    struct stat st;
    bool was = stat(path, &st) == 0;
    if (system(cmd)) return;
    FILE *o = fopen(path, "wb"), *l = fopen("uploads.txt", "a");
    fwrite(f, 1, body_n - (size_t)(f - body) - bound - 6, o);
    fprintf(l, "%.0f %s%s\n", sim_us / 1e6, path, was ? " over" : "");
    fclose(o); fclose(l);
}
bool noise_ctrl_req_send(int64_t id, const void *d, size_t n, bool last, int ms) {
    (void)id; (void)ms;
    body = realloc(body, body_n + n + 1);
    memcpy(body + body_n, d, n);
    body[body_n += n] = 0;
    if (!last) return true;
    if (!muse_way) { on_body(body_ctx, -3, NULL, 0, true); return true; }      /* NOISE_CTRL_REQ_NO_SESSION */
    if (chat) say(); else store();
    if (muse_way != 2) on_body(body_ctx, 200, NULL, 0, true);
    return true;
}
void noise_ctrl_req_cancel(int64_t id) { (void)id; }
bool noise_ctrl_is_connected(void) { return true; }
const char *identity_paired_node_id(void) { return "node"; }
int config_key_lookup(const char *k) { (void)k; return CONFIG_KEY_FOUND; }
int64_t vm_api_parse_http_date(const char *s) { (void)s; return 0; }
uint32_t esp_random(void) { return (uint32_t)rand(); }
size_t hana_vm_piece(void) { return 4352; }
void hana_vm_sent(size_t a, size_t b, bool c, bool d) { (void)a; (void)b; (void)c; (void)d; }
void hana_vm_heard(bool a, bool b) { (void)a; (void)b; }
int hana_vm_call(hana_call_t *r) {          /* only whether the file is there; the first time there is no answer, as from a telephone that sleeps */
    static int calls;
    struct stat st;
    return !calls++ ? HANA_CALL_LATE : stat(r->path, &st) ? 404 : 206;
}
