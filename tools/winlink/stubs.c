/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of the Winlink modem bridge: the radio, the settings, the player and PulseAudio stood in by a few
 *  variables, so src/winlink.c runs on a PC and a modem (ardopcf, x6x00-mercury, winlink_proto_test.py) can
 *  connect to it. Two of it make two stations: what one transmits the other hears. Build with `make` here.
 *
 *    WL_SOCK      the modem socket (WINLINK_ARDOP_SOCK), default /tmp/winlink-test.sock
 *    WL_RIG_PORT  the rigctld's port, default 14532
 *    WL_PLAYED    each transmission is written here when it ends (int16, 44.1 kHz), and a line is added to
 *                 WL_PLAYED.log: "played <samples> stopped <0|1> freq <the frequency it went out on, Hz>"
 *    WL_AIR_IN    a UNIX datagram socket this station hears the other on; without it, a tone of WL_TONE Hz
 *                 (default 1000)
 *    WL_AIR_OUT   the other station's WL_AIR_IN: what this one transmits goes there, as the radio sends it
 *    WL_DIGI_CAP  digital ceiling in W, default 7
 *    WL_PWR_MAX   the top of PWR in W, default BOARD_PWR_MAX (the X6200's 8 W); 5 is the X6200 on its battery
 *    WL_PWR_XVTR  a transverter's TX power limit in force, W (#104), default none; give WL_PWR_MAX the same
 *    WL_NO_DATA   set: the base sends no data (#152, radio_no_data), the radio's TX refused
 *    WL_APP       a file: while it is there, its text is the digital app open (FT8...), else none is
 *    WL_SWR       a file: when it is there during a key, the SWR protection stops that key as radio.c's does (a trip
 *                 counted, the radio unkeyed, "TX stopped: SWR 3.0"), and the file goes: one trip each
 *    WL_SWR_LATE  a file: a trip counted at the next look at the trips (radio_swr_trips), outside any key, and the
 *                 file goes: as swr_trip_cb counts one the LVGL thread runs after the key ended, or another
 *                 transmission's (a PTT, FT8)
 *    WL_PRESET    set: no modem waited for; APP > Mail's Connect (#322) step by step, a line on stdout each
 *                 (preset_steps), then the end
 *    WL_LISTEN    set: APP > Mail's Listen (#357) step by step, with a modem of its own on the socket that keys as
 *                 a call is answered (listen_steps), a line on stdout each, then the end
 *    WL_MONITOR   a file toggling Monitor while listening on Mercury: present means on. Log the Listen page's
 *                 station text when it changes
 *    WL_MODE_BACK set: the mode Winlink leaves the dial and the bands in (#466), a line on stdout for each step, then
 *                 the end: "steps" a connection each way it begins (mode_steps), "chosen" a gateway chosen in the web
 *                 mailbox and no call, a minute of it (mode_chosen)
 *    WL_LOCK      Pat's session lock (tools/pat, 0013), which those steps hold as Pat does; a file on a tmpfs
 *  The receiver has a little noise under what it hears. The player keeps time as the low-latency stream does
 *  (100 ms queued), keys the radio for the whole of it and unkeys once the last sample is out.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#define _GNU_SOURCE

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
#include "stub_env.h"
#include "tx_player.h"
#include "winlink.h"

#include <liquid/liquid.h>

#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <pthread.h>
#include <pulse/error.h>
#include <pulse/simple.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define PLAY_RATE   44100
#define AIR_SIZE    (10 * PLAY_RATE)    /* what the other station sent, not yet heard */
#define NOISE       30.0f               /* the receiver's noise, rms: -61 dBFS */

static uint64_t now_us(void) {
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;
}

static void sleep_until(uint64_t us) {
    uint64_t now = now_us();

    if (us > now)
        usleep((useconds_t)(us - now));
}

/* ---- the environment ---- */

const char *stub_sock(void) {
    const char *s = getenv("WL_SOCK");
    return s && *s ? s : "/tmp/winlink-test.sock";
}

int stub_rig_port(void) {
    const char *s = getenv("WL_RIG_PORT");
    return s && *s ? atoi(s) : 14532;
}

const char *stub_lock(void) {
    const char *s = getenv("WL_LOCK");
    return s && *s ? s : "build/session.lock";
}

/* ---- settings: a value behind each opaque pointer ---- */

struct ParamInt { int32_t v; };
struct ComputedParamInt { int32_t v; };
struct ParamFloat { float v; };

static struct ParamInt         xit, rit, tx_shift, split, tx_low = {100}, tx_high = {2900};
static struct ParamInt         mail_monitor;
ParamInt *cfg_mail_monitor = &mail_monitor;
static struct ComputedParamInt freq = {14105000}, mode, low = {100}, high = {2900};
static struct ParamFloat       pwr = {5.0f};
ParamInt         *cfg_xit = &xit, *cfg_rit = &rit, *cfg_band_tx_shift = &tx_shift, *cfg_band_split = &split;
ParamInt         *cfg_tx_filter_low = &tx_low, *cfg_tx_filter_high = &tx_high;
ComputedParamInt *cfg_fg_freq = &freq, *cfg_cur_mode = &mode, *cfg_cur_filter_low = &low, *cfg_cur_filter_high = &high;
ParamFloat       *cfg_pwr = &pwr;

/* The dial's mode (mode, above) is the one kept for its band and VFO, as src/cfg keeps it: a tune into another band
 * brings that band's. The bands are cluster/spots.c's; the first row is between them */
static int32_t         modes[17][2];
static struct ParamInt vfo, vfoa_mode, vfob_mode;
ParamInt *cfg_band_current_vfo = &vfo, *cfg_band_vfoa_mode = &vfoa_mode, *cfg_band_vfob_mode = &vfob_mode;

static int32_t *mode_on(int32_t hz, int32_t v) { return &modes[cluster_band_of(hz) + 1][v]; }

static void modes_all(int32_t m) {
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); i++)
        modes[i][RADIO_VFO_A] = modes[i][RADIO_VFO_B] = m;
}

static int32_t *param_at(const ParamInt *p) {
    return p == &vfoa_mode   ? mode_on(freq.v, RADIO_VFO_A)
           : p == &vfob_mode ? mode_on(freq.v, RADIO_VFO_B)
                             : (int32_t *)&p->v;
}

static int32_t *cparam_at(const ComputedParamInt *p) {
    return p == &mode ? mode_on(freq.v, vfo.v) : (int32_t *)&p->v;
}

int32_t param_i_get(const ParamInt *p) { return *param_at(p); }
void    param_i_set(ParamInt *p, int32_t v) { *param_at(p) = v; }
int32_t cparam_i_get(const ComputedParamInt *p) { return *cparam_at(p); }
float   param_f_get(const ParamFloat *p) { return p->v; }
void    cparam_i_set(ComputedParamInt *p, int32_t v) { *cparam_at(p) = v; }

