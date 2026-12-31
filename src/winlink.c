/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - Winlink: the radio's side of the Winlink modems and Pat (winlink.h)
 *
 *  The modem bridge. The modem, ardopcf, Mercury's bridge x6x00-mercury, XARA, VerityRF or x6x00-data2g,
 *  connects to WINLINK_ARDOP_SOCK (SOCK_SEQPACKET) and every packet is one message: a 4-byte header {type, arg,
 *  n} (host byte order), then n samples, mono, signed 16 bits, at the session's rate.
 *    H  modem -> GUI  hello on each connect, arg = the protocol version, the first message.
 *                     Version 1 (ardopcf): n = 0, 12000 Hz, a key of 30 s at most.
 *                     Version 2: n = 2, {the rate, 8000 or 12000 Hz; the longest key the modem
 *                     may need, in seconds}; the GUI keys for KEY_MAX_S at most. Mercury: 8000 Hz,
 *                     40 s; XARA and VerityRF: 12000 Hz, 30 s; Data2G: 8000 Hz, 30 s
 *    R  GUI -> modem  the receiver, 20 ms a message (240 samples at 12000 Hz, 160 at 8000); none
 *                     while the radio transmits, and dropped when the socket is full. For Mercury
 *                     only, arg = 0 (normal) or the current Mail Listen monitor id
 *    M  Mercury -> GUI  MONITOR line, NUL terminated in 64 words, arg echoes that nonzero id
 *    T  modem -> GUI  audio to send, n <= 1200
 *    P  modem -> GUI  arg 1: key now; arg 0: the end, every T before it is played out, then
 *                     the radio unkeys. A P 0 without a P 1 is an insurance unkey (ardopcf's)
 *  One client at a time: a new connection replaces the old one. Once its hello is in, a thread reads
 *  the receiver from PulseAudio at the session's rate (as the TCI server's capture does, the GUI's own
 *  capture and the decoders untouched) and a worker sends the modem's audio through tx_player, which
 *  keys the radio, caps the power and steers the drive as for the other digital modes. The client
 *  going ends everything: the stream stops, a transmission is cut and the radio unkeyed.
 *  Winlink is simplex: a key goes out only where the radio listens (radio_tx_freq() is the dial, no
 *  XIT, no RIT), on the frequency of the connection under way (Pat's last tune or the last key's,
 *  for REF_MS; then the dial again), and not while a QSY Pat was told was made could not be
 *  (missed_hz). Checked as it begins (tx_off_freq) and at each block of it (tx_abort). A frame
 *  the modem keys before the last one is out goes out in the same key, unless Pat asked a QSY
 *  meanwhile: then it is a key of its own, after the QSY.
 *
 *  P2P listening (#357) only while APP > Mail is open with Listen on, its operator at the radio: the app calls
 *  winlink_listen_start() and then winlink_listen_keep() each second, which writes WINLINK_LISTEN_FILE, stamped
 *  with the time since boot; our Pat (tools/pat, 0011) listens only on the transport that file names while it
 *  is fresh (3 s). The file goes when Listen goes off, the app is closed, the radio leaves the frequency, the
 *  screen goes dark, and as the GUI starts. A key while listening goes out only on that frequency, and one the
 *  modem makes for a call it took as listening ended is not taken (listen_refused).
 *
 *  Pat's QSY, the modem's key, and APP > Mail's Set freq and Listen all set USB-D even from USB (mode_usb_d).
 *  Once Winlink is done, mode_look restores the band's previous mode (#466).
 *
 *  The rigctld server, for Pat's hamlib rig on 127.0.0.1:WINLINK_RIG_PORT: one command a line
 *  (CR LF or LF), at most one line back. \get_freq (f), \set_freq (F: tunes as TCI does and sets
 *  USB-D as above), \get_ptt (t), \set_ptt (T: answered only, the modem keys
 *  through the socket; Pat runs with ptt_ctrl false), \chk_vfo, \quit (q); anything else RPRT -11.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#define _GNU_SOURCE     /* accept4 */

#include "winlink.h"

#include "app_window.h"
#include "audio.h"
#include "cfg/cfg_api.h"
#include "channel_list.h"
#include "cluster/spots.h"
#include "msg.h"
#include "radio.h"
#include "scheduler.h"
#include "screen_light.h"
#include "screen_main.h"
#include "tx_player.h"

#include "lvgl/lvgl.h"

#include <liquid/liquid.h>

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <pulse/error.h>
#include <pulse/simple.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define PROTO_V1        1               /* ardopcf: V1_RATE, keys of V1_KEY_S at most */
#define PROTO_V2        2               /* the rate and the longest key in the hello */
#define V1_RATE         12000
#define V1_KEY_S        30
#define KEY_MAX_S       40              /* one key at most, whatever the modem asks: Mercury's rounds are 30 s of air */
#define RATE_MAX        12000
#define RX_BLOCK_MAX    (RATE_MAX / 50) /* 20 ms, ardopcf's own block */
#define T_MAX           1200            /* samples in a T message at most */
#define RING_S          4               /* TX audio waiting, seconds of it: the modem sends 100 ms ahead of the clock */
#define IN_BLOCK_MAX    (RATE_MAX / 100)    /* 10 ms of the modem's audio a block: 441 samples to play */
#define OUT_MAX         1024            /* the resampler's output for a block, with room (1 + 2 r n) */
#define WAIT_MS         10              /* the worker looks at the ring this often while it waits */
#define SILENCE_MS      500             /* keyed without audio this long: unkeyed */
#define SWR_HOLD_MS     (5 * 60 * 1000) /* no keying this long after an SWR trip in a Winlink TX, on its band */
#define SWR_NEAR_HZ     100000          /* and this near the trip's frequency, whatever the band (swr_hold_covers) */
#define SWR_LATE_MS     2000            /* a trip counted this soon after our key ended was that key's (tx_refused) */
#define TURN_MS         500             /* after our own TX the base may still report it this long */

#define RIG_CLIENTS     4
#define RIG_LINE        256
#define TUNE_WAIT_MS    700             /* \set_freq waits this long for the LVGL thread (Pat reads for 1 s) */
#define MODE_WAIT_MS    500             /* a key waits this long for the LVGL thread's USB-D (key_mode) */
#define PENDING_MS      (30 * 1000)     /* a QSY asked on the air is done at the end of it, if within this */
#define REF_MS          (60 * 1000)     /* Pat's tune or the modem's key this recent: a connection under way */
#define PRESET_QSY_MS   4000            /* no first press of APP > Mail's Connect this soon after a tune of Pat's */
#define LISTEN_END_MS   10000           /* after P2P listening ended, keys of no session are refused until this quiet */
#define PAT_LATE_MS     10000           /* a key this soon after a connection of Pat's is its last, the modem's ID */

typedef struct {
    uint8_t  type;
    uint8_t  arg;
    uint16_t n;         /* samples after the header */
} hdr_t;

_Static_assert(sizeof(hdr_t) == 4, "the socket header is 4 bytes");

/* Where the modem's key stands, between the socket thread and the worker */
typedef enum {
    KEY_NONE,           /* receiving */
    KEY_WANTED,         /* a P 1 for the worker: its audio collects in the ring */
    KEY_ON,             /* on the air through tx_player */
    KEY_DISCARD,        /* refused, or ended before its P 0: the audio is thrown away until then */
} key_state_t;

/* The modem's connection: one at a time, so one of these */
static struct {
    int             fd;             /* -1: none */
    atomic_bool     quit;           /* the connection ends: its threads stop */
    pthread_t       rx_th, tx_th;
    bool            rx_up, tx_up;

    /* from the hello on, fixed for the connection */
    unsigned        proto;          /* the hello's version; 0: none yet, no threads */
    unsigned        rate;           /* the modem's audio, Hz */
    size_t          rx_block;       /* samples in an R, 20 ms */
    size_t          in_block;       /* the worker's block, 10 ms */
    size_t          ring_size;      /* RING_S of audio */
    uint64_t        key_limit_ms;   /* one key at most */

    pthread_mutex_t lock;           /* the key and the ring */
    pthread_cond_t  cond;           /* CLOCK_MONOTONIC */
    key_state_t     key;
    bool            eos;            /* the P 0 of this key came */
    bool            fill_done;      /* the last block of this key is given: later audio is not its */
    uint64_t        audio_ms;       /* the last T of this key, or the key itself */
    int16_t         ring[RING_S * RATE_MAX];
    size_t          head, len;      /* head: the oldest sample */
    bool            cut_on;         /* a frame keyed with Pat's QSY pending: this key ends after `cut` more */
    size_t          cut;            /* samples, the frame before it (in the ring) */

    /* the worker's alone */
    msresamp_rrrf   rs;             /* the rate -> 44100, made at the hello, its state kept from block to block */
    size_t          tail_len;       /* zeros that bring out what the filter still holds */
    float           out[OUT_MAX];
    int16_t         pend[OUT_MAX];  /* resampled, not yet given to tx_player */
    size_t          pend_pos, pend_len;
    uint64_t        key_ms;
    int32_t         key_hz;         /* where this key goes out: the frequency the radio listens on */
} ses = {.fd = -1};

/* The worker's, kept from one connection to the next */
static uint64_t unkey_ms;           /* our last transmission ended */
static int32_t  unkey_hz;           /* where it went out */
static atomic_ullong swr_trip_ms;   /* the SWR protection stopped one, 0 never (the radio file reads it) */
static atomic_int    swr_trip_hz;   /* where that one went out: the hold is there (swr_hold_covers) */
static unsigned key_trips;          /* radio_swr_trips() when our last key began */
static atomic_bool keying;          /* the worker transmits: on_air() may not show it yet, or no more */

static void rig_pending_tune(void);
static void said_refused(const char *why);
static void said_qsy(int32_t hz, const char *why);
static int  swr_hold_left_s(void);
static void swr_hold_begin(void);
static const char *swr_held(int32_t hz);
static atomic_int    pending_hz;    /* a \set_freq asked on the air, done once it is over; 0 none */
static atomic_int    missed_hz;     /* a QSY Pat was told was done and that could not be (rig_pending_tune); 0 none */
/* The frequency of the connection under way: Pat's last tune, or where the modem last keyed; 0 none. Written by
 * the rig thread under tune_lock, and by the worker in tx_off_freq after its own rig_pending_tune: a \set_freq
 * from then on is kept for later (keying), so never both at once */
static atomic_int    ref_hz;
static atomic_ullong ref_ms;
static atomic_ullong pat_tune_ms;   /* Pat's last \set_freq, made or kept for later; 0 none (winlink_preset) */
static atomic_ullong pat_held_ms;   /* when a connection of Pat's was last seen under way (pat_connected); 0 never */
/* APP > Mail: set on the socket and LVGL threads, read by the worker */
static atomic_bool   modem_audio;   /* both bridge workers running */
static atomic_int    aprs_hz;       /* the dial reserved for APRS, zero outside that page */
static atomic_ullong aprs_until;    /* one key for the manual beacon, zero in receive */
static atomic_int    listen_hz;     /* the radio listens for P2P calls there; 0 not */
static atomic_ullong listen_start_ms;   /* when the last listening began */
static atomic_ullong listen_end_ms; /* when it ended, or a key was refused since (listen_refused); 0 never */
static const char *listen_refused(int32_t rx, uint64_t now);

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000ULL + ts.tv_nsec / 1000000;
}

