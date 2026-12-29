/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  2G ALE on the air (ale_tx.h).
 */

#include "ale_tx.h"

#include "ale_modem.h"
#include "audio.h"
#include "radio.h"
#include "tx_meters.h"
#include "tx_player.h"

#include <pthread.h>

static pthread_mutex_t mux = PTHREAD_MUTEX_INITIALIZER;
static bool            allowed, stop;
static bool            filled;          /* the whole frame is with the sound card */
static ale_tx_t        state = ALE_TX_IDLE;
static ale_mod_t       mod;             /* the TX thread's while the state is ALE_TX_ON */

/* The sound card has up to 0.8 s of the frame before it goes out, and tx_player.c waits for the end of that before it
 * lets the radio go: a frame that is stopped takes it back, so the radio is off the air at once */

/* The operator's PTT goes before ours */
static bool abort_cb(void *ctx) {
    bool cut;

    (void)ctx;
    pthread_mutex_lock(&mux);
    if (radio_get_ptt()) stop = true;
    cut = stop || !allowed;
    pthread_mutex_unlock(&mux);
    if (cut) audio_play_flush();
    return cut;
}

static size_t fill(int16_t *buf, size_t n, void *ctx) {
    n = ale_mod_fill(&mod, buf, n);
    if (!n) {
        pthread_mutex_lock(&mux);
        filled = true;                  /* from here on ale_tx_stop takes it back */
        pthread_mutex_unlock(&mux);
        abort_cb(ctx);                  /* tx_player does not ask again */
    }
    return n;
}

/* The tones are where they belong in the audio (750 to 2500 Hz), so the dial stays: the offset of the app is the
 * frequency tx_player takes the audio to be made on */
static void *tx_thread(void *arg) {
    bool sent = false;

    (void)arg;
    if (!abort_cb(NULL)) {
        tx_info_set_length((float)ale_frame_ms(&mod.frame) / 1000.0f);
        sent = tx_player_stream(fill, NULL, TX_PLAYER_AUDIO_HZ, tx_player_base_gain_offset(), abort_cb, NULL);
        if (!sent) tx_info_set_length(0);   /* tx_player does so too, but not when it never started */
    }
    pthread_mutex_lock(&mux);
    state = sent && !stop && allowed ? ALE_TX_SENT : ALE_TX_CUT;
    pthread_mutex_unlock(&mux);
    return NULL;
}

void ale_tx_allow(bool on) {
    if (!on) ale_tx_stop();
    pthread_mutex_lock(&mux);
    allowed = on;
    if (on && state != ALE_TX_ON) state = ALE_TX_IDLE;
    pthread_mutex_unlock(&mux);
}

bool ale_tx_send(const ale_frame_t *f) {
    pthread_t thread;
    bool      go = false;

    pthread_mutex_lock(&mux);
    if (allowed && state != ALE_TX_ON && f->n > 0 && !radio_get_ptt()) {
        ale_mod_start(&mod, f, AUDIO_PLAY_RATE);
        stop   = false;
        filled = false;
        state  = ALE_TX_ON;
        go    = pthread_create(&thread, NULL, tx_thread, NULL) == 0;
        if (go) pthread_detach(thread);
        else state = ALE_TX_CUT;
    }
    pthread_mutex_unlock(&mux);
    return go;
}

void ale_tx_stop(void) {
    bool take_back;

    pthread_mutex_lock(&mux);
    stop      = true;
    take_back = state == ALE_TX_ON && filled;
    pthread_mutex_unlock(&mux);
    if (take_back) audio_play_flush();
}

ale_tx_t ale_tx_state(void) {
    ale_tx_t s;

    pthread_mutex_lock(&mux);
    s = state;
    pthread_mutex_unlock(&mux);
    return s;
}
