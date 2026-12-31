/* SPDX-License-Identifier: Apache-2.0
 * Core2 のマイクとスピーカー、Muse との会話。
 * I2S の扱いは Meta の muse-gadget-sdk（Apache-2.0）の board_m5stack_core2.c、
 * 1 回の会話の流れは同じく main/voice.c の mg_turn に合わせた。 */
#include "hana.h"
#include "hana_hear.h"
#include "hana_hw.h"
#include "hana_tune.h"
#include "hana_loud.h"

#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "driver/i2s_pdm.h"
#include "driver/i2s_std.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"

#if CONFIG_MUSE_GADGET_BLE_STANDALONE
#include "mg_ble.h"
#include "mg_press_src.h"
#include "mg_voice.h"
#include "mgcommands.h"
#include "hana_ble.h"
#include "noise_control.h"
#endif

static const char *TAG = "hana.voice";
#define RATE 16000
#define CHUNK 320            /* 20 ms */
#if HANA_S3                          /* CoreS3 の仲間: マイク（ES7210）もスピーカー（AW88298）も、同じ線の I2S */
#define MCLK GPIO_NUM_0
#define SPK_BCLK GPIO_NUM_34
#define SPK_WS GPIO_NUM_33
#define SPK_DATA GPIO_NUM_13
#define MIC_DATA GPIO_NUM_14
#define MIC_GAIN 2
#define SWAP 0
#else                                /* Core2 の仲間: PDM のマイクと、I2S のアンプ */
#define MCLK I2S_GPIO_UNUSED
#define MIC_CLK GPIO_NUM_0
#define MIC_DATA GPIO_NUM_34
#define SPK_BCLK GPIO_NUM_12
#define SPK_WS GPIO_NUM_0             /* マイクの時計の線と同じ端子: 話すのと聞くのは同時にできない */
#define SPK_DATA GPIO_NUM_2
#define MIC_GAIN 16
#define SWAP 1                       /* ESP32 の 16 ビット・モノラルは、2 つずつ逆の順で出ていく */
#endif
/* DMA のため。フラッシュを消している間（4 KB で 50 ms 前後が続く）は、ほかの仕事がほとんど進まないので、その分を持っておく */
#define MIC_SLICES 10
#define MIC_FRAMES 240       /* 15 ms ずつ、全部で 150 ms */
#define SPK_SLICES 8
#define SPK_FRAMES 480       /* 30 ms ずつ、全部で 240 ms */
#define SPK_US (SPK_SLICES * SPK_FRAMES * 1000000LL / RATE)

/* ---- 音の出入り。マイク（PDM）とスピーカーは I2S0 を共用するので、向きを切り替えて使う ---- */

static SemaphoreHandle_t s_lock;
static i2s_chan_handle_t s_mic, s_spk;
static atomic_bool s_mic_busy;

/* 途切れの見張り。DMA の 1 切れごとに呼ばれる。割り込みが遅れると、ドライバは最後の 1 切れしか渡さず、間の音が黙って抜ける（だから sdkconfig で I2S の割り込みを IRAM に置く）。
 * 切れは輪になって順に回るので、1 周目に並びを覚え、順番が飛んだら、その数だけ抜けたと分かる */
#define RING (MIC_SLICES > SPK_SLICES ? MIC_SLICES : SPK_SLICES)
typedef struct { volatile uint32_t lost, full; volatile int late; int64_t last; int us, known, at; const void *ring[RING]; } watch_t;   /* full: 受け取りが遅れて捨てた数 / late: 割り込みがいちばん遅れた時間（us） */
static __attribute__((unused)) watch_t s_in, s_out;      /* s_in と lost_ms: 話しかけられる Bluetooth 版だけ */
static __attribute__((unused)) int lost_ms(const watch_t *w) { return (int)w->lost * w->us / 1000; }
static int64_t s_spk_end;                    /* 渡した音が鳴り終わる時刻 */
static atomic_uint s_write_errors;
static uint32_t s_dry_ms;                    /* 続けて鳴らしているのに、次の音が間に合わなかった時間の合計 */
static bool IRAM_ATTR on_slice(i2s_chan_handle_t h, i2s_event_data_t *e, void *arg) {
    (void)h;
    watch_t *w = arg;
    int64_t now = esp_timer_get_time();
    if (w->last && (int)(now - w->last) - w->us > w->late) w->late = (int)(now - w->last) - w->us;
    w->last = now;
    int k = 0;
    while (k < w->known && w->ring[k] != e->dma_buf) k++;
    if (k < w->known) w->lost += (uint32_t)((k - w->at - 1 + w->known) % w->known);
    else if (w->known < RING) {
        k = w->known ? w->at + 1 : 0;
        if (k < w->known) { w->lost++; for (int i = w->known; i > k; i--) w->ring[i] = w->ring[i - 1]; }      /* 1 周目に飛ばされていたもの */
        w->ring[k] = e->dma_buf;
        w->known++;
    }
    w->at = k;
    return false;
}
static bool IRAM_ATTR on_full(i2s_chan_handle_t h, i2s_event_data_t *e, void *arg) { (void)h; (void)e; ((watch_t *)arg)->full++; return false; }

