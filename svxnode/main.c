/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - a node on a SvxLink reflector for the radio's repeater (#193): the small program that talks to the
 *  reflector, so the GUI does not. The GUI (src/node.c in the session of src/voice_net.c) starts it when the operator
 *  turns the repeater on and ends it when he turns it off; it keys nothing and knows nothing of the radio.
 *
 *    x6100-svxnode <the settings' folder> <the station's callsign>
 *
 *  Its stdin and stdout are one SOCK_SEQPACKET socket with the GUI. A record whose first byte is 0 is audio, 16 bits,
 *  16 kHz, mono; anything else is lines of text, the ones svxconnect --stdio speaks (src/svx_proto.h):
 *
 *    to the GUI     hello, error <why> (it cannot start and ends), conn ..., server ..., tg <n> 1,
 *                   ca <sha256>                the reflector's CA, which the operator has not confirmed (link.h). This
 *                                              one is ours, svxconnect has no such line
 *                   active [<tg>:<call>:0]     another station's audio is coming, or has ended
 *                   tx on <tg>, tx off [<why>], refused <why>
 *    from the GUI   ptt on, ptt off            our over to the talkgroup, its audio between them
 *
 *  Nothing goes to the reflector but the login and the heartbeats until the GUI says "ptt on". Its log (stderr) names
 *  no password and no key.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "../src/node_conf.h"
#include "link.h"

#include <errno.h>
#include <opus/opus.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define VERSION     "1"
#define RATE        16000
#define FRAME       320             /* 20 ms: a packet of ours */
#define LONGEST     1920            /* 120 ms: Opus's longest */
#define RECORD      1024            /* samples a record to the GUI */
#define HOLE_MAX    5               /* packets lost in a row made up for; more is silence */
#define QUIET_MS    2000            /* an over whose audio stops coming, without its end: over */
#define TAIL_MS     100             /* its end said over TCP: what UDP still brings */

static link_t       lk;
static OpusEncoder *enc;
static OpusDecoder *dec;
static uint32_t     tg;

/* Our over */
static struct {
    bool    on;
    int16_t pcm[FRAME];
    int     have;
} tx;

/* Another station's */
static struct {
    char     call[32];              /* who the reflector says talks */
    bool     on;                    /* its audio is coming */
    bool     ended;                 /* the reflector said it stopped */
    uint64_t last_ms;               /* its last packet */
    int      frame;                 /* samples a packet */
} rx;

static uint64_t now_ms(void) {
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

/* A record to the GUI. Text waits for room; audio does not, a late piece is worth nothing */
static void put(const void *p, size_t n, bool wait) {
    if (send(STDOUT_FILENO, p, n, MSG_NOSIGNAL | (wait ? 0 : MSG_DONTWAIT)) < 0 && errno == ENOTSOCK) {
        if (write(STDOUT_FILENO, p, n) < 0) return;     /* run by hand, in a terminal */
    }
}

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...) {
    static char last[300];
    char        line[300], when[24];
    time_t      t = time(NULL);
    struct tm   tm;
    va_list     ap;
    int         n;

    va_start(ap, fmt);
    n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(line) - 2) n = (int)sizeof(line) - 2;
    if (strcmp(line, last)) {                           /* the log: what changes, once */
        strftime(when, sizeof(when), "%F %T", localtime_r(&t, &tm));
        fprintf(stderr, "%s %s\n", when, line);
        snprintf(last, sizeof(last), "%s", line);
    }
    line[n]     = '\n';
    line[n + 1] = 0;
    put(line, (size_t)n + 1, true);
}

/* ---------- the reflector's audio ---------- */

static void to_gui(const int16_t *pcm, int n) {
    uint8_t rec[1 + 2 * RECORD];

    rec[0] = 0;
    while (n > 0) {
        int k = n > RECORD ? RECORD : n;

        memcpy(rec + 1, pcm, 2 * (size_t)k);
        put(rec, 1 + 2 * (size_t)k, false);
        pcm += k;
        n -= k;
    }
}

static void say_active(void) {
    if (rx.on) say("active %u:%s:0", (unsigned)tg, rx.call[0] ? rx.call : "?");
    else say("active");
}

static void over_ends(void) {
    if (!rx.on) return;
    rx.on = false;
    say_active();
}

/* A station talks once its audio is here, not when the reflector says it will: a talker without a sound does not key
 * a transmitter */
static void on_audio(const uint8_t *opus, size_t n, uint32_t lost) {
    int16_t pcm[LONGEST];
    int     k = opus_decoder_get_nb_samples(dec, opus, (opus_int32)n);

    if (k <= 0 || k > LONGEST) return;
    if (!rx.on) {
        rx.on    = true;
        rx.ended = false;
        lost     = 0;                                   /* what went missing before it is not of this over */
        opus_decoder_ctl(dec, OPUS_RESET_STATE);
        say_active();
    }
    rx.last_ms = now_ms();
    rx.frame   = k;
    if (lost && lost <= HOLE_MAX) {
        for (uint32_t i = 1; i < lost; i++) {
            int m = opus_decode(dec, NULL, 0, pcm, rx.frame, 0);

            if (m > 0) to_gui(pcm, m);
        }
        /* The last lost one from what this packet carries of it, where its sender does that */
        int m = opus_decode(dec, opus, (opus_int32)n, pcm, rx.frame, 1);

        if (m > 0) to_gui(pcm, m);
    }
    k = opus_decode(dec, opus, (opus_int32)n, pcm, LONGEST, 0);
    if (k > 0) to_gui(pcm, k);
}

static void on_flush(void) {
    link_flushed(&lk, now_ms());
    over_ends();
}

