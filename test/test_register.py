#!/usr/bin/env python3
"""Muse への登録（link.register）の大きさを測る。8,190 バイトを 1 でも超えると、機器ごと登録されなくなる。
SDK の本物の関数を noise_control.cpp から切り出し、hana_control.inc といっしょに PC で動かす。要: gcc、build.sh で 1 度組んだあと"""
import json, os, pathlib, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parents[1]
SDK = pathlib.Path(os.environ.get("MUSE_SDK", pathlib.Path.home() / "dev/muse-gadget-sdk-hana")) / "esp32"
BUILDS = pathlib.Path.home() / ".cache/hanasumeter"
CONFIG = next((c for c in (BUILDS / "ble-public/config", BUILDS / "ble-public-bench-emulate/config", BUILDS / "ble-private/config") if c.exists()), BUILDS)      # a build without a token first: this test has no business with one
LIMIT = 8190
if not (SDK / "main/noise_control.cpp").exists() or CONFIG == BUILDS:
    print("skipped: needs the SDK and a firmware built once (PUBLIC=1 ./build.sh)")
    sys.exit(os.environ.get("MUST_RUN") == "1")
SRC = (SDK / "main/noise_control.cpp").read_text()


def function(sig, text):
    i = text.index(sig)
    # skip forward declarations
    while True:
        b = text.index("{", i); semi = text.find(";", i)
        if semi != -1 and semi < b:
            i = text.index(sig, semi); continue
        break
    depth, j = 0, b
    in_s = in_c = None
    while True:
        c = text[j]
        two = text[j:j+2]
        if in_c == "//":
            if c == "\n": in_c = None
        elif in_c == "/*":
            if two == "*/": in_c = None; j += 1
        elif in_s:
            if c == "\\": j += 1
            elif c == in_s: in_s = None
        elif two in ("//", "/*"): in_c = two; j += 1
        elif c in "\"'": in_s = c
        elif c == "{": depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0: return text[i:j+1]
        j += 1


fns = ("static cJSON *string_param(", "static void add_command(", "static void add_register_metadata_string(",
       "static void add_register_boot(", "static char *build_register_json(", "static void queue_result(")


def build(W):
    (W / "h.cpp").write_text(r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "sdkconfig.h"
extern "C" {
#include "cJSON.h"
}
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define pdMS_TO_TICKS(ms) (ms)
#define pdTRUE 1
#include "register_family.h"
#include "reset_reason.h"
esp_reset_reason_t esp_reset_reason(void) { return ESP_RST_POWERON; }
#include "noise_control.h"
struct pending_result { noise_ctrl_session_generation_t session_generation; char *request_id; cJSON *result; int64_t queued_us; };
static int64_t esp_timer_get_time(void) { return 123456000000LL; }
static std::vector<pending_result> results;
static auto *s_result_q = &results;
static int xQueueSend(std::vector<pending_result> *q, pending_result *p, int) { q->push_back(*p); return pdTRUE; }
struct esp_app_desc_t { char version[32]; };
static const esp_app_desc_t desc = {"1.0.0+gdfff3ea5.dirty"};
static const esp_app_desc_t *esp_app_get_description() { return &desc; }
static const char *s_node_id = "gadget-a1b2c3", *s_display_name = "MuseGadget-A1B2C3";
static char s_wifi_ssid[33] = "", s_register_req_id[40];
static void copy_wifi_ssid(char *out, size_t cap) { snprintf(out, cap, "%s", s_wifi_ssid); }
static void make_uuid(char *out, size_t cap) { snprintf(out, cap, "0123abcd-0123-4567-89ab-0123456789ab"); }
#include "hana_control.h"
''' + "\n".join(function(f, SRC) for f in fns).replace("PRODUCT_CONTROL_REGISTER_COMMANDS(commands);", "PRODUCT_CONTROL_REGISTER_COMMANDS(commands); if (PAD) add_command(commands, \"x\", std::string(PAD, 'x').c_str(), nullptr, nullptr);").replace("static char *build_register_json(void) {", "static int PAD;\nstatic char *build_register_json(void) {") + r'''
#include "hana_control.inc"
int main(int argc, char **argv) {
    char *r = build_register_json();
    if (!r) { puts("DOES NOT FIT: the gadget would never register"); return 1; }
    FILE *f = fopen(argv[1], "w"); fputs(r, f); fclose(f);
    size_t now = strlen(r); int left = 0;
    for (PAD = 1; PAD < 9000 && (r = build_register_json()); PAD++) { left = (int)(strlen(strstr(r, "\"x\":")) , PAD); cJSON_free(r); }
    printf("link.register: %zu bytes; one more command could have a description of %d bytes\n", now, left);
}
''')


with tempfile.TemporaryDirectory() as d:
    W, cj = pathlib.Path(d), ROOT / "managed_components/espressif__cjson/cJSON"
    build(W)
    inc = ["-I", CONFIG, "-I", cj, "-I", SDK / "main", "-I", ROOT / "components/hana/integration", "-I", ROOT / "components/hana/include", "-I", SDK / "tests/link_fakes"]
    subprocess.run(["gcc", "-c", cj / "cJSON.c", "-o", W / "cJSON.o"], check=True)
    subprocess.run(["g++", "-std=c++17", "-w", *inc, W / "h.cpp", W / "cJSON.o", "-Wl,--unresolved-symbols=ignore-all", "-o", W / "h"], check=True)
    r = subprocess.run([W / "h", W / "register.json"], capture_output=True, text=True)
    if r.returncode: sys.exit("登録が大きすぎる: " + r.stdout)
    text = (W / "register.json").read_bytes()
    for n, c in json.loads(text)["params"]["commands_v2"].items():
        print(f"  {n:16s} {len(json.dumps({n: c}, ensure_ascii=False, separators=(',', ':')).encode()) - 1:5d}")
    print(f"全体 {len(text)} バイト（{LIMIT} まで。残り {LIMIT - len(text)}）")
    sys.exit(len(text) > LIMIT)