int32_t cfg_band_of(int32_t f) { return cluster_band_of(f); }
int32_t cfg_band_current(void) { return cluster_band_of(freq.v); }

bool cfg_band_dial_get(int32_t f, cfg_band_dial_t *d) {
    int32_t id = cluster_band_of(f);

    if (id < 0)
        return false;
    *d = (cfg_band_dial_t){.band_id = id};
    for (int v = 0; v < 2; v++) {
        d->val[CFG_BAND_DIAL_MODE + v]    = modes[id + 1][v];
        d->stored[CFG_BAND_DIAL_MODE + v] = true;
    }
    return true;
}

bool cfg_band_dial_put(const cfg_band_dial_t *d) {
    if (d->band_id < 0 || d->band_id == cfg_band_current())
        return false;
    for (int v = 0; v < 2; v++)
        modes[d->band_id + 1][v] = d->val[CFG_BAND_DIAL_MODE + v];
    return true;
}

bool    cfg_is_valid_hw_freq(int32_t f) { return f >= 100000 && f <= 55000000; }
/* Why the radio may not transmit (#121): WL_TX_NO's words anywhere, none without it */
const char *cfg_tx_refusal(int32_t f) { (void)f; return getenv("WL_TX_NO"); }
float   tx_digital_cap(void) { return getenv("WL_DIGI_CAP") ? (float)atof(getenv("WL_DIGI_CAP")) : 7.0f; }
float   cfg_pwr_max_get(void) { return getenv("WL_PWR_MAX") ? (float)atof(getenv("WL_PWR_MAX")) : BOARD_PWR_MAX; }
float   cfg_pwr_xvtr_get(void) { return getenv("WL_PWR_XVTR") ? (float)atof(getenv("WL_PWR_XVTR")) : 0.0f; }

/* ---- the radio, the screen, the scheduler (the work done at once: no LVGL thread here) ---- */

static atomic_bool   keyed;
static atomic_int    keyed_mode = -1;   /* the dial's mode as the last key began, -1 none since mode_line */
static atomic_uint   plays;         /* transmissions played to their end or stopped, for listen_steps */
static atomic_uint   swr_trips;
static atomic_ullong swr_trip_at;

/* A trip counted, as swr_trip_cb (radio.c) does: its time before the count */
static void swr_trip_count(void) {
    atomic_store(&swr_trip_at, now_us() / 1000);
    atomic_fetch_add(&swr_trips, 1);
}

/* WL_SWR_LATE there: a trip counted now */
unsigned radio_swr_trips(void) {
    const char *path = getenv("WL_SWR_LATE");

    if (path && *path && unlink(path) == 0)
        swr_trip_count();
    return atomic_load(&swr_trips);
}

radio_state_t radio_get_state(void) { return atomic_load(&keyed) ? RADIO_TX : RADIO_RX; }
bool          radio_no_data(void) { return getenv("WL_NO_DATA") != NULL; }
bool          radio_get_modem(void) { return atomic_load(&keyed); }
int32_t       radio_tx_freq(void) { return freq.v; }
uint64_t      radio_swr_trip_at(void) { return atomic_load(&swr_trip_at); }
uint32_t      radio_caps(void) { return HW_CAP_TX_FILTER; }

const char *channels_mode_name(int m) {
    static const char *const names[] = {"LSB", "LSB-D", "USB", "USB-D", "CW"};

    return m >= 0 && m <= radio_mode_cw ? names[m] : "other";
}

bool backlight_tick(void) { return true; }
/* The screen dark (Screen off, POWER): WL_LISTEN's steps set it */
static atomic_bool dark;
bool backlight_is_dark(void) { return atomic_load(&dark); }

/* WL_APP: the app open is the text of that file, none while there is no file. Asked from several threads */
const char *main_screen_digital_app(void) {
    static __thread char name[32];
    const char          *path = getenv("WL_APP");
    FILE                *f;
    size_t               n;

    if (!path || !*path || !(f = fopen(path, "r")))
        return NULL;
    n = fread(name, 1, sizeof(name) - 1, f);
    fclose(f);
    name[n] = 0;
    return n ? name : NULL;
}

bool main_screen_freq_locked(void) { return false; }
/* WL_MODE_LOCKED: an app holds the mode (the CW Trainer, an SSTV transmission); mode_steps sets the other */
static atomic_bool mode_locked;
bool main_screen_mode_locked(void) { return atomic_load(&mode_locked) || getenv("WL_MODE_LOCKED") != NULL; }
/* The Scanner or another app open that puts the radio back as it closes; mode_steps sets it */
static atomic_bool app_restores;
bool dialog_restores_radio(void) { return atomic_load(&app_restores); }
void main_screen_set_freq(uint64_t f) { freq.v = (int32_t)f; fprintf(stderr, "[stub] freq %d\n", freq.v); }

/* One at a time, as on the LVGL thread; mode_steps takes the same lock for what the app calls there (ON_GUI) */
static pthread_mutex_t gui_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;

bool scheduler_put(scheduler_fn_t fn, void *arg, size_t arg_size) {
    (void)arg_size;
    pthread_mutex_lock(&gui_lock);
    fn(arg);
    pthread_mutex_unlock(&gui_lock);
    return true;
}

void msg_schedule_text_fmt(const char *fmt, ...) {
    va_list ap;

    va_start(ap, fmt);
    fprintf(stderr, "[msg ] ");
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}

void audio_play_flush(void) {}
bool audio_play_lowlat_begin(void) { return true; }
void audio_play_lowlat_end(void) {}

/* ---- the air: what this station sends goes to WL_AIR_OUT, what comes in on WL_AIR_IN is heard ---- */

static int             air_out = -1;
static struct sockaddr_un air_out_addr = {.sun_family = AF_UNIX};
static pthread_mutex_t air_lock = PTHREAD_MUTEX_INITIALIZER;
static int16_t         air[AIR_SIZE];
static size_t          air_head, air_len;
static bool            air_in;              /* WL_AIR_IN given: the other station, not the tone */

static void air_send(const int16_t *s, size_t n) {
    if (air_out < 0)
        return;
    sendto(air_out, s, n * sizeof(int16_t), MSG_DONTWAIT, (struct sockaddr *)&air_out_addr, sizeof(air_out_addr));
}

static void *air_thread(void *arg) {
    int     fd = *(int *)arg;
    int16_t buf[4096];

    for (;;) {
        ssize_t len = recv(fd, buf, sizeof(buf), 0);

        if (len <= 0)
            continue;
        pthread_mutex_lock(&air_lock);
        for (size_t i = 0; i < (size_t)len / sizeof(int16_t) && air_len < AIR_SIZE; i++, air_len++)
            air[(air_head + air_len) % AIR_SIZE] = buf[i];
        pthread_mutex_unlock(&air_lock);
    }
    return NULL;
}

