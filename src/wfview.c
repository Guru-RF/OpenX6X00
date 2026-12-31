/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * OpenX6X00 - wfview LAN server. UDP transport adapted from OpenX6X00's
 * wfbridge (d6b43590), Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF.
 * Packet layout and login credits in wf_proto.h.
 *
 * One socket thread owns all sessions. The radio and CAT requests run on
 * the GUI thread. PulseAudio capture must never block the TX watchdog.
 */
#include "wfview.h"
#include "cat.h"
#include "cfg/cfg_api.h"
#include "cfg/ham_bands.h"
#include "control_owner.h"
#include "network_tx.h"
#include "radio.h"
#include "scheduler.h"
#include "tx_player.h"
#include "wf_proto.h"
#include "winlink.h"

#include <arpa/inet.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <poll.h>
#include <pthread.h>
#include <pulse/simple.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define CONF_MS 500
#define IFS_MS 5000
#define IDLE_MS 100 /* a stream with nothing to say sends an idle packet this often */
#define PING_MS 500
#define RESEND_MS 100 /* a missing packet asked for this often, RESEND_TRIES times */
#define RESEND_TRIES 4
#define GAP_MAX 50        /* a jump in the sequence numbers beyond this is a new start, not a loss */
#define STALE_MS 10000    /* a client not heard for this long is gone */
#define TX_SILENT_MS 1500 /* not heard for this long while it transmits: unkeyed */
#define LOGIN_MS 5000     /* a client that has not logged in this long after it came is gone, whatever it sends */
#define MAX_CTL 4         /* clients at the login; one of them has the radio */
#define MAX_NEW 2         /* those of one address that have not logged in */
#define RING 64           /* packets kept for a resend, a stream */
#define MISS_MAX 32

typedef struct {
    uint32_t addr, mask;
} wf_if_t;

/* Wrong logins: 5 from an address and it waits; 16 from all addresses that never logged in, and all of those wait. So
 * more addresses do not make a guess any faster. One that has logged in is held to its own, or a stranger's guesses
 * would keep the owner's PC out */
#define WF_FAILS_MAX 5
#define WF_FAILS_ALL 16
#define WF_FAIL_WAIT_MS 60000 /* they count until this long after the address's last one */
#define WF_KNOWN_MAX 8
#define WF_FAIL_SLOTS (WF_FAILS_ALL + WF_KNOWN_MAX) /* one each: none that counts is ever pushed out */

typedef struct {
    struct {
        uint32_t addr;
        int      fails;
        uint64_t last_ms;
    } slot[WF_FAIL_SLOTS];
    uint32_t known[WF_KNOWN_MAX]; /* the last addresses that logged in */
    unsigned nknown;
} wf_throttle_t;

/* One UDP stream's far end */
typedef struct {
    bool               used, ready; /* ready: it has asked "are you ready" */
    struct sockaddr_in peer;
    uint32_t           my_id, remote_id;
    uint16_t           tx_seq;
    struct {
        uint16_t seq, len;
        uint8_t  data[WF_PACKET_MAX];
    } ring[RING];
    int      ring_n, ring_next;
    uint16_t ping_seq;
    uint64_t ping_ms, sent_ms, heard_ms;
    /* what it sent us: the next sequence number, and those missing before it */
    bool     rx_any;
    uint16_t rx_next;
    struct {
        uint16_t seq;
        int      tries;
        uint64_t ms;
    } miss[MISS_MAX];
    int nmiss;
} stream_t;

typedef struct {
    stream_t s;
    bool     authed;
    uint64_t since_ms, order; /* here since when, and after how many others: several can come in one ms */
    uint16_t tokreq;
    uint32_t token;
    char     name[WF_NAME_MAX + 1];
} ctl_t;

enum {
    S_CTL,
    S_CIV,
    S_AUDIO,
    S_N
};

static wf_conf_t     conf;
static int           fd[S_N] = {-1, -1, -1};
static wf_if_t       ifs[16];
static int           nifs;
static wf_throttle_t throttle;
static wf_cap_t      cap;
static ctl_t         ctl[MAX_CTL];
static uint64_t      t0_ms;

/* The client that has the radio (ctl's index, -1 none), its two streams and what it asked for */
static struct {
    int      owner;
    stream_t civ, audio;
    uint8_t  rx_codec, tx_codec;
    uint32_t rx_rate, tx_rate;
    uint16_t civ_port, audio_port; /* the client's own, as it named them */
    uint16_t civ_seq, audio_seq;   /* our inner sequence numbers */
    bool     audio_any;
    uint16_t audio_last; /* the client's last audio packet, by its inner number */
} ses = {.owner = -1};

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000ULL + ts.tv_nsec / 1000000;
}