static void drop_locked(i2s_chan_handle_t *ch) {
    if (!*ch) return;
    if (HANA_S3) hana_hw_sound(HANA_SOUND_OFF);
    i2s_channel_disable(*ch);
    i2s_del_channel(*ch);
    *ch = NULL;
}
static i2s_std_config_t wires(i2s_slot_mode_t slots, gpio_num_t out, gpio_num_t in) {
    return (i2s_std_config_t){
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, slots),
        .gpio_cfg = {.mclk = MCLK, .bclk = SPK_BCLK, .ws = SPK_WS, .dout = out, .din = in, .invert_flags.ws_inv = !HANA_S3},
    };
}

#if CONFIG_MUSE_GADGET_BLE_STANDALONE    /* 話しかけられるのは、Bluetooth 版だけ */
static StreamBufferHandle_t s_held;    /* マイクから取り出した音（ear_task → turn） */
static TaskHandle_t s_ear;
static SemaphoreHandle_t s_ear_out;       /* 取り出す係が、マイクから手を離した */
static uint32_t s_spilt;               /* それでもあふれて捨てたバイト数 */
static bool mic_open(void) {
    if (!s_ear) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    drop_locked(&s_spk);
    bool ok = false;
    if (!s_mic) {
        i2s_chan_config_t c = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        c.dma_desc_num = MIC_SLICES;
        c.dma_frame_num = MIC_FRAMES;
#if HANA_S3
        const i2s_std_config_t p = wires(I2S_SLOT_MODE_STEREO, I2S_GPIO_UNUSED, MIC_DATA);
        #define MIC_INIT i2s_channel_init_std_mode
#else
        i2s_pdm_rx_config_t p = {
            .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(RATE),
            .slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
            .gpio_cfg = {.clk = MIC_CLK, .din = MIC_DATA},
        };
        p.clk_cfg.dn_sample_mode = I2S_PDM_DSR_16S;
        #define MIC_INIT i2s_channel_init_pdm_rx_mode
#endif
        s_in = (watch_t){.us = (int)(MIC_FRAMES * 1000000LL / RATE)};
        ok = i2s_new_channel(&c, NULL, &s_mic) == ESP_OK && MIC_INIT(s_mic, &p) == ESP_OK &&
             i2s_channel_register_event_callback(s_mic, &(i2s_event_callbacks_t){.on_recv = on_slice, .on_recv_q_ovf = on_full}, &s_in) == ESP_OK && i2s_channel_enable(s_mic) == ESP_OK;
        if (!ok) drop_locked(&s_mic); else if (HANA_S3) hana_hw_sound(HANA_SOUND_MIC);
    }
    if (ok) {
        xStreamBufferReset(s_held);
        xSemaphoreTake(s_ear_out, 0);
        s_spilt = 0;
        atomic_store(&s_mic_busy, true);
        xTaskNotifyGive(s_ear);
    }
    xSemaphoreGive(s_lock);
    return ok;                          /* false: 開けないか、もう使っている */
}

static void mic_close(void) {
    atomic_store(&s_mic_busy, false);
    xSemaphoreTake(s_ear_out, pdMS_TO_TICKS(2000));
    xSemaphoreTake(s_lock, portMAX_DELAY);
    drop_locked(&s_mic);
    xSemaphoreGive(s_lock);
}

/* マイクから取り出す係。雑音を減らす・詰める・送る仕事が、フラッシュへの書き込みや重い画面で遅れても、音は外の RAM に 1 秒までためておける。
 * （じかに読んでいたときは、書き続けながら重い画面を出すと、13 秒で 40〜80 ms 抜けた。遅れるとドライバが、残りの 1 切れを黙って捨てる） */
#define HELD (RATE * 4)                /* 1 秒ぶん（16 ビット × 左右） */
static void ear_task(void *arg) {
    (void)arg;
    static EXT_RAM_BSS_ATTR int16_t b[MIC_FRAMES * 2];
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        while (atomic_load(&s_mic_busy)) {
            size_t got = 0;
            if (i2s_channel_read(s_mic, b, sizeof(b), &got, 200) == ESP_OK) s_spilt += got - xStreamBufferSend(s_held, b, got, 0); else vTaskDelay(pdMS_TO_TICKS(5));
        }
        xSemaphoreGive(s_ear_out);
    }
}
static bool mic_read(int16_t *to, size_t bytes) {
    for (size_t at = 0; at < bytes;) {
        size_t k = xStreamBufferReceive(s_held, (uint8_t *)to + at, bytes - at, pdMS_TO_TICKS(500));
        if (!k) return false;
        at += k;
    }
    return true;
}
static uint32_t mic_lost_ms(void) { return (uint32_t)lost_ms(&s_in) + (uint32_t)s_in.full * MIC_FRAMES * 1000 / RATE + s_spilt / (RATE * 4 / 1000); }
#endif

/* The driver can time out after accepting part of a block. Retry only
 * the missing suffix, and never hold the speaker lock indefinitely. */
static bool speaker_block(const void *data, size_t size) {
    const uint8_t *src = data;
    for (int attempt = 0; size && attempt < 3; attempt++) {
        size_t wrote = 0;
        esp_err_t err = i2s_channel_write(s_spk, src, size, &wrote, attempt ? 80 : 1000);
        if (wrote > size || (err != ESP_OK && err != ESP_ERR_TIMEOUT)) return false;
        src += wrote;
        size -= wrote;
    }
    return size == 0;
}