static void air_init(void) {
    const char *in = getenv("WL_AIR_IN"), *out = getenv("WL_AIR_OUT");

    if (out && *out && strlen(out) < sizeof(air_out_addr.sun_path)) {
        air_out = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        strcpy(air_out_addr.sun_path, out);
    }
    if (in && *in && strlen(in) < sizeof(air_out_addr.sun_path)) {
        static int         fd;
        struct sockaddr_un a = {.sun_family = AF_UNIX};
        pthread_t          th;

        strcpy(a.sun_path, in);
        unlink(in);
        fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (fd < 0 || bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
            perror("[stub] air in");
            exit(1);
        }
        air_in = true;
        pthread_create(&th, NULL, air_thread, &fd);
        pthread_detach(th);
    }
}

/* ---- PulseAudio: the record stream at the rate asked, on the wall clock ---- */

struct pa_simple {
    unsigned      rate;
    msresamp_rrrf rs;           /* 44100 -> rate */
    uint64_t      next_us;      /* when the next read is due */
    double        phase;        /* the tone's */
    float         out[4096];    /* resampled, not read yet */
    size_t        out_len;
};

static float noise(void) {
    float u1 = (rand() + 1.0f) / (RAND_MAX + 2.0f), u2 = (rand() + 1.0f) / (RAND_MAX + 2.0f);

    return NOISE * sqrtf(-2.0f * logf(u1)) * cosf(2.0f * (float)M_PI * u2);
}

pa_simple *pa_simple_new(const char *server, const char *name, pa_stream_direction_t dir, const char *dev,
                         const char *stream_name, const pa_sample_spec *ss, const void *map,
                         const pa_buffer_attr *attr, int *error) {
    pa_simple *s = calloc(1, sizeof(*s));

    (void)server; (void)dir; (void)dev; (void)map; (void)attr; (void)error;
    s->rate    = ss->rate;
    s->rs      = msresamp_rrrf_create((float)ss->rate / PLAY_RATE, 60.0f);
    s->next_us = now_us();
    fprintf(stderr, "[stub] %s/%s: recording at %u Hz, %u bytes a fragment\n", name, stream_name, ss->rate,
            attr ? attr->fragsize : 0);
    return s;
}

int pa_simple_read(pa_simple *s, void *data, size_t bytes, int *error) {
    size_t n    = bytes / sizeof(int16_t);
    double tone = getenv("WL_TONE") ? atof(getenv("WL_TONE")) : 1000.0;

    (void)error;
    s->next_us += n * 1000000ULL / s->rate;
    sleep_until(s->next_us);
    while (s->out_len < n) {
        float    in[441];
        unsigned ny = 0;

        pthread_mutex_lock(&air_lock);
        for (size_t i = 0; i < 441; i++) {
            float v = 0.0f;

            if (air_in) {
                if (air_len) {
                    v = air[air_head];
                    air_head = (air_head + 1) % AIR_SIZE;
                    air_len--;
                }
            } else {
                v = 8000.0f * (float)sin(s->phase);
                s->phase += 2.0 * M_PI * tone / PLAY_RATE;
            }
            in[i] = (v + noise()) / 32768.0f;
        }
        pthread_mutex_unlock(&air_lock);
        msresamp_rrrf_execute(s->rs, in, 441, s->out + s->out_len, &ny);
        s->out_len += ny;
    }
    for (size_t i = 0; i < n; i++)
        ((int16_t *)data)[i] = (int16_t)lrintf(fmaxf(-32767.0f, fminf(32767.0f, s->out[i] * 32768.0f)));
    memmove(s->out, s->out + n, (s->out_len - n) * sizeof(float));
    s->out_len -= n;
    return 0;
}

void pa_simple_free(pa_simple *s) {
    msresamp_rrrf_destroy(s->rs);
    free(s);
}

const char *pa_strerror(int error) {
    (void)error;
    return "stub";
}

/* ---- the player: keyed for the whole transmission, on the wall clock, 100 ms queued ---- */

/* WL_SWR there: the SWR protection stops this key, as swr_trip_cb (radio.c) does, the trip counted before the unkey */
static void swr_check(void) {
    const char *path = getenv("WL_SWR");

    if (!path || !*path || unlink(path) != 0)
        return;
    swr_trip_count();
    atomic_store(&keyed, false);
    msg_schedule_text_fmt("TX stopped: SWR %.1f", 3.0);
}

float tx_player_base_gain_offset(void) { return 0.0f; }

static void played_write(const int16_t *s, size_t n, bool stopped, int32_t hz) {
    const char *path = getenv("WL_PLAYED");
    char        tmp[4096], log[4096];
    FILE       *f;

    if (!path || !*path)
        return;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    snprintf(log, sizeof(log), "%s.log", path);
    if ((f = fopen(tmp, "wb"))) {
        fwrite(s, sizeof(int16_t), n, f);
        fclose(f);
        rename(tmp, path);
    }
    if ((f = fopen(log, "a"))) {
        fprintf(f, "played %zu stopped %d freq %d\n", n, stopped, (int)hz);
        fclose(f);
    }
}

bool tx_player_stream(tx_fill_fn_t fill, void *fill_ctx, int32_t offset_hz, float base_gain, tx_abort_fn_t abort,
                      void *abort_ctx) {
    int16_t  block[2048];
    int16_t *all = NULL;
    size_t   played = 0, cap = 0;
    bool     stopped = false;
    uint64_t t0 = now_us();
    int32_t  hz = radio_tx_freq();      /* a QSY asked meanwhile is made once the key is over */

    (void)offset_hz;
    (void)base_gain;
    atomic_store(&keyed_mode, cparam_i_get(&mode));
    atomic_store(&keyed, true);
    fprintf(stderr, "[stub] keyed\n");
    for (;;) {
        size_t n = fill(block, 2048, fill_ctx);

        if (n == 0)
            break;
        swr_check();
        if ((abort && abort(abort_ctx)) || !atomic_load(&keyed)) {
            stopped = true;
            break;
        }
        if (played + n > cap) {
            cap = (played + n) * 2;
            all = realloc(all, cap * sizeof(int16_t));
        }
        memcpy(all + played, block, n * sizeof(int16_t));
        air_send(block, n);
        played += n;
        sleep_until(t0 + played * 1000000ULL / PLAY_RATE - 100000);
    }
    sleep_until(t0 + played * 1000000ULL / PLAY_RATE);     /* the queue plays out */
    atomic_store(&keyed, false);
    fprintf(stderr, "[stub] unkeyed: %zu samples, %.2f s%s\n", played, played / (double)PLAY_RATE,
            stopped ? ", stopped" : "");
    played_write(all, played, stopped, hz);
    free(all);
    atomic_fetch_add(&plays, 1);
    return !stopped;
}

