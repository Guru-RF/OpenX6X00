/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE (#272) without a radio, the last of three: from the operator's key to the radio's. The real station
 *  (src/ale_link.c) on the real transmitter (src/ale_tx.c, on its own thread); in place of src/tx_player.c one that
 *  keeps what it would have sent, and counts how often the radio would have been keyed. Its sound card is the radio's:
 *  0.8 s of audio wait in it before they go out. Twenty times as fast as on the air.
 */

#include "test.h"

#include "ale_link.h"
#include "audio.h"
#include "radio.h"
#include "tx_meters.h"
#include "tx_player.h"

#include <stdatomic.h>
#include <time.h>
#include <unistd.h>

#define BLOCK  2048     /* tx_player.c's */
#define QUEUED 17       /* 0.8 s of them */

/* ---- The radio ---- */

static atomic_bool ptt, modem, other_tx;
static atomic_int  keyed, blocks;       /* blocks: those that went out */
static atomic_int  queue;
static int32_t     offset;
static float       length_s;
static int16_t     sent[AUDIO_PLAY_RATE * 30];
static atomic_int  samples;

bool radio_get_ptt(void) {
    return ptt;
}

void tx_info_set_length(float seconds) {
    length_s = seconds;
}

float tx_player_base_gain_offset(void) {
    return -9.4f;
}

void audio_play_flush(void) {
    queue = 0;
}

/* A block's time on the air */
static void play_one(void) {
    usleep(2000);
    if (queue > 0) {
        queue--;
        blocks++;
    }
}

/* As in tx_player.c: refused while something else is on the air, the abort asked after each block, unkeyed when what
 * is queued has gone out */
bool tx_player_stream(tx_fill_fn_t fill, void *fill_ctx, int32_t offset_hz, float base_gain, tx_abort_fn_t abort_fn,
                      void *abort_ctx) {
    int16_t block[BLOCK];
    size_t  n;
    bool    stopped = false;

    (void)base_gain;
    if (ptt || modem || other_tx) return false;
    offset = offset_hz;
    keyed++;
    modem   = true;
    samples = 0;
    while ((n = fill(block, BLOCK, fill_ctx)) > 0) {
        if (abort_fn(abort_ctx)) {
            stopped = true;
            break;
        }
        if ((size_t)samples + n <= sizeof(sent) / sizeof(sent[0])) memcpy(sent + samples, block, n * sizeof(*block));
        samples += (int)n;
        queue++;
        while (queue >= QUEUED) play_one();
    }
    while (queue > 0) play_one();
    modem = false;
    return !stopped;
}

/* Until the transmitter is in that state */
static bool wait_for(ale_tx_t s) {
    for (int i = 0; i < 5000; i++) {
        if (ale_tx_state() == s) return true;
        usleep(1000);
    }
    return false;
}

/* ---- The transmitter alone ---- */

static ale_reader_t reader, got;

static void hear(const ale_heard_t *h, void *ctx) {
    ale_read_t r = ALE_READ_MORE;

    (void)ctx;
    if (h->type == ALE_HEARD_WORD) {
        if (h->fresh) ale_read_start(&reader);
        r = ale_read_word(&reader, h->word, h->votes, h->noise);
    } else if (h->type == ALE_HEARD_GAP) {
        r = ale_read_gap(&reader, h->tones);
    }
    if (r == ALE_READ_DONE) got = reader;
}

static void transmitter(void) {
    ale_frame_t f, scan;
    ale_rx_t   *rx;
    float       x;
    int         peak = 0, before;

    ale_frame(&f, "ON6URE", "KQ6XA", 0, NULL, false);
    ale_frame(&scan, "ON6URE", "KQ6XA", 39, NULL, false);

    CHECK(!ale_tx_send(&f) && ale_tx_state() == ALE_TX_IDLE, "it is off when the GUI starts");
    usleep(20000);
    CHECK(!keyed, "off: the radio is not keyed");

    ale_tx_allow(true);
    CHECK(ale_tx_send(&f), "on: a frame goes out");
    CHECK(!ale_tx_send(&f), "and not a second one with it");
    CHECK(wait_for(ALE_TX_SENT) && keyed == 1 && !modem, "whole, and the radio is let go");
    CHECK(offset == TX_PLAYER_AUDIO_HZ, "the dial is not moved for it: %d", (int)offset);
    CHECK(samples == f.n * 49 * AUDIO_PLAY_RATE / 125, "%d words are %d samples", f.n, (int)samples);
    for (int i = 0; i < samples; i++)
        if (abs(sent[i]) > peak) peak = abs(sent[i]);
    CHECK(peak > 26000 && peak < 26300, "as loud as the other modes, 0.8 of full scale: %d", peak);
    rx = ale_rx_new(hear, NULL);
    ale_read_start(&reader);
    for (int i = 0; i < samples + AUDIO_PLAY_RATE; i += 4) {
        x = i < samples ? sent[i] / 32768.0f : 0.0f;
        x += 0.001f * noise();
        ale_rx_put(rx, &x, 1);
    }
    ale_rx_free(rx);
    CHECK(got.to_n == 1 && !strcmp(got.to[0], "ON6URE") && !strcmp(got.from, "KQ6XA"), "what was played reads %s from %s",
          got.to_n ? got.to[0] : "-", got.from);

    /* A frame of 2.35 s: its last 0.8 s are with the sound card, and tx_player.c only waits for them */
    before = blocks;
    CHECK(ale_tx_send(&f), "a short one");
    while (blocks < before + samples / BLOCK - 8) usleep(200);
    before = blocks;
    ale_tx_stop();
    CHECK(wait_for(ALE_TX_CUT) && !modem && blocks - before <= 2, "stopped near its end, within %d blocks",
          blocks - before);
    before = blocks;
    CHECK(ale_tx_send(&f), "once more");
    while (blocks < before + samples / BLOCK - 8) usleep(200);
    before = blocks;
    ale_tx_allow(false);
    CHECK(wait_for(ALE_TX_CUT) && !modem && blocks - before <= 2, "or switched off there, within %d blocks",
          blocks - before);
    ale_tx_allow(true);

    CHECK(ale_tx_send(&scan), "a long one");
    before = blocks;
    while (blocks < before + 60) usleep(500);
    before = blocks;
    ale_tx_stop();
    CHECK(wait_for(ALE_TX_CUT) && !modem && blocks - before <= 2, "stopped within %d blocks", blocks - before);

    CHECK(ale_tx_send(&scan), "another");
    while (blocks < before + 30) usleep(500);
    before = blocks;
    ptt    = true;
    CHECK(wait_for(ALE_TX_CUT) && !modem && blocks - before <= 2, "the operator's PTT stops it within %d blocks",
          blocks - before);
    before = keyed;
    CHECK(!ale_tx_send(&f), "and while it is pressed nothing is sent");
    ptt = false;

    other_tx = true;
    CHECK(ale_tx_send(&f) && wait_for(ALE_TX_CUT) && keyed == before && length_s == 0.0f,
          "nothing over another transmission");
    other_tx = false;

    CHECK(ale_tx_send(&scan), "another");
    usleep(30000);
    ale_tx_allow(false);
    CHECK(wait_for(ALE_TX_CUT) && !modem, "off in the middle: it stops");
    before = keyed;
    CHECK(!ale_tx_send(&f), "and nothing goes out any more");
    usleep(20000);
    CHECK(keyed == before, "off is off");
}

/* ---- The station on it ---- */

static ale_link_t station;
static ale_lqa_t  lqa;
static int64_t    now;

static void io_tune(void *ctx, int32_t hz) {
    (void)ctx;
    (void)hz;
}

static void io_fresh(void *ctx, int ms) {
    (void)ctx;
    (void)ms;
}

static int io_busy(void *ctx, int ms) {
    (void)ctx;
    (void)ms;
    return 0;
}

static bool io_send(void *ctx, const ale_frame_t *f) {
    (void)ctx;
    return ale_tx_send(f);
}

static void io_stop(void *ctx) {
    (void)ctx;
    ale_tx_stop();
}

static ale_tx_t io_sending(void *ctx) {
    (void)ctx;
    return ale_tx_state();
}

static bool io_may_send(void *ctx, int32_t hz) {
    (void)ctx;
    (void)hz;
    return true;
}

static unsigned io_dice(void *ctx) {
    (void)ctx;
    return 0;
}

static int64_t io_clock(void *ctx) {
    (void)ctx;
    return now / 1000;
}

static void io_tell(void *ctx, const ale_news_t *n) {
    (void)ctx;
    (void)n;
}

static const ale_io_t io = {io_tune, io_fresh, io_busy, io_send, io_stop, io_sending, io_may_send, io_dice, io_clock,
                            io_tell};

static void ticks(int ms) {
    for (int64_t end = now + ms; now < end; now += 20) ale_link_tick(&station, now);
}

/* A frame as the receiver would tell of it, word by word */
static void comes_in(const ale_frame_t *f) {
    ale_heard_t h = {.type = ALE_HEARD_WORD, .fresh = true, .tones = true, .noise = 0.1f};

    for (int i = 0; i < f->n; i++) {
        ticks(ALE_WORD_MS);
        h.word = f->w[i];
        ale_link_heard(&station, &h, now, now);
        h.fresh = false;
    }
    h.type  = ALE_HEARD_GAP;
    h.tones = false;
    ticks(200);
    ale_link_heard(&station, &h, now, now);
}

static void press_everything(void) {
    ale_link_scan(&station, true, now);
    ale_link_call(&station, "KQ6XA", 0, now);
    ale_link_call(&station, ALE_ALLCALL, 7185000, now);
    ale_link_answer(&station, now);
    ticks(3000);
    ale_link_answer(&station, now);
    ale_link_end(&station, now);
    ticks(3000);
}

static void off_means_no_ptt(void) {
    static const char *const to[] = {"ON6URE", "HFL", ALE_ALLCALL, "ON6???", "@@?"};
    ale_channel_t            ch[2] = {{.hz = 7185000, .scan = true}, {.hz = 14346000, .scan = true}};
    ale_cfg_t cfg = {.self = {.addr = "ON6URE", .net = {{"HFL", 1, 3}}, .nets = 1}, .call_ms = 15000, .tune_ms = 3000,
                     .listen = true};
    ale_frame_t f;
    int         before = keyed;

    /* As dialog_ale.c opens and closes it: the station, and the leave to transmit */
    ale_lqa_open(&lqa);
    CHECK(station.state == ALE_OFF, "the station is off when the GUI starts");
    press_everything();
    ale_tx_allow(true);
    ale_link_open(&station, &io, NULL, &cfg, &lqa, 7185000, now);
    ale_link_set_channels(&station, ch, 2);
    ale_link_close(&station);
    ale_tx_allow(false);
    for (size_t i = 0; i < sizeof(to) / sizeof(to[0]); i++) {
        ale_frame(&f, to[i], "KQ6XA", 10, NULL, false);
        comes_in(&f);
        press_everything();
    }
    usleep(50000);
    CHECK(keyed == before && !modem, "off: the radio was keyed %d times", keyed - before);

    /* On, scanning, called in every way, and no key pressed */
    ale_tx_allow(true);
    ale_link_open(&station, &io, NULL, &cfg, &lqa, 7185000, now);
    ale_link_set_channels(&station, ch, 2);
    ale_link_scan(&station, true, now);
    for (size_t i = 0; i < sizeof(to) / sizeof(to[0]); i++) {
        ale_frame(&f, to[i], "KQ6XA", 10, NULL, false);
        comes_in(&f);
        ticks(60000);
        ale_link_end(&station, now);
    }
    usleep(50000);
    CHECK(keyed == before && !modem, "scanning, and nobody pressed a key: keyed %d times", keyed - before);

    /* A key pressed: now it is */
    CHECK(ale_link_call(&station, "KQ6XA", 0, now) == ALE_CALL_STARTED, "the operator calls");
    ticks(3000);
    for (int i = 0; i < 100 && !modem; i++) usleep(1000);
    CHECK(keyed == before + 1 && modem, "and the radio is keyed");
    ptt = true;
    ale_link_ptt(&station, now);
    CHECK(wait_for(ALE_TX_CUT) && !modem, "until the operator's own PTT");
    ptt = false;
    ticks(60000);
    usleep(50000);
    CHECK(keyed == before + 1 && station.state == ALE_READY, "nothing follows it");

    /* And closed while it is on the air */
    CHECK(ale_link_call(&station, "KQ6XA", 0, now) == ALE_CALL_STARTED, "called again");
    ticks(3000);
    for (int i = 0; i < 100 && !modem; i++) usleep(1000);
    CHECK(modem, "on the air");
    ale_link_close(&station);
    ale_tx_allow(false);
    CHECK(wait_for(ALE_TX_CUT) && !modem, "off: let go at once");
    before = keyed;
    press_everything();
    usleep(50000);
    CHECK(keyed == before, "and nothing after it");
    ale_lqa_close(&lqa);
}

int main(void) {
    transmitter();
    off_means_no_ptt();
    return result("tx_test");
}