/* The radio on the air, whoever keyed it */
static bool on_air(void) {
    return radio_get_modem() || radio_get_state() != RADIO_RX;
}

/* ---- The TX audio ring, under ses.lock ---------------------------------------------- */

static void ring_clear(void) {
    ses.head = ses.len = 0;
}

static void ring_push(const int16_t *s, size_t n) {
    static uint64_t said;

    if (n > ses.ring_size - ses.len) {
        if (now_ms() - said > 5000) {
            said = now_ms();
            LV_LOG_WARN("winlink: TX audio overflow, %zu samples dropped", n - (ses.ring_size - ses.len));
        }
        n = ses.ring_size - ses.len;
    }
    for (size_t i = 0, at = (ses.head + ses.len) % ses.ring_size; i < n; i++, at = (at + 1) % ses.ring_size)
        ses.ring[at] = s[i];
    ses.len += n;
}

/* Up to n samples out of the ring, as floats */
static size_t ring_take(float *out, size_t n) {
    if (n > ses.len)
        n = ses.len;
    for (size_t i = 0; i < n; i++) {
        out[i] = ses.ring[ses.head] / 32768.0f;
        ses.head = (ses.head + 1) % ses.ring_size;
    }
    ses.len -= n;
    return n;
}

static void wait_ms(int ms) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    ts.tv_nsec += ms * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }
    pthread_cond_timedwait(&ses.cond, &ses.lock, &ts);
}

/* ---- The modem's messages, on the socket thread ------------------------------------- */

static bool session_hello(const hdr_t *h, const int16_t *samples);

/* Under ses.lock: a new key, its audio from now on */
static void key_new(void) {
    ses.key      = KEY_WANTED;
    ses.eos      = false;
    ses.audio_ms = now_ms();
    ses.cut_on   = false;
    ring_clear();
}

/* P 1, under ses.lock */
static void key_on(void) {
    switch (ses.key) {
        case KEY_NONE:
        case KEY_DISCARD:   /* a P 0 lost on the way: a new key all the same */
            key_new();
            break;
        case KEY_WANTED:
            break;
        case KEY_ON:
            /* The next frame before this one is out: one transmission, the radio stays keyed.
             * Once the last block was given, it is a key of its own after this one. So it is when Pat
             * asked a QSY during this one: the next frame is for the new frequency, and the QSY is made
             * before a key (tx_off_freq), so this key ends where this frame does (next_block) */
            if (ses.fill_done) {
                key_new();
            } else {
                if (ses.eos && atomic_load(&pending_hz) && !ses.cut_on) {
                    ses.cut_on = true;
                    ses.cut    = ses.len;
                }
                ses.eos      = false;
                ses.audio_ms = now_ms();
            }
            break;
    }
}

/* P 0, under ses.lock */
static void key_off(void) {
    switch (ses.key) {
        case KEY_NONE:      /* an insurance unkey (ardopcf's) */
            break;
        case KEY_DISCARD:
            ses.key = KEY_NONE;
            break;
        case KEY_WANTED:
        case KEY_ON:
            ses.eos = true;
            break;
    }
}

/* Mail Listen's passive Mercury reports. Each start gets a new id so packets still in the
 * socket cannot repopulate the display after Monitor or Listen was switched off. */
static atomic_uchar monitor_id;
static atomic_ullong monitor_until;
static pthread_mutex_t monitor_lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    char call[16], kind[5];
} heard[2];

void winlink_monitor_update(bool ready) {
    static uint8_t next_id;     /* LVGL thread only */
    bool on = ready && atomic_load(&listen_hz) && param_i_get(cfg_mail_monitor);

    if (on == (atomic_load(&monitor_id) != 0))
        return;
    pthread_mutex_lock(&monitor_lock);
    memset(heard, 0, sizeof(heard));
    if (on)
        next_id = next_id == UINT8_MAX ? 1 : next_id + 1;
    atomic_store(&monitor_id, on ? next_id : 0);
    pthread_mutex_unlock(&monitor_lock);
}

/* process_monitor_frame() only names the sender of a CALL or CQ. Never infer a
 * peer from a session id, a CRC or the last connection. */
static void monitor_line(uint8_t id, const char *line) {
    char kind[5], call[16], end;

    if (!id || id != atomic_load(&monitor_id) || !memchr(line, 0, 128))
        return;
    if (sscanf(line, "MONITOR %*15[A-Z0-9_] %4[A-Z] FROM=%15[A-Z0-9-]%c", kind, call, &end) != 3 ||
        end != ' ' || (strcmp(kind, "CALL") && strcmp(kind, "CQ")))
        return;

    pthread_mutex_lock(&monitor_lock);
    if (id == atomic_load(&monitor_id)) {
        if (strcmp(heard[0].call, call))
            heard[1] = heard[0];
        strcpy(heard[0].call, call);
        strcpy(heard[0].kind, kind);
    }
    pthread_mutex_unlock(&monitor_lock);
}

void winlink_monitor_text(char *out, size_t n) {
    pthread_mutex_lock(&monitor_lock);
    if (heard[1].call[0])
        snprintf(out, n, "%s %s    %s %s", heard[0].call, heard[0].kind, heard[1].call, heard[1].kind);
    else if (heard[0].call[0])
        snprintf(out, n, "%s %s", heard[0].call, heard[0].kind);
    else if (n)
        out[0] = 0;
    pthread_mutex_unlock(&monitor_lock);
}

/* One message. False: a client we do not speak with */
static bool ardop_msg(const hdr_t *h, const int16_t *samples, ssize_t len) {
    if (len < (ssize_t)sizeof(*h) || len != (ssize_t)(sizeof(*h) + h->n * sizeof(int16_t)))
        return true;    /* cut or padded: not ours to guess */

    if (h->type == 'H')
        return session_hello(h, samples);
    if (!ses.proto)
        return true;    /* before the hello: no rate, no worker */

    switch (h->type) {
        case 'M':
            if (ses.rate == 8000 && h->n == 64)
                monitor_line(h->arg, (const char *)samples);
            break;
        case 'T':
            if (h->n > T_MAX)
                break;
            pthread_mutex_lock(&ses.lock);
            if (ses.key == KEY_WANTED || (ses.key == KEY_ON && !ses.fill_done)) {
                ring_push(samples, h->n);
                ses.audio_ms = now_ms();
                pthread_cond_broadcast(&ses.cond);
            }
            pthread_mutex_unlock(&ses.lock);
            break;
        case 'P':
            pthread_mutex_lock(&ses.lock);
            if (h->arg)
                key_on();
            else
                key_off();
            pthread_cond_broadcast(&ses.cond);
            pthread_mutex_unlock(&ses.lock);
            break;
        default:
            break;
    }
    return true;
}

/* ---- The receiver to the modem ------------------------------------------------------ */

/* While the modem is there: its own record stream at its rate in 20 ms fragments, PulseAudio
 * converts the codec's 44.1 kHz. Never blocks on the socket: a full one drops the message */
static void *rx_thread(void *arg) {
    int        fd = *(int *)arg;
    pa_simple *pa = NULL;
    bool       said = false;
    size_t     bytes = ses.rx_block * sizeof(int16_t);
    struct {
        hdr_t   h;
        int16_t pcm[RX_BLOCK_MAX];
    } m = {.h = {.type = 'R', .arg = 0, .n = (uint16_t)ses.rx_block}};

    while (!atomic_load(&ses.quit)) {
        if (radio_rx_private()) {
            if (pa) pa_simple_free(pa);
            pa = NULL;
            usleep(50000);
            continue;
        }
        if (!pa) {
            pa_sample_spec spec = {.format = PA_SAMPLE_S16NE, .rate = ses.rate, .channels = 1};
            /* 0.5 s kept at most: a stall drops audio, it never grows the delay */
            pa_buffer_attr attr = {.maxlength = ses.rate, .tlength = (uint32_t)-1, .prebuf = (uint32_t)-1,
                                   .minreq = (uint32_t)-1, .fragsize = bytes};
            int            err  = 0;

            pa = pa_simple_new(NULL, "OpenX6X00 Winlink", PA_STREAM_RECORD, BOARD_PA_SOURCE, "Winlink RX", &spec,
                               NULL, &attr, &err);
            if (!pa) {
                if (!said)
                    LV_LOG_ERROR("winlink: no capture stream: %s", pa_strerror(err));
                said = true;
                for (int i = 0; i < 20 && !atomic_load(&ses.quit); i++)
                    usleep(50000);
                continue;
            }
        }
        if (pa_simple_read(pa, m.pcm, bytes, NULL) < 0 || radio_rx_private()) {
            pa_simple_free(pa);
            pa = NULL;
            usleep(100000);     /* a stream that fails at once does not spin */
            continue;
        }
        if (on_air())
            continue;   /* the capture is not the receiver now; the modem does not listen either */
        if (ses.rate == 8000) {
            m.h.arg = atomic_load(&monitor_id);
            if (m.h.arg && now_ms() >= atomic_load(&monitor_until))
                m.h.arg = 0;    /* no more keeps from the GUI */
        }
        /* full: dropped, the modem catches up; gone: the socket thread ends the connection */
        send(fd, &m, sizeof(m.h) + bytes, MSG_DONTWAIT | MSG_NOSIGNAL);
    }
    if (pa)
        pa_simple_free(pa);
    return NULL;
}

/* ---- The modem's audio on the air --------------------------------------------------- */

/* The next block into pend; false at the end of the key: its P 0 and every sample played, no
 * audio for SILENCE_MS, or the client gone */
static bool next_block(void) {
    float    in[IN_BLOCK_MAX];
    size_t   k    = 0;
    bool     end  = false, tail = false;
    unsigned ny   = 0;

    pthread_mutex_lock(&ses.lock);
    for (;;) {
        if (ses.fill_done || atomic_load(&ses.quit)) {
            end = true;
            break;
        }
        if (ses.cut_on) {
            /* The frame before Pat's QSY to its end, then this key's; the next one waits in the ring for
             * the worker, which keys it once the QSY is made */
            if (ses.cut) {
                k = ring_take(in, LV_MIN(ses.in_block, ses.cut));
                ses.cut -= k;
            } else {
                tail       = true;
                ses.cut_on = false;
                ses.key    = KEY_WANTED;
            }
            break;
        }
        if (ses.len >= ses.in_block || (ses.eos && ses.len)) {
            k = ring_take(in, ses.in_block);
            break;
        }
        if (ses.eos) {
            tail = true;    /* all of it in: what the filter still holds, then the end */
            break;
        }
        if (now_ms() - ses.audio_ms > SILENCE_MS) {
            LV_LOG_WARN("winlink: no audio from the modem for %d ms, unkeyed", SILENCE_MS);
            end = true;
            break;
        }
        wait_ms(WAIT_MS);
    }
    if (end || tail)
        ses.fill_done = true;
    pthread_mutex_unlock(&ses.lock);

    if (end) {
        if (atomic_load(&ses.quit))
            audio_play_flush();     /* the modem gone: off the air now, not after the queue */
        return false;
    }
    if (tail) {
        k = ses.tail_len;
        memset(in, 0, k * sizeof(float));
    }
    msresamp_rrrf_execute(ses.rs, in, (unsigned)k, ses.out, &ny);
    for (unsigned i = 0; i < ny; i++)
        ses.pend[i] = (int16_t)lrintf(LV_CLAMP(-32767.0f, ses.out[i] * 32768.0f, 32767.0f));
    ses.pend_pos = 0;
    ses.pend_len = ny;
    return ny > 0 || !tail;
}