/* WL_PRESET: APP > Mail's Connect as the app presses it (#322), a line on stdout for each step, then the end. The
 * first press tunes and keys nothing, the second finds the radio there, and the way back is to where the radio was */
static void preset_line(const char *step, bool ok, const char *why, int32_t asked) {
    printf("%s ok=%d freq=%d mode=%s at=%d keyed=%d busy=%d why=%s\n", step, ok, (int)freq.v,
           channels_mode_name(cparam_i_get(&mode)), winlink_preset_at(asked), atomic_load(&keyed) ? 1 : 0,
           winlink_busy() ? 1 : 0, why);
}

/* Pat's \set_freq through the rigctld, its answer in reply */
static const char *pat_tunes(int32_t hz, char *reply, size_t size) {
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(stub_rig_port()),
                            .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    char               line[32];
    ssize_t            n  = -1;
    int                fd = -1;

    for (int i = 0; i < 50; i++) {      /* the rigctld listens a moment after winlink_init() */
        fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd >= 0 && connect(fd, (struct sockaddr *)&a, sizeof(a)) == 0)
            break;
        if (fd >= 0)
            close(fd);
        fd = -1;
        usleep(100000);
    }
    reply[0] = 0;
    if (fd < 0)
        return reply;
    snprintf(line, sizeof(line), "F %d\n", (int)hz);
    if (send(fd, line, strlen(line), MSG_NOSIGNAL) > 0)
        n = recv(fd, reply, size - 1, 0);
    close(fd);
    reply[n > 0 ? n : 0] = 0;
    reply[strcspn(reply, "\r\n")] = 0;
    return reply;
}

static int preset_steps(void) {
    const char *app = getenv("WL_APP");
    char        why[96] = "";
    bool        ok;
    FILE       *f;

    setvbuf(stdout, NULL, _IOLBF, 0);
    freq.v = 14105000;
    modes_all(radio_mode_cw);       /* the gateway's band too: USB-D there is what the first press set */
    ok = winlink_preset(7101500, why, sizeof(why));
    preset_line("first", ok, why, 7101500);
    ok = winlink_preset(10145000, why, sizeof(why));        /* another gateway chosen: the way back stays */
    preset_line("other", ok, why, 10145000);
    preset_line("other-first", ok, why, 7101500);
    winlink_preset_back(false);
    preset_line("back", true, "", 10145000);

    ok     = winlink_preset(7101500, why, sizeof(why));
    freq.v = 7050000;                                       /* the dial turned after the first press */
    preset_line("turned", ok, why, 7101500);
    winlink_preset_back(false);
    preset_line("turned-back", true, "", 7101500);

    if (app && (f = fopen(app, "w"))) {                     /* a digital app holds the radio */
        fputs("FT8", f);
        fclose(f);
        why[0] = 0;
        ok     = winlink_preset(7101500, why, sizeof(why));
        preset_line("app", ok, why, 7101500);
        unlink(app);
    }
    why[0] = 0;
    ok     = winlink_preset(99000000, why, sizeof(why));
    preset_line("far", ok, why, 99000000);

    /* the connection over while the modem's last frame is on the air: back once it is out */
    freq.v = 14105000;
    why[0] = 0;
    ok     = winlink_preset(7101500, why, sizeof(why));
    atomic_store(&keyed, true);
    winlink_preset_back(true);
    preset_line("air", ok, why, 7101500);
    atomic_store(&keyed, false);
    for (int i = 0; i < 30 && freq.v != 14105000; i++)
        usleep(100000);
    preset_line("air-over", true, "", 7101500);

    /* the second press: Pat's QSY finds the radio there, its tune back after the session leaves it there, and the
     * way back is the app's */
    ok = winlink_preset(7101500, why, sizeof(why));
    preset_line("again", ok, why, 7101500);
    preset_line("pat-qsy", !strcmp(pat_tunes(7101500, why, sizeof(why)), "RPRT 0"), why, 7101500);
    preset_line("pat-back", !strcmp(pat_tunes(7101500, why, sizeof(why)), "RPRT 0"), why, 7101500);
    winlink_preset_back(true);
    preset_line("over", true, "", 7101500);

    /* the first press, then a connection from the web mailbox on that frequency: the list left in the app does not
     * take the radio from it. Before that, a tune of Pat's from before the press (the last connection's) counts
     * for nothing: the way back is made */
    why[0] = 0;
    ok     = winlink_preset(10145000, why, sizeof(why));    /* Pat tuned a moment ago: no first press yet */
    preset_line("pat-soon", ok, why, 10145000);
    usleep(4100000);
    ok = winlink_preset(7101500, why, sizeof(why));
    winlink_preset_back(false);
    preset_line("retry", ok, why, 7101500);
    ok = winlink_preset(7101500, why, sizeof(why));
    usleep(20000);
    pat_tunes(7101500, why, sizeof(why));
    {
        /* the web mailbox's connection begins (Pat's QSY, before Pat says it is dialing): a first press for another
         * gateway does not move the radio under it */
        char no[96] = "";
        bool moved  = winlink_preset(10145000, no, sizeof(no));

        preset_line("web-press", moved, no, 10145000);
    }
    winlink_preset_back(false);
    preset_line("web", ok, why, 7101500);
    freq.v = 14105000;

    /* on the air at the first press: not tuned */
    atomic_store(&keyed, true);
    why[0] = 0;
    ok     = winlink_preset(7101500, why, sizeof(why));
    preset_line("air-first", ok, why, 7101500);
    atomic_store(&keyed, false);

    /* After call: Stay (#336), from 14.105 MHz in CW: the radio is left on the gateway's frequency, a way back asked
     * later moves nothing, and a press there is a first one again, from the frequency it now is on. Still in USB-D:
     * Pat tuned less than a minute ago with no lock held (mode_steps has the mode's way back, #466) */
    usleep(4100000);                                        /* Pat's tune of the web mailbox's connection: over */
    freq.v = 14105000;
    modes_all(radio_mode_cw);
    why[0] = 0;
    ok     = winlink_preset(7101500, why, sizeof(why));
    winlink_preset_stay();
    preset_line("stay", ok, why, 7101500);
    winlink_preset_back(true);
    preset_line("stay-back", true, "", 7101500);
    ok = winlink_preset(7101500, why, sizeof(why));
    preset_line("stay-again", ok, why, 7101500);
    winlink_preset_back(false);
    preset_line("stay-home", true, "", 7101500);
    /* the connection over while the modem's last frame is on the air: it stays there too */
    freq.v = 14105000;
    ok     = winlink_preset(7101500, why, sizeof(why));
    atomic_store(&keyed, true);
    winlink_preset_stay();
    atomic_store(&keyed, false);
    usleep(500000);
    winlink_preset_back(true);
    preset_line("stay-air", ok, why, 7101500);
    return 0;
}