/* 16 kHz モノラルを流す。DMA が詰まるまで待つので、そのまま再生の速さになる。 */
static bool spk_write(const int16_t *pcm, size_t n, int volume) {
    if (atomic_load(&s_mic_busy)) return false;   /* 話しかけている間は鳴らさない */
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = s_spk != NULL;
    if (!ok && !s_mic) {
        i2s_chan_config_t c = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        c.auto_clear = true;
        c.dma_desc_num = SPK_SLICES;
        c.dma_frame_num = SPK_FRAMES;
        i2s_std_config_t s = wires(I2S_SLOT_MODE_MONO, SPK_DATA, I2S_GPIO_UNUSED);   /* 左右とも同じ音。ための大きさが半分で済む */
        s.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
        s_out = (watch_t){.us = (int)(SPK_FRAMES * 1000000LL / RATE)};
        ok = i2s_new_channel(&c, &s_spk, NULL) == ESP_OK && i2s_channel_init_std_mode(s_spk, &s) == ESP_OK &&
             i2s_channel_register_event_callback(s_spk, &(i2s_event_callbacks_t){.on_sent = on_slice, .on_send_q_ovf = on_full}, &s_out) == ESP_OK && i2s_channel_enable(s_spk) == ESP_OK;
        if (!ok) drop_locked(&s_spk); else if (HANA_S3) hana_hw_sound(HANA_SOUND_SPEAKER);
    }
    static int16_t out[CHUNK];
    while (ok && n) {
        size_t k = n < CHUNK ? n : CHUNK;
        if (k & 1) out[k - 1] = 0;
        for (size_t i = 0; i < k; i++) out[i ^ SWAP] = (int16_t)(pcm[i] * volume / 100);
        int64_t now = esp_timer_get_time(), late = now - s_spk_end;
        if (late > 0) {
            if (late < 400000) s_dry_ms += (uint32_t)(late / 1000);
            if (late > 10000 && late < 400000) ESP_LOGW(TAG, "the speaker ran dry for %d ms", (int)(late / 1000));
            s_spk_end = now;
        }
        s_spk_end += (int64_t)k * 1000000 / RATE;
        ok = speaker_block(out, ((k + 1) & ~(size_t)1) * sizeof(*out));
        if (!ok) atomic_fetch_add(&s_write_errors, 1);
        pcm += k;
        n -= k;
    }
    xSemaphoreGive(s_lock);
    return ok;
}

/* ---- お知らせの音と振動 ---- */

/* 渡しすぎない: ためが深いので、詰めて渡すと、音の変化が 0.24 秒遅れて聞こえる */
static void pace(void) { while (s_spk_end - esp_timer_get_time() > 90000) vTaskDelay(pdMS_TO_TICKS(5)); }

static void tone(int hz, int ms, int volume) {
    int16_t b[CHUNK / 2];
    static float ph;
    int total = ms / 10;
    for (int k = 0; k < total; k++) {
        float env = k == 0 || k == total - 1 ? 0.4f : 1.0f;   /* プツッと言わせない */
        for (int i = 0; i < CHUNK / 2; i++) {
            ph = fmodf(ph + 2 * (float)M_PI * hz / RATE, 2 * (float)M_PI);
            b[i] = hz ? (int16_t)(30000 * env * sinf(ph)) : 0;
        }
        spk_write(b, CHUNK / 2, volume);
        pace();
    }
}

static int volume(void) {
    hana_config_t c;
    hana_config_get(&c);
    int v = (int)((float)c.volume * hana_tune()->sound);
    return v > 100 ? 100 : v;
}

typedef struct { int hz, ms, volume, shake_ms; } sound_t;   /* hz 0: お知らせの音。volume が 1000: 音量の設定によらず 90%（点検） */
static QueueHandle_t s_sounds;
static volatile bool s_quiet;     /* 試験のとき: 音も振動も出さない（>hana_quiet=1。電源を切ると戻る） */
void hana_quiet(bool on) { s_quiet = on; }