/* tx_player's fill: at most a block (10 ms) a call, the low-latency stream takes no more at once */
static size_t tx_fill(int16_t *buf, size_t n, void *ctx) {
    (void)ctx;
    while (ses.pend_pos == ses.pend_len) {
        if (!next_block())
            return 0;
    }
    size_t k = LV_MIN(n, ses.pend_len - ses.pend_pos);

    memcpy(buf, ses.pend + ses.pend_pos, k * sizeof(int16_t));
    ses.pend_pos += k;
    return k;
}

/* 14105000 as "14.105.000" */
static const char *mhz(char *s, size_t size, int32_t hz) {
    snprintf(s, size, "%d.%03d.%03d", (int)(hz / 1000000), (int)(hz / 1000 % 1000), (int)(hz % 1000));
    return s;
}

/* tx_player's abort, once a block, before it is played: the client gone, the key too long, a digital app opened, or
 * its frequency left. Split turned on, a shift, XIT, the other VFO, the dial turned: the base sends the rest of it
 * elsewhere. An app holds the radio's mode and audio as well, also one that opens on this frequency */
static bool tx_abort(void *ctx) {
    (void)ctx;
    bool        quit  = atomic_load(&ses.quit);
    bool        limit = now_ms() - ses.key_ms > ses.key_limit_ms;
    const char *app   = main_screen_digital_app();
    int32_t     tx    = radio_tx_freq() + param_i_get(cfg_xit);
    bool        moved = tx != ses.key_hz || cparam_i_get(cfg_fg_freq) != ses.key_hz;

    if (!quit && !limit && !app && !moved)
        return false;
    if (limit) {
        LV_LOG_WARN("winlink: keyed for %d s, unkeyed", (int)(ses.key_limit_ms / 1000));
        msg_schedule_text_fmt("Winlink: TX stopped after %d s", (int)(ses.key_limit_ms / 1000));
    } else if (app && !quit) {
        /* before the frequency: an app opening usually moves it too, and the app is what to close */
        LV_LOG_WARN("winlink: %s opened, unkeyed", app);
        msg_schedule_text_fmt("Winlink: TX stopped, %s is open", app);
    } else if (moved && !quit) {
        char f[16];

        LV_LOG_WARN("winlink: the TX frequency left %d Hz, unkeyed", (int)ses.key_hz);
        msg_schedule_text_fmt("Winlink: TX stopped, it left %s MHz", mhz(f, sizeof(f), ses.key_hz));
    }
    pthread_mutex_lock(&ses.lock);
    ses.fill_done = true;
    pthread_mutex_unlock(&ses.lock);
    audio_play_flush();     /* this thread's stream: what tx_player plays into */
    return true;
}

/* ---- What the GUI itself holds: an app, a refused QSY ------------------------------- */

/* A digital app open (FT8, PSK, Olivia, RTTY...) holds the radio's frequency, mode and audio: Winlink would key
 * between its slots on its frequency, or tune it away. Why, into why; false: none is open. Any thread */
static bool app_holds_radio(char *why, size_t n) {
    const char *app = main_screen_digital_app();

    if (!app)
        return false;
    snprintf(why, n, "%s is open, close it", app);
    return true;
}

/* Why Pat's QSY to f is not made, into why; false: it is made. The LVGL thread */
static bool tune_refused(int32_t f, char *why, size_t n) {
    const char *no = NULL;

    if (app_holds_radio(why, n))
        return true;
    if (on_air())
        no = "the radio is on the air";
    else if (main_screen_freq_locked())
        no = "the frequency is locked (LOCK)";
    else if (!cfg_is_valid_hw_freq(f))
        no = "not a frequency the radio can tune";
    if (no)
        snprintf(why, n, "%s", no);
    return no != NULL;
}

/* A QSY of Pat's not made: said on the screen, where Pat's log only has "Unable to QSY" */
static void qsy_refused(int32_t f, const char *why) {
    char a[16];

    LV_LOG_WARN("winlink: no QSY to %d Hz, %s", (int)f, why);
    msg_schedule_text_fmt("Winlink: no QSY to %s MHz, %s", mhz(a, sizeof(a), f), why);
    said_qsy(f, why);
}

/* Why the modem's key is not taken, the radio's state; NULL: it is, if tx_off_freq and the SWR hold agree */
static const char *tx_refused(void) {
    static char app[64];    /* the worker's */

    if (app_holds_radio(app, sizeof(app)))
        return app;     /* also while it transmits: the app is what to close */
    /* Our own transmission just ended: the base reports RX on its next packet */
    while (!radio_get_modem() && radio_get_state() != RADIO_RX && now_ms() - unkey_ms < TURN_MS &&
           !atomic_load(&ses.quit))
        usleep(10000);
    if (on_air())
        return "the radio is on the air";
    /* A trip the guard reported after our last key ended (its callback runs on the LVGL thread,
     * maybe after tx_player returned) counts for that key: its hold begins (swr_held). Only one counted
     * as it ended: a later one stopped another transmission (a PTT, FT8, maybe on another band) and
     * holds no Winlink band. Up to v0.3.8 any later one counted too, and said "no TX for 5 minutes"
     * also hours on (#147) */
    if (unkey_ms && radio_swr_trips() != key_trips) {
        int64_t after = (int64_t)(radio_swr_trip_at() - unkey_ms);

        if (after <= SWR_LATE_MS) {
            swr_hold_begin();
        } else {
            key_trips = radio_swr_trips();
            LV_LOG_WARN("winlink: an SWR trip %lld s after our last key, another transmission's: no hold",
                        (long long)(after / 1000));
        }
    }
    return NULL;
}

/* Pat's QSY or the modem's key less than REF_MS ago: a connection under way, as the keys go by it */
static bool ref_recent(void) {
    uint64_t at = atomic_load(&ref_ms);

    return atomic_load(&ref_hz) && at && now_ms() - at < REF_MS;
}

bool winlink_busy(void) {
    if (ses.fd < 0)     /* the socket thread's: an int read */
        return false;
    return atomic_load(&keying) || ref_recent();
}

/* ---- USB-D while Winlink needs it, then the mode from before (#466) ------------------ */

/* The settings keep a mode for each band and VFO. Set and never taken back, USB-D was what the gateway's band opened in
 * from then on, and the band Pat tuned back to with it: a microphone's PTT gives no power there, and the SSB key only
 * goes to LSB-D. So each one USB-D was set on is owed the mode from before. The LVGL thread's; mode_look reads how many
 * there are */
typedef struct {
    int32_t band, vfo;  /* where: cfg_band_current(), -1 between the bands */
    int32_t hz;         /* the dial there */
    int32_t mode;       /* the mode from before */
} mode_was_t;

#define MODES_OWED_MAX 8        /* one or two, but under the Scanner, with one gateway after another chosen */
static mode_was_t mode_was[MODES_OWED_MAX];
static atomic_int modes_owed;

static bool mode_is_data(int32_t mode) {
    return mode == radio_mode_usb_dig || mode == radio_mode_lsb_dig;
}

/* A mode the operator chose there since stays, but LSB-D goes too: it is what the SSB key makes of USB-D. The frequency
 * is left alone */
static void mode_back(const mode_was_t *was) {
    cfg_band_dial_t d;
    ParamInt       *p  = was->vfo == RADIO_VFO_A ? cfg_band_vfoa_mode : cfg_band_vfob_mode;
    int             at = CFG_BAND_DIAL_MODE + was->vfo;

    if (cfg_band_current() == was->band) {
        if (!mode_is_data(param_i_get(p)))
            return;
        param_i_set(p, was->mode);
    } else {
        /* the radio is on another band: this one's as the settings keep it */
        if (!cfg_band_dial_get(was->hz, &d) || !d.stored[at] || !mode_is_data(d.val[at]))
            return;
        d.val[at] = was->mode;
        cfg_band_dial_put(&d);
    }
    LV_LOG_USER("winlink: back to %s, on %d Hz", channels_mode_name(was->mode), (int)was->hz);
}

void winlink_mode_back(void) {
    int n = atomic_load(&modes_owed);

    if (main_screen_mode_locked())      /* an app holds the mode: they stay owed */
        return;
    for (int i = 0; i < n; i++)
        mode_back(&mode_was[i]);
    atomic_store(&modes_owed, 0);
}

/* USB-D on the dial for Winlink. False if an app holds it in another mode. The LVGL thread */
static bool mode_usb_d(void) {
    int32_t mode = cparam_i_get(cfg_cur_mode), band = cfg_band_current(), vfo = param_i_get(cfg_band_current_vfo);
    int     n, i = 0;

    if (mode == radio_mode_usb_dig)
        return true;
    if (main_screen_mode_locked())
        return false;
    if (atomic_load(&modes_owed) == MODES_OWED_MAX)
        winlink_mode_back();
    n = atomic_load(&modes_owed);
    while (i < n && (mode_was[i].band != band || mode_was[i].vfo != vfo))
        i++;
    if (i == n) {       /* else changed by hand meanwhile: owed is still the one before Winlink */
        mode_was[i] = (mode_was_t){.band = band, .vfo = vfo, .hz = cparam_i_get(cfg_fg_freq), .mode = mode};
        atomic_store(&modes_owed, n + 1);
    }
    cparam_i_set(cfg_cur_mode, radio_mode_usb_dig);
    LV_LOG_USER("winlink: %s to USB-D%s", channels_mode_name(mode),
                atomic_load(&keying) ? " for the modem's key" : "");
    return true;
}

/* An app is open that puts the radio back as it closes, in the mode it found it in: USB-D, when it was opened during a
 * connection. What is owed is given back after that */
static bool app_puts_back(void) {
    return main_screen_digital_app() || dialog_restores_radio();
}

/* The dial to hz for Winlink. A band it leaves gets its mode back first, while it is the one in use. The LVGL thread */
static void dial_to(int32_t hz) {
    if (cfg_band_of(hz) != cfg_band_current() && !app_puts_back())
        winlink_mode_back();
    main_screen_set_freq((uint64_t)hz);
}

/* A connection of Pat's is under way: Pat holds WINLINK_SESSION_LOCK shared from Connect's start to its end, after its
 * tune back, and while a call that came in runs (tools/pat, 0013); one that was killed holds nothing. Read in the
 * kernel's list of locks: trying the lock here could have Pat refuse a connection that begins. The kernel may take its
 * time over the list: not on the LVGL thread, nor the worker's */
static bool pat_connected(void) {
    struct stat st;
    char        line[128];
    bool        held = false;
    FILE       *f;

    if (stat(WINLINK_SESSION_LOCK, &st) != 0 || !(f = fopen("/proc/locks", "re")))
        return false;
    while (!held && fgets(line, sizeof(line), f)) {
        unsigned           maj, min;
        unsigned long long ino;

        held = sscanf(line, "%*d: FLOCK ADVISORY READ %*d %x:%x:%llu", &maj, &min, &ino) == 3 &&
               maj == major(st.st_dev) && min == minor(st.st_dev) && ino == st.st_ino;
    }
    fclose(f);
    if (held)
        atomic_store(&pat_held_ms, now_ms());
    return held;
}