/* WL_LISTEN: APP > Mail's Listen as the app calls it (#357), a line on stdout for each step: whether it took, the
 * frequency listened on, the dial and its mode, the listen file as Pat reads it (its transport, and whether it is
 * fresh: stamped within Pat's 3 s), whether the modem's last key went out (a call answered) and why not */
static int listen_fd = -1;      /* the modem of these steps, protocol 1 as ardopcf */

/* The listen file: its transport, "none" without one; fresh, stamped less than 3 s ago on the boot clock */
static void listen_file(char *transport, size_t n, bool *fresh) {
    char               line[128];
    unsigned long long up = 0;
    struct timespec    ts;
    FILE              *f = fopen(WINLINK_LISTEN_FILE, "r");

    snprintf(transport, n, "none");
    *fresh = false;
    if (!f)
        return;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        if (!strncmp(line, "transport=", 10))
            snprintf(transport, n, "%.15s", line + 10);
        else if (!strncmp(line, "up_ms=", 6))
            up = strtoull(line + 6, NULL, 10);
    }
    fclose(f);
    clock_gettime(CLOCK_BOOTTIME, &ts);
    *fresh = up && (unsigned long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 - up <= 3000;
}

static void listen_line(const char *step, bool ok, const char *why, int key) {
    char transport[16];
    bool fresh;

    listen_file(transport, sizeof(transport), &fresh);
    printf("%s ok=%d hz=%d freq=%d mode=%s file=%s fresh=%d key=%d why=%s\n", step, ok, (int)winlink_listen_hz(),
           (int)freq.v, channels_mode_name(cparam_i_get(&mode)), transport, fresh, key, why);
}

/* The radio file's last refusal and its number (radio_file_body); connected, whether it says the modem is */
static unsigned radio_refused(char *why, size_t n, bool *connected) {
    char     line[160];
    unsigned seq = 0;
    FILE    *f   = fopen(WINLINK_RADIO_FILE, "r");

    why[0]     = 0;
    *connected = false;
    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = 0;
        if (!strncmp(line, "refused=", 8))
            snprintf(why, n, "%s", line + 8);
        else if (!strncmp(line, "refused_seq=", 12))
            seq = (unsigned)strtoul(line + 12, NULL, 10);
        else if (!strcmp(line, "modem=connected"))
            *connected = true;
    }
    fclose(f);
    return seq;
}

static void modem_send(uint8_t type, uint8_t arg, const int16_t *s, uint16_t n) {
    uint8_t buf[4 + 2 * 1200];

    buf[0] = type;
    buf[1] = arg;
    memcpy(buf + 2, &n, 2);
    if (n)
        memcpy(buf + 4, s, 2 * (size_t)n);
    send(listen_fd, buf, 4 + 2 * (size_t)n, MSG_NOSIGNAL);
}

/* A key of the modem's, half a second of a tone: 1 when it went out, 0 when it was refused (why from the radio file,
 * which says so within a second), -1 when neither came. A moment after the last one, as a modem's turns are: a key
 * the moment the last one is played out goes into it, as its tail (KEY_ON), and its audio is thrown away */
static int modem_key(char *why, size_t n) {
    static int16_t tone[1200];
    char           said[96];
    bool           up;
    unsigned       before = atomic_load(&plays), seq = radio_refused(said, sizeof(said), &up);

    for (int i = 0; i < 1200; i++)
        tone[i] = (int16_t)(8000 * sin(2 * M_PI * 1000 * i / 12000.0));
    why[0] = 0;
    usleep(300000);
    modem_send('P', 1, NULL, 0);
    for (int i = 0; i < 5; i++)
        modem_send('T', 0, tone, 1200);
    modem_send('P', 0, NULL, 0);
    for (int ms = 0; ms < 4000; ms += 50) {
        if (atomic_load(&plays) != before) {
            usleep(100000);     /* the worker's end of it (unkey_ms) after the player returned */
            return 1;
        }
        if (radio_refused(said, sizeof(said), &up) != seq) {
            snprintf(why, n, "%s", said);
            return 0;
        }
        usleep(50000);
    }
    return -1;
}

/* The modem on the socket. The radio file of a run before goes first: its refusals are not this one's; then until it is
 * this run's, with the modem in it: its refusals are counted from there */
static bool modem_connect(void) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    char               why[96];

    unlink(WINLINK_RADIO_FILE);
    snprintf(a.sun_path, sizeof(a.sun_path), "%s", stub_sock());
    for (int i = 0; i < 50 && listen_fd < 0; i++) {
        listen_fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        if (connect(listen_fd, (struct sockaddr *)&a, sizeof(a)) != 0) {
            close(listen_fd);
            listen_fd = -1;
            usleep(100000);
        }
    }
    if (listen_fd < 0)
        return false;
    modem_send('H', 1, NULL, 0);
    for (int ms = 0; ms < 5000; ms += 50) {
        bool up;

        radio_refused(why, sizeof(why), &up);
        if (up)
            break;
        usleep(50000);
    }
    return true;
}