/* 鳴らし続ける音（プログラムの hana.sound）。高さと大きさは、鳴っている間に変えられる。急に変えるとプツッと言うので、なめらかに追わせる */
#define VOICES 4
static struct { const void *owner; int id; uint8_t type; volatile bool mute; volatile float hz, vol; float ph, now_hz, now_vol; } s_voice[VOICES];
static uint32_t s_noise = 1;
static float wave(int type, float ph) {
    switch (type) {
    case 1: return ph < 0.5f ? 4 * ph - 1 : 3 - 4 * ph;           /* 三角 */
    case 2: return ph < 0.5f ? 0.6f : -0.6f;                      /* 四角 */
    case 3: return (2 * ph - 1) * 0.7f;                           /* のこぎり */
    case 4: s_noise = s_noise * 1664525u + 1013904223u; return (float)(int32_t)s_noise / 2147483648.0f * 0.6f;   /* 雑音 */
    default: return sinf(2 * (float)M_PI * ph);
    }
}
static bool voices_step(int v) {       /* 10 ms ぶんを混ぜて流す。何も鳴っていなければ false */
    float mix[CHUNK / 2] = {0};
    int16_t b[CHUNK / 2];
    bool any = false;
    for (int k = 0; k < VOICES; k++) {
        float hz = s_voice[k].hz, vol = s_voice[k].owner && !s_voice[k].mute ? s_voice[k].vol : 0;
        if (vol <= 0 && s_voice[k].now_vol < 0.002f) { s_voice[k].now_vol = 0; if (!s_voice[k].owner) s_voice[k].now_hz = 0; continue; }
        any = true;
        if (s_voice[k].now_hz <= 0) s_voice[k].now_hz = hz;
        for (int i = 0; i < CHUNK / 2; i++) {
            s_voice[k].now_hz += (hz - s_voice[k].now_hz) * 0.003f;
            s_voice[k].now_vol += (vol - s_voice[k].now_vol) * 0.004f;
            s_voice[k].ph += s_voice[k].now_hz / RATE;
            s_voice[k].ph -= floorf(s_voice[k].ph);
            mix[i] += wave(s_voice[k].type, s_voice[k].ph) * s_voice[k].now_vol;
        }
    }
    if (!any) return false;
    for (int i = 0; i < CHUNK / 2; i++) b[i] = (int16_t)(fmaxf(-1, fminf(1, mix[i])) * 30000);
    if (atomic_load(&s_mic_busy) || hana_talk_state(NULL) != HANA_TALK_IDLE || !spk_write(b, CHUNK / 2, v)) vTaskDelay(pdMS_TO_TICKS(20));   /* 会話中は黙る */
    pace();
    return true;
}
bool hana_voice_set(const void *owner, int id, const char *type, float hz, float vol, bool mute) {
    static const char *const T[] = {"sine", "triangle", "square", "sawtooth", "noise"};
    int at = -1, spare = -1, kind = 0;
    for (int k = 0; k < VOICES; k++) if (s_voice[k].owner == owner && s_voice[k].id == id) at = k; else if (!s_voice[k].owner && spare < 0) spare = k;
    for (int k = 0; k < VOICES && spare < 0; k++) if (s_voice[k].vol <= 0) spare = k;   /* 大きさ 0 で黙っているもの。また鳴らすときは、空いている席に座り直す */
    if (at < 0 && !(vol > 0)) return true;
    if (at < 0 && (at = spare) < 0) return false;
    for (int k = 0; type && k < 5; k++) if (strcmp(type, T[k]) == 0) kind = k;
    s_voice[at].type = (uint8_t)kind;
    s_voice[at].hz = !(hz >= 20) ? 20 : hz > 7000 ? 7000 : hz;
    s_voice[at].vol = !(vol > 0) ? 0 : vol > 1 ? 1 : vol;
    s_voice[at].id = id;
    s_voice[at].mute = mute;
    s_voice[at].owner = owner;
    if (s_sounds) xQueueSend(s_sounds, &((sound_t){.ms = 1}), 0);     /* 眠っていたら起こす */
    return true;
}
void hana_voice_mute(const void *owner, bool mute) {   /* 見えなくなった画面の音は止め、戻ったら続ける */
    for (int k = 0; k < VOICES; k++) if (s_voice[k].owner == owner) s_voice[k].mute = mute;
    if (s_sounds && !mute) xQueueSend(s_sounds, &((sound_t){.ms = 1}), 0);
}
void hana_voice_drop(const void *owner) { for (int k = 0; k < VOICES; k++) if (s_voice[k].owner == owner) s_voice[k].owner = NULL; }

static void beep_task(void *arg) {
    (void)arg;
    bool on = false;
    for (sound_t q;;) {
        if (xQueueReceive(s_sounds, &q, on ? 0 : pdMS_TO_TICKS(1000)) != pdTRUE) {
            if (on) { on = !s_quiet && voices_step(volume()); continue; }
            xSemaphoreTake(s_lock, portMAX_DELAY);           /* しばらく鳴らしていなければ片付ける（内蔵の RAM が 8 KB 空く） */
            if (s_spk && esp_timer_get_time() - s_spk_end > 4000000) drop_locked(&s_spk);
            xSemaphoreGive(s_lock);
            continue;
        }
        if (s_quiet) continue;
        if (!q.hz && q.ms == 1 && !q.shake_ms) { on = true; continue; }
        int v = volume();         /* 0 は本当に無音 */
        if (q.shake_ms) hana_hw_vibrate(true);
        if (!q.hz && !q.ms) {
            if (v && v < 40) v = 40;   /* お知らせは小さくしすぎない */
            if (v && !atomic_load(&s_mic_busy)) { tone(880, 130, v); tone(0, 60, v); tone(1175, 220, v); }
            else vTaskDelay(pdMS_TO_TICKS(300));
        } else if (q.hz) {
            if (q.volume == 1000) v = 90; else v = v * q.volume / 100;
            if (v && !atomic_load(&s_mic_busy)) tone(q.hz, q.ms, v);
        } else vTaskDelay(pdMS_TO_TICKS(q.shake_ms));
        if (q.shake_ms) hana_hw_vibrate(false);
        if (v && uxQueueMessagesWaiting(s_sounds) == 0 && !atomic_load(&s_mic_busy)) tone(0, 120, v);   /* 尻切れにしない */
    }
}
void hana_beep(void) { if (s_sounds) xQueueSend(s_sounds, &((sound_t){.shake_ms = 1}), 0); }
void hana_tone(int hz, int ms, double vol) {
    if (!s_sounds || hz < 40 || hz > 7000) return;
    ms = ms < 10 ? 10 : ms > 2000 ? 2000 : ms;
    xQueueSend(s_sounds, &((sound_t){hz, ms, vol >= 0 && vol <= 1 ? (int)(vol * 100) : 100, 0}), 0);
}
void hana_test_tone(int hz, int ms) { if (s_sounds) xQueueSend(s_sounds, &((sound_t){hz, ms, 1000, 0}), 0); }
void hana_vibrate(int ms) { if (s_sounds) xQueueSend(s_sounds, &((sound_t){.shake_ms = ms < 20 ? 20 : ms > 1500 ? 1500 : ms, .ms = 1}), 0); }

