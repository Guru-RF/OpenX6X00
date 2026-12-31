// SPDX-License-Identifier: LGPL-2.1-or-later
// Mic Shy (#723). The side key owns a local recording, never a transmitter or network session.
#include "mic_shy.h"

#include "audio.h"
#include "i18n.h"
#include "radio.h"
#include "util.h"
#include "voice.h"
#include "voice_net.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

static const mic_shy_turn_t first[] = {
    {"C Q, C Q. Golf four Lima Echo Echo, listening.",
     "G4LEE, this is Mike Zero Alpha Bravo Charlie. Over."},
    {"Mike zero Alpha Bravo Charlie, you're five and nine. Over.",
     "Thanks for the five and nine. You're five and seven. Over."},
    {"Thanks for the report. Seventy three from Golf four Lima Echo Echo.",
     "Seventy three, G4LEE. M0ABC clear."},
};

static const mic_shy_turn_t town[] = {
    {"C Q from Golf three Sierra Uniform Echo. Over.",
     "G3SUE, Mike Zero Alpha Bravo Charlie calling."},
    {"Mike zero Alpha Bravo Charlie, five and eight here. My name is Sue. Over.",
     "Hello Sue. You're five and nine. My name is Sam. Over."},
    {"Thanks Sam. I'm in York. Where are you?",
     "I'm in Bath, in the south west. Back to you, Sue."},
    {"Good to meet you, Sam. Seventy three from Golf three Sierra Uniform Echo.",
     "Thanks for the chat, Sue. G3SUE, M0ABC clear."},
};

static const mic_shy_turn_t cq[] = {
    {NULL, "CQ, CQ, this is Mike Zero Alpha Bravo Charlie, listening."},
    {"Mike zero Alpha Bravo Charlie, this is Golf seven Juliet Oscar Echo.",
     "G7JOE, thanks for calling. You're five and nine in Bath. Over."},
    {"Thanks. Five and six in Leeds. The name is Joe. Over.",
     "Thanks Joe. I'm Sam. Good to hear you from Leeds. Over."},
    {"All the best, Sam. Seventy three from Golf seven Juliet Oscar Echo.",
     "Seventy three, Joe. G7JOE, M0ABC clear."},
};

static const mic_shy_contact_t contacts[] = {
    {N_("First contact"), first, ARRAY_SIZE(first)},
    {N_("Name and town"), town, ARRAY_SIZE(town)},
    {N_("Call CQ"), cq, ARRAY_SIZE(cq)},
};

#define TAKE_SECONDS 20
#define CAPACITY (TAKE_SECONDS * AUDIO_CAPTURE_RATE)
_Static_assert(AUDIO_CAPTURE_RATE == AUDIO_PLAY_RATE, "practice plays the take at its recorded rate");

static mic_shy_t session;
static size_t played;
static uint64_t progress_ms;
static radio_listener_t held;

/* Only the audio callback writes a take. Never call audio_user_* under this lock:
 * the callback already holds the sound server's lock. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int16_t *take;
static size_t count;
static bool recording, audible;
static uint64_t from_ms;

bool mic_shy_capture(size_t n, const int16_t *samples) {
    if (!radio_rx_private()) return false;
    pthread_mutex_lock(&lock);
    if (recording && get_time() >= from_ms) {
        if (n > CAPACITY - count) n = CAPACITY - count;
        /* As in the voice keyer, warn about a missing hand mic without grading the reply. */
        for (size_t i = 0; !audible && i < n; i++) audible = abs(samples[i]) >= 330;
        memcpy(take + count, samples, n * sizeof(*samples));
        count += n;
    }
    pthread_mutex_unlock(&lock);
    return true;
}

static void stop(void) {
    if (session.state == MIC_STATION) voice_stop();
    if (session.state == MIC_PLAYING) audio_user_close(AUDIO_USER_MIC_SHY);
    if (session.state == MIC_RECORDING) {
        pthread_mutex_lock(&lock);
        recording = false;
        pthread_mutex_unlock(&lock);
        audio_user_rec(AUDIO_USER_MIC_SHY, false);
    }
    session.state = count ? MIC_REVIEW : MIC_READY;
    session.notice = NULL;
}

