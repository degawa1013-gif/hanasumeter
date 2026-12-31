/* SPDX-License-Identifier: MIT
 * ハナスメーターの本体。SDK は変えず、起動・状態表示・設定用の 1 行命令だけを
 * リンク時に差し替えて相乗りする（CMakeLists.txt の --wrap）。 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "hana_csv.h"
#include "hana_rules.h"
#include "hana_trend.h"

#define HANA_VERSION "0.6.4"
#define HANA_REMOTE_DIR "workspace/hana-log"
#define HANA_NVS "leaf"          /* the drawer in the flash where the settings lie. It has had this name since the first car, and keeps it: under another one every gadget would forget them */

typedef enum { HANA_LINK_SEARCH, HANA_LINK_WAIT, HANA_LINK_CAR_OFF, HANA_LINK_READING, HANA_LINK_UNSUPPORTED } hana_link_t;

#define HANA_HISTORY 300   /* 出力のグラフ（1 点 = 1 回の読み取り） */

#define HANA_ALERT_MS 20000   /* お知らせを出しておく長さ */
typedef struct { char big[48], say[HANA_SAY_MAX]; int ms; bool sound, shake; char who[17]; } hana_notice_t;      /* it fills the screen for so long; whether it beeps, or shakes */
typedef struct {
    hana_values_t v;
    int64_t read_ms;        /* 最後に読めた時刻（起動から）。0: まだ */
    time_t read_at;
    hana_link_t link;
    hana_state_t state;
    char trip[24];
    double obd_volts;       /* 車 OFF のあいだにアダプタで測った 12V */
    bool muse, wifi, usb;
    int battery;            /* %、-1: 不明 */
    int queued;             /* まだ送っていないファイル */
    time_t sent_at;
    char last_error[48];
    /* 頼まれた計測 */
    int64_t rec_until_ms;   /* 0: していない */
    int rec_every_s;
    char rec_items[48];
    char rec_label[49];
} hana_snap_t;

typedef struct {
    int interval_s;     /* 走行中に読む間隔 */
    int segment_s;      /* 1 ファイルの長さ = 送る間隔 */
    int brightness;     /* % */
    int battery_min;    /* USB の電気がないとき、本体の電池で待つ分 */
    int volume;         /* 返事の声の大きさ（%） */
    char show[5][12];   /* 標準の画面に出す値。1 つ目を大きく */
    /* ここから後ろは、あとから足した項目（前の版の保存には無いので、初期値になる） */
    int refresh_ms;     /* 走行中、画面のために読む間隔。0: interval_s と同じ */
    int screen_off_min; /* 車が OFF になってから画面を消すまでの分。0: 消さない */
    char lang[4];       /* "ja", "en", "": the gadget finds out (hana_main.c, taste_now) */
    uint8_t miles, fahrenheit;
} hana_config_t;

void hana_start(void);
void hana_get(hana_snap_t *out);
void hana_config_get(hana_config_t *out);
/* Muse の命令。返りは malloc した JSON。すぐ返る。Programs on the gadget call it, too, by themselves and as often as they like */
char *hana_command(const char *name, const char *params_json);
/* the same from Muse itself (or from the USB): a person stands behind it. It counts as somebody doing something with the car, and may forget the adapter */
char *hana_command_of_muse(const char *name, const char *params_json);
void hana_someone(void);                     /* somebody is doing something with the car: a parked one is read again as if it had just stopped */

/* hana_ui.c fetches what has to be told, one at a time, when it can really be seen. false: there is nothing */
bool hana_alert_next(hana_notice_t *out);     /* an alert of the gadget (hana_rules.h) that nobody has seen yet */
bool hana_notice_next(hana_notice_t *out);    /* what a program says (hana_notify). ms 0: it takes back what it has said */
/* 状態の書き換え（hana_main.c の鍵の中で f を呼ぶ）。 */
void hana_update(void (*f)(hana_snap_t *s, const void *arg), const void *arg);
/* 画面が使っている値（HANA_HAS_*）。ふだん 1 分ごとの値も、使っている間は細かく読む。 */
bool hana_odo_goes_on(void);                 /* the odometer stands where this car's stood last, or a little further */
void hana_raw_forget(void);                  /* 別の車: 「この車で返事をもらった要求」を忘れる */
void hana_want(uint32_t has, int refresh_ms);   /* refresh_ms: 動いているプログラムが望む読む間隔。0: 決めない */
/* 直近 seconds 秒の値と、今回の走行の集計。 */
size_t hana_history(const char *key, double seconds, hana_point_t *out, size_t cap);
void hana_totals(hana_totals_t *out);
/* 触った・Muse に頼まれた: 車 OFF とみなしていても 1 回確かめる。 */
void hana_soon(void);                        /* 読んでいる最中なら、次の周回をすぐ始める。眠っている車は起こさない */
void hana_wake(void);
/* Is the car parked? A proven car says so itself (gear and speed). In every other no file is believed: the standard speed must be 0, the motion sensor still, and the driver must have
 * touched "parked" on the gadget. Whatever moves the car ends that */