/* Whether USB-D is still needed: the radio is on the air or about to be, APP > Mail listens or has it on a gateway's
 * frequency (Set freq), or a QSY or a key came in the last minute that was none of Pat's connection, over by now: a
 * gateway chosen in the web mailbox, before Connect, or another program that uses the modem. The LVGL thread */
static bool mode_needed(void) {
    if (on_air() || atomic_load(&keying) || atomic_load(&pending_hz) || atomic_load(&listen_hz) ||
        atomic_load(&aprs_hz) || winlink_preset_at(cparam_i_get(cfg_fg_freq)))
        return true;
    return ref_recent() && atomic_load(&ref_ms) > atomic_load(&pat_held_ms) + PAT_LATE_MS;
}

/* A connection that began since mode_look saw none sets USB-D again, at its first key if not before */
static void mode_look_cb(void *arg) {
    (void)arg;
    if (!app_puts_back() && !mode_needed())
        winlink_mode_back();
}

/* Each second (radio_file_thread) */
static void mode_look(void) {
    if (!atomic_load(&modes_owed) || pat_connected())
        return;
    if (!on_air() && !atomic_load(&keying) && !atomic_load(&pending_hz))
        scheduler_put(mode_look_cb, NULL, 0);
    else if (now_ms() - atomic_load(&pat_held_ms) < PAT_LATE_MS)
        atomic_store(&pat_held_ms, now_ms());   /* a connection's last frame, and the tune back that waits for it */
}

static atomic_uint mode_done;   /* the last key_mode() request mode_cb went through */

/* LVGL thread: USB-D for the modem's key, as Pat's QSY sets it (tune_cb) */
static void mode_cb(void *arg) {
    mode_usb_d();
    atomic_store(&mode_done, *(unsigned *)arg);
}

/* NULL if the dial is in USB-D for the modem's key, otherwise the reason the key was refused.
 * Only Pat's QSY set USB-D: a connection with no frequency in it (a call typed in, a gateway without one) keyed in
 * the dial's mode, in CW 0.0 to 0.4 W at full ALC on the bench X6100, in AM or FM not what the gateway listens for.
 * The worker, keying set */
static const char *key_mode(void) {
    static char     why[64];
    static unsigned last;
    int32_t         mode = cparam_i_get(cfg_cur_mode);

    if (mode == radio_mode_usb_dig)
        return NULL;
    if (!++last)
        last = 1;
    unsigned id = last;

    if (scheduler_put(mode_cb, &id, sizeof(id)))
        for (int ms = 0; atomic_load(&mode_done) != id && ms < MODE_WAIT_MS; ms += 5)
            usleep(5000);
    mode = cparam_i_get(cfg_cur_mode);
    if (mode == radio_mode_usb_dig)
        return NULL;
    snprintf(why, sizeof(why), "the radio is in %s, not USB-D%s", channels_mode_name(mode),
             main_screen_mode_locked() ? " (an app holds the mode)" : "");
    return why;
}

/* Why the modem's key would not go out where the radio listens, on the connection's frequency; NULL: it would, on
 * ses.key_hz. Winlink is simplex, the gateway answers on the frequency it is called on. The key goes out on
 * radio_tx_freq() (tx_player), in split the other VFO or the shifted one, and the X6100's base adds the XIT
 * (lo = fg + xit); with RIT the radio, and the modem, listen beside the dial. Only a TX shift was refused: plain split
 * with B elsewhere called the gateway from B (audit C07). Checked here, on what the radio is set to as it keys,
 * after the QSY Pat asked during the last key: it can bring another band's split.
 * The connection's frequency: Pat's last tune (made, or not made: missed_hz), or where the modem keyed, while either
 * is less than REF_MS old; the dial once it is older, so a connection made without a QSY keys where the radio
 * listens. A dial turned, or the other VFO chosen, during a connection keys no more there. Last, where the radio may
 * not transmit (#121), and the base sending no data (#152): the page says why, not only the radio's own note.
 * First of all APP > Mail's P2P listening (#357): a call answered only where it listens, and none as it ends */
static const char *tx_off_freq(void) {
    static char why[96];    /* the worker's */
    char        a[16], b[16];
    const char *no;
    int32_t     rx, tx, xit, rit, missed, ref;
    uint64_t    now;

    rig_pending_tune();     /* a QSY Pat asked during the last key: this one goes out there */
    rx     = cparam_i_get(cfg_fg_freq);
    tx     = radio_tx_freq();
    xit    = param_i_get(cfg_xit);
    rit    = param_i_get(cfg_rit);
    missed = atomic_load(&missed_hz);
    if (missed) {
        if (missed != rx) {
            snprintf(why, sizeof(why), "the radio could not go to Pat's %s MHz", mhz(a, sizeof(a), missed));
            return why;
        }
        atomic_compare_exchange_strong(&missed_hz, &missed, 0);    /* there after all */
    }
    now = now_ms();
    int32_t aprs = atomic_load(&aprs_hz);
    if (aprs) {
        if (now >= atomic_exchange(&aprs_until, 0))
            return "no APRS beacon requested";
        if (rx != aprs || aprs != atomic_load(&aprs_hz) || cparam_i_get(cfg_cur_mode) != radio_mode_usb_dig)
            return "the radio left the APRS frequency or USB-D";
    } else if (now < atomic_load(&aprs_until)) {
        return "APRS was just stopped";
    }
    if ((no = listen_refused(rx, now)))
        return no;      /* before the connection's frequency: a key refused here begins no connection */
    /* The beacon already checked its own dial. Leave Pat's frequency and its age alone. */
    if (!aprs) {
        ref = atomic_load(&ref_hz);
        if (!ref || now - atomic_load(&ref_ms) >= REF_MS)
            ref = rx;
        atomic_store(&ref_hz, ref);
        atomic_store(&ref_ms, now);     /* the modem keys, keyed or not: its connection goes on */
        if (rx != ref) {
            snprintf(why, sizeof(why), "the radio left %s MHz", mhz(a, sizeof(a), ref));
            return why;
        }
    }
    if (xit) {
        snprintf(why, sizeof(why), "XIT is set (%+d Hz)", (int)xit);
        return why;
    }
    if (rit) {
        snprintf(why, sizeof(why), "RIT is set (%+d Hz)", (int)rit);
        return why;
    }
    if (tx != rx) {
        if (param_i_get(cfg_band_tx_shift))
            return "a TX shift is set on this band";
        snprintf(why, sizeof(why), "split would send on %s, not %s", mhz(a, sizeof(a), tx), mhz(b, sizeof(b), rx));
        return why;
    }
    if ((no = cfg_tx_refusal(tx))) {
        snprintf(why, sizeof(why), "%s MHz: %s", mhz(a, sizeof(a), tx), no);
        return why;
    }
    if (radio_no_data())
        return "no data from the base";
    if ((no = key_mode()))
        return no;
    ses.key_hz = rx;
    return NULL;
}

/* One key on the air, the whole of it, on the worker */
static void transmit(void) {
    /* Opened on this thread, the one tx_player plays from: 100 ms queued instead of play_stm's 800 */
    bool     low   = audio_play_lowlat_begin();
    unsigned trips = radio_swr_trips();

    key_trips = trips;

    if (!low)
        LV_LOG_WARN("winlink: no low-latency stream, playing through the usual one");
    msresamp_rrrf_reset(ses.rs);
    ses.pend_pos = ses.pend_len = 0;
    ses.key_ms   = now_ms();

    tx_player_stream(tx_fill, NULL, TX_PLAYER_AUDIO_HZ, tx_player_base_gain_offset(), tx_abort, NULL);
    atomic_store(&keying, false);

    if (low)
        audio_play_lowlat_end();
    unkey_ms = now_ms();
    unkey_hz = ses.key_hz;
    if (radio_swr_trips() != trips)
        swr_hold_begin();
}

/* The worker: one per connection, it waits for the modem's keys */
static void *tx_thread(void *arg) {
    static uint64_t said;
    (void)arg;

    pthread_mutex_lock(&ses.lock);
    while (!atomic_load(&ses.quit)) {
        if (ses.key != KEY_WANTED) {
            pthread_cond_wait(&ses.cond, &ses.lock);
            continue;
        }
        pthread_mutex_unlock(&ses.lock);
        const char *no = tx_refused();

        if (!no) {
            atomic_store(&keying, true);    /* a QSY Pat asks from now on waits for the end of this key */
            if ((no = tx_off_freq()) || (no = swr_held(ses.key_hz)))
                atomic_store(&keying, false);
        }
        pthread_mutex_lock(&ses.lock);

        if (no) {
            /* The modem believes it sends: its audio is thrown away until its P 0 */
            ses.key = ses.eos ? KEY_NONE : KEY_DISCARD;
            ring_clear();
            pthread_mutex_unlock(&ses.lock);
            LV_LOG_WARN("winlink: not keyed, %s", no);
            said_refused(no);
            if (now_ms() - said > 3000) {   /* once, not for every retry */
                said = now_ms();
                msg_schedule_text_fmt("Winlink: no TX, %s", no);
            }
            pthread_mutex_lock(&ses.lock);
            continue;
        }
        ses.key       = KEY_ON;
        ses.fill_done = false;
        pthread_mutex_unlock(&ses.lock);

        transmit();

        pthread_mutex_lock(&ses.lock);
        if (ses.key == KEY_ON) {    /* else the modem keyed again meanwhile: that key is next */
            ses.key    = ses.eos ? KEY_NONE : KEY_DISCARD;
            ses.cut_on = false;
            ring_clear();
        }
    }
    pthread_mutex_unlock(&ses.lock);
    return NULL;
}

/* ---- The connection, on the socket thread ------------------------------------------- */

/* A client: nothing runs for it until its hello */
static void session_start(int fd) {
    pthread_mutex_lock(&ses.lock);
    ses.fd        = fd;
    ses.proto     = 0;
    ses.key       = KEY_NONE;
    ses.eos       = false;
    ses.fill_done = false;
    ses.cut_on    = false;
    ring_clear();
    pthread_mutex_unlock(&ses.lock);
    atomic_store(&ses.quit, false);
}

/* The hello: the modem's rate and longest key, then the capture and the worker at that rate. False: a client
 * we do not speak with */
