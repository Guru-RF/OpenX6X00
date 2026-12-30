/* SPDX-License-Identifier: LGPL-2.1-or-later
 * Exercise Field Ops through the actual FT8 slot player, with a simulated dial,
 * clock and audio sink. No radio, keying or audio output is linked.
 */
#include "field/sotamat.h"
#include "board.h"
#include "cfg/cfg_api.h"
#include "main_screen.h"
#include "radio.h"
#include "tx_player.h"
#include <ft8lib/encode.h>
#include <ft8lib/message.h>
#include <assert.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int32_t freq = 14285000, mode = radio_mode_usb;
static int32_t target;
static bool capped, split, fail, pause_clock;
static atomic_bool waiting;
static int moves, sends, encoded;
static float power;
static const char *expected;

ComputedParamInt *cfg_fg_freq = (ComputedParamInt *)&freq;
ComputedParamInt *cfg_cur_mode = (ComputedParamInt *)&mode;
ParamFloat *cfg_pwr;

int32_t cparam_i_get(const ComputedParamInt *p) { return *(const int32_t *)p; }
void cparam_i_set(ComputedParamInt *p, int32_t v) { *(int32_t *)p = v; }
int32_t cfg_band_of(int32_t f) { return f < 10000000 ? 40 : 20; }
int32_t cfg_band_current(void) { return cfg_band_of(freq); }
bool cfg_band_dial_get(int32_t f, cfg_band_dial_t *d) { d->band_id = cfg_band_of(f); return true; }
bool cfg_band_dial_put(const cfg_band_dial_t *d) { assert(d->band_id != cfg_band_current()); return true; }
const char *cfg_tx_refusal(int32_t f) { return f == target ? NULL : "Outside TX range"; }
void main_screen_set_freq(uint64_t f) {
    freq = f;
    mode = radio_mode_lsb;  /* the band brings a mode of its own */
    moves++;
}
bool main_screen_freq_locked(void) { return false; }
bool main_screen_band_locked(void) { return false; }
bool main_screen_mode_locked(void) { return false; }
void main_screen_lock_freq(bool on) {}
void main_screen_lock_band(bool on) {}
void main_screen_lock_mode(bool on) {}
void main_screen_lock_ab(bool on) {}
radio_state_t radio_get_state(void) { return RADIO_RX; }
bool radio_get_modem(void) { return false; }
bool radio_no_data(void) { return false; }
uint32_t radio_caps(void) { return 0; }
int32_t radio_tx_freq(void) { return freq + (split ? 5000 : 0); }
void radio_set_digi_cap(bool on) { capped = on; }
float tx_digital_cap(void) { return 7.0f; }

float cfg_pwr_max_get(void) { return BOARD_PWR_MAX; }
float param_f_get(const ParamFloat *p) { assert(p == cfg_pwr); return power; }
void tx_info_set_length(float seconds) { assert(seconds == 15); }

/* The worker's clock starts at 12 seconds into the minute. */
static int64_t ns;
int __wrap_clock_gettime(clockid_t id, struct timespec *t) {
    assert(id == CLOCK_REALTIME);
    *t = (struct timespec){.tv_sec = ns / 1000000000, .tv_nsec = ns % 1000000000};
    return 0;
}
int __wrap_usleep(useconds_t us) {
    if (pause_clock) atomic_store(&waiting, true);
    else ns += us * 1000LL;
    return 0;
}
int __wrap_nanosleep(const struct timespec *t, struct timespec *left) {
    ns += t->tv_sec * 1000000000LL + t->tv_nsec;
    return 0;
}

/* Decode the exact payload handed to the tone encoder, then let it run. */
void __real_ft8_encode(const uint8_t *payload, uint8_t *tones);
void __wrap_ft8_encode(const uint8_t *payload, uint8_t *tones) {
    ftx_message_t msg = {0};
    char out[FTX_MAX_MESSAGE_LENGTH];
    memcpy(msg.payload, payload, sizeof(msg.payload));
    assert(ftx_message_get_type(&msg) == FTX_MESSAGE_TYPE_FREE_TEXT);
    assert(ftx_message_decode(&msg, NULL, out) == FTX_MESSAGE_RC_OK);
    assert(!strcmp(out, expected));
    encoded++;
    __real_ft8_encode(payload, tones);
}

bool __wrap_tx_player_stream(tx_fill_fn_t fill, void *data, int32_t hz, float gain, tx_abort_fn_t abort, void *ctx) {
    int16_t block[256];
    size_t n, total = 0;
    assert(!abort(ctx) && capped && tx_player_busy());
    assert(freq == target && mode == radio_mode_usb_dig && hz == TX_PLAYER_AUDIO_HZ);
    assert(tx_player_power() == (power > 7 ? 7 : power));
    int64_t late = ns - (sends + 1) * 15000000000LL;
    assert(late >= 0 && late < 50000000);   /* within a polling interval */
    if (fail) return false;
    while ((n = fill(block, 256, data))) total += n;
    assert(total == 79 * (AUDIO_PLAY_RATE * 160 / 1000));
    ns += 12640000000LL;
    sends++;
    return true;
}

static void run(const char *text, int32_t dial, float watts) {
    target = dial;
    expected = text;
    power = watts;
    moves = sends = encoded = 0;
    ns = 12000000000LL;
    assert(!sotamat_check(text));
    assert(!moves && !sotamat_active());
    assert(!sotamat_start(text, dial));
    assert(sotamat_start(text, dial));   /* no second job */
    while (!sotamat_finish(false)) sched_yield();
    assert(encoded == (fail ? 1 : 3));
    assert(sends == (fail ? 0 : 3) && sotamat_sent() == sends);
    assert(!sotamat_active() && !capped && !tx_player_busy());
    assert(moves == 2 && freq == 14285000 && mode == radio_mode_usb);
}

int main(void) {
    alarm(10);
    target = 7074000;
    const char *bad[] = {"S VA3NCA/1FF", "S VA3NCA/1FFHX", "S VA3NCA/1FF!", "s VA3NCA/1FFH"};
    for (unsigned i = 0; i < sizeof(bad) / sizeof(*bad); i++) {
        assert(sotamat_check(bad[i]));
        assert(sotamat_start(bad[i], target));
        assert(!sotamat_active() && !moves && !encoded && !sends);
    }
    split = true;
    assert(sotamat_start("S VA3NCA/1FFH", target));
    assert(!sotamat_active() && !sends && freq == 14285000 && mode == radio_mode_usb);
    split = false;
    pause_clock = true;
    assert(!sotamat_start("S VA3NCA/1FFH", target));
    while (!atomic_load(&waiting)) sched_yield();
    assert(sotamat_finish(true));
    assert(!encoded && !sends && !capped && !tx_player_busy() && freq == 14285000 && mode == radio_mode_usb);
    pause_clock = false;
    run("S VA3NCA/1FFH", 7074000, BOARD_PWR_MAX);
    run("CQ K1ABC FN20", 14074000, 2.5f);   /* even a standard CQ must use free text */
    fail = true;
    run("S VA3NCA/1FFH", 7074000, 5);
    puts("SOTAmat: OK");
}