bool hana_park_by_hand(void);                /* this car needs the driver's word */
void hana_park_ask(int seconds);             /* put the question on the screen for so long */
bool hana_park_asked(void);                  /* hana_ui.c: show it? */
const char *hana_park_useless(void);         /* why there is no point in asking the driver right now (the car moves). NULL: there is */
void hana_park_yes(void);                    /* hana_ui.c: the driver has touched the button */
bool hana_park_told(void);                   /* the driver's word still holds */
bool hana_rolls(void);                       /* it is being read, and it doesn't stand */
void hana_restart(const char *why);          /* close everything, then start again, in about three seconds */
/* 揺れた: ドアが開いて車が起きたかもしれない。空振りが続くほど間を空けて確かめる。 */
void hana_shake(void);

/* hana_store.c: 本体フラッシュの待ち行列 */
bool hana_store_init(void);
void hana_store_settle(void);               /* 前の持ち主の分が消え終わるまで待つ。書く前に */
bool hana_store_append(const char *trip, const char *row, size_t len);
void hana_store_close(void);                 /* 書いている 1 本を送れる状態にする */
int hana_store_count(void);
char *hana_store_newest(void);               /* 確認用: 書いている途中も含めて最後の 1 本。free する */
bool hana_store_put(const char *remote_name, const char *data, size_t len);   /* 1 本まるごと */
/* いちばん古い 1 本。data は free する。 */
bool hana_store_oldest(char *name, size_t cap, char **data, size_t *len);
void hana_store_done(const char *name);
/* 消えては困る小さなファイル（画面のプログラムなど）。読んだものは free する。 */
bool hana_file_write(const char *name, const void *data, size_t len);
char *hana_file_read(const char *name, size_t *len);
bool hana_file_remove(const char *name);
bool hana_file_rename(const char *from, const char *to);
long hana_file_size(const char *name);       /* 無ければ -1 */
/* the bytes of all files (prefix ""), or of those whose name begins so and has no dot: "f-" are the copies of fetched files (f-1a2b3c4d), and never a program (f-gauge@1.js) */
size_t hana_file_total(const char *prefix, char *oldest, size_t cap);

/* hana_sync.c */
void hana_sync_start(void);
void hana_sync_now(void);
/* Muse の会話に、記録係からの一言として送る（返事は Muse アプリに出る）。送れるまで 10 分待つ。 */
void hana_sync_ask(const char *text);
/* The same for something that has time but needs a car that stands: it waits as long as it takes, and not a moment on the road. Its number, 0: something else is waiting to be sent, so try again later */
uint32_t hana_sync_ask_parked(const char *text);
int hana_sync_told(uint32_t no);             /* 1: Muse has got it / 0: it still waits / -1: another one has taken its place */

/* hana_voice.c: 音と会話 */
typedef enum {
    HANA_TALK_IDLE, HANA_TALK_LISTENING, HANA_TALK_THINKING, HANA_TALK_SPEAKING, HANA_TALK_NO_PHONE, HANA_TALK_ERROR, HANA_TALK_NO_MIC,
    HANA_TALK_BUFFERING,
} hana_talk_t;
void hana_voice_start(void);
void hana_beep(void);                        /* お知らせの音と振動 */
void hana_tone(int hz, int ms, double volume);   /* volume 0〜1（設定の音量に掛ける） */
void hana_vibrate(int ms);
void hana_test_tone(int hz, int ms);         /* 点検用: 音量の設定によらない */
/* 鳴らし続ける音。owner と id で 1 つ（全部で 4 つまで。いっぱいなら false）。vol 0: 黙る */
bool hana_voice_set(const void *owner, int id, const char *type, float hz, float vol, bool mute);
void hana_voice_mute(const void *owner, bool mute);
void hana_voice_drop(const void *owner);
void hana_quiet(bool on);                    /* 試験用: 音も振動も出さない */
/* 試験用: 偽のアダプタ（test/device/fake_obd.py）だけにつなぎ、読んだ値を何ひとつ残さない（記録・設定・Muse への送信）。
 * >hana_fake=1 で入る。偽の値を抱えたまま本物の車につながないよう、出るときは再起動する。 */
