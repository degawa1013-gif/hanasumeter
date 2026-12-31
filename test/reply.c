/* SPDX-License-Identifier: MIT
 * Feed the patched SDK the same SBC frames at different arrival times. Count
 * empty pops during a reply, including long gaps classified as idle by the SDK.
 * No Bluetooth, device, audio files, or recorded speech are used. */
#include "mg_play.h"
#include "mgcommands.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t input[128000], output[MG_PLAY_MAX_POP];
static size_t frame;
static mg_play_t p;

static void encode(void) {
    struct sbc_frame f = {.freq=SBC_FREQ_16K, .mode=SBC_MODE_MONO, .bam=SBC_BAM_LOUDNESS,
                          .nblocks=16, .nsubbands=8, .bitpool=26};
    sbc_t encoder;
    sbc_reset(&encoder);
    frame = sbc_get_frame_size(&f);   /* 8 ms */
    for (size_t off = 0; off + frame <= sizeof(input); off += frame) {
        int16_t samples[128] = {0};
        if ((off / frame) % 13) samples[0] = (int16_t)(off % 24000);
        assert(!sbc_encode(&encoder, samples, 1, NULL, 0, &f, input + off, frame));
    }
}

static void start(unsigned live_ms, bool call) {
    mg_play_params_t params = {.codec=mg_data_type_audio_sbc, .rate=16000, .live_depth_ms=live_ms};
    assert(!mg_play_check(&params));
    assert(mg_play_start(&p, &params));
    p.keep_open = call;
    p.out_us = 240000;
}
static size_t pop(void) {
    size_t n = mg_play_pop(&p, output, sizeof output, MG_PLAY_CHUNK_US);
    mg_play_set_pending(&p, 0);
    return n;
}

typedef struct { int arrival, duration; } burst_t;
static void replay(const char *name, const burst_t *a, size_t count, int deadline) {
    start(0, false);
    int first = -1, gaps = 0, ms = 0, peak = 0, hole = 0;
    size_t sent = 0, played = 0, i = 0;
    while (ms < 30000) {
        while (i < count && ms >= a[i].arrival) {
            assert(a[i].duration % 8 == 0);
            size_t bytes = a[i++].duration / 8 * frame;
            assert(sent + bytes <= sizeof input);
            /* Deliver in whole frames, as in BLE writes. */
            for (size_t end = sent + bytes; sent < end; sent += frame)
                assert(mg_play_write(&p, input + sent, frame));
            if (i == count) mg_play_stop(&p, true);
        }
        size_t n = pop();
        if (n) {
            if (first < 0) first = ms;
            assert(played + n <= sent && !memcmp(output, input + played, n));
            played += n;
            if (hole > peak) peak = hole;
            hole = 0;
            ms += (int)(n / frame) * 8;
        } else if (p.state == MG_PLAY_DONE) break;
        else {
            if (played) {
                if (!hole) gaps++;
                hole += 10;
            }
            ms += 10;
        }
    }
    printf("%s: first %d ms, %d gaps, longest %d ms, %zu frames\n", name, first, gaps, peak, played / frame);
    assert(p.state == MG_PLAY_DONE && i == count && played == sent && !p.st.bytes_dropped);
#ifndef BASELINE
    assert(first >= 0 && first <= deadline && gaps == 0);
#else
    (void)deadline;
#endif
    mg_play_stop(&p, false);
}
#define RUN(name, bursts, delay) replay(name, bursts, sizeof(bursts)/sizeof(*bursts), delay)

/* The sender follows actual credits. Model several radio stalls and verify
 * the complete byte stream, including a final frame shorter than a pop. */
