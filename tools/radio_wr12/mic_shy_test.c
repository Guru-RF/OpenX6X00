// SPDX-License-Identifier: LGPL-2.1-or-later
// Practice on the stub base. Only the sound device and speech worker are stood in for.
#include "fakes.h"
#include "gui_events.h"
#include "mic_shy.h"
#include "radio.h"
#include "voice.h"
#include "voice_net.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool rec, playing, speaking, practice, no_voice;
static bool linked;

const vnet_app_t *__wrap_vnet_current(void) {
    static const vnet_app_t link;
    return linked ? &link : NULL;
}

static int lines;
static size_t heard;
static int16_t sample = 500;

const char *i18n_tr(const char *text) { return text; }

void voice_practice(bool open) { practice = open; }
bool voice_busy(void) { return speaking; }
bool voice_practice_failed(void) { return false; }
void voice_stop(void) { speaking = false; }

bool voice_practice_say(const char *text) {
    assert(practice && !rec && !playing && *text && radio_listen_reason());
    if (no_voice) return false;
    lines++;
    speaking = true;
    return true;
}

void audio_user_rec(audio_user_t u, bool on) {
    assert(u == AUDIO_USER_MIC_SHY && !playing && !speaking && rec != on);
    rec = on;
    radio_set_play_mode(on ? AUDIO_PLAY_VOICE_REC : AUDIO_PLAY_OFF);
}

int audio_user_open(audio_user_t u) {
    assert(u == AUDIO_USER_MIC_SHY && !playing && !speaking && !rec);
    heard = 0;
    return 0;
}

void audio_user_claim(audio_user_t u) {
    assert(u == AUDIO_USER_MIC_SHY && !playing);
    playing = true;
    radio_set_play_mode(AUDIO_PLAY_ON);
}

size_t audio_user_write(audio_user_t u, const int16_t *buf, size_t n) {
    assert(u == AUDIO_USER_MIC_SHY && playing && n);
    if (n > 512) n = 512;
    for (size_t i = 0; i < n; i++) assert(buf[i] == sample);
    heard += n;
    return n;
}

bool audio_user_drained(audio_user_t u) {
    assert(u == AUDIO_USER_MIC_SHY && playing);
    return true;
}

void audio_user_close(audio_user_t u) {
    assert(u == AUDIO_USER_MIC_SHY && playing);
    playing = false;
    radio_set_play_mode(AUDIO_PLAY_OFF);
}

static void select_sdr(void) {
    assert(radio_listen_only(RADIO_WEB_SDR, true));
}

static void quiet(void) {
    assert(!base.ptt && !base.modem && !base.key && !base.swrscan && !base.ptt_starts);
    assert(!radio_get_ptt() && !radio_get_modem() && radio_get_state() == RADIO_RX);
    assert(!base.vox && base.train && base.pwr == 0 && radio_rx_private());
}

/* screen_main.c sends the key to side_ptt_key only if vnet_ptt_key declines it. */
static void side(keypad_state_t state) {
    assert(vnet_ptt_key(state));
    quiet();
}

static int16_t audio[1024];

static void answer(const mic_shy_t *s) {
    side(KEYPAD_PRESS);
    assert(rec && s->state == MIC_RECORDING && base.record && base.hmic == 18 && !base.imic);
    assert(mic_shy_capture(1024, audio));    /* still receiver audio, must be discarded */
    clock_add(700);
    side(KEYPAD_LONG);
    side(KEYPAD_PRESS);                      /* a duplicate must not restart the recording */
    assert(rec);
    sample++;
    for (int i = 0; i < 1024; i++) audio[i] = sample;
    assert(mic_shy_capture(1024, audio));
    mic_shy_next();
    mic_shy_change_contact();
    mic_shy_listen();
    assert(rec);
    side(KEYPAD_LONG_RELEASE);
    assert(!rec && s->state == MIC_REVIEW && !s->notice);
    assert(!base.record && base.hmic == 18 && base.imic == 12);
}