static int listen_steps(void) {
    char               why[96] = "", kwhy[96];
    const char        *app = getenv("WL_APP");
    bool               ok;
    int                k;
    FILE              *f;

    setvbuf(stdout, NULL, _IOLBF, 0);
    freq.v = 7101500;
    cparam_i_set(&mode, radio_mode_cw);

    /* Listen pressed in CW: USB-D, the file for Pat, kept fresh by each second's keep */
    ok = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    listen_line("start", ok, why, -1);
    usleep(1500000);
    ok = winlink_listen_keep(why, sizeof(why));
    listen_line("keep", ok, why, -1);
    /* The app's timer stops (the GUI hangs): Pat finds the file stale after 3 s */
    usleep(3600000);
    listen_line("stale", true, "", -1);
    ok = winlink_listen_keep(why, sizeof(why));
    listen_line("kept", ok, why, -1);

    /* What stops it, at the next keep */
    xit.v = 50;
    ok    = winlink_listen_keep(why, sizeof(why));
    listen_line("xit", ok, why, -1);
    xit.v = 0;
    ok    = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    freq.v = 7102000;       /* the dial turned */
    ok     = winlink_listen_keep(why, sizeof(why));
    listen_line("dial", ok, why, -1);
    ok     = winlink_listen_start("varahf", "N0BBB", why, sizeof(why));
    cparam_i_set(&mode, radio_mode_cw);
    ok     = winlink_listen_keep(why, sizeof(why));
    listen_line("mode", ok, why, -1);
    ok = winlink_listen_start("varahf", "N0BBB", why, sizeof(why));
    atomic_store(&dark, true);  /* Screen off's minutes, or POWER */
    ok = winlink_listen_keep(why, sizeof(why));
    listen_line("dark", ok, why, -1);
    ok = winlink_listen_start("varahf", "N0BBB", why, sizeof(why));
    listen_line("dark-start", ok, why, -1);
    atomic_store(&dark, false);
    ok = winlink_listen_start("varahf", "N0BBB", why, sizeof(why));
    winlink_listen_stop();
    listen_line("stop", true, "", -1);

    /* What refuses it */
    rit.v = 100;
    ok    = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    listen_line("rit", ok, why, -1);
    rit.v = 0;
    if (app && (f = fopen(app, "w"))) {
        fputs("FT8", f);
        fclose(f);
        ok = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
        listen_line("app", ok, why, -1);
        unlink(app);
    }
    setenv("WL_TX_NO", "outside the band plan", 1);
    ok = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    listen_line("tx-no", ok, why, -1);
    unsetenv("WL_TX_NO");
    setenv("WL_MODE_LOCKED", "1", 1);
    cparam_i_set(&mode, radio_mode_cw);
    ok     = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    listen_line("locked", ok, why, -1);
    unsetenv("WL_MODE_LOCKED");
    ok = winlink_listen_start("telnet", "N0BBB", why, sizeof(why));
    listen_line("telnet", ok, why, -1);
    atomic_store(&keyed, true);
    ok = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    listen_line("air", ok, why, -1);
    atomic_store(&keyed, false);
    pat_tunes(7101500, kwhy, sizeof(kwhy));
    ok = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    listen_line("pat-soon", ok, why, -1);
    usleep(4100000);

    /* The modem on the socket, and its keys as calls come in */
    if (!modem_connect())
        return 1;
    freq.v = 7101500;
    ok     = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    k      = modem_key(kwhy, sizeof(kwhy));
    listen_line("answer", ok, kwhy, k);         /* a call answered where it listens */
    freq.v = 7102000;
    k      = modem_key(kwhy, sizeof(kwhy));     /* the dial turned, before the app's next keep */
    listen_line("moved", ok, kwhy, k);
    freq.v = 7101500;
    k      = modem_key(kwhy, sizeof(kwhy));
    winlink_listen_stop();
    k = modem_key(kwhy, sizeof(kwhy));          /* the session that came in goes on after Listen off */
    listen_line("session", true, kwhy, k);

    ok = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    winlink_listen_stop();
    k = modem_key(kwhy, sizeof(kwhy));          /* a call the modem took as listening ended */
    listen_line("ended", ok, kwhy, k);
    k = modem_key(kwhy, sizeof(kwhy));          /* and its next try */
    listen_line("ended-again", ok, kwhy, k);
    usleep(10500000);
    k = modem_key(kwhy, sizeof(kwhy));          /* the modem quiet for 10 s: a connection of Pat's keys again */
    listen_line("quiet", ok, kwhy, k);

    /* Pat tunes for a connection from the web mailbox while the app listens: its keys go out there, and the next keep
     * ends listening */
    ok = winlink_listen_start("ardop", "N0BBB", why, sizeof(why));
    usleep(20000);
    pat_tunes(10145000, kwhy, sizeof(kwhy));
    k = modem_key(kwhy, sizeof(kwhy));
    listen_line("pat-key", ok, kwhy, k);
    ok = winlink_listen_keep(why, sizeof(why));
    listen_line("pat-keep", ok, why, -1);
    close(listen_fd);
    return 0;
}

/* WL_MODE_BACK: the mode Winlink leaves the radio in (#466), for each way a connection begins and ends. After each step
 * a line on stdout: the dial and its mode, the modes kept for 80, 40 and 20 m (VFO A), and the one the modem's key
 * since the last line went out in */
#define HZ_80M 3598500      /* a gateway's, on each */
#define HZ_40M 7101500

/* What the app and the radio's keys do on the LVGL thread, where the look for the mode's way back runs too */
#define ON_GUI(...)                         \
    do {                                    \
        pthread_mutex_lock(&gui_lock);      \
        __VA_ARGS__;                        \
        pthread_mutex_unlock(&gui_lock);    \
    } while (0)

/* The radio switched off (screen_main.c). Weak: these steps also run on a winlink.c without it, and fail there */
void winlink_mode_back(void) __attribute__((weak));

static int pat_lock = -1;

/* A connection of Pat's from its start to its end: the session lock, shared (tools/pat, 0013) */
static void pat_begins(void) {
    pat_lock = open(stub_lock(), O_RDONLY | O_CREAT | O_CLOEXEC, 0644);
    if (pat_lock < 0 || flock(pat_lock, LOCK_SH | LOCK_NB) != 0) {
        perror("[stub] the session lock");
        exit(1);
    }
}

static void pat_ends(void) {
    close(pat_lock);
    pat_lock = -1;
}

static void pat_qsy(int32_t hz) {
    char reply[96];

    if (strcmp(pat_tunes(hz, reply, sizeof(reply)), "RPRT 0"))
        fprintf(stderr, "[stub] Pat's QSY to %d: %s\n", (int)hz, reply);
}

/* The operator's radio: 80 and 40 m in LSB, 20 m in USB, the dial on hz in the mode m */
static void dial(int32_t hz, int32_t m) {
    ON_GUI(*mode_on(HZ_80M, RADIO_VFO_A) = *mode_on(HZ_40M, RADIO_VFO_A) = radio_mode_lsb;
           *mode_on(14105000, RADIO_VFO_A) = radio_mode_usb; vfo.v = RADIO_VFO_A; freq.v = hz; cparam_i_set(&mode, m));
}

static void mode_line(const char *step) {
    ON_GUI(printf("%s freq=%d mode=%s b80=%s b40=%s b20=%s key=%s\n", step, (int)freq.v,
                  channels_mode_name(cparam_i_get(&mode)), channels_mode_name(*mode_on(HZ_80M, RADIO_VFO_A)),
                  channels_mode_name(*mode_on(HZ_40M, RADIO_VFO_A)),
                  channels_mode_name(*mode_on(14105000, RADIO_VFO_A)), channels_mode_name(atomic_load(&keyed_mode)));
           atomic_store(&keyed_mode, -1));
}

/* The line after two of winlink.c's looks, one a second: what it leaves alone is as it was */
static void mode_holds(const char *step) {
    usleep(2200000);
    mode_line(step);
}

/* The line once the dial is on `at` and hz's band in the mode `want`, 5 s at most */
static void mode_comes(const char *step, int32_t at, int32_t hz, int32_t want) {
    bool there = false;

    for (int i = 0; i < 100 && !there; i++) {
        usleep(50000);
        ON_GUI(there = freq.v == at && *mode_on(hz, RADIO_VFO_A) == want);
    }
    mode_line(step);
}