/* ---- 会話 ---- */

static atomic_int s_state = HANA_TALK_IDLE;
static atomic_int s_level;         /* 0-100 */

hana_talk_t hana_talk_state(int *level) {
    if (level) *level = atomic_load(&s_level);
    return (hana_talk_t)atomic_load(&s_state);
}

#if CONFIG_MUSE_GADGET_BLE_STANDALONE
static int64_t s_until;            /* 考え中・失敗の表示をやめる時刻 */
static TaskHandle_t s_task;
static atomic_int s_assistant = -1;
extern uint32_t mg_play_refills;   /* sdk-ble.patch */
static uint32_t s_refills;
static atomic_uint s_reply_wait_ms;

static bool reply_active(hana_talk_t t) {
    return t == HANA_TALK_BUFFERING || t == HANA_TALK_SPEAKING;
}

static void state(hana_talk_t t, int for_ms) {
    atomic_store(&s_state, t);
    s_until = for_ms ? esp_timer_get_time() + for_ms * 1000LL : 0;
    hana_ble_relax(t == HANA_TALK_THINKING ? HANA_QUIET_THINKING : t == HANA_TALK_LISTENING || reply_active(t) ? HANA_QUIET_SOUND : HANA_QUIET_NO);
}

/* SDK が呼ぶ所（hana_main.c の __wrap_mg_ble_init で渡す）。 */
bool hana_voice_speaker(const int16_t *pcm, size_t n) {
    static hana_loud_t loud;
    static int64_t last;
    static int16_t b[CHUNK];
    int64_t t = esp_timer_get_time();
    if (!last || t - last > 1000000) hana_loud_reset(&loud);   /* 新しい返事 */
    last = t;
    int v = volume();
    for (bool ok = true; n; ) {
        size_t k = n < CHUNK ? n : CHUNK;
        memcpy(b, pcm, k * 2);
        hana_loud_run(&loud, b, k, v);
        ok = spk_write(b, k, 100);
        if (!ok) return false;
        pcm += k;
        n -= k;
    }
    last = esp_timer_get_time();
    return true;
}
uint32_t hana_voice_depth_us(void) { return SPK_US; }
void hana_voice_assistant(uint8_t st) { atomic_store(&s_assistant, st); }

static volatile int64_t s_touched;     /* 触った時刻 */
void hana_talk_press(void) {
    /* A custom pointer listener and the physical gesture can race while
     * mic_open() is still starting. Coalesce them before notifying the voice
     * task: another notification can cancel a recording with no speech yet. */
    /* Keep the clock in 64-bit microseconds. A 32-bit millisecond stamp
     * aliases the first press after about 50 days. Never wait on another tap. */
    static atomic_flag checking = ATOMIC_FLAG_INIT;
    static int64_t last_start = -HANA_TALK_DOUBLE_MS * 1000LL;
    if (atomic_flag_test_and_set(&checking)) return;
    const int64_t now = esp_timer_get_time();
    bool duplicate = now - last_start < HANA_TALK_DOUBLE_MS * 1000LL;
    if (!duplicate && hana_talk_state(NULL) == HANA_TALK_IDLE) last_start = now;
    atomic_flag_clear(&checking);
    if (duplicate) return;
    s_touched = now;
    mg_ble_press(MG_PRESS_SRC_PANEL);
    mg_ble_link_activity();
    noise_ctrl_user_action();
    if (s_task) xTaskNotifyGive(s_task);
}

/* 試験用: マイクの代わりに、USB から入れた声（8 kHz・8 bit）を使う。次の 1 回だけ（残ると、使う人の声が届かない）。 */
static uint8_t *s_test;
static int s_test_n;
void hana_talk_test_audio(const char *hex) {
    if (!s_test) s_test = heap_caps_malloc(64000, MALLOC_CAP_SPIRAM);
    if (!*hex) { s_test_n = 0; return; }
    for (; s_test && hex[0] && hex[1] && s_test_n < 64000; hex += 2) {
        char h[3] = {hex[0], hex[1], 0};
        s_test[s_test_n++] = (uint8_t)strtol(h, NULL, 16);
    }
}

