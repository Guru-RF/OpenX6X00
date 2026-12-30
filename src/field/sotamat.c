/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Field Ops: send the phone app's message in three FT8 slots.
 */
#include "sotamat.h"

#include "../cfg/cfg_api.h"
#include "../ft8/tx_worker.h"
#include "../ft8/utils.h"
#include "../main_screen.h"
#include "../radio.h"

#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static struct {
    bool            active, keep_band;
    int32_t         freq, mode, dial;
    cfg_band_dial_t band;
    pthread_t       thread;
    ftx_message_t   msg;
    atomic_int      sent;
    atomic_bool     stop, done;
} tx;

static const char *pack(ftx_message_t *msg, const char *text) {
    if (!text || strlen(text) != SOTAMAT_LEN) return "Enter exactly 13 characters";
    /* The general QSO encoder can take two words for a pair of calls. */
    ftx_message_init(msg);
    if (ftx_message_encode_free(msg, text) != FTX_MESSAGE_RC_OK)
        return "FT8 allows A-Z, 0-9, space and + - . / ? only";
    return NULL;
}

const char *sotamat_check(const char *text) {
    ftx_message_t msg;
    return pack(&msg, text);
}

static bool stopped(void *ctx) {
    return atomic_load(&tx.stop) || radio_no_data() || radio_tx_freq() != tx.dial ||
           cparam_i_get(cfg_fg_freq) != tx.dial || cparam_i_get(cfg_cur_mode) != radio_mode_usb_dig;
}

static void *send_slots(void *arg) {
    if (tx_player_claim()) {
        /* Allow a second for band switching. Wait unkeyed for a fresh slot,
         * also after each send. tx_worker lines the audio up to the slot. */
        struct timespec now;
        clock_gettime(CLOCK_REALTIME, &now);
        const int period = (int)FT8_SLOT_TIME;
        int64_t slot = ftx_slot_start(now.tv_sec + 1, now.tv_nsec, FT8_SLOT_TIME) + period;

        while (!stopped(NULL) && atomic_load(&tx.sent) < SOTAMAT_SENDS) {
            clock_gettime(CLOCK_REALTIME, &now);
            /* A clock step must not leave the sender armed for a distant
             * future slot or make it catch up on a slot that has passed. */
            if (slot - now.tv_sec > period + 1 || now.tv_sec >= slot + period) break;
            if (now.tv_sec < slot) {
                usleep(50000);
                continue;
            }
            if (tx_worker_ft8(&tx.msg, stopped, NULL) != TX_WORKER_SENT) break;
            atomic_fetch_add(&tx.sent, 1);
            slot += period;
        }
        tx_player_release();
    }
    atomic_store(&tx.done, true);
    return NULL;
}

static void hold_dial(bool hold) {
    main_screen_lock_freq(hold);
    main_screen_lock_band(hold);
    main_screen_lock_mode(hold);
    main_screen_lock_ab(hold);
    radio_set_digi_cap(hold);  /* keep the digital cap even if PWR changes during TX */
}

static void restore(void) {
    main_screen_set_freq(tx.freq);
    cparam_i_set(cfg_cur_mode, tx.mode);  /* a band change loads its own mode */
    if (tx.keep_band) cfg_band_dial_put(&tx.band);
    hold_dial(false);
    tx.active = false;
}

const char *sotamat_start(const char *text, int32_t dial_hz) {
    if (tx.active) return "SOTAmat already sending";
    const char *why = pack(&tx.msg, text);
    if (why) return why;
    if (main_screen_freq_locked() || main_screen_band_locked() || main_screen_mode_locked())
        return "Unlock the frequency, band and mode first";
    if (radio_no_data()) return "No data from the base";
    if (radio_get_state() != RADIO_RX || radio_get_modem() || tx_player_busy()) return "Radio busy";
    why = cfg_tx_refusal(dial_hz);
    if (why) return why;

    tx.freq = cparam_i_get(cfg_fg_freq);
    tx.mode = cparam_i_get(cfg_cur_mode);
    tx.dial = dial_hz;
    tx.keep_band = cfg_band_of(dial_hz) != cfg_band_current() && cfg_band_dial_get(dial_hz, &tx.band);
    hold_dial(true);
    main_screen_set_freq(dial_hz);
    cparam_i_set(cfg_cur_mode, radio_mode_usb_dig);
    atomic_store(&tx.stop, false);
    atomic_store(&tx.done, false);
    atomic_store(&tx.sent, 0);
    if (stopped(NULL)) {
        restore();
        return "Check FT8 frequency, mode and split";
    }
    if (pthread_create(&tx.thread, NULL, send_slots, NULL) != 0) {
        restore();
        return "Cannot start FT8 sender";
    }
    tx.active = true;
    return NULL;
}

bool sotamat_active(void) {
    return tx.active;
}

int sotamat_sent(void) {
    return atomic_load(&tx.sent);
}

bool sotamat_finish(bool stop) {
    if (!tx.active) return true;
    if (stop) atomic_store(&tx.stop, true);
    else if (!atomic_load(&tx.done) || radio_get_state() != RADIO_RX) return false;
    pthread_join(tx.thread, NULL);
    restore();
    return true;
}
