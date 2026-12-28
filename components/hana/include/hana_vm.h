/* SPDX-License-Identifier: MIT
 * Muse の領域（自分用サーバ）への 1 往復と、ファイルの読み出し、文字での頼みごと。
 * どれも待つので、自分のタスクから呼ぶ（mg_vm＝Muse の命令が来るタスクの中で待つと、返事を運ぶ側が止まる）。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    const char *verb, *path;
    const char *const *headers;   /* 名前, 値, …, NULL（6 組まで） */
    const void *body;             /* NULL: なし */
    size_t body_len;
    void *to;                     /* 返事の置き場所 */
    size_t cap;
    int wait_ms;
    /* 結果 */
    size_t len;                   /* to に入った数 */
    size_t total;                 /* Content-Range に書かれた全体の長さ。0: なし */
    bool over;                    /* cap に入りきらなかった */
} hana_call_t;
enum { HANA_CALL_BUSY = 0, HANA_CALL_CUT = -1, HANA_CALL_TOO_LARGE = -2, HANA_CALL_NO_SESSION = -3, HANA_CALL_LATE = -4 };

bool hana_vm_start(void);
/* 送る中身の 1 切れの長さ */
size_t hana_vm_piece(void);
/* その長さで送れたか。open: 送り始めたとき、道が開いていた */
void hana_vm_sent(size_t piece, size_t len, bool open, bool ok);
/* 頼みごとが 1 つ終わった。返事の無いことが続いたら、つなぎ直させる */
void hana_vm_heard(bool open, bool answered);
/* HTTP の番号か、上の HANA_CALL_*。 */
int hana_vm_call(hana_call_t *r);
/* "workspace/…" を PSRAM に読む。成功なら NULL、*out（終わりに 0 が付く。free する）と *len。だめなら Muse に返せる理由。 */
const char *hana_fetch(const char *path, size_t max, int timeout_ms, char **out, size_t *len);
/* "workspace/…" へ書く（まるごと置き換え。無いフォルダは作られる）。画面の絵を Muse に見せるときはこれで置き、返事に path を書く。成功なら NULL。 */
const char *hana_put(const char *path, const void *data, size_t len, int timeout_ms);
/* 文字で頼み、返事を USB に出す（@muse …）。side: 別の会話の名前（英数字と -）。NULL ならいつもの会話。 */
void hana_say(const char *text, const char *side);
/* 会話の出来事を USB へそのまま流す（1 行 1 件: @muse {"event":"delta.text_append","payload":{…},…}）。side の会話だけ、または NULL でいつもの会話。
 * CONFIG_MUSE_GADGET_BLE_SESSION_MAX_MESSAGE を 32768 以上にしてから使う（最初の 1 件が 17 KB 以上あり、既定の 16384 だと道ごと切れる）。 */
void hana_follow(const char *side, int seconds);
/* USB から文字で頼む（試験用）: "hana_say <会話> <文>" と "hana_follow <会話> <秒>"。会話が - ならいつもの会話。自分の行でなければ false。 */
bool hana_vm_usb(const char *line);