static void paced(int rate, bool stalls) {
    start(0, false);
    int first = -1, ms = 0, due = 0;
    size_t sent = 0, got = 0, total = 1401 * frame;
    uint32_t edge = 0;
    while (ms < 24000) {
        if (sent < total && ms >= due) {
            int paused = 0;
            if (stalls) {
                const int gaps[][2] = {{1250, 940}, {3050, 360}, {4700, 820}};
                for (size_t k = 0; k < 3; k++) {
                    int d = ms - gaps[k][0];
                    if (d > 0) paused += d < gaps[k][1] ? d : gaps[k][1];
                }
            }
            size_t target = ((ms - paused) * rate / 8 + 1) * frame;
            uint32_t credit = mg_play_credit(&p, 0);
            assert(sent + credit >= edge && credit <= p.size - p.len);
            edge = sent + credit;
            while (sent < total && sent < target && sent + frame <= edge) {
                assert(mg_play_write(&p, input + sent, frame));
                sent += frame;
            }
            assert(p.buffered_us <= 2800000);
            due = ms + 30;
            if (sent == total) mg_play_stop(&p, true);
        }
        size_t n = pop();
        if (n) {
            if (first < 0) first = ms;
            assert(got + n <= sent && !memcmp(output, input + got, n));
            got += n;
            ms += (int)(n / frame) * 8;
        } else if (p.state == MG_PLAY_DONE) break;
        else { assert(!got); ms += 10; }
    }
    assert(p.state == MG_PLAY_DONE && p.done_keep && got == total && !p.st.bytes_dropped);
    assert(first >= 0 && first <= (stalls ? 3500 : 2240 / rate + 50));
    printf("paced x%d, stalls %d: first %d ms, all %zu frames in order\n", rate, stalls, first, got / frame);
    mg_play_stop(&p, false);
}

int main(void) {
    encode();
    mg_play_init(&p, REPLY_BYTES);
    const burst_t small[] = {{0, 112}, {80, 64}};
    const burst_t uneven[] = {{0, 640}, {940, 352}, {1300, 480}, {2120, 512}, {2760, 704}, {4240, 432}, {4580, 560}};
    const burst_t stall[] = {{0, 800}, {2160, 608}, {3240, 864}, {4960, 592}, {6140, 1696}};
    const burst_t fluent[] = {{0, 880}, {250, 880}, {500, 880}, {3000, 640}};
    RUN("short", small, 90);
    RUN("uneven", uneven, 4600);
    RUN("stalled", stall, 3500);
    RUN("continuous", fluent, 510);
#ifndef BASELINE
    for (int rate = 1; rate <= 4; rate++) {
        paced(rate, false);
        paced(rate, true);
    }
    assert(mg_play_drain_chunks(240000) == 25);
    assert(mg_play_drain_chunks(MG_PLAY_DEPTH_UNKNOWN) == MG_PLAY_TAIL_CHUNKS);
    /* No end marker, then cancellation. Never wait forever or replay stale audio. */
    start(0, false);
    assert(mg_play_write(&p, input, frame));
    int tries = 0;
    while (!pop()) assert(++tries <= 245);
    assert(tries > 0);
    mg_play_stop(&p, false);
    start(0, false);
    assert(mg_play_write(&p, input, 20 * frame) && !pop());
    assert(mg_play_flush(&p) && !pop());
    mg_play_stop(&p, false);
    assert(!pop());
    RUN("after cancel", small, 90);
    /* Live calls and depth-limited streams keep their original threshold. */
    for (int mode = 0; mode < 2; ++mode) {
        start(mode ? 80 : 0, !mode);
        assert(mg_play_write(&p, input, 75 * frame));
        assert(pop() > 0);
        mg_play_stop(&p, false);
    }
    /* When the reserve really runs out, a brief radio gap must not cost a
     * new startup delay. A longer one waits once, then drains on completion. */
    for (int delay = 30; delay <= 120; delay += 90) {
        start(0, false);
        assert(mg_play_write(&p, input, 326 * frame));
        for (int k = 0; k < 163; k++) assert(pop() == 2 * frame);
        assert(p.len == 0);
        for (int k = 0; k < delay; k += 10) assert(!pop());
        assert(mg_play_write(&p, input, 12 * frame));
        size_t resumed = pop();
        assert(resumed == (delay < 60 ? 2 * frame : 0));
        mg_play_stop(&p, true);
        while (p.state == MG_PLAY_DRAINING) resumed += pop();
        assert(resumed == 12 * frame);
        mg_play_stop(&p, false);
    }
    /* A sender that disappears before sending any bytes still times out. */
    start(0, false);
    for (int i = 0; i < 1050 && p.state != MG_PLAY_DONE; i++) assert(!pop());
    assert(p.state == MG_PLAY_DONE);
    mg_play_stop(&p, false);
    /* A full-rate raw PCM sender cannot reach the time target in a 64 KiB ring. */
    mg_play_params_t raw = {.codec=mg_data_type_audio_pcm, .rate=16000};
    assert(!mg_play_check(&raw) && mg_play_start(&p, &raw));
    assert(mg_play_write(&p, input, REPLY_BYTES * 7 / 8) && pop() > 0);
    mg_play_stop(&p, false);
#endif
    mg_play_release(&p);
    return 0;
}