static void ptt(bool down) {
    if (session.state == MIC_BUSY) return;
    if (!down) {
        if (session.state == MIC_REVIEW) session.notice = NULL;
        if (session.state == MIC_RECORDING) {
            stop();
            if (!count) session.notice = N_("No audio. Hold the radio PTT a little longer.");
            else if (!audible) session.notice = N_("Very quiet. Check the hand mic and try again.");
        }
        return;
    }
    if (radio_get_state() != RADIO_RX) return;
    stop();
    audio_user_rec(AUDIO_USER_MIC_SHY, true);
    pthread_mutex_lock(&lock);
    count = 0;
    audible = false;
    from_ms = get_time() + 150;    /* same switch from receiver to hand mic as Zello */
    recording = true;
    pthread_mutex_unlock(&lock);
    session.state = MIC_RECORDING;
}

static void prompt(void) {
    const char *line = session.contact->turns[session.turn].station;
    if (!line) return;     /* the operator calls CQ first */
    if (voice_practice_say(line)) session.state = MIC_STATION;
    else session.notice = N_("Speech unavailable. Hold the radio PTT to reply.");
}

void mic_shy_repeat(void) {
    if (session.state == MIC_BUSY || session.state == MIC_RECORDING) return;
    stop();
    prompt();
}

static void begin_turn(void) {
    stop();
    count = 0;
    session.state = MIC_READY;
    prompt();
}

void mic_shy_change_contact(void) {
    if (session.state == MIC_BUSY || session.state == MIC_RECORDING) return;
    session.number = (session.number + 1) % session.total;
    session.contact = &contacts[session.number];
    session.turn = 0;
    begin_turn();
}

void mic_shy_next(void) {
    if (session.state != MIC_REVIEW && session.state != MIC_PLAYING) return;
    if (session.turn + 1 == session.contact->count) {
        mic_shy_change_contact();
    } else {
        session.turn++;
        begin_turn();
    }
}

void mic_shy_listen(void) {
    if (session.state == MIC_PLAYING) {
        stop();
    } else if (session.state == MIC_REVIEW && radio_get_state() == RADIO_RX) {
        if (audio_user_open(AUDIO_USER_MIC_SHY) < 0) {
            session.notice = N_("Cannot play recording");
            return;
        }
        audio_user_claim(AUDIO_USER_MIC_SHY);
        played = 0;
        progress_ms = get_time();
        session.notice = NULL;
        session.state = MIC_PLAYING;
    }
}

void mic_shy_tick(void) {
    static const char paused[] = N_("Practice paused. Release the hand mic PTT.");
    if (session.state == MIC_BUSY) return;
    if (radio_get_state() != RADIO_RX) {
        stop();
        session.notice = paused;
        return;
    }
    if (session.notice == paused) session.notice = NULL;
    if (session.state == MIC_STATION && !voice_busy()) {
        stop();
        if (voice_practice_failed()) session.notice = N_("Speech unavailable. Hold the radio PTT to reply.");
    } else if (session.state == MIC_RECORDING && get_time() >= from_ms + TAKE_SECONDS * 1000) {
        stop();
        session.notice = N_("20 second limit. Release the radio PTT.");
    } else if (session.state == MIC_PLAYING) {
        if (played < count) {
            size_t n = audio_user_write(AUDIO_USER_MIC_SHY, take + played, count - played);
            if (n) progress_ms = get_time();
            played += n;
        } else if (audio_user_drained(AUDIO_USER_MIC_SHY)) {
            stop();
            return;
        }
        if (get_time() - progress_ms > 3000) {
            stop();
            session.notice = N_("Cannot play recording");
        }
    }
}

const mic_shy_t *mic_shy_open(void) {
    session = (mic_shy_t){.contact = contacts, .total = ARRAY_SIZE(contacts), .state = MIC_BUSY};
    vnet_local_ptt(ptt);     /* even an unavailable practice window consumes the key */
    /* Even the busy window blocks TX, but only practice owns the capture device.
     * A relay needs receiver samples right through the squelch closing. */
    radio_listener_t who = vnet_current() ? RADIO_MIC_SHY_BUSY : RADIO_MIC_SHY;
    held = radio_listen_only(who, true) ? who : 0;
    if (!held) session.notice = N_("Radio busy. Reopen Mic Shy on receive.");
    else if (held == RADIO_MIC_SHY_BUSY) session.notice = N_("Stop the voice link and reopen Mic Shy.");
    else if (!(take = malloc(CAPACITY * sizeof(*take)))) session.notice = N_("No memory for recording");
    else {
        voice_practice(true);
        session.state = MIC_READY;
        prompt();
    }
    return &session;
}

void mic_shy_close(void) {
    vnet_local_ptt(NULL);
    if (take) {
        stop();
        voice_practice(false);
        free(take);
        take = NULL;
        count = 0;
    }
    if (held) radio_listen_only(held, false);
    held = 0;
}