/* A connection to the gateway on 80 m begins, from LSB on 40 m */
static void pat_calls_80m(void) {
    dial(7100000, radio_mode_lsb);
    pat_begins();
    pat_qsy(HZ_80M);
}

static int mode_steps(void) {
    static int16_t tone[1200];
    const char    *app = getenv("WL_APP");
    char           why[96];
    int32_t        noted;
    FILE          *f;

    setvbuf(stdout, NULL, _IOLBF, 0);

    /* From the web mailbox: Pat's QSY, its tune back a second after the session, the connection's end */
    pat_calls_80m();
    mode_holds("web");
    pat_qsy(7100000);
    pat_ends();
    mode_comes("web-over", 7100000, 7100000, radio_mode_lsb);
    /* the same from CW on 20 m, and 80 m in USB-D as the operator keeps it */
    dial(14060000, radio_mode_cw);
    ON_GUI(*mode_on(HZ_80M, RADIO_VFO_A) = radio_mode_usb_dig);
    pat_begins();
    pat_qsy(HZ_80M);
    pat_qsy(14060000);
    pat_ends();
    mode_comes("own-usb-d", 14060000, 14060000, radio_mode_cw);
    /* On 20 m, USB-D for the connection even from USB, then the original mode */
    dial(14105000, radio_mode_usb);
    pat_begins();
    pat_qsy(14110000);
    mode_holds("usb");
    pat_qsy(14105000);
    pat_ends();
    mode_comes("usb-over", 14105000, 14105000, radio_mode_usb);
    dial(14105000, radio_mode_usb_dig);
    pat_begins();
    pat_qsy(14110000);
    pat_qsy(14105000);
    pat_ends();
    mode_holds("usb-d-over");
    /* the mailbox's dialog tunes as a gateway is chosen in it: Pat's connection then finds the radio there, and its
     * tune back leaves it there */
    dial(7100000, radio_mode_lsb);
    pat_qsy(HZ_80M);
    pat_begins();
    pat_qsy(HZ_80M);
    pat_qsy(HZ_80M);
    mode_line("dialog");
    pat_ends();
    mode_comes("dialog-over", HZ_80M, HZ_80M, radio_mode_lsb);

    /* What the operator does during the connection: a band key, the other VFO, CW, the SSB key (USB-D to LSB-D) */
    pat_calls_80m();
    ON_GUI(main_screen_set_freq(14105000));
    pat_ends();
    mode_comes("band-key", 14105000, HZ_80M, radio_mode_lsb);
    pat_calls_80m();
    ON_GUI(*mode_on(HZ_80M, RADIO_VFO_B) = radio_mode_cw; vfo.v = RADIO_VFO_B);
    pat_ends();
    mode_comes("vfo-key", HZ_80M, HZ_80M, radio_mode_lsb);
    pat_calls_80m();
    ON_GUI(cparam_i_set(&mode, radio_mode_cw));
    pat_ends();
    mode_holds("cw-key");
    pat_calls_80m();
    ON_GUI(cparam_i_set(&mode, radio_mode_lsb_dig));
    pat_ends();
    mode_comes("ssb-key", HZ_80M, HZ_80M, radio_mode_lsb);
    /* and an app opened, or one that holds the mode, as it ends: once that is closed */
    pat_calls_80m();
    if (app && (f = fopen(app, "w"))) {
        fputs("FT8", f);
        fclose(f);
    }
    pat_ends();
    mode_holds("app");
    if (app)
        unlink(app);
    mode_comes("app-closed", HZ_80M, HZ_80M, radio_mode_lsb);
    pat_calls_80m();
    atomic_store(&mode_locked, true);
    pat_ends();
    mode_holds("locked");
    atomic_store(&mode_locked, false);
    mode_comes("unlocked", HZ_80M, HZ_80M, radio_mode_lsb);

    /* APP > Mail's Set freq from CW on 20 m, then another gateway, then no call after all */
    usleep(4100000);        /* Pat's last tune is over: a first press is taken */
    dial(14060000, radio_mode_cw);
    ON_GUI(winlink_preset(HZ_40M, why, sizeof(why)));
    mode_holds("set-freq");
    ON_GUI(winlink_preset(HZ_80M, why, sizeof(why)));
    mode_line("set-other");
    ON_GUI(winlink_preset_back(false));
    mode_line("set-back");
    dial(7100000, radio_mode_lsb_dig);
    ON_GUI(winlink_preset(HZ_40M, why, sizeof(why)));
    mode_line("lsb-d");
    ON_GUI(winlink_preset_back(false));
    mode_line("lsb-d-back");
    /* the dial turned away from the gateway */
    dial(7100000, radio_mode_lsb);
    ON_GUI(winlink_preset(HZ_40M, why, sizeof(why)));
    ON_GUI(main_screen_set_freq(7050000));
    mode_comes("turned", 7050000, 7050000, radio_mode_lsb);
    ON_GUI(winlink_preset_back(false));

    /* Its Listen, and the radio switched off with it on */
    dial(HZ_40M, radio_mode_lsb);
    ON_GUI(winlink_listen_start("ardop", "N0BBB", why, sizeof(why)));
    mode_holds("listen");
    ON_GUI(winlink_listen_stop());
    mode_comes("listen-off", HZ_40M, HZ_40M, radio_mode_lsb);
    /* the Scanner opened over it, which ends it: the Scanner notes the dial's mode as it opens, sets it as it closes */
    ON_GUI(winlink_listen_start("ardop", "N0BBB", why, sizeof(why)));
    ON_GUI(winlink_listen_stop(); noted = cparam_i_get(&mode); atomic_store(&app_restores, true));
    mode_holds("scanner");
    ON_GUI(cparam_i_set(&mode, noted); atomic_store(&app_restores, false));
    mode_comes("scanner-closed", HZ_40M, HZ_40M, radio_mode_lsb);
    /* and opened during a call: Pat tunes back under it, and as it closes the radio is on the gateway's frequency
     * again, in the USB-D it noted there */
    pat_calls_80m();
    ON_GUI(atomic_store(&app_restores, true));
    pat_qsy(7100000);
    pat_ends();
    mode_holds("scanner-call");
    ON_GUI(main_screen_set_freq(HZ_80M); cparam_i_set(&mode, radio_mode_usb_dig); atomic_store(&app_restores, false));
    mode_comes("scanner-call-closed", HZ_80M, HZ_80M, radio_mode_lsb);
    dial(HZ_40M, radio_mode_lsb);
    usleep(4100000);        /* Pat's last tune is over: Listen is taken */
    ON_GUI(winlink_listen_start("ardop", "N0BBB", why, sizeof(why)));
    ON_GUI(if (winlink_mode_back) winlink_mode_back());
    mode_line("power-off");
    ON_GUI(winlink_listen_stop());

    /* Its call: Set freq, then Pat's connection there; After call: Go back, and Stay */
    dial(7100000, radio_mode_lsb);
    ON_GUI(winlink_preset(HZ_40M, why, sizeof(why)));
    pat_begins();
    pat_qsy(HZ_40M);
    pat_qsy(HZ_40M);
    pat_ends();
    ON_GUI(winlink_preset_back(true));
    mode_line("go-back");
    usleep(4100000);
    dial(14060000, radio_mode_cw);
    ON_GUI(winlink_preset(HZ_40M, why, sizeof(why)));
    pat_begins();
    pat_qsy(HZ_40M);
    pat_qsy(HZ_40M);
    pat_ends();
    ON_GUI(winlink_preset_stay());
    mode_comes("stay", HZ_40M, HZ_40M, radio_mode_lsb);

    /* A call typed in without a frequency: no QSY, the modem's first key sets USB-D. Then a key of the modem's just
     * after the connection, its ID */
    if (!modem_connect())
        return 1;
    dial(HZ_40M, radio_mode_lsb);
    pat_begins();
    modem_key(why, sizeof(why));
    mode_holds("typed");
    pat_ends();
    mode_comes("typed-over", HZ_40M, HZ_40M, radio_mode_lsb);
    modem_key(why, sizeof(why));
    mode_comes("late-key", HZ_40M, HZ_40M, radio_mode_lsb);

    /* No QSY from USB on 40 m either: the first key must switch the dial to USB-D */
    dial(HZ_40M, radio_mode_usb);
    pat_begins();
    modem_key(why, sizeof(why));
    mode_holds("typed-usb");
    pat_ends();
    mode_comes("typed-usb-over", HZ_40M, HZ_40M, radio_mode_usb);

    /* Pat's tune back, and the connection's end, while the modem's last frame is on the air: tuned after it */
    pat_calls_80m();
    for (int i = 0; i < 1200; i++)
        tone[i] = (int16_t)(8000 * sin(2 * M_PI * 1000 * i / 12000.0));
    modem_send('P', 1, NULL, 0);
    for (int i = 0; i < 20; i++)
        modem_send('T', 0, tone, 1200);
    modem_send('P', 0, NULL, 0);
    for (int i = 0; i < 100 && !atomic_load(&keyed); i++)
        usleep(20000);
    pat_qsy(7100000);
    pat_ends();
    mode_line("air");
    mode_comes("air-over", 7100000, 7100000, radio_mode_lsb);

    /* Another program's connection through the modem (ardopcf's port), which knows no session lock, long after Pat's:
     * USB-D stays for it, it receives in it too */
    usleep(11000000);
    dial(7100000, radio_mode_lsb);
    modem_key(why, sizeof(why));
    mode_holds("other-program");
    close(listen_fd);
    return 0;
}