static void on_talker(const char *call, bool on) {
    if (!on) {
        rx.ended   = true;
        rx.call[0] = 0;
        return;
    }
    snprintf(rx.call, sizeof(rx.call), "%s", call);
    for (char *p = rx.call; *p; p++) {
        if (*p == ' ') *p = '_';                        /* the line's words are told apart by spaces */
    }
    rx.ended = false;
    if (rx.on) say_active();                            /* the audio came first */
}

static void rx_tick(uint64_t now) {
    if (rx.on && now - rx.last_ms > (rx.ended ? TAIL_MS : QUIET_MS)) over_ends();
}

/* ---------- our over ---------- */

static void send_frame(void) {
    uint8_t opus[1275];
    int     n = opus_encode(enc, tx.pcm, FRAME, opus, sizeof(opus));

    tx.have = 0;
    if (n > 0) link_audio(&lk, opus, (size_t)n, now_ms());
}

static void on_ptt(bool on) {
    if (on == tx.on) return;
    if (on && !link_is_on(&lk)) {
        say("refused not connected to the reflector");
        return;
    }
    tx.on = on;
    if (on) {
        tx.have = 0;
        opus_encoder_ctl(enc, OPUS_RESET_STATE);
        say("tx on %u", (unsigned)tg);
        return;
    }
    if (tx.have) {
        memset(tx.pcm + tx.have, 0, (size_t)(FRAME - tx.have) * sizeof(int16_t));
        send_frame();
    }
    link_flush(&lk, now_ms());
    say("tx off");
}

static void on_mic(const uint8_t *p, size_t bytes) {
    size_t n = bytes / 2;

    if (!tx.on) return;
    while (n) {
        size_t k = (size_t)(FRAME - tx.have) < n ? (size_t)(FRAME - tx.have) : n;

        memcpy(tx.pcm + tx.have, p, 2 * k);
        tx.have += (int)k;
        p += 2 * k;
        n -= k;
        if (tx.have == FRAME) send_frame();
    }
}

static void on_down(void) {
    if (tx.on) {
        tx.on = false;
        say("tx off the connection is lost");
    }
    over_ends();
    rx.call[0] = 0;
}

/* ---------- the start and the loop ---------- */

/* As SvxLink's nodes send: 20 ms packets at 20 kbit/s, no gaps in a silence */
static bool codec_open(void) {
    int err;

    enc = opus_encoder_create(RATE, 1, OPUS_APPLICATION_AUDIO, &err);
    if (err != OPUS_OK) return false;
    opus_encoder_ctl(enc, OPUS_SET_COMPLEXITY(9));
    opus_encoder_ctl(enc, OPUS_SET_BITRATE(20000));
    opus_encoder_ctl(enc, OPUS_SET_VBR(1));
    opus_encoder_ctl(enc, OPUS_SET_VBR_CONSTRAINT(1));
    opus_encoder_ctl(enc, OPUS_SET_MAX_BANDWIDTH(OPUS_BANDWIDTH_MEDIUMBAND));
    opus_encoder_ctl(enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    opus_encoder_ctl(enc, OPUS_SET_INBAND_FEC(0));
    opus_encoder_ctl(enc, OPUS_SET_DTX(0));
    opus_encoder_ctl(enc, OPUS_SET_LSB_DEPTH(16));
    dec = opus_decoder_create(RATE, 1, &err);
    return err == OPUS_OK;
}

static int give_up(const char *why) {
    say("error %s", why);
    return 1;
}

int main(int argc, char **argv) {
    static const link_cb_t cb = {.say = say, .audio = on_audio, .flush = on_flush, .talker = on_talker,
                                 .down = on_down};
    static char host[NODE_HOST_MAX + 1];
    node_conf_t set;
    link_conf_t conf;

    if (argc != 3) {
        fprintf(stderr, "usage: x6100-svxnode <settings folder> <station callsign>\n");
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    say("hello " VERSION);

    node_conf_read(argv[1], &set);
    conf = (link_conf_t){.dir = argv[1], .host = host, .call = set.callsign[0] ? set.callsign : argv[2],
                         .tg = set.talkgroup, .password = set.password};
    if (!set.reflector[0] || !node_conf_host(set.reflector, host, &conf.port)) return give_up("no reflector is set");
    if (!set.talkgroup) return give_up("no talkgroup is set");
    if (!node_conf_call_ok(conf.call)) return give_up("the callsign is not one a reflector takes");
    if (!codec_open()) return give_up("the audio codec does not start");
    tg = set.talkgroup;

    link_init(&lk, &conf, &cb, now_ms());
    for (;;) {
        struct pollfd p[3] = {{.fd = STDIN_FILENO, .events = POLLIN}};
        uint8_t       rec[8192];
        int           wait, n = link_poll(&lk, p + 1, now_ms(), &wait);

        if (rx.on && wait > TAIL_MS / 2) wait = TAIL_MS / 2;
        if (poll(p, (nfds_t)n + 1, wait) < 0 && errno != EINTR) break;

        if (p[0].revents) {
            ssize_t got = read(STDIN_FILENO, rec, sizeof(rec) - 1);

            if (got <= 0) break;                        /* the GUI has closed it: off */
            if (rec[0] == 0) {
                on_mic(rec + 1, (size_t)got - 1);
            } else {
                char *save = NULL;

                rec[got] = 0;
                for (char *l = strtok_r((char *)rec, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
                    if (!strcmp(l, "ptt on")) on_ptt(true);
                    else if (!strcmp(l, "ptt off")) on_ptt(false);
                }
            }
        }
        link_run(&lk, p + 1, n, now_ms());
        rx_tick(now_ms());
    }

    link_close(&lk);
    opus_encoder_destroy(enc);
    opus_decoder_destroy(dec);
    return 0;
}