static bool session_hello(const hdr_t *h, const int16_t *samples) {
    unsigned rate, key_s;
    float    r;

    if (ses.proto) {
        LV_LOG_WARN("winlink: a second hello from the modem, ignored");
        return true;
    }
    if (h->arg == PROTO_V1) {
        rate  = V1_RATE;
        key_s = V1_KEY_S;
    } else if (h->arg == PROTO_V2 && h->n == 2) {
        rate  = (uint16_t)samples[0];
        key_s = (uint16_t)samples[1];
        if ((rate != 8000 && rate != 12000) || !key_s) {
            LV_LOG_ERROR("winlink: the modem asks for %u Hz and keys of %u s, not spoken here", rate, key_s);
            return false;
        }
        if (key_s > KEY_MAX_S) {
            LV_LOG_WARN("winlink: the modem may key for %u s, the GUI stops a key after %d", key_s, KEY_MAX_S);
            key_s = KEY_MAX_S;
        }
    } else {
        LV_LOG_ERROR("winlink: the modem speaks protocol %u, the GUI 1 and 2", h->arg);
        return false;
    }
    ses.proto        = h->arg;
    ses.rate         = rate;
    ses.rx_block     = rate / 50;
    ses.in_block     = rate / 100;
    ses.ring_size    = RING_S * rate;
    ses.key_limit_ms = key_s * 1000ULL;

    /* The worker's resampler for this rate, reset at each key; 60 dB as the other apps' */
    r            = (float)AUDIO_PLAY_RATE / rate;
    ses.rs       = msresamp_rrrf_create(r, 60.0f);
    ses.tail_len = LV_MIN((size_t)ceilf(msresamp_rrrf_get_delay(ses.rs) / r) + 2, ses.in_block);

    LV_LOG_USER("winlink: the modem connected, protocol %u, %u Hz, keys of %u s at most", ses.proto, rate, key_s);
    ses.rx_up = pthread_create(&ses.rx_th, NULL, rx_thread, &ses.fd) == 0;
    ses.tx_up = pthread_create(&ses.tx_th, NULL, tx_thread, NULL) == 0;
    if (!ses.rx_up || !ses.tx_up)
        LV_LOG_ERROR("winlink: no thread for the modem");
    atomic_store(&modem_audio, ses.rx_up && ses.tx_up);
    return true;
}

/* The client gone or replaced: a transmission cut and unkeyed, the capture stopped */
static void session_end(void) {
    if (ses.fd < 0)
        return;
    atomic_store(&modem_audio, false);
    atomic_store(&ses.quit, true);
    pthread_mutex_lock(&ses.lock);
    pthread_cond_broadcast(&ses.cond);
    pthread_mutex_unlock(&ses.lock);
    if (ses.tx_up)
        pthread_join(ses.tx_th, NULL);
    if (ses.rx_up)
        pthread_join(ses.rx_th, NULL);
    ses.rx_up = ses.tx_up = false;
    if (ses.rs) {
        msresamp_rrrf_destroy(ses.rs);
        ses.rs = NULL;
    }
    ses.proto = 0;
    close(ses.fd);
    ses.fd = -1;
}

static int ardop_listen(void) {
    static bool        said;
    struct sockaddr_un a   = {.sun_family = AF_UNIX};
    size_t             len = strlen(WINLINK_ARDOP_SOCK);
    int                fd;

    if (len >= sizeof(a.sun_path)) {    /* a PC build deep in the tree: cut, it would be another file */
        if (!said)
            LV_LOG_ERROR("winlink: %s is too long for a socket", WINLINK_ARDOP_SOCK);
        said = true;
        return -1;
    }
    if ((fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0)) < 0)
        return -1;
    memcpy(a.sun_path, WINLINK_ARDOP_SOCK, len + 1);
    unlink(a.sun_path);     /* the last run's */
    /* 0600 before listen(): nobody connects to it before */
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0 || chmod(a.sun_path, 0600) < 0 || listen(fd, 2) < 0) {
        if (!said)
            LV_LOG_ERROR("winlink: can't listen on %s: %s", a.sun_path, strerror(errno));
        said = true;
        close(fd);
        return -1;
    }
    LV_LOG_USER("winlink: the modem's audio on %s", a.sun_path);
    return fd;
}

static void *ardop_thread(void *arg) {
    int lfd = -1;
    union {
        hdr_t   h;
        int16_t s[2 + T_MAX];   /* the header is two samples long */
    } m;
    (void)arg;

    for (;;) {
        if (lfd < 0 && (lfd = ardop_listen()) < 0) {
            sleep(5);
            continue;
        }
        struct pollfd pfd[2] = {{.fd = lfd, .events = POLLIN}, {.fd = ses.fd, .events = POLLIN}};
        nfds_t        n      = ses.fd >= 0 ? 2 : 1;

        if (poll(pfd, n, 1000) < 0) {
            if (errno != EINTR)
                usleep(100000);
            continue;
        }
        if (pfd[0].revents & POLLIN) {
            int fd = accept4(lfd, NULL, NULL, SOCK_CLOEXEC);

            if (fd >= 0) {
                if (ses.fd >= 0)
                    LV_LOG_USER("winlink: a new modem connection replaces the old one");
                session_end();
                session_start(fd);
            }
            continue;
        }
        if (n < 2 || !pfd[1].revents)
            continue;
        /* What has come, 64 messages at most: a flood keeps no new client waiting */
        for (int i = 0; i < 64 && ses.fd >= 0; i++) {
            ssize_t len = recv(ses.fd, &m, sizeof(m), MSG_DONTWAIT);

            if (len < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
                break;
            if (len <= 0) {
                LV_LOG_USER("winlink: the modem gone");
                session_end();
                break;
            }
            if (!ardop_msg(&m.h, m.s + 2, len)) {
                session_end();
                break;
            }
        }
    }
    return NULL;
}

/* ---- rigctld for Pat ---------------------------------------------------------------- */

typedef enum {
    RIG_NONE,           /* an empty line: no answer */
    RIG_GET_FREQ,
    RIG_SET_FREQ,
    RIG_GET_PTT,
    RIG_SET_PTT,
    RIG_CHK_VFO,
    RIG_QUIT,
    RIG_BAD_ARG,        /* a command we know without the number it needs */
    RIG_UNKNOWN,
} rig_cmd_t;

/* One line, its CR LF cut: the command, with its number in *arg */
static rig_cmd_t rig_parse(const char *line, double *arg) {
    static const struct {
        const char *brief, *full;
        rig_cmd_t  cmd;
        bool       number;
    } cmds[] = {
        {"f", "\\get_freq", RIG_GET_FREQ, false},
        {"F", "\\set_freq", RIG_SET_FREQ, true},
        {"t", "\\get_ptt", RIG_GET_PTT, false},
        {"T", "\\set_ptt", RIG_SET_PTT, true},
        {NULL, "\\chk_vfo", RIG_CHK_VFO, false},
        {"q", "\\quit", RIG_QUIT, false},
        {"Q", NULL, RIG_QUIT, false},
    };
    char   word[32];
    size_t n;

    while (*line == ' ' || *line == '\t')
        line++;
    if (!*line)
        return RIG_NONE;
    n = strcspn(line, " \t");
    if (n >= sizeof(word))
        return RIG_UNKNOWN;
    memcpy(word, line, n);
    word[n] = 0;
    line += n;

    for (size_t i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++) {
        if (!(cmds[i].brief && !strcmp(word, cmds[i].brief)) && !(cmds[i].full && !strcmp(word, cmds[i].full)))
            continue;
        if (cmds[i].number) {
            char *end;

            *arg = strtod(line, &end);
            while (*end == ' ' || *end == '\t')
                end++;
            if (end == line || *end || !isfinite(*arg))
                return RIG_BAD_ARG;
        }
        return cmds[i].cmd;
    }
    return RIG_UNKNOWN;
}

/* One tune at a time, the rig thread's or the worker's, each waited for by its own number. With a count of the
 * tunes made shared by all, one given up on after TUNE_WAIT_MS was still made when the LVGL thread came to it,
 * after Pat had been told it timed out, and its count woke the next one's wait, whose answer was then decided on
 * the frequency the late one had left */
typedef struct {
    int32_t  hz;
    unsigned id;
} tune_t;

static pthread_mutex_t tune_lock = PTHREAD_MUTEX_INITIALIZER;
static atomic_uint     tune_queued;     /* the tune in the LVGL queue that is still wanted; 0 none */
static atomic_uint     tune_done;       /* the last one tune_cb made */

/* On the LVGL thread, tune as TCI does for Pat's QSY, then set USB-D. Skip requests cancelled by rig_do_tune.
 * If the radio is transmitting, an app or LOCK holds the frequency, or the radio cannot tune there, show why. */
static void tune_cb(void *arg) {
    const tune_t *t  = arg;
    unsigned      id = t->id;
    int32_t       f  = t->hz;
    char          why[64];

    if (!atomic_compare_exchange_strong(&tune_queued, &id, 0))
        return;
    if (tune_refused(f, why, sizeof(why))) {
        qsy_refused(f, why);
    } else {
        backlight_tick();   /* tuned from a program: the screen wakes as for a key */
        if (f != cparam_i_get(cfg_fg_freq))
            dial_to(f);
        mode_usb_d();   /* on Pat's tune back too, which looks no different here: mode_look sees to it a moment later */
    }
    atomic_store(&tune_done, t->id);
}

static atomic_ullong pending_ms;    /* when pending_hz was asked */

/* The tune on the LVGL thread, waited for: hamlib's code, 0 when the radio is there. Under tune_lock */
static int rig_do_tune(int32_t f) {
    static unsigned last;
    tune_t          t = {.hz = f};

    if (!++last)
        last = 1;       /* 0 is none */
    t.id = last;
    atomic_store(&tune_queued, t.id);
    if (!scheduler_put(tune_cb, &t, sizeof(t))) {
        atomic_store(&tune_queued, 0);
        return -9;      /* RIG_ERJCTED */
    }
    for (int ms = 0; atomic_load(&tune_done) != t.id; ms += 5) {
        unsigned id = t.id;

        /* Not begun: taken back, the LVGL thread passes it by. Begun: its end is a moment away */
        if (ms >= TUNE_WAIT_MS && atomic_compare_exchange_strong(&tune_queued, &id, 0))
            return -5;  /* RIG_ETIMEOUT: the LVGL thread busy */
        usleep(5000);
    }
    return cparam_i_get(cfg_fg_freq) == f ? 0 : -9;
}

/* A QSY kept while on the air, now that it is over (the rig thread) or before the next key (the
 * worker): whichever comes first takes it. Pat was told it was done: one that cannot be (an app holds
 * the frequency, the LVGL thread busy, too late) leaves the radio where Pat does not think it is, and
 * the modem does not key until it is there or Pat tunes again (missed_hz) */
static void rig_pending_tune(void) {
    int32_t f;

    /* The worker also waits out a QSY of the rig thread's under way: its key is checked where that leaves the radio */
    pthread_mutex_lock(&tune_lock);
    f = atomic_load(&pending_hz);
    if (f && !(on_air() && !atomic_load(&keying))) {
        atomic_store(&pending_hz, 0);
        if (now_ms() - atomic_load(&pending_ms) >= PENDING_MS || rig_do_tune(f) != 0)
            atomic_store(&missed_hz, f);
        atomic_store(&ref_hz, f);   /* where Pat waits, made or not */
        atomic_store(&ref_ms, now_ms());
    }
    pthread_mutex_unlock(&tune_lock);
}

/* \set_freq: hamlib's code. On the air it is answered at once and done at the end of the
 * transmission: tx_player puts its own dial back as it unkeys, and Pat tunes back a second after
 * its session, while the modem may still send (ardopcf its ID). Not on a frequency an app holds */
static int rig_tune(double hz) {
    int32_t f;
    int     ret = 0;

    if (atomic_load(&aprs_hz))
        return -5;
    if (!(hz >= 1.0 && hz < 2147483647.0))
        return -1;      /* RIG_EINVAL */
    f = (int32_t)llround(hz);
    if (!cfg_is_valid_hw_freq(f)) {
        qsy_refused(f, "not a frequency the radio can tune");
        return -1;
    }
    pat_connected();                    /* noted: its tune back comes just before its connection's end (mode_needed) */
    pthread_mutex_lock(&tune_lock);     /* kept or made with no tune of the worker's in between */
    atomic_store(&missed_hz, 0);    /* Pat's QSY before this one is not where Pat waits any more */
    atomic_store(&pat_tune_ms, now_ms());
    if (on_air() || atomic_load(&keying)) {
        atomic_store(&pending_ms, now_ms());
        atomic_store(&pending_hz, f);
    } else {
        atomic_store(&pending_hz, 0);   /* asked again since: the newest wins */
        ret = rig_do_tune(f);
        if (ret == -5)
            qsy_refused(f, "the radio was busy, try again");
        else if (ret == 0)
            said_qsy(f, "");
        atomic_store(&ref_hz, ret == 0 ? f : 0);    /* not made: Pat knows, and waits nowhere */
        atomic_store(&ref_ms, now_ms());
    }
    pthread_mutex_unlock(&tune_lock);
    return ret;
}

/* ---- APP > Mail's Connect: on the gateway's frequency before the call (#322) -------- */

/* The first press of Connect puts the radio on the gateway's dial frequency and transmits nothing, so the antenna
 * tuner can be run there; the second one calls. Pat then finds the radio there already, and its tune back after the
 * session leaves it there: winlink_preset_back() brings it to where it was before the first press, as Pat's tune back
 * does for a connection from the web mailbox. Neither is a tune of Pat's: no connection is under way for it
 * (winlink_busy), so TUNE goes. All on the LVGL thread */
static int32_t     preset_hz;       /* where winlink_preset() put the radio; 0 none */
static int32_t     preset_from_hz;  /* where the radio was before */
static uint64_t    preset_ms;       /* when it was put there */
static atomic_bool preset_waits;    /* a way back asked on the air: made once it is over (preset_back_thread) */

bool winlink_preset(int32_t hz, char *why, size_t n) {
    int32_t  now = cparam_i_get(cfg_fg_freq);
    uint64_t pat = atomic_load(&pat_tune_ms);

    if (tune_refused(hz, why, n))
        return false;
    /* Never under a connection, also one from the web mailbox. The app asks Pat first (x6100-winlink-mail busy), but
     * Pat says "dialing" only once its QSY and the 3 s it waits after it are over (app/connect.go, v1.0.1): a tune
     * of Pat's this recent is a connection that begins, or one that just ended. And a key of the modem's is one */
    if (atomic_load(&keying) || (pat && now_ms() - pat < PRESET_QSY_MS)) {
        snprintf(why, n, "Pat just tuned the radio for a connection, try again in a moment");
        return false;
    }
    /* A second gateway tried from the first one's frequency: the way back is still to where the radio was. The dial
     * turned since: from there */
    if (!preset_hz || now != preset_hz)
        preset_from_hz = now;
    backlight_tick();
    if (hz != now)
        dial_to(hz);
    if (cparam_i_get(cfg_fg_freq) != hz) {
        snprintf(why, n, "the radio did not tune there");
        return false;
    }
    mode_usb_d();       /* as Pat's QSY (tune_cb): what the tuner is run in is what is sent in */
    preset_hz = hz;
    preset_ms = now_ms();
    LV_LOG_USER("winlink: on %d Hz for a gateway, from %d Hz, nothing sent", (int)hz, (int)preset_from_hz);
    return true;
}

bool winlink_preset_at(int32_t hz) {
    return hz && preset_hz == hz && cparam_i_get(cfg_fg_freq) == hz;
}

/* The way back, now that the radio is off the air (or was not heard of for PENDING_MS: then it stays) */
static void preset_back_cb(void *arg) {
    int32_t hz = *(int32_t *)arg, back = preset_from_hz;
    char    why[64];

    atomic_store(&preset_waits, false);
    /* the dial turned meanwhile, or a new first press: the radio is where the operator wants it */
    if (preset_hz != hz || cparam_i_get(cfg_fg_freq) != hz)
        return;
    preset_hz = 0;
    if (tune_refused(back, why, sizeof(why))) {
        LV_LOG_WARN("winlink: not back to %d Hz after the gateway's %d Hz, %s", (int)back, (int)hz, why);
        return;
    }
    winlink_mode_back();    /* with the frequency; what cannot go back here, mode_look does */
    main_screen_set_freq((uint64_t)back);
}

static void *preset_back_thread(void *arg) {
    int32_t hz = (int32_t)(intptr_t)arg;

    for (int ms = 0; (on_air() || atomic_load(&keying)) && ms < PENDING_MS; ms += 100)
        usleep(100000);
    if (on_air() || atomic_load(&keying) || !scheduler_put(preset_back_cb, &hz, sizeof(hz)))
        atomic_store(&preset_waits, false);
    return NULL;
}

void winlink_preset_back(bool after_call) {
    int32_t hz = preset_hz;

    if (!hz || atomic_load(&preset_waits))
        return;
    if (cparam_i_get(cfg_fg_freq) != hz || preset_from_hz == hz) {
        preset_hz = 0;      /* the dial was turned since, or the radio was there from the start: it stays */
        return;
    }
    /* No call from the app, but Pat tuned there after the first press: a connection from the web mailbox, on the
     * frequency the radio was put on for it. The radio is that connection's, and Pat's tune back leaves it there */
    if (!after_call && atomic_load(&ref_hz) == hz && atomic_load(&ref_ms) >= preset_ms &&
        now_ms() - atomic_load(&ref_ms) < REF_MS) {
        preset_hz = 0;
        return;
    }
    if (on_air() || atomic_load(&keying)) {
        /* the modem's last frame after the session (ardopcf's ID): once it is out, as Pat's own tune back waits */
        pthread_t      th;
        pthread_attr_t attr;

        atomic_store(&preset_waits, true);
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&th, &attr, preset_back_thread, (void *)(intptr_t)hz) != 0)
            atomic_store(&preset_waits, false);
        pthread_attr_destroy(&attr);
        return;
    }
    preset_back_cb(&hz);
}