/* A gateway chosen in the web mailbox's dialog, and no call: a minute for the call to begin */
static int mode_chosen(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    dial(7100000, radio_mode_lsb);
    pat_qsy(HZ_80M);
    mode_holds("chosen");
    usleep(55000000);
    mode_line("chosen-57s");
    mode_comes("chosen-over", HZ_80M, HZ_80M, radio_mode_lsb);
    return 0;
}

static int monitor_steps(const char *path) {
    char why[96], line[64], last[64] = "";

    if (!winlink_listen_start("varahf", "N0BBB", why, sizeof(why))) {
        fprintf(stderr, "Listen: %s\n", why);
        return 1;
    }
    for (unsigned i = 0; ; i++) {
        if (i % 20 == 0 && !winlink_listen_keep(why, sizeof(why)))
            return 1;
        param_i_set(cfg_mail_monitor, access(path, F_OK) == 0);
        winlink_monitor_update(true);
        winlink_monitor_text(line, sizeof(line));
        if (strcmp(line, last)) {
            fprintf(stderr, "[stub] Heard: %s\n", line);
            strcpy(last, line);
        }
        usleep(50000);
    }
}

int stub_kiss_port(void) {
    return atoi(getenv("WL_APRS_PORT"));
}

/* Start as the APRS page would once Mercury is ready. A file stands for the manual send. */
static int aprs_steps(void) {
    aprs_rx_t rx = {0};
    uint8_t bytes[512], pos[APRS_BEACON_SIZE];
    const char *trigger = getenv("WL_APRS_TX"), *stop = getenv("WL_APRS_STOP");
    char why[96];

    for (int i = 0; ; i++) {
        const char *no = winlink_aprs_start();
        if (!no)
            break;
        if (i == 200) {
            fprintf(stderr, "APRS: %s\n", no);
            return 1;
        }
        usleep(50000);
    }
    if (!aprs_beacon(pos, "N0AAA-7", 51.25, -1.5))
        return 1;
    xit.v = 50;
    if (winlink_aprs_send(pos, why, sizeof(why)) || !strstr(why, "XIT"))
        return 1;
    xit.v = 0;
    fprintf(stderr, "[stub] APRS ready, XIT refused\n");
    while (!stop || access(stop, F_OK) != 0) {
        int n = winlink_aprs_read(bytes, sizeof(bytes));
        if (n < 0)
            break;
        if (aprs_receive(&rx, bytes, n, time(NULL)))
            fprintf(stderr, "[stub] APRS heard %s %.5f %.5f\n", rx.heard[0].call, rx.heard[0].lat, rx.heard[0].lon);
        if (trigger && unlink(trigger) == 0) {
            if (!winlink_aprs_send(pos, why, sizeof(why)))
                fprintf(stderr, "APRS refused: %s\n", why);
        }
        usleep(50000);
    }
    winlink_aprs_stop();
    fprintf(stderr, "[stub] APRS stopped busy=%d\n", winlink_busy());
    return 0;
}

int main(void) {
    setvbuf(stderr, NULL, _IOLBF, 0);
    /* the dial's mode as it starts, radio_mode_t; USB-D otherwise. On every band */
    modes_all(getenv("WL_MODE") ? atoi(getenv("WL_MODE")) : radio_mode_usb_dig);
    if (getenv("WL_MAIL_PAGE")) {
        winlink_mail_page(true);
        puts("open");
        fflush(stdout);
        getchar();
        winlink_mail_page(false);
        return 0;
    }
    air_init();
    winlink_init();
    if (getenv("WL_APRS_PORT"))
        return aprs_steps();
    if (getenv("WL_PRESET"))
        return preset_steps();
    if (getenv("WL_LISTEN"))
        return listen_steps();
    if (getenv("WL_MONITOR"))
        return monitor_steps(getenv("WL_MONITOR"));
    if (getenv("WL_MODE_BACK"))
        return strcmp(getenv("WL_MODE_BACK"), "chosen") ? mode_steps() : mode_chosen();
    for (;;)
        pause();
}