/* 試験用の録音: スマホへ送る代わりに、マイクそのままの音と、送るはずの音をためて、USB へ出す（>hana_mic=秒） */
static int16_t *s_tape;
static size_t s_tape_n, s_tape_cap;    /* 標本の数。前半が元の音、後半が送るはずの音 */
static void tape(int half, const int16_t *p, size_t stride) { if (s_tape && s_tape_n + CHUNK <= s_tape_cap) for (int i = 0; i < CHUNK; i++) s_tape[(half ? s_tape_cap : 0) + s_tape_n + (size_t)i] = p[(size_t)i * stride]; }
static void tape_out(void) {
    static const char B[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char l[4 * 80 + 1];
    printf("@mic begin %u, lost %d ms, dropped %u ms\n", (unsigned)s_tape_n, lost_ms(&s_in), (unsigned)s_in.full * MIC_FRAMES * 1000 / RATE);
    for (int half = 0; half < 2; half++) for (size_t at = 0; at + 120 <= s_tape_n; at += 120) {
        const uint8_t *p = (const uint8_t *)(s_tape + (half ? s_tape_cap : 0) + at);
        for (int i = 0; i < 80; i++) { uint32_t v = (uint32_t)p[i * 3] << 16 | (uint32_t)p[i * 3 + 1] << 8 | p[i * 3 + 2]; for (int k = 0; k < 4; k++) l[i * 4 + k] = B[v >> (18 - 6 * k) & 63]; }
        l[320] = 0;
        printf("@mic %d %u %s\n", half, (unsigned)at, l);
        if (at % 2400 == 0) vTaskDelay(1);
    }
    printf("@mic end\n");
    fflush(stdout);
    heap_caps_free(s_tape);
    s_tape = NULL;
}

#if HANA_BENCH
static volatile int s_rawmic;          /* 試験用の本体だけ: 雑音を減らす前の音を、この長さ（20 ms ずつ）送る（>hana_rawmic=秒。次の 1 回だけ） */
#endif
/* 1 回ぶん聞いて送る。声のあとに 1 秒黙るか、もう一度触るか、29 秒（SDK の上限 30 秒の手前）で終わり。 */
static void turn(void) {
    static EXT_RAM_BSS_ATTR int16_t raw[CHUNK * 2];
    static int16_t pcm[CHUNK];
    if (!hana_hw()->mic) { state(HANA_TALK_NO_MIC, 4000); return; }
    bool dry = s_tape != NULL;          /* 試験用の録音 */
    if (!dry) mg_voice_claim(true);   /* 返事の途中なら止める */
    mg_route_t route = dry ? MG_ROUTE_BLE : mg_voice_route(false);
    if (route != MG_ROUTE_BLE && route != MG_ROUTE_HELD) {
        ESP_LOGW(TAG, "no way to Muse (route %s)", mg_route_name(route));
        mg_voice_claim(false);
        state(HANA_TALK_NO_PHONE, 4000);
        return;
    }
    if (!mic_open()) {
        ESP_LOGE(TAG, "microphone failed");
        hana_event("the microphone could not be opened");
        if (!dry) mg_voice_claim(false);
        state(HANA_TALK_ERROR, 3000);
        return;
    }
    state(HANA_TALK_LISTENING, 0);
    ulTaskNotifyTake(pdTRUE, 0);
    if (route == MG_ROUTE_HELD) mg_voice_held_begin();
    bool down = !dry && mg_voice_gesture(true);
    bool ok = dry || mg_voice_begin(route, false);
    static EXT_RAM_BSS_ATTR hana_hear_t hear;   /* 雑音の見当は次の会話へ引き継ぐ */
    hana_hear_start(&hear);
    float dc[2] = {0}, hp = 0, last = 0, gain = MIC_GAIN * hana_tune()->hear;
    int n = 0, best = 0;
    double sum[2] = {0};
    const char *why = "29 s";
    int64_t work = 0, t0 = 0;               /* 1 コマごとの計算と送信にかかった時間 */
    int began = 0;                          /* 触ってから、声が残り始めるまで（ms） */
    int rest = -1;                          /* もう一度触って終えるとき: あと何コマ残っているか */
    for (; ok && n < (dry ? 1500 : 1450); n++) {
        if (t0) work += esp_timer_get_time() - t0;
        bool rd = mic_read(raw, sizeof(raw));
        t0 = esp_timer_get_time();
        if (rd && s_test_n) {
            int at = (n - 5) * CHUNK / 2;
            for (int i = 0; i < CHUNK; i++) {
                int k = at + i / 2;
                raw[2 * i] = raw[2 * i + 1] = k >= 0 && k < s_test_n ? (int16_t)((s_test[k] - 128) * 8) : 0;
            }
            if (at > s_test_n + 8000) { why = "test end"; break; }
        }
        if (!rd) { why = "mic read"; ok = false; break; }
        if (n < 5) {   /* 起き始めの 0.1 秒は落ち着くまで捨てつつ、直流分と、鳴っている側を決める */
            for (int c = 0; c < 2; c++) {
                float m = 0;
                for (int i = 0; i < CHUNK; i++) m += raw[2 * i + c];
                m /= CHUNK;
                dc[c] = n ? dc[c] * 0.5f + m * 0.5f : m;
                for (int i = 0; i < CHUNK; i++) sum[c] += fabsf(raw[2 * i + c] - m);
            }
            best = sum[1] > sum[0];
            if (n == 4) began = (int)((t0 - s_touched) / 1000);
            continue;
        }
        hana_ble_relax_poll();
        float e = 0;
        for (int i = 0; i < CHUNK; i++) {
            float x = raw[2 * i + best];
            dc[best] += (x - dc[best]) * 0.004f;
            x = (x - dc[best]) * gain;
            hp = 0.955f * (hp + x - last);   /* 約 120 Hz より下（走行のゴーという音）を落とす */
            last = x;
            pcm[i] = (int16_t)(hp > 32767 ? 32767 : hp < -32768 ? -32768 : hp);
            e += hp * hp;
        }
        e = sqrtf(e / CHUNK);
        tape(0, raw + best, 2);
#if HANA_BENCH
        static int16_t before[CHUNK];
        memcpy(before, pcm, sizeof(before));
#endif
        hana_hear_end_t heard = hana_hear_run(&hear, pcm, CHUNK);
#if HANA_BENCH
        if (s_rawmic) { memcpy(pcm, before, sizeof(before)); heard = HANA_HEAR_MORE; if (n >= s_rawmic) heard = HANA_HEAR_DONE; }
#endif
        if (dry) {
            tape(1, pcm, 1);
            s_tape_n += CHUNK;
            if (s_tape_n + CHUNK > s_tape_cap) { why = "tape full"; break; }
            atomic_store(&s_level, 50);
            continue;
        }
        if (!mg_voice_audio(pcm, CHUNK)) { why = "phone gone"; ok = false; break; }
        int lv = (int)(hear.score * 5);   /* 丸の大きさは、雑音ではなく声に合わせる */
        atomic_store(&s_level, lv > 100 ? 100 : lv);
        if (rest < 0 && ulTaskNotifyTake(pdTRUE, 0)) {
            why = "tap";
            if (n < 74 && !hear.voiced) { why = "tapped again at once"; ok = false; n++; break; }     /* 何も話さないうちに触り直した: やめる */
            rest = (int)(xStreamBufferBytesAvailable(s_held) / sizeof(raw));      /* 触るまでに話した分は、遅れていても全部送る */
        }
        if (rest >= 0 && rest-- == 0) { n++; break; }
        if (heard == HANA_HEAR_DONE) { why = "silence"; break; }
        if (heard == HANA_HEAR_NOTHING) { why = "nothing said"; ok = false; break; }
    }
    mic_close();
    bool test = s_test_n > 0;
    s_test_n = 0;
#if HANA_BENCH
    s_rawmic = 0;
#endif
    atomic_store(&s_level, 0);
    if (dry) { state(HANA_TALK_IDLE, 0); tape_out(); return; }
    if (down) mg_voice_gesture(false);
    /* 時間いっぱいで切れたときは、声らしいものが入っていれば送る */
    bool keep = ok && n > 25 && (strcmp(why, "29 s") != 0 || hana_hear_speech(&hear));
    mg_voice_end(keep);
    mg_voice_claim(false);
    ESP_LOGI(TAG, "talk: heard from %d ms after the touch, %d ms, voice %d ms, loud %d ms, slot %d, %d%% busy, %s (%s), %u ms of sound lost", began, n * 20, hear.voiced * 8, hear.loud * 8, best, n ? (int)(work / (n * 200)) : 0, keep ? "sent" : "dropped", test ? "test audio" : why, (unsigned)mic_lost_ms());
    hana_event("somebody talked to Muse for %d s", (n * 20 + 500) / 1000);
    atomic_store(&s_assistant, -1);
    if (keep) state(HANA_TALK_THINKING, 60000);
    else if (strcmp(why, "phone gone") == 0) state(HANA_TALK_NO_PHONE, 4000);
    else state(HANA_TALK_IDLE, 0);
}

/* 試験用: 音が途切れないかの点検。>hana_mic=秒（録って USB へ）、>hana_hum=高さ,秒（鳴らし続ける）、>hana_busy=秒（その間、フラッシュに書き続ける）、>hana_sound（途切れの数） */
static void busy_task(void *arg) {
    int64_t end = esp_timer_get_time() + (intptr_t)arg * 1000000LL;
    uint8_t *b = heap_caps_calloc(1, 16384, MALLOC_CAP_SPIRAM);
    int n = 0;
    while (b && esp_timer_get_time() < end) { b[n % 16384]++; hana_file_write("/busy.tmp", b, 16384); n++; vTaskDelay(pdMS_TO_TICKS(120)); }
    hana_file_remove("/busy.tmp");
    heap_caps_free(b);
    printf("@hana_busy %d writes\n", n);
    fflush(stdout);
    vTaskDelete(NULL);
}
bool hana_voice_usb(const char *line) {
    int hz, sec;
    if (sscanf(line, "hana_mic=%d", &sec) == 1) {
        sec = sec < 1 ? 1 : sec > 20 ? 20 : sec;
        s_tape_n = 0;
        s_tape_cap = (size_t)sec * RATE;
        if (!s_tape && s_task && (s_tape = heap_caps_malloc(s_tape_cap * 4, MALLOC_CAP_SPIRAM))) xTaskNotifyGive(s_task); else { printf("@mic failed\n"); fflush(stdout); }
    } else if (sscanf(line, "hana_hum=%d,%d", &hz, &sec) == 2) xQueueSend(s_sounds, &((sound_t){hz, sec * 1000, 100, 0}), 0);
#if HANA_BENCH
    else if (sscanf(line, "hana_rawmic=%d", &sec) == 1) s_rawmic = sec * 50;
#endif
    else if (sscanf(line, "hana_busy=%d", &sec) == 1) xTaskCreate(busy_task, "hana_busy", 4096, (void *)(intptr_t)sec, 3, NULL);
    else if (strcmp(line, "hana_sound") == 0) { printf("@hana_sound microphone: lost %d ms, dropped %u ms, latest %.1f ms; speaker: lost %d ms, ran dry for %u ms, latest %.1f ms, %u write errors, last reply buffer %u ms\n", (int)mic_lost_ms(), (unsigned)s_in.full * MIC_FRAMES * 1000 / RATE, s_in.late / 1000.0, lost_ms(&s_out), (unsigned)s_dry_ms, s_out.late / 1000.0, (unsigned)atomic_load(&s_write_errors), (unsigned)atomic_load(&s_reply_wait_ms)); fflush(stdout); }
    else return false;
    return true;
}

static void talk_task(void *arg) {
    (void)arg;
    for (;;) {
        bool press = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(60)) != 0;
        hana_ble_relax_poll();
        hana_talk_t now = atomic_load(&s_state);
        if (press) {
            if (reply_active(now)) {   /* 準備中でも、返事を止めるだけ */
                mg_voice_claim(true);
                mg_voice_claim(false);
                state(HANA_TALK_IDLE, 0);
            } else {
                turn();
            }
            continue;
        }
        bool buffering;
        bool reply = mg_voice_reply(&buffering);
        int a = atomic_exchange(&s_assistant, -1);
        if (a == mg_assistant_state_error) state(HANA_TALK_ERROR, 4000);
        else if (a == mg_assistant_state_thinking && now == HANA_TALK_IDLE) state(HANA_TALK_THINKING, 60000);
        else if ((a == mg_assistant_state_done || a == mg_assistant_state_idle) && !reply) state(HANA_TALK_IDLE, 0);
        if (reply) {
            static int64_t received;
            if (!reply_active(now)) { received = esp_timer_get_time(); s_refills = mg_play_refills; }
            if (!buffering && now != HANA_TALK_SPEAKING && received) {
                unsigned wait = (unsigned)((esp_timer_get_time() - received) / 1000);
                atomic_store(&s_reply_wait_ms, wait);
                ESP_LOGI(TAG, "reply playback started after %u ms of buffering", wait);
                received = 0;
            }
            state(buffering ? HANA_TALK_BUFFERING : HANA_TALK_SPEAKING, 0);
        } else if (reply_active(now)) {
            ESP_LOGI(TAG, "reply over: %u pause(s) to refill", (unsigned)(mg_play_refills - s_refills));
            state(HANA_TALK_IDLE, 0);
        } else if (s_until && esp_timer_get_time() > s_until) {
            state(HANA_TALK_IDLE, 0);
        }
    }
}
#else
void hana_talk_press(void) {}
#endif