void winlink_preset_stay(void) {
    if (!preset_hz || atomic_load(&preset_waits))
        return;
    LV_LOG_USER("winlink: the radio stays on the gateway's %d Hz", (int)preset_hz);
    preset_hz = 0;
}

/* The answer to one line into reply, "" for none. False: the client says goodbye */
static bool rig_answer(const char *line, char *reply, size_t size) {
    double arg = 0;

    reply[0] = 0;
    switch (rig_parse(line, &arg)) {
        case RIG_NONE:
            break;
        case RIG_GET_FREQ:
            snprintf(reply, size, "%d\n", (int)cparam_i_get(cfg_fg_freq));
            break;
        case RIG_SET_FREQ:
            snprintf(reply, size, "RPRT %d\n", rig_tune(arg));
            break;
        case RIG_GET_PTT:
            snprintf(reply, size, "%d\n", on_air() ? 1 : 0);
            break;
        case RIG_SET_PTT:
            snprintf(reply, size, "RPRT 0\n");      /* the modem keys through the socket */
            break;
        case RIG_CHK_VFO:
            snprintf(reply, size, "0\n");
            break;
        case RIG_QUIT:
            return false;
        case RIG_BAD_ARG:
            snprintf(reply, size, "RPRT -1\n");     /* RIG_EINVAL */
            break;
        case RIG_UNKNOWN:
            snprintf(reply, size, "RPRT -11\n");    /* RIG_ENAVAIL */
            break;
    }
    return true;
}

typedef struct {
    int    fd;
    char   in[RIG_LINE];
    size_t len;
} rig_client_t;

static rig_client_t rig_clients[RIG_CLIENTS];

static void rig_close(rig_client_t *c) {
    close(c->fd);
    c->fd  = -1;
    c->len = 0;
}

static void rig_read(rig_client_t *c) {
    ssize_t n = recv(c->fd, c->in + c->len, sizeof(c->in) - 1 - c->len, MSG_DONTWAIT);
    char   *p, *nl;

    if (n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
        rig_close(c);
        return;
    }
    if (n < 0)
        return;
    c->len += n;
    p = c->in;
    while ((nl = memchr(p, '\n', c->len - (size_t)(p - c->in)))) {
        char reply[64];
        bool stay;

        *nl = 0;
        if (nl > p && nl[-1] == '\r')
            nl[-1] = 0;
        stay = rig_answer(p, reply, sizeof(reply));
        if (reply[0])
            send(c->fd, reply, strlen(reply), MSG_DONTWAIT | MSG_NOSIGNAL);
        if (!stay) {
            rig_close(c);
            return;
        }
        p = nl + 1;
    }
    c->len -= (size_t)(p - c->in);
    memmove(c->in, p, c->len);
    if (c->len == sizeof(c->in) - 1)
        rig_close(c);   /* a line that never ends */
}

static int rig_listen(void) {
    static bool        said;
    struct sockaddr_in a   = {.sin_family = AF_INET, .sin_port = htons(WINLINK_RIG_PORT),
                              .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int                fd  = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    int                one = 1;

    if (fd < 0)
        return -1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(fd, 4) < 0) {
        if (!said)
            LV_LOG_ERROR("winlink: can't listen on 127.0.0.1:%d: %s", WINLINK_RIG_PORT, strerror(errno));
        said = true;
        close(fd);
        return -1;
    }
    LV_LOG_USER("winlink: rigctld on 127.0.0.1:%d", WINLINK_RIG_PORT);
    return fd;
}

static void *rig_thread(void *arg) {
    int lfd = -1;
    (void)arg;

    for (;;) {
        if (lfd < 0 && (lfd = rig_listen()) < 0) {
            sleep(5);
            continue;
        }
        struct pollfd pfd[1 + RIG_CLIENTS];
        int           slot[1 + RIG_CLIENTS];
        nfds_t        n = 0;

        pfd[n++] = (struct pollfd){.fd = lfd, .events = POLLIN};
        for (int i = 0; i < RIG_CLIENTS; i++) {
            if (rig_clients[i].fd < 0)
                continue;
            slot[n]  = i;
            pfd[n++] = (struct pollfd){.fd = rig_clients[i].fd, .events = POLLIN};
        }
        if (poll(pfd, n, atomic_load(&pending_hz) ? 100 : -1) < 0) {
            if (errno != EINTR)
                usleep(100000);
            continue;
        }
        if (atomic_load(&pending_hz) && !on_air() && !atomic_load(&keying))
            rig_pending_tune();
        for (nfds_t k = 1; k < n; k++) {
            if (pfd[k].revents)
                rig_read(&rig_clients[slot[k]]);
        }
        if (pfd[0].revents & POLLIN) {
            int fd  = accept4(lfd, NULL, NULL, SOCK_CLOEXEC);
            int one = 1;

            if (fd < 0)
                continue;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
            for (int i = 0; i < RIG_CLIENTS && fd >= 0; i++) {
                if (rig_clients[i].fd < 0) {
                    rig_clients[i].fd  = fd;
                    rig_clients[i].len = 0;
                    fd = -1;
                }
            }
            if (fd >= 0)
                close(fd);  /* all taken */
        }
    }
    return NULL;
}

/* ---- The radio's state for the Winlink page: WINLINK_RADIO_FILE ---------------------- */

/* While a modem is connected the radio file is written each second it changed, and every RADIO_KEEP_MS: its
 * readers (the web page, x6100-winlink) take one not written for 15 s for a GUI that is gone. Once the modem went
 * it is written once more, with modem=none. What a web page cannot ask the radio itself: the frequencies, the
 * simplex check, the filters, the power and Winlink's cap, the app open, the SWR hold, and the last "no TX" and QSY
 * with their reasons, each with a number that goes up, so the supervisor puts each new one into Pat's log once. A
 * file in /run, not a port: 127.0.0.1 is open to the tailnet in Tailscale's userspace mode */