int main(void) {
    fake_cfg_init();
    radio_init();
    radio_start();
    gui_run();
    set_i(cfg_hmic, 18);
    set_i(cfg_imic, 12);
    assert(!mic_shy_capture(1024, audio));
    /* The receiver can be selected after the first check, during TX preparation. */
    radio_set_tx_prepare_fn(select_sdr);
    assert(radio_set_modem(true) == RADIO_TX_HELD && !base.modem);
    radio_set_tx_prepare_fn(NULL);
    radio_listen_only(RADIO_WEB_SDR, false);

    linked = true;
    const mic_shy_t *s = mic_shy_open();
    assert(s->state == MIC_BUSY && !practice && !mic_shy_capture(1024, audio));
    assert(vnet_ptt_key(KEYPAD_PRESS) && !rec && vnet_ptt_key(KEYPAD_RELEASE));
    assert(radio_set_modem(true) == RADIO_TX_HELD);
    assert(!radio_get_modem() && !radio_set_ptt(true) && !radio_set_morse_key(true));
    assert(!base.vox && base.train && base.pwr == 0 && !base.ptt_starts);
    mic_shy_close();
    assert(!radio_listen_reason() && !mic_shy_capture(1024, audio));
    linked = false;

    s = mic_shy_open();
    assert(s->state == MIC_STATION && speaking && lines == 1 && vnet_window_open());
    quiet();
    radio_set_play_mode(AUDIO_PLAY_ON);   /* interrupt the prompt before its speaker release */
    assert(base.record && !base.hmic && !base.imic);
    answer(s);
    assert(!radio_set_ptt(true));
    assert(radio_set_modem(true) == RADIO_TX_HELD);
    assert(!radio_set_morse_key(true));
    assert(!radio_start_swrscan(7100000));
    radio_start_atu();
    quiet();

    for (int i = 0; i < 2; i++) {
        mic_shy_listen();
        for (int j = 0; j < 3; j++) mic_shy_tick();
        assert(heard == 1024 && !playing && s->state == MIC_REVIEW);
        quiet();
        if (!i) answer(s);     /* replace the previous take */
    }
    mic_shy_repeat();
    assert(lines == 2 && speaking);
    speaking = false;
    mic_shy_tick();
    assert(s->state == MIC_REVIEW);

    for (int contact = 0; contact < 3; contact++) {
        int turns = s->contact->count;
        for (int turn = 0; turn < turns; turn++) {
            assert(s->number == contact && s->turn == turn);
            assert(*s->contact->turns[turn].reply);
            if (contact || turn) {
                assert(speaking == !(contact == 2 && !turn));    /* CQ starts with the operator */
                speaking = false;
                mic_shy_tick();
                assert(s->state == MIC_READY);
                answer(s);
            }
            mic_shy_next();
            quiet();
        }
    }
    assert(!s->number && !s->turn);
    side(KEYPAD_PRESS);
    side(KEYPAD_RELEASE);    /* a tap with no audio */
    assert(!rec && s->state == MIC_READY && s->notice);
    side(KEYPAD_PRESS);
    clock_add(200);
    int16_t silence[1024] = {0};
    for (int i = 0; i < 900; i++) assert(mic_shy_capture(1024, silence));
    clock_add(20000);
    mic_shy_tick();
    assert(!rec && s->state == MIC_REVIEW && s->notice);
    side(KEYPAD_LONG_RELEASE);
    mic_shy_change_contact();
    assert(s->number == 1 && s->turn == 0 && s->state == MIC_STATION);
    side(KEYPAD_PRESS);
    mic_shy_close();
    assert(!rec && !practice && !vnet_window_open() && !radio_listen_reason());
    assert(!base.record && base.hmic == 18 && base.imic == 12);
    assert(mic_shy_capture(1024, audio) && vnet_ptt_key(KEYPAD_LONG_RELEASE));
    assert(!base.ptt_starts && base.vox && !base.train && base.pwr == 5);

    assert(radio_rx_private());
    clock_add(300);
    assert(!radio_rx_private() && !mic_shy_capture(1024, audio));

    no_voice = true;
    assert(radio_listen_only(RADIO_WEB_SDR, true));
    s = mic_shy_open();
    assert(s->state == MIC_READY && s->notice);
    answer(s);
    mic_shy_listen();
    mic_shy_close();
    assert(!playing && radio_listen_reason());
    quiet();
    radio_listen_only(RADIO_WEB_SDR, false);

    /* A press that belonged to the radio before entry must still unkey it. */
    assert(!vnet_ptt_key(KEYPAD_PRESS) && radio_set_ptt(true) && base.ptt);
    assert(mic_shy_open()->state == MIC_BUSY && !practice);
    assert(!vnet_ptt_key(KEYPAD_RELEASE));
    radio_set_ptt(false);
    assert(!base.ptt && vnet_ptt_key(KEYPAD_PRESS) && !rec && vnet_ptt_key(KEYPAD_RELEASE));
    mic_shy_close();
    assert(!radio_listen_reason() && base.ptt_starts == 1 && !fake_errors);
    puts("Mic Shy: side PTT, local takes, contacts and receive-only hold passed");
    return 0;
}