/* 点検: ms の間マイクを聞き、部屋の音の大きさを測る。会話中なら false */
bool hana_mic_check(int ms, int *rms, int *peak, int *dc) {
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    static EXT_RAM_BSS_ATTR int16_t raw[CHUNK * 2];
    if (atomic_load(&s_state) != HANA_TALK_IDLE || !mic_open()) return false;
    double sum[2] = {0}, sq[2] = {0};
    int count = 0, top[2] = {0};
    bool ok = true;
    for (int n = 0; ok && n < ms / 20 + 10; n++) {
        ok = mic_read(raw, sizeof(raw));
        if (n < 10 || !ok) continue;       /* 起き始めの 0.2 秒は捨てる */
        for (int i = 0; i < CHUNK; i++) for (int c = 0; c < 2; c++) { int x = raw[2 * i + c]; sum[c] += x; sq[c] += (double)x * x; if (abs(x) > top[c]) top[c] = abs(x); }
        count += CHUNK;
    }
    mic_close();
    if (!count) return false;
    int c = sq[1] - sum[1] * sum[1] / count > sq[0] - sum[0] * sum[0] / count;   /* 鳴っている側 */
    *dc = (int)(sum[c] / count);
    *rms = (int)sqrt(fmax(0, sq[c] / count - (sum[c] / count) * (sum[c] / count)) + 0.5);
    *peak = top[c];
    return ok;
#else
    (void)ms; (void)rms; (void)peak; (void)dc;
    return false;
#endif
}

void hana_voice_start(void) {
    s_lock = xSemaphoreCreateMutex();
    if (!HANA_S3) hana_hw_sound(HANA_SOUND_SPEAKER);   /* アンプは入れたままにする。CoreS3 の仲間では、使うたびに入り切りする */
    s_sounds = xQueueCreate(16, sizeof(sound_t));
    xTaskCreatePinnedToCore(beep_task, "hana_beep", 4096, NULL, 4, NULL, 1);
#if CONFIG_MUSE_GADGET_BLE_STANDALONE
    s_held = xStreamBufferCreateWithCaps(HELD, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_ear_out = xSemaphoreCreateBinary();
    if (s_held && s_ear_out) xTaskCreatePinnedToCoreWithCaps(ear_task, "hana_ear", 3072, NULL, 12, &s_ear, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    xTaskCreatePinnedToCore(talk_task, "hana_talk", 7168, NULL, 6, &s_task, 1);
#endif
}