#define RADIO_POLL_MS   1000
#define RADIO_KEEP_MS   5000

static pthread_mutex_t said_lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    char     refused[96];       /* the last reason the modem's key was not taken */
    unsigned refused_seq;
    time_t   refused_at;
    int32_t  qsy_hz;            /* Pat's last QSY, and why it was not made ("" made) */
    char     qsy_why[64];
    unsigned qsy_seq;
    time_t   qsy_at;
} said;

/* The worker */
static void said_refused(const char *why) {
    pthread_mutex_lock(&said_lock);
    snprintf(said.refused, sizeof(said.refused), "%s", why);
    said.refused_seq++;
    said.refused_at = time(NULL);
    pthread_mutex_unlock(&said_lock);
}

/* The rig thread, or the LVGL thread for a QSY not made */
static void said_qsy(int32_t hz, const char *why) {
    pthread_mutex_lock(&said_lock);
    said.qsy_hz = hz;
    snprintf(said.qsy_why, sizeof(said.qsy_why), "%s", why);
    said.qsy_seq++;
    said.qsy_at = time(NULL);
    pthread_mutex_unlock(&said_lock);
}

/* What would keep a key off the frequency the radio listens on, or off the air there (#121; no_data: the base sends
 * none, #152), in tx_off_freq's words, into why; "" none. On the values given: for the page before a connection,
 * while tx_off_freq decides at the key */
static void simplex_issue(char *why, size_t n, int32_t rx, int32_t tx, int32_t xit, int32_t rit, int32_t shift,
                          bool no_data) {
    char        a[16], b[16];
    const char *no;

    why[0] = 0;
    if (xit)
        snprintf(why, n, "XIT is set (%+d Hz)", (int)xit);
    else if (rit)
        snprintf(why, n, "RIT is set (%+d Hz)", (int)rit);
    else if (tx != rx && shift)
        snprintf(why, n, "a TX shift is set on this band");
    else if (tx != rx)
        snprintf(why, n, "split would send on %s, not %s", mhz(a, sizeof(a), tx), mhz(b, sizeof(b), rx));
    else if ((no = cfg_tx_refusal(tx)))
        snprintf(why, n, "%s MHz: %s", mhz(a, sizeof(a), tx), no);
    else if (no_data)
        snprintf(why, n, "no data from the base");
}

/* Seconds left of the hold after an SWR trip in a Winlink transmission, 0 none. Read before swr_trip_hz */
static int swr_hold_left_s(void) {
    uint64_t trip = atomic_load(&swr_trip_ms), now = now_ms();

    if (!trip || now - trip >= SWR_HOLD_MS)
        return 0;
    return (int)((SWR_HOLD_MS - (now - trip) + 999) / 1000);
}

/* The hold of a trip on `trip` Hz covers hz: on the band of the trip, the one the screen names under the frequency
 * (cluster_band_of: the amateur bands, 160 m to 70 cm), and within SWR_NEAR_HZ of the trip on any band or none (the
 * table's 80 m and 40 m end at 3.8 and 7.2 MHz, where other regions' go on). The modem's and Pat's tries go out where
 * the trip was, and are held; another band, where the antenna may well be fine, keys at once. Up to v0.3.8 the hold
 * was on every band (#147) */
static bool swr_hold_covers(int32_t trip, int32_t hz) {
    int band = cluster_band_of(trip);

    return (band >= 0 && cluster_band_of(hz) == band) || llabs((long long)hz - trip) <= SWR_NEAR_HZ;
}

/* Where the hold of a trip on `trip` Hz is, for the words: "on 30m", "near 7.250.000 MHz" off the bands */
static const char *swr_hold_where(char *s, size_t size, int32_t trip) {
    int  band = cluster_band_of(trip);
    char f[16];

    if (band >= 0)
        snprintf(s, size, "on %s", cluster_band_name(band));
    else
        snprintf(s, size, "near %s MHz", mhz(f, sizeof(f), trip));
    return s;
}

/* The SWR protection stopped our last transmission (unkey_ms, unkey_hz): the hold begins there. On the screen after
 * the guard's own "TX stopped: SWR", and in the radio file (swr_hold). The worker */
static void swr_hold_begin(void) {
    char where[32];

    key_trips = radio_swr_trips();      /* counted once */
    atomic_store(&swr_trip_hz, unkey_hz);   /* before the time: whoever reads the new time reads where too */
    atomic_store(&swr_trip_ms, unkey_ms);
    swr_hold_where(where, sizeof(where), unkey_hz);
    LV_LOG_WARN("winlink: SWR trip on %d Hz, no TX %s for %d minutes", (int)unkey_hz, where, SWR_HOLD_MS / 60000);
    msg_schedule_text_fmt("Winlink: no TX %s for %d minutes, check the antenna", where, SWR_HOLD_MS / 60000);
}

/* Why a key on hz is held after an SWR trip; NULL: it is not. The worker, once tx_off_freq has put the key on hz */
static const char *swr_held(int32_t hz) {
    static char why[64];    /* the worker's */
    char        where[32];
    int         left = swr_hold_left_s();
    int32_t     trip = atomic_load(&swr_trip_hz);

    if (!left || !swr_hold_covers(trip, hz))
        return NULL;
    snprintf(why, sizeof(why), "high SWR %s, the hold ends in %d min", swr_hold_where(where, sizeof(where), trip),
             (left + 59) / 60);
    return why;
}

/* The file's lines into buf */
static void radio_file_body(char *buf, size_t size, bool modem) {
    int32_t     rx    = cparam_i_get(cfg_fg_freq);
    int32_t     xit   = param_i_get(cfg_xit);
    int32_t     tx    = radio_tx_freq() + xit;
    int32_t     rit   = param_i_get(cfg_rit);
    int32_t     shift = param_i_get(cfg_band_tx_shift);
    const char *app   = main_screen_digital_app();
    bool        txf   = radio_caps() & HW_CAP_TX_FILTER;  /* 0-0: the base has none (an X6200 with Xiegu's) */
    /* The most a key gets: PWR, at most the digital cap, and PWR no higher than its top, which the
     * battery lowers (BOARD_PWR_MAX_BAT, radio.c) and a transverter's TX power limit (#104): cap_battery or
     * cap_transverter when that is what holds Winlink */
    float       top   = cfg_pwr_max_get();
    float       xv    = cfg_pwr_xvtr_get();
    float       digi  = tx_digital_cap();
    float       cap   = LV_MIN(top, digi);
    bool        xvtr  = xv > 0.0f && xv <= top && top < digi;
    bool        bat   = !xvtr && top < BOARD_PWR_MAX && top < digi;
    char        simplex[96];
    /* The hold after an SWR trip: its seconds left, wherever it is; where it is, and whether the radio is there */
    int         hold  = swr_hold_left_s();
    int32_t     trip  = atomic_load(&swr_trip_hz);
    char        where[32] = "";

    if (hold)
        swr_hold_where(where, sizeof(where), trip);
    simplex_issue(simplex, sizeof(simplex), rx, tx, xit, rit, shift, radio_no_data());
    pthread_mutex_lock(&said_lock);
    snprintf(buf, size,
             "modem=%s\nrx=%d\ntx=%d\nmode=%s\nsplit=%d\nshift=%d\nrit=%d\nxit=%d\nsimplex=%s\n"
             "filter_low=%d\nfilter_high=%d\ntx_filter_low=%d\ntx_filter_high=%d\npwr=%.1f\ncap=%.1f\n"
             "cap_battery=%d\ncap_transverter=%d\napp=%s\nlocked=%d\non_air=%d\nswr_hold=%d\n"
             "refused=%s\nrefused_seq=%u\nrefused_at=%lld\nqsy=%d\nqsy_why=%s\nqsy_seq=%u\nqsy_at=%lld\n"
             "swr_hold_where=%s\nswr_hold_here=%d\n",
             modem ? "connected" : "none", (int)rx, (int)tx, channels_mode_name(cparam_i_get(cfg_cur_mode)),
             param_i_get(cfg_band_split) ? 1 : 0, (int)shift, (int)rit, (int)xit, simplex,
             (int)cparam_i_get(cfg_cur_filter_low), (int)cparam_i_get(cfg_cur_filter_high),
             txf ? (int)param_i_get(cfg_tx_filter_low) : 0, txf ? (int)param_i_get(cfg_tx_filter_high) : 0,
             param_f_get(cfg_pwr), cap, bat ? 1 : 0, xvtr ? 1 : 0, app ? app : "", main_screen_freq_locked() ? 1 : 0,
             on_air() ? 1 : 0, hold, said.refused, said.refused_seq, (long long)said.refused_at,
             (int)said.qsy_hz, said.qsy_why, said.qsy_seq, (long long)said.qsy_at, where,
             hold && swr_hold_covers(trip, rx) ? 1 : 0);
    pthread_mutex_unlock(&said_lock);
}

/* body into path whole: its readers never see half of it */
static bool file_write(const char *path, const char *body) {
    char  dir[256], tmp[264];
    char *slash;
    FILE *f;

    snprintf(dir, sizeof(dir), "%s", path);
    if ((slash = strrchr(dir, '/'))) {
        *slash = 0;
        mkdir(dir, 0755);   /* x6100-winlink makes it too */
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (!(f = fopen(tmp, "w")))
        return false;
    fputs(body, f);
    if (fclose(f) != 0)
        return false;
    return rename(tmp, path) == 0;
}

/* A fresh inode for every visit. A delayed write to an earlier one has no effect. */
void winlink_mail_page(bool active) {
    static int fd = -1;

    if (fd >= 0) {
        unlink(WINLINK_MAIL_MODEM);
        close(fd);
        fd = -1;
    }
    if (active && file_write(WINLINK_MAIL_MODEM, "")) {
        fd = open(WINLINK_MAIL_MODEM, O_RDONLY | O_CLOEXEC);
        if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) < 0) {
            close(fd);
            fd = -1;
        }
    }
}

static bool radio_file_write(const char *body) {
    return file_write(WINLINK_RADIO_FILE, body);
}

static void *radio_file_thread(void *arg) {
    static char body[1024], last[1024];
    uint64_t    wrote = 0;
    bool        was   = false;
    (void)arg;

    for (;;) {
        usleep(RADIO_POLL_MS * 1000);
        mode_look();                /* also with no modem connected */
        bool up = ses.fd >= 0;      /* the socket thread's: an int read */

        if (!up && !was)
            continue;
        radio_file_body(body, sizeof(body), up);
        if ((strcmp(body, last) || now_ms() - wrote >= RADIO_KEEP_MS) && radio_file_write(body)) {
            memcpy(last, body, sizeof(last));
            wrote = now_ms();
        }
        was = up;
    }
    return NULL;
}

/* ---- APP > Mail's Listen: P2P calls answered while the app is open (#357) ------------- */

/* The radio may transmit for a P2P call only with someone at it: Pat answers calls only while APP > Mail is open with
 * Listen on (the owner's rule). The app calls winlink_listen_start() on Listen, then winlink_listen_keep() each
 * second from its timer, and winlink_listen_stop() when Listen goes off or the app closes. Each keep writes the
 * listen file with the time since boot (the wall clock may jump as the radio sets its clock); our Pat reads it twice
 * a second and listens while it is less than 3 s old (tools/pat, 0011). A GUI that hangs or is gone stamps it no
 * more, and Pat stops listening on its own. Everything here on the LVGL thread, the worker reading listen_hz */