static uint32_t rnd32(void) {
    uint32_t v = 0;
    return getrandom(&v, sizeof(v), 0) == sizeof(v) ? v : 0;
}

static int wf_ifs_read(wf_if_t *ifs, int max) {
    struct ifaddrs *list, *i;
    int             n = 0;

    if (getifaddrs(&list) < 0)
        return 0;
    for (i = list; i && n < max; i = i->ifa_next) {
        if (!i->ifa_addr || !i->ifa_netmask || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP))
            continue;
        ifs[n].addr = ((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr;
        ifs[n].mask = ((struct sockaddr_in *)i->ifa_netmask)->sin_addr.s_addr;
        n++;
    }
    freeifaddrs(list);
    return n;
}

static bool wf_on_link(uint32_t src, const wf_if_t *ifs, int n) {
    for (int i = 0; i < n; i++)
        if (ifs[i].mask && (src & ifs[i].mask) == (ifs[i].addr & ifs[i].mask) &&
            (ifs[i].mask != 0xFFFFFFFFu || src == ifs[i].addr))
            return true;
    return false;
}

static bool wf_known(const wf_throttle_t *t, uint32_t addr) {
    for (int i = 0; i < WF_KNOWN_MAX; i++)
        if (t->known[i] == addr)
            return true;
    return false;
}

/* The slot's wrong logins that still count */
static int wf_fails(const wf_throttle_t *t, int i, uint64_t now_ms) {
    return now_ms - t->slot[i].last_ms < WF_FAIL_WAIT_MS ? t->slot[i].fails : 0;
}

static bool wf_throttle_blocked(const wf_throttle_t *t, uint32_t addr, uint64_t now_ms) {
    int own = 0, all = 0;

    for (int i = 0; i < WF_FAIL_SLOTS; i++) {
        int n = wf_fails(t, i, now_ms);
        if (t->slot[i].addr == addr)
            own += n;
        if (!wf_known(t, t->slot[i].addr))
            all += n;
    }
    return own >= WF_FAILS_MAX || (all >= WF_FAILS_ALL && !wf_known(t, addr));
}

/* After wf_throttle_blocked() said no, so there is a slot that no longer counts */
static void wf_throttle_fail(wf_throttle_t *t, uint32_t addr, uint64_t now_ms) {
    int to = -1;

    for (int i = 0; i < WF_FAIL_SLOTS; i++) {
        if (!wf_fails(t, i, now_ms)) {
            to = i;
        } else if (t->slot[i].addr == addr) {
            t->slot[i].fails++;
            t->slot[i].last_ms = now_ms;
            return;
        }
    }
    if (to < 0)
        return;
    t->slot[to].addr    = addr;
    t->slot[to].fails   = 1;
    t->slot[to].last_ms = now_ms;
}

static void wf_throttle_ok(wf_throttle_t *t, uint32_t addr) {
    for (int i = 0; i < WF_FAIL_SLOTS; i++)
        if (t->slot[i].addr == addr)
            t->slot[i].fails = 0;
    if (!wf_known(t, addr))
        t->known[t->nknown++ % WF_KNOWN_MAX] = addr;
}

/* ---- The streams ------------------------------------------------------------------------------------------- */

static void stream_start(stream_t *s, const struct sockaddr_in *peer, uint32_t remote_id) {
    memset(s, 0, sizeof(*s));
    s->used      = true;
    s->peer      = *peer;
    s->my_id     = rnd32();
    s->remote_id = remote_id;
    s->ping_seq  = (uint16_t)rnd32();
    s->heard_ms = s->sent_ms = s->ping_ms = now_ms();
}

static void raw_send(int f, const stream_t *s, const uint8_t *p, size_t n) {
    sendto(f, p, n, MSG_DONTWAIT, (const struct sockaddr *)&s->peer, sizeof(s->peer));
}

/* A packet with the stream's next sequence number, kept for a resend */
static void tracked_send(int f, stream_t *s, uint8_t *p, size_t n) {
    wf_put_le16(p + 6, s->tx_seq);
    wf_put_le32(p + 8, s->my_id);
    wf_put_le32(p + 12, s->remote_id);
    s->ring[s->ring_next].seq = s->tx_seq;
    s->ring[s->ring_next].len = (uint16_t)n;
    memcpy(s->ring[s->ring_next].data, p, n);
    s->ring_next = (s->ring_next + 1) % RING;
    if (s->ring_n < RING)
        s->ring_n++;
    s->tx_seq++;
    s->sent_ms = now_ms();
    raw_send(f, s, p, n);
}

/* An answer to "are you there" or "are you ready": with the client's number, or tracked when it gave none */
static void control_reply(int f, stream_t *s, uint16_t type, uint16_t seq) {
    uint8_t p[WF_CONTROL_SIZE];

    wf_build_control(p, type, seq, s->my_id, s->remote_id);
    if (seq)
        raw_send(f, s, p, sizeof(p));
    else
        tracked_send(f, s, p, sizeof(p));
}

static void resend(int f, stream_t *s, uint16_t seq) {
    for (int i = 0; i < s->ring_n; i++)
        if (s->ring[i].seq == seq) {
            raw_send(f, s, s->ring[i].data, s->ring[i].len);
            return;
        }
    uint8_t p[WF_CONTROL_SIZE]; /* no longer kept: an idle packet in its place, so the client stops asking */
    wf_build_control(p, WF_T_DATA, seq, s->my_id, s->remote_id);
    raw_send(f, s, p, sizeof(p));
}

/* A data packet's place in what the client sent. 1: next in line, or the first after a new start; 2: one that was
 * missing and came late; 0: seen before. Those jumped over are asked for (stream_tick) */
static int rx_order(stream_t *s, uint16_t seq) {
    if (!s->rx_any) {
        s->rx_any  = true;
        s->rx_next = (uint16_t)(seq + 1);
        return 1;
    }
    int16_t d = (int16_t)(seq - s->rx_next);
    if (d < 0) {
        for (int i = 0; i < s->nmiss; i++)
            if (s->miss[i].seq == seq) {
                s->miss[i] = s->miss[--s->nmiss];
                return 2;
            }
        return 0;
    }
    if (d > GAP_MAX) {
        s->nmiss = 0;
    } else {
        for (uint16_t q = s->rx_next; q != seq; q++) {
            if (s->nmiss == MISS_MAX) {
                s->nmiss = 0;
                break;
            }
            s->miss[s->nmiss].seq   = q;
            s->miss[s->nmiss].tries = 0;
            s->miss[s->nmiss].ms    = 0;
            s->nmiss++;
        }
    }
    s->rx_next = (uint16_t)(seq + 1);
    return 1;
}

/* What every stream does with a packet: pings, resends, the two questions. True when it was one of those */
static bool stream_common(int f, stream_t *s, const uint8_t *p, size_t n) {
    uint16_t type = wf_le16(p + 4), seq = wf_le16(p + 6);

    if (type == WF_T_PING && n == WF_PING_SIZE) {
        if (p[0x10] == 0) {
            uint8_t r[WF_PING_SIZE];
            wf_build_ping(r, true, seq, wf_le32(p + 0x11), s->my_id, s->remote_id);
            raw_send(f, s, r, sizeof(r));
        } else if (seq == s->ping_seq) {
            s->ping_seq++;
        }
        return true;
    }
    if (type == WF_T_RETRANSMIT) {
        if (n == WF_CONTROL_SIZE) {
            resend(f, s, seq);
        } else {
            uint16_t last = 0;
            bool     any  = false;
            for (size_t i = WF_CONTROL_SIZE; i + 1 < n && i < WF_CONTROL_SIZE + 4 * RING; i += 2) {
                uint16_t q = wf_le16(p + i);
                if (!any || q != last)
                    resend(f, s, q);
                last = q;
                any  = true;
            }
        }
        return true;
    }
    if (type == WF_T_ARE_YOU_THERE && n == WF_CONTROL_SIZE) {
        control_reply(f, s, WF_T_I_AM_HERE, seq);
        return true;
    }
    if (type == WF_T_READY && n == WF_CONTROL_SIZE) {
        s->ready = true;
        control_reply(f, s, WF_T_READY, seq);
        return true;
    }
    return false;
}

static void stream_tick(int f, stream_t *s, uint64_t now, bool idle) {
    uint8_t p[WF_CONTROL_SIZE + 4 * MISS_MAX];

    if (!s->used)
        return;
    if (now - s->ping_ms >= PING_MS) {
        s->ping_ms = now;
        wf_build_ping(p, false, s->ping_seq, (uint32_t)(now - t0_ms), s->my_id, s->remote_id);
        raw_send(f, s, p, WF_PING_SIZE);
    }
    if (idle && s->ready && now - s->sent_ms >= IDLE_MS) {
        wf_build_control(p, WF_T_DATA, 0, 0, 0);
        tracked_send(f, s, p, WF_CONTROL_SIZE);
    }
    size_t n = WF_CONTROL_SIZE;
    for (int i = 0; i < s->nmiss;) {
        if (now - s->miss[i].ms < RESEND_MS) {
            i++;
        } else if (s->miss[i].tries >= RESEND_TRIES) {
            s->miss[i] = s->miss[--s->nmiss];
        } else {
            s->miss[i].tries++;
            s->miss[i].ms = now;
            wf_put_le16(p + n, s->miss[i].seq); /* each twice, as wfview writes them */
            wf_put_le16(p + n + 2, s->miss[i].seq);
            n += 4;
            i++;
        }
    }
    if (n == WF_CONTROL_SIZE + 4) {
        wf_build_control(p, WF_T_RETRANSMIT, wf_le16(p + WF_CONTROL_SIZE), s->my_id, s->remote_id);
        raw_send(f, s, p, WF_CONTROL_SIZE);
    } else if (n > WF_CONTROL_SIZE) {
        wf_build_control(p, WF_T_RETRANSMIT, 0, s->my_id, s->remote_id);
        wf_put_le32(p, (uint32_t)n);
        raw_send(f, s, p, n);
    }
}

/* Capture in 10 ms blocks. PulseAudio does the rate conversion, including
 * anti-alias filtering. A changed generation discards an old session's reads. */
typedef struct {
    unsigned generation;
    int16_t  pcm[480];
} rx_block_t;

static int         rx_pipe[2];
static atomic_uint rx_generation, rx_rate;

static void *capture(void *arg) {
    (void)arg;
    for (;;) {
        unsigned gen  = atomic_load(&rx_generation);
        unsigned rate = atomic_load(&rx_rate);
        if (!rate) {
            /* The reverse direction of the socket pair wakes us on the
             * next stream. No periodic capture work with the server off. */
            char wake;
            if (recv(rx_pipe[1], &wake, 1, 0) <= 0 && errno != EINTR)
                return NULL;
            continue;
        }
        if (radio_rx_private()) {
            usleep(50000);
            continue;
        }
        size_t         bytes  = rate / 100 * sizeof(int16_t);
        pa_sample_spec spec   = {.format = PA_SAMPLE_S16LE, .rate = rate, .channels = 1};
        pa_buffer_attr attr   = {.maxlength = (uint32_t)-1, .fragsize = bytes};
        pa_simple     *stream = pa_simple_new(NULL, "OpenX6X00 wfview", PA_STREAM_RECORD, BOARD_PA_SOURCE, "wfview RX",
                                              &spec, NULL, &attr, NULL);
        if (!stream) {
            sleep(1);
            continue;
        }
        rx_block_t block = {.generation = gen};
        while (atomic_load(&rx_generation) == gen) {
            if (pa_simple_read(stream, block.pcm, bytes, NULL) < 0 || radio_rx_private())
                break;
            send(rx_pipe[1], &block, sizeof(block), MSG_DONTWAIT);
        }
        pa_simple_free(stream);
    }
    return NULL;
}

static void rx_send(void) {
    rx_block_t block;
    uint8_t    wire[sizeof(block.pcm) * 2], p[WF_PACKET_MAX];

    if (recv(rx_pipe[0], &block, sizeof(block), MSG_DONTWAIT) != sizeof(block) || ses.owner < 0 || !ses.audio.ready ||
        block.generation != atomic_load(&rx_generation))
        return;
    size_t bytes = wf_encode(ses.rx_codec, block.pcm, ses.rx_rate / 100, wire);
    for (size_t i = 0; i < bytes; i += WF_AUDIO_CHUNK) {
        size_t n = bytes - i < WF_AUDIO_CHUNK ? bytes - i : WF_AUDIO_CHUNK;
        tracked_send(fd[S_AUDIO], &ses.audio, p, wf_build_audio(p, wire + i, n, ses.audio_seq++));
    }
}

static network_tx_t tx;
static bool         keyed;
static uint64_t     started, last_audio;

/* Split and TX shift are in radio_tx_freq. The X6100 also applies XIT. */
static bool amateur_band(void) {
    int32_t hz = radio_tx_freq();
    return ham_band_of(hz, NULL, NULL) && ham_band_of(hz + param_i_get(cfg_xit), NULL, NULL);
}

/* GUI thread. Serial CAT's PTT would select the microphone. Only key the
 * modem, and enforce the amateur bands even with the local override on. */
static void key_gui(void *arg) {
    int mode = cparam_i_get(cfg_cur_mode);
    if (mode == radio_mode_cw || mode == radio_mode_cwr || radio_get_ptt() || winlink_busy() || !amateur_band() ||
        now_ms() - started > TX_SILENCE_MS || !ctl_claim(CTL_WFVIEW, 0, "wfview", true))
        return;
    if (!network_tx_begin(&tx)) {
        ctl_give_back(CTL_WFVIEW, 0);
        return;
    }
    radio_set_tci_mute(true);
    *(bool *)arg = true;
}

static void unkey_gui(void *arg) {
    network_tx_end(&tx, *(bool *)arg);
    radio_set_tci_mute(false);
    ctl_give_back(CTL_WFVIEW, 0);
}

/* Claim and release the app player on the same thread. A full scheduler
 * queue must never lose a release. */
static void unkey(bool drain) {
    if (!keyed)
        return;
    while (!scheduler_call(unkey_gui, &drain))
        usleep(5000);
    tx_player_release();
    keyed = false;
}

static bool ptt(bool on) {
    if (!on) {
        unkey(true);
        return true;
    }
    if (keyed)
        return radio_get_modem();
    if (!ses.tx_codec || !ses.audio.ready || now_ms() - ctl[ses.owner].s.heard_ms > TX_SILENT_MS || !tx_player_claim())
        return false;
    started = last_audio = now_ms();
    if (!scheduler_call(key_gui, &keyed) || !keyed)
        tx_player_release();
    return keyed;
}

static void watchdog(uint64_t now) {
    if (keyed &&
        (!radio_get_modem() || !amateur_band() || now - last_audio > TX_SILENCE_MS || now - started > TX_LIMIT_MS ||
         now - ses.civ.heard_ms > TX_SILENT_MS || now - ctl[ses.owner].s.heard_ms > TX_SILENT_MS))
        unkey(false);
}

static void session_end(void) {
    if (ses.owner < 0)
        return;
    unkey(false);
    atomic_store(&rx_rate, 0);
    atomic_fetch_add(&rx_generation, 1);
    ses.owner    = -1;
    ses.civ.used = ses.audio.used = false;
    ses.civ.ready = ses.audio.ready = false;
}

static void ctl_drop(int i) {
    if (ses.owner == i)
        session_end();
    ctl[i].s.used = ctl[i].authed = false;
}

static void civ_packet(const uint8_t *p, size_t n) {
    int order = rx_order(&ses.civ, wf_le16(p + 6));
    if (!order || n <= WF_CIV_HEAD || wf_le16(p + 0x11) != n - WF_CIV_HEAD)
        return;
    if (p[0x10] == 0xC0 && n == WF_OPENCLOSE_SIZE && p[0x15] == 0) {
        session_end();
        return;
    }
    if (p[0x10] != 0xC1)
        return;
    const uint8_t *d = p + WF_CIV_HEAD, *end = p + n;
    /* Leave time for TX audio and the watchdog even in a burst of requests. */
    unsigned frames = 0;
    while (end - d >= 6 && frames < 8) {
        if (d[0] != 0xFE || d[1] != 0xFE || d[2] == 0xFE) {
            d++;
            continue;
        }
        const uint8_t *stop = memchr(d, 0xFD, end - d);
        if (!stop)
            break;
        /* A delayed PTT-on must never undo a later PTT-off. Honour a
         * retransmitted release, but discard all other late writes. */
        bool release = stop - d == 7 && d[4] == 0x1C && d[5] == 0 && d[6] == 0;
        if (order == 1 || release) {
            uint8_t frame[1024], out[WF_PACKET_MAX];
            frames++;
            size_t len = cat_network_request(d, stop - d + 1, frame, sizeof(frame), ptt);
            if (len)
                tracked_send(fd[S_CIV], &ses.civ, out, wf_build_civ(out, frame, len, ses.civ_seq++));
        }
        d = stop + 1;
    }
}

static void audio_packet(const uint8_t *p, size_t n) {
    if (n <= WF_AUDIO_HEAD || n > WF_AUDIO_HEAD + WF_AUDIO_CHUNK ||
        (wf_le16(p + 0x10) != 0x0080 && wf_le16(p + 0x10) != 0x9781) || wf_be16(p + 0x16) != n - WF_AUDIO_HEAD)
        return;
    uint16_t seq = wf_be16(p + 0x12);
    if (ses.audio_any && (int16_t)(seq - ses.audio_last) <= 0)
        return;
    ses.audio_any  = true;
    ses.audio_last = seq;
    watchdog(now_ms());
    if (!keyed)
        return;
    int16_t pcm[WF_AUDIO_CHUNK];
    size_t  frames = wf_decode(ses.tx_codec, p + WF_AUDIO_HEAD, n - WF_AUDIO_HEAD, pcm);
    if (frames) {
        last_audio = now_ms();
        network_tx_play(&tx, pcm, frames, ses.tx_rate);
    }
}

static void ctl_send(ctl_t *c, uint8_t *p, size_t n, const uint8_t *in) {
    wf_auth_fields(p, in ? wf_le16(in + 0x16) : 0, c->tokreq, c->token);
    tracked_send(fd[S_CTL], &c->s, p, n);
}

static void send_conninfo(ctl_t *c) {
    uint8_t p[WF_PACKET_MAX];
    ctl_t  *o = ses.owner >= 0 ? &ctl[ses.owner] : NULL;
    ctl_send(c, p, wf_build_conninfo(p, &cap, o != NULL, o ? o->name : NULL, o ? ntohl(o->s.peer.sin_addr.s_addr) : 0),
             NULL);
}

static void login(ctl_t *c, const uint8_t *p) {
    uint8_t  user[WF_NAME_MAX + 1] = {0}, pass[WF_NAME_MAX + 1] = {0}, out[WF_PACKET_MAX];
    uint32_t addr = c->s.peer.sin_addr.s_addr;
    uint64_t now  = now_ms();

    if (wf_throttle_blocked(&throttle, addr, now))
        return;
    wf_passcode(conf.user, user);
    wf_passcode(conf.password, pass);
    unsigned diff = 0;
    for (int i = 0; i < WF_NAME_MAX; i++)
        diff |= (user[i] ^ p[0x40 + i]) | (pass[i] ^ p[0x50 + i]);
    c->tokreq = wf_le16(p + 0x1A);
    c->token  = diff ? 0 : rnd32();
    c->authed = c->token != 0;
    if (c->authed) {
        wf_throttle_ok(&throttle, addr);
        memcpy(c->name, p + 0x60, WF_NAME_MAX);
    } else {
        wf_throttle_fail(&throttle, addr, now);
    }
    ctl_send(c, out, wf_build_login_response(out, c->authed, c->token), p);
}

static void stream_request(int i, const uint8_t *p) {
    ctl_t   *c = &ctl[i];
    uint8_t  out[WF_PACKET_MAX];
    uint8_t  rxc = p[0x72], txc = p[0x71] ? p[0x73] : 0;
    uint32_t rxr = wf_be32(p + 0x74), txr = wf_be32(p + 0x78);
    uint32_t cp = wf_be32(p + 0x7C), ap = wf_be32(p + 0x80);
    if ((ses.owner >= 0 && ses.owner != i) || !wf_codec_ok(rxc) || !wf_rate_ok(rxr) ||
        (txc && (!wf_codec_ok(txc) || !wf_rate_ok(txr))) || !cp || cp > 65535 || !ap || ap > 65535) {
        ctl_send(c, out, wf_build_status(out, 0, 0, true), p);
        return;
    }
    session_end();
    ses.owner      = i;
    ses.rx_codec   = rxc;
    ses.tx_codec   = txc;
    ses.rx_rate    = rxr;
    ses.tx_rate    = txr;
    ses.civ_port   = cp;
    ses.audio_port = ap;
    ses.civ_seq = ses.audio_seq = 0;
    ses.audio_any               = false;
    ctl_send(c, out, wf_build_status(out, WF_PORT + 1, WF_PORT + 2, false), p);
    send_conninfo(c);
}

static void ctl_packet(int i, const uint8_t *p, size_t n) {
    ctl_t  *c = &ctl[i];
    uint8_t out[WF_PACKET_MAX];
    if (!rx_order(&c->s, wf_le16(p + 6)))
        return;
    if (n == WF_LOGIN_SIZE && !c->authed && p[0x14] == 1 && p[0x15] == 0) {
        login(c, p);
        return;
    }
    if (n < WF_TOKEN_SIZE || !c->authed || wf_le32(p + 0x1C) != c->token || wf_le16(p + 0x1A) != c->tokreq ||
        p[0x14] != 1)
        return;
    uint8_t req = p[0x15];
    if (n == WF_TOKEN_SIZE) {
        if (req == 2) {
            ctl_send(c, out, wf_build_capabilities(out, &cap), p);
            send_conninfo(c);
            return;
        }
        ctl_send(c, out, wf_build_token(out, req, &cap), p);
        if (req == 1) {
            ctl_drop(i);
        } else if (req == 4 && ses.owner == i) {
            session_end();
            send_conninfo(c);
        }
    } else if (n == WF_CONNINFO_SIZE && req == 3) {
        stream_request(i, p);
    }
}

/* Of two clients that have not logged in, the one that makes room first (b -1: a does): one that never answered us, as
 * a packet can name any sender, then the one that came first */
static bool goes_first(int a, int b) {
    if (b < 0)
        return true;
    if (ctl[a].s.ready != ctl[b].s.ready)
        return !ctl[a].s.ready;
    return ctl[a].order < ctl[b].order;
}

/* The place for a new client at this address: a free one, else that of a client that has not logged in; -1 when all
 * have. One address does not get more than MAX_NEW of them */
static int ctl_place(uint32_t addr) {
    int free_i = -1, any = -1, own = -1, owns = 0;

    for (int i = 0; i < MAX_CTL; i++) {
        if (!ctl[i].s.used) {
            free_i = i;
        } else if (!ctl[i].authed) {
            if (goes_first(i, any))
                any = i;
            if (ctl[i].s.peer.sin_addr.s_addr == addr) {
                owns++;
                if (goes_first(i, own))
                    own = i;
            }
        }
    }
    return owns >= MAX_NEW ? own : free_i >= 0 ? free_i : any;
}

/* The control client at this address and port; a new one when it starts as a client does */
static int ctl_find(const struct sockaddr_in *from, const uint8_t *p, size_t n) {
    static uint64_t came;
    int             i;

    for (i = 0; i < MAX_CTL; i++)
        if (ctl[i].s.used && ctl[i].s.peer.sin_addr.s_addr == from->sin_addr.s_addr &&
            ctl[i].s.peer.sin_port == from->sin_port)
            return i;
    if (n != WF_CONTROL_SIZE || wf_le16(p + 4) != WF_T_ARE_YOU_THERE || (i = ctl_place(from->sin_addr.s_addr)) < 0)
        return -1;
    memset(&ctl[i], 0, sizeof(ctl[i]));
    stream_start(&ctl[i].s, from, wf_le32(p + 8));
    ctl[i].since_ms = now_ms();
    ctl[i].order    = came++;
    return i;
}

static void udp_read(int which) {
    uint8_t            p[2048];
    struct sockaddr_in from;
    socklen_t          fl = sizeof(from);
    ssize_t            r  = recvfrom(fd[which], p, sizeof(p), MSG_DONTWAIT, (struct sockaddr *)&from, &fl);
    size_t             n  = r > 0 ? (size_t)r : 0;

    /* A packet says its own length, and comes from a network the radio is on */
    if (n < WF_CONTROL_SIZE || n > WF_PACKET_MAX || wf_le32(p) != n || fl != sizeof(from) ||
        !wf_on_link(from.sin_addr.s_addr, ifs, nifs))
        return;
    int       i = -1;
    stream_t *s;
    uint16_t  type = wf_le16(p + 4);
    if (which == S_CTL) {
        i = ctl_find(&from, p, n);
        if (i < 0)
            return;
        s = &ctl[i].s;
    } else {
        /* Only the endpoints negotiated by the authenticated control stream. */
        if (ses.owner < 0 || from.sin_addr.s_addr != ctl[ses.owner].s.peer.sin_addr.s_addr ||
            ntohs(from.sin_port) != (which == S_CIV ? ses.civ_port : ses.audio_port))
            return;
        s = which == S_CIV ? &ses.civ : &ses.audio;
        if (!s->used) {
            if (n != WF_CONTROL_SIZE || type != WF_T_ARE_YOU_THERE)
                return;
            stream_start(s, &from, wf_le32(p + 8));
        }
    }
    if (wf_le32(p + 8) != s->remote_id || (type != WF_T_ARE_YOU_THERE && wf_le32(p + 12) != s->my_id))
        return;
    s->heard_ms = now_ms();
    if (stream_common(fd[which], s, p, n)) {
        if (which == S_AUDIO && s->ready && !atomic_load(&rx_rate)) {
            atomic_fetch_add(&rx_generation, 1);
            atomic_store(&rx_rate, ses.rx_rate);
            send(rx_pipe[0], "r", 1, MSG_DONTWAIT);
        }
        return;
    }
    if (type == WF_T_DISCONNECT && n == WF_CONTROL_SIZE) {
        if (which == S_CTL)
            ctl_drop(i);
        else
            session_end();
        return;
    }
    if (!s->ready || type != WF_T_DATA)
        return;
    switch (which) {
        case S_CTL:
            ctl_packet(i, p, n);
            break;
        case S_CIV:
            civ_packet(p, n);
            break;
        case S_AUDIO:
            audio_packet(p, n);
            break;
    }
}

static void sockets_close(void) {
    session_end();
    for (int i = 0; i < MAX_CTL; i++)
        ctl[i].s.used = false;
    for (int i = 0; i < S_N; i++) {
        if (fd[i] >= 0)
            close(fd[i]);
        fd[i] = -1;
    }
}

static void sockets_open(void) {
    for (int i = 0; i < S_N; i++) {
        struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(WF_PORT + i)};
#ifdef WF_LOOPBACK
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#endif
        fd[i] = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (fd[i] < 0 || bind(fd[i], (struct sockaddr *)&a, sizeof(a)) < 0) {
            fprintf(stderr, "wfview: UDP %d: %s\n", WF_PORT + i, strerror(errno));
            sockets_close();
            return;
        }
    }
}