bool hana_rehearsal(void);
#if HANA_BENCH
bool hana_soak(void);                        /* 試験用（>hana_fake=2）: 偽の車だが、保存も送信も本番どおりに動かす。置き先は reports/_test/soak/（同じ 40 本に上書き） */
#else
static inline bool hana_soak(void) { return false; }
#endif
void hana_talk_test_audio(const char *hex);
bool hana_voice_usb(const char *line);        /* 試験用: 途切れの点検（hana_voice.c） */
#define HANA_TALK_DOUBLE_MS 390   /* physical double tap and start-request debounce */
void hana_talk_press(void);                  /* 「話す」を触った: 始める・送る・返事を止める */
hana_talk_t hana_talk_state(int *level);     /* level: 声の大きさ 0-100 */
bool hana_voice_speaker(const int16_t *pcm, size_t n);
uint32_t hana_voice_depth_us(void);
void hana_voice_assistant(uint8_t state);

/* hana_board.c: 電池・時計・タッチ、hana_motion.c: 加速度 */
bool hana_board_init(void);
void hana_board_power(bool *usb, int *battery);
void hana_board_off(void);
void hana_clock_load(void);                  /* 本体の時計 → システム時刻 */
void hana_clock_save(void);
/* 起きたこと（切れた・送れない・画面が止まった……）を覚えておき、次の生の記録の頭に書く。PC のつながっていない車の中で何があったかを、あとで調べるため（hanadata.py health） */
void hana_event(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
size_t hana_events(char *out, size_t cap);   /* "# event 時刻 文\n" を並べて、消す。書いた長さ */
void hana_clock_hint(time_t t);              /* 外から分かった時刻。まだ合っていないか、ずれていれば合わせる */
bool hana_moved(void);                       /* 車が揺れた（ドアの開け閉めなど）。60 ms ごとに呼ぶ */
bool hana_accel(float g[3]);                 /* hana_moved が最後に測った加速度（g） */
#define HANA_MOTION_HZ 100
/* 振動を調べるための細かい加速度（g、1 秒に 100 回）。新しい n 個を古い順に。呼ばれている間だけ測り、返りは入れた数（始めは 0）。 */
int hana_motion(int n, float *x, float *y, float *z);
/* 前に呼んでからの平均。a: 加速度（g）、w: 回転（度/秒。軸の先から見て反時計回りが正）、shake: 揺れの大きさ（g）。数えた回数（0: 無い）。hana_moved と同じタスクから呼ぶ */
int hana_motion_mean(float a[3], float w[3], float *shake);
/* 本体の調子（JSON）。生の記録の頭に書く */
void hana_health(char *out, size_t cap);
void hana_touch_tune(void);
bool hana_finger(int *x, int *y);            /* a finger on the gadget's own touch chip. y >= 240: the strip below the screen, if there is one */
bool hana_touch(int *x, int *y);             /* the same, or, in a gadget whose touch chip nobody knows, where a program says that somebody touches (0-239). For the pages only */

/* First use of each firmware version. Only READY permits a voice request,
 * and only while parked. A visible custom screen or the standard button
 * completes the choice. */
typedef enum {
    HANA_FIRST_OFF, HANA_FIRST_SEARCH, HANA_FIRST_CONNECT, HANA_FIRST_CHECK,
    HANA_FIRST_READY, HANA_FIRST_CAR_OFF, HANA_FIRST_UNSUPPORTED, HANA_FIRST_RECONNECT
} hana_first_t;
hana_first_t hana_first(const hana_snap_t *s);
bool hana_first_pending(void);
bool hana_first_adapter(char *name, size_t cap);  /* printable ASCII, empty until known */
void hana_first_done(void);

/* hana_ui.c */
void hana_ui_start(void);
void hana_ui_link_state(int led_state);      /* SDK の led_state_t */
void hana_ui_tap(void);
bool hana_ui_confirming(void);               /* a phone waits for its approval */
bool hana_nobody(void);                      /* hana_main.c: this gadget has met no car yet, and the one it is in doesn't answer */
bool hana_ui_pressed(void);                  /* the SDK's one button: a finger says yes to that phone, or holds the middle of the strip on the status page (five seconds: set up again) */
void hana_ui_shot(void);                     /* 今の画面を USB に書き出す */