static char    listen_transport[8];     /* ardop or varahf, Pat's names */
static char    listen_call[16];

static uint64_t boot_ms(void) {
    struct timespec ts;

    clock_gettime(CLOCK_BOOTTIME, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static bool listen_file_write(void) {
    char body[128];

    snprintf(body, sizeof(body), "transport=%s\nhz=%d\ncall=%s\nup_ms=%llu\n", listen_transport,
             (int)atomic_load(&listen_hz), listen_call, (unsigned long long)boot_ms());
    if (!file_write(WINLINK_LISTEN_FILE, body))
        return false;
    atomic_store(&monitor_until, now_ms() + 3000);    /* same lifetime as Pat's listener */
    return true;
}

/* Why a call could not be answered on the dial, rx, into why; false: it could. What tx_off_freq and the SWR hold
 * would refuse the answer for, on the radio's settings now, and what holds the radio */
static bool listen_issue(int32_t rx, char *why, size_t n) {
    int32_t xit  = param_i_get(cfg_xit);
    int     hold = swr_hold_left_s();
    int32_t trip = atomic_load(&swr_trip_hz);

    if (app_holds_radio(why, n))
        return true;
    simplex_issue(why, n, rx, radio_tx_freq() + xit, xit, param_i_get(cfg_rit), param_i_get(cfg_band_tx_shift),
                  radio_no_data());
    if (why[0])
        return true;
    if (hold && swr_hold_covers(trip, rx)) {
        char where[32];

        snprintf(why, n, "high SWR %s, the hold ends in %d min", swr_hold_where(where, sizeof(where), trip),
                 (hold + 59) / 60);
        return true;
    }
    if (backlight_is_dark()) {
        snprintf(why, n, "the screen is dark");
        return true;
    }
    return false;
}

/* ---- APP > Mail > APRS. One KISS client, never a Pat listener. ----------------------- */

#ifndef MERCURY_KISS_PORT
#define MERCURY_KISS_PORT 8100
#endif
static int aprs_fd = -1, aprs_lock = -1;

void winlink_aprs_stop(void) {
    if (aprs_fd >= 0)
        close(aprs_fd);
    aprs_fd = -1;
    /* Keep an outstanding deadline: until it passes the worker refuses a late key
     * for the cancelled beacon, and a new page cannot inherit the request. */
    atomic_store(&aprs_hz, 0);
    if (aprs_lock >= 0)
        close(aprs_lock);
    aprs_lock = -1;
}

const char *winlink_aprs_start(void) {
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(MERCURY_KISS_PORT),
                               .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int32_t hz = cparam_i_get(cfg_fg_freq);

    if (aprs_fd >= 0 || !atomic_load(&modem_audio) || atomic_load(&listen_hz) || on_air() ||
        atomic_load(&keying) || atomic_load(&pending_hz) || main_screen_digital_app() ||
        now_ms() < atomic_load(&aprs_until))
        return "Radio busy or modem audio unavailable";
    if (cparam_i_get(cfg_cur_mode) != radio_mode_usb_dig)
        return "Select USB-D on the APRS frequency first";

    /* Pat takes this shared before a call, the supervisor exclusively for a modem change. */
    aprs_lock = open(WINLINK_SESSION_LOCK, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (aprs_lock < 0 || flock(aprs_lock, LOCK_EX | LOCK_NB) < 0) {
        winlink_aprs_stop();
        return "Winlink session lock unavailable";
    }
    aprs_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (aprs_fd < 0 || (connect(aprs_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 && errno != EINPROGRESS)) {
        winlink_aprs_stop();
        return "Cannot connect to Mercury";
    }
    atomic_store(&aprs_hz, hz);
    return NULL;
}

static bool aprs_ready(void) {
    return aprs_fd >= 0 && atomic_load(&modem_audio) && cparam_i_get(cfg_fg_freq) == atomic_load(&aprs_hz) &&
           cparam_i_get(cfg_cur_mode) == radio_mode_usb_dig;
}

int winlink_aprs_read(uint8_t *buf, size_t size) {
    if (!aprs_ready())
        return -1;
    ssize_t n = recv(aprs_fd, buf, size, MSG_DONTWAIT);
    if (n < 0 && (errno == EAGAIN || errno == EINTR))
        return 0;
    return n > 0 ? (int)n : -1;
}

bool winlink_aprs_send(const uint8_t beacon[APRS_BEACON_SIZE], char *why, size_t size) {
    if (!aprs_ready()) {
        snprintf(why, size, "Check Mercury, frequency and USB-D");
        return false;
    }
    if (on_air() || atomic_load(&keying) || atomic_load(&aprs_until) > now_ms()) {
        snprintf(why, size, "Radio busy");
        return false;
    }
    if (listen_issue(atomic_load(&aprs_hz), why, size))
        return false;
    /* The worker also checks the actual key, including frequency, SWR and TX permission. */
    atomic_store(&aprs_until, now_ms() + 5000);
    if (send(aprs_fd, beacon, APRS_BEACON_SIZE, MSG_NOSIGNAL) != APRS_BEACON_SIZE) {
        winlink_aprs_stop();    /* never append to a partial frame */
        snprintf(why, size, "Mercury write failed");
        return false;
    }
    return true;
}

bool winlink_listen_start(const char *transport, const char *call, char *why, size_t n) {
    int32_t  rx   = cparam_i_get(cfg_fg_freq);
    int32_t  mode = cparam_i_get(cfg_cur_mode);
    uint64_t pat  = atomic_load(&pat_tune_ms);

    why[0] = 0;
    if (!transport || (strcmp(transport, "ardop") && strcmp(transport, "varahf"))) {
        snprintf(why, n, "no modem Pat listens with");
        return false;
    }
    if (on_air() || atomic_load(&keying)) {
        snprintf(why, n, "the radio is on the air");
        return false;
    }
    if (pat && now_ms() - pat < PRESET_QSY_MS) {
        snprintf(why, n, "Pat just tuned the radio for a connection, try again in a moment");
        return false;
    }
    if (listen_issue(rx, why, n))
        return false;
    /* USB-D as for a connection (Pat's QSY, tune_cb): what the modem's answer goes out in */
    if (!mode_usb_d()) {
        snprintf(why, n, "the radio is in %s and an app holds the mode", channels_mode_name(mode));
        return false;
    }
    snprintf(listen_transport, sizeof(listen_transport), "%s", transport);
    snprintf(listen_call, sizeof(listen_call), "%s", call ? call : "");
    atomic_store(&listen_start_ms, now_ms());
    atomic_store(&listen_end_ms, 0);
    atomic_store(&ref_hz, 0);   /* the last connection's frequency is no more the one a key goes out on */
    atomic_store(&listen_hz, rx);
    if (!listen_file_write()) {
        snprintf(why, n, "%s could not be written", WINLINK_LISTEN_FILE);
        winlink_listen_stop();
        return false;
    }
    LV_LOG_USER("winlink: listening for P2P calls to %s on %d Hz through %s", listen_call, (int)rx, transport);
    return true;
}

bool winlink_listen_keep(char *why, size_t n) {
    int32_t  hz   = atomic_load(&listen_hz);
    int32_t  rx   = cparam_i_get(cfg_fg_freq);
    int32_t  mode = cparam_i_get(cfg_cur_mode);
    char     a[16];

    why[0] = 0;
    if (!hz) {
        snprintf(why, n, "listening is off");
        return false;
    }
    if (rx != hz) {
        /* Pat's QSY for a connection from the web mailbox, or the dial turned */
        if (atomic_load(&pat_tune_ms) > atomic_load(&listen_start_ms))
            snprintf(why, n, "Pat tuned the radio for a connection");
        else
            snprintf(why, n, "the radio left %s MHz", mhz(a, sizeof(a), hz));
    } else if (mode != radio_mode_usb && mode != radio_mode_usb_dig) {
        snprintf(why, n, "the radio is in %s, not USB-D", channels_mode_name(mode));
    } else if (!listen_issue(rx, why, n) && !listen_file_write()) {
        snprintf(why, n, "%s could not be written", WINLINK_LISTEN_FILE);
    }
    if (!why[0])
        return true;
    LV_LOG_WARN("winlink: P2P listening stopped, %s", why);
    winlink_listen_stop();
    return false;
}

void winlink_listen_stop(void) {
    if (!atomic_load(&listen_hz))
        return;
    winlink_monitor_update(false);
    unlink(WINLINK_LISTEN_FILE);
    atomic_store(&listen_end_ms, now_ms());
    atomic_store(&listen_hz, 0);
    LV_LOG_USER("winlink: P2P listening off");
}

int32_t winlink_listen_hz(void) {
    return atomic_load(&listen_hz);
}

/* Why the modem's key is not taken for P2P listening; NULL: it is. While listening a call is answered only on the
 * frequency listened on: a key elsewhere is for a connection of Pat's (it tuned the radio since listening began), or
 * the dial turned a moment before the app's next look. Once listening ended Pat tells the modem within a second, and
 * a call the modem took meanwhile is not answered: a key then is refused, unless a session was under way (our key
 * since listening began, less than REF_MS ago) or Pat tuned since, until the modem has been quiet for LISTEN_END_MS.
 * Each key refused begins that wait again: the modem goes on answering the call until the caller gives up. The
 * worker, in tx_off_freq */
static const char *listen_refused(int32_t rx, uint64_t now) {
    static char why[80];    /* the worker's */
    char        a[16];
    int32_t     hz    = atomic_load(&listen_hz);
    uint64_t    pat   = atomic_load(&pat_tune_ms);
    uint64_t    begun = atomic_load(&listen_start_ms);
    uint64_t    end   = atomic_load(&listen_end_ms);

    if (hz) {
        if (rx == hz || pat > begun)
            return NULL;
        snprintf(why, sizeof(why), "the radio left the listening frequency %s MHz", mhz(a, sizeof(a), hz));
        return why;
    }
    if (!end || now - end >= LISTEN_END_MS || pat > end || (unkey_ms >= begun && now - unkey_ms < REF_MS))
        return NULL;
    atomic_store(&listen_end_ms, now);
    return "P2P listening was just turned off";
}

/* ---- Public ------------------------------------------------------------------------- */

void winlink_init(void) {
    pthread_condattr_t ca;
    pthread_t          th;

    pthread_mutex_init(&ses.lock, NULL);
    pthread_condattr_init(&ca);
    pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
    pthread_cond_init(&ses.cond, &ca);
    pthread_condattr_destroy(&ca);

    for (int i = 0; i < RIG_CLIENTS; i++)
        rig_clients[i].fd = -1;
    /* Left by a GUI before this one: nothing listens until APP > Mail's Listen is pressed again */
    unlink(WINLINK_LISTEN_FILE);

    if (pthread_create(&th, NULL, ardop_thread, NULL) == 0)
        pthread_detach(th);
    if (pthread_create(&th, NULL, rig_thread, NULL) == 0)
        pthread_detach(th);
    if (pthread_create(&th, NULL, radio_file_thread, NULL) == 0)
        pthread_detach(th);
}