static void *serve(void *arg) {
    (void)arg;
    pthread_t reader;
    if (pthread_create(&reader, NULL, capture, NULL)) {
        close(rx_pipe[0]);
        close(rx_pipe[1]);
        return NULL;
    }
    pthread_detach(reader);
    uint64_t conf_ms = 0, ifs_ms = 0;
    t0_ms   = now_ms();
    cap.civ = CAT_ADDRESS;
    snprintf(cap.name, sizeof(cap.name), "%s", BOARD_NAME);
    /* A stable locally administered identifier for the radio list. */
    char host[64] = "";
    gethostname(host, sizeof(host) - 1);
    uint32_t h = 2166136261u;
    for (const char *c = host; *c; c++)
        h = (h ^ (uint8_t)*c) * 16777619u;
    cap.mac[0] = 0x02;
    cap.mac[1] = 0x61;
    memcpy(cap.mac + 2, &h, 4);

    for (;;) {
        uint64_t now = now_ms();
        if (!conf_ms || now - conf_ms >= CONF_MS) {
            conf_ms     = now;
            wf_conf_t c = wfview_read();
            if (fd[S_CTL] >= 0 && (!c.enabled || strcmp(c.user, conf.user) || strcmp(c.password, conf.password)))
                sockets_close();
            conf = c;
            if (conf.enabled && fd[S_CTL] < 0)
                sockets_open();
        }
        if (fd[S_CTL] < 0) {
            usleep(CONF_MS * 1000);
            continue;
        }
        if (!ifs_ms || now - ifs_ms >= IFS_MS) {
            ifs_ms = now;
            nifs   = wf_ifs_read(ifs, sizeof(ifs) / sizeof(ifs[0]));
        }
        struct pollfd pf[S_N + 1];
        for (int i = 0; i < S_N; i++)
            pf[i] = (struct pollfd){.fd = fd[i], .events = POLLIN};
        pf[S_N] = (struct pollfd){.fd = rx_pipe[0], .events = POLLIN};
        if (poll(pf, S_N + 1, 50) > 0) {
            for (int i = 0; i < S_N; i++)
                if (pf[i].revents & POLLIN)
                    udp_read(i);
            if (pf[S_N].revents & POLLIN)
                rx_send();
        }
        now = now_ms();
        watchdog(now);
        for (int i = 0; i < MAX_CTL; i++) {
            if (!ctl[i].s.used)
                continue;
            if (now - ctl[i].s.heard_ms > STALE_MS || (!ctl[i].authed && now - ctl[i].since_ms > LOGIN_MS))
                ctl_drop(i);
            else
                stream_tick(fd[S_CTL], &ctl[i].s, now, true);
        }
        if (ses.owner >= 0 && ((ses.civ.used && now - ses.civ.heard_ms > STALE_MS) ||
                               (ses.audio.used && now - ses.audio.heard_ms > STALE_MS)))
            session_end();
        if (ses.owner >= 0) {
            stream_tick(fd[S_CIV], &ses.civ, now, true);
            stream_tick(fd[S_AUDIO], &ses.audio, now, false);
        }
    }
    return NULL;
}

void wfview_init(void) {
    pthread_t thread;
    if (socketpair(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0, rx_pipe))
        return;
    if (pthread_create(&thread, NULL, serve, NULL)) {
        close(rx_pipe[0]);
        close(rx_pipe[1]);
        return;
    }
    pthread_detach(thread);
}
