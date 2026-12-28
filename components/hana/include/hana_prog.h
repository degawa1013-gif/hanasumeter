/* SPDX-License-Identifier: MIT
 * Muse が書いたプログラム（画面と、裏で動くもの）を受け取り、試し、動かし、覚えておく。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cJSON.h"
#include "noise_control.h"

bool hana_prog_start(void);
/* すぐ済む仕事を 1 つ片づける（見張りのタスクから）。無ければ wait_ms まで待つ。false: プログラムは使えない（待っていない） */
bool hana_prog_clerk(int wait_ms);
void hana_prog_nudge(void);                             /* hana_prog_clerk() の待ちを切り上げさせる */
void hana_prog_flush(void);                             /* 電源を切る前に、ためているものを書く（見張りのタスクから） */
/* Muse の命令 hana.screen・hana.program・hana.data。違う名前なら false。答えはあとで別のタスクから。id が NULL なら USB へ出す */
bool hana_prog_command(const char *name, const cJSON *params, noise_ctrl_session_generation_t gen, const char *id);
void hana_prog_status(cJSON *to);                       /* hana.status に足す */
int hana_prog_screens(void);                            /* Muse が作った画面の数 */
void hana_prog_select(int screen);                      /* 指でページを送った。-1: 標準 */
void hana_prog_touch(int kind, int x, int y);           /* 0 触れた 1 動いた 2 離した 3 軽く押した 4 長押し */
void hana_prog_fresh(void);                             /* 車の新しい値を読んだ */
void hana_prog_dark(bool dark);                         /* 画面が消えている */
const uint16_t *hana_prog_pixels(void);                 /* 320×240 RGB565 */
bool hana_prog_drags(void);                 /* 見せている画面が、指の動きを自分で使う */
uint32_t hana_prog_needs(void);                         /* the values of the car the page that is seen uses (HANA_HAS_*) */
bool hana_prog_demo(void);                              /* 見本の値だと、いま札を出すとき（20 秒ごとに 4 秒。出したままだと、作った画面の肝心な所が隠れる） */
bool hana_prog_usb(const char *line);                   /* USB から: hana_js… */

/* hana_main.c: 生の読み取り（読むタスクが順に送る） */
int hana_raw_add(const char *ecu, const char *req, double every_s, void *ctx, const char **why);
void hana_raw_remove(int id);
void hana_raw_remove_all(const void *ctx);
void hana_prog_raw_done(void *ctx, int id, const uint8_t *d, int n, const char *why);   /* 返事が来た */
/* hana_main.c: a full-screen notice of a program, or of the gadget itself where it isn't an alert. title NULL: what has been said this way is taken back; from HANA_SAYS only what the gadget has said itself, and from anybody
 * else never that */
#define HANA_SAYS "the gadget"               /* no program can have this name: there is a blank in it */
void hana_notify(const char *title, const char *text, bool sound, bool shake, float seconds);
void hana_notify_from(const char *who, const char *title, const char *text, bool sound, bool shake, float seconds);

/* hana_ui.c */
void hana_ui_screen_dirty(int x0, int y0, int x1, int y1);   /* 画面のメモリのここが変わった */
void hana_ui_screen_broken(const char *why);            /* 動いていた画面が止まった */
void hana_ui_screen_working(bool on);                   /* Muse の画面を試している最中 */
void hana_ui_show_screen(int screen);                   /* この画面のページへ。-1: 標準 */
bool hana_ui_on_program(void);                          /* Muse の画面のページが出ているか */
void hana_ui_step(int by);                              /* ページを送る */
void hana_ui_brightness(int percent);                   /* 今の画面の間だけの明るさ */
uint16_t *hana_ui_picture(void);                        /* いま見えている絵（c2d_free_mem する） */
