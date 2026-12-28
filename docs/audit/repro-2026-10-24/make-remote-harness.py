"""The browser remote's commands as src/remote_server.c handles them: handle_text and what it calls for keys, the
PTT lease, the log, "set", the pairing code and the TUNE lease, extracted as they are, around stand-ins for the clock,
the input devices, the GUI thread's queue, the sockets and the radio's TUNE (ext_tune.h). remote-scenarios.c drives
them (26 October audit: C02, C03, C13; issue #58: the pairing code's waits; #85: TUNE for an external tuner; #46: a
page that goes with its jobs queued, two browsers with two tabs each, letters beyond ASCII, refused commands)."""
import os
import re
from pathlib import Path

p = Path(os.environ['AUDIT_TMP']) / 'remote'     # its own radio.h and control_owner.c, apart from the B01 harness's
p.mkdir(exist_ok=True)
s = Path('src/remote_server.c').read_text()


def fn(name):
    m = re.search(r'^static [^\n;]*\b' + re.escape(name) + r'\([^;{]*\{', s, re.M)
    if not m:
        raise SystemExit('no ' + name + ' in src/remote_server.c')
    level, end = 1, m.end()
    while level:
        level += (s[end] == '{') - (s[end] == '}')
        end += 1
    return s[m.start():end]


def between(first, last):
    a = s.index(first)
    return s[a:s.index(last, a) + len(last)]


defines = '\n'.join(l for l in s.splitlines()
                    if re.match(r'#define (MAX_CLIENTS|MAX_HELD|TOKEN_LEN|SESS_MAX|PTT_LEASE_MS|PTT_LIMIT_MS|TEXT_MAX|IN_SIZE|'
                                r'PTT_CODE|FT8_RING|LOG_ANSWERS|PAIR_[A-Z_]+)\b', l))
pairing = '\n'.join(l for l in s.splitlines()     # the pairing code's state, as it is declared
                    if re.match(r'static [^(]*\bpair_(code|until_ms|hide_ms|tries|next_ms|wait_ms)\b', l))
parts = [
    defines,
    pairing,
    'enum { ROLE_VIEW = 0, ROLE_OPERATE = 1, ROLE_ADMIN = 2 };',
    between('typedef struct {\n    int             fd;', '} client_t;'),
    between('typedef struct {\n    uint8_t  hash[32];', '} session_t;'),
    'static session_t sessions[SESS_MAX];\nstatic int nsessions;\nstatic client_t clients[MAX_CLIENTS];',
    between('static const struct {\n    const char *name;\n    uint16_t    code;\n} keys[] = {', '\n};'),
    between('enum { PIC_SHARP', '};\n'),
    between('static const struct { const char *name; int quality; bool half; } pics[PIC_N]', '};'),
    between('typedef enum { P_FREQ', '} pcmd_t;'),
    between('typedef enum { A_FT8_OPEN', '} acmd_t;'),
    between('typedef struct {\n    int      ci;', '} tcmd_t;'),
    between('static pthread_mutex_t app_mux = PTHREAD_MUTEX_INITIALIZER;', '} ft8_ring[FT8_RING];'),
    between('static struct {                     /* the last log commands\' answers', 'static atomic_bool log_pending;'),
]
names = ['role_name', 'sess_key', 'log_sum', 'log_slot', 'log_queued', 'log_answer', 'log_query', 'log_flush',
         'app_apply', 'app_log_cmd', 'mode_supported', 'panel_put', 'set_refused', 'panel_set', 'role_tell', 'ctl_tell', 'allowed',
         'ptt_down', 'ptt_lease', 'tune_apply', 'tune_cmd', 'tune_lease', 'key_code', 'name_clean', 'pair_msg_apply', 'pair_paused_apply', 'pair_show', 'pair_try',
         'wall_s', 'token_hash', 'from_hex', 'sess_save_locked', 'sess_load', 'random_hex', 'sess_add_locked', 'sess_new',
         'sess_find', 'sess_revoke', 'sess_held_locked', 'sess_away_of', 'sess_away', 'client_release_keys',
         'client_close', 'handle_text']
targets = re.search(r'^typedef enum \{[^{}]*\} settings_target_t;', Path('src/settings_window.h').read_text(), re.M)
if not targets:
    raise SystemExit('no settings_target_t in src/settings_window.h')
pre = r'''
#include <ctype.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <linux/input.h>
#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "control_owner.h"
#include "radio.h"
#include "tci_ws.h"
static char sessions_path[512];     /* REMOTE_SESSIONS: a temporary file (remote-scenarios.c) */
#define REMOTE_SESSIONS sessions_path
#define LV_LOG_USER(...) ((void)0)
#define LV_CLAMP(lo, v, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define VERSION "audit"
static uint64_t fake_ms = 1000000;
static uint64_t now_ms(void) { return fake_ms; }
static int  keyed, key_downs, key_ups;
radio_state_t radio_get_state(void) { return keyed ? RADIO_TX : RADIO_RX; }
static void key_emit(uint16_t code, bool down) {
    ctl_injected();
    if (code != BTN_TRIGGER_HAPPY4) return;
    keyed = down;
    key_downs += down;
    key_ups += !down;
    printf("%7.3f  radio: PTT %s\n", (fake_ms - 1000000) / 1000.0, down ? "down" : "up");
}
static bool knob_emit(const char *name, int n) { (void)name; (void)n; return true; }
typedef int ft8_rc_t, wefax_rc_t, remote_js8_rc_t;
typedef struct { int unused; } cell_data_t;
static bool app_ft8_cmd(const char *what, const char *arg) { (void)what; (void)arg; return true; }
static bool dialog_type_is_run(int d) { (void)d; return false; }
static int  dialog_ft8, dialog_wefax;
enum { ACTION_APP_FT8, ACTION_APP_WEFAX, ACTION_APP_JS8 };
static void backlight_tick(void) {}
static void main_screen_start_app(int a) { (void)a; }
static void main_screen_close_app(void) {}
static bool ft8_window_remote(ft8_rc_t rc, int32_t arg, const cell_data_t *c) { return false; }
static bool app_wefax_cmd(const char *what) { return false; }
static bool wefax_window_remote(wefax_rc_t rc) { return false; }
static bool app_js8_cmd(const char *what, const char *arg) { return false; }
static bool js8_window_running(void) { return false; }
static bool js8_window_remote(remote_js8_rc_t rc, int32_t arg, const char *text) { return false; }
/* Remote's shortcuts to the settings (#44): their names are settings_window.h's own, no window here */
@SETTINGS_TARGETS@
static void settings_window_readiness(settings_target_t target) { (void)target; }
static bool main_screen_has_keys(void) { return true; }
static const char *main_screen_digital_app(void) { return NULL; }
static void msg_update_text_fmt(const char *fmt, ...) { (void)fmt; }
static int  field_refs;     /* references the GUI thread was given */
static void field_ref_apply(void *arg) { (void)arg; field_refs++; }
static bool radio_get_modem(void) { return false; }
static void conditions_refresh(bool force) {}
static void gps_phone_set(double lat, double lon, int acc) {}
static void voice_msg_hold(bool on) {}
static void voice_say_text_fmt(const char *fmt, ...) {}
static int  writes;
static char written[512];   /* the last one, as the log was given it */
static bool dialog_field_qso_log(const char *text) {
    if (text[0] == '|') return false;       /* no call sign: not logged */
    printf("        the day's log: %s\n", text);
    snprintf(written, sizeof(written), "%s", text);
    writes++;
    return true;
}
static bool freq_locked, mode_locked, band_locked;
static bool main_screen_freq_locked(void) { return freq_locked; }
static bool main_screen_mode_locked(void) { return mode_locked; }
static bool main_screen_band_locked(void) { return band_locked; }
static bool cfg_is_valid_hw_freq(int32_t f) { return f >= 100000 && f <= 55000000; }
enum { radio_mode_sam = 8, radio_mode_last = 9 };
#define HW_CAP_SAM_WFM 1
static int  radio_caps(void) { return 0; }
static bool radio_ptt_refused(int32_t *f) { *f = 14074000; return false; }     /* in band: the PTT's #121 check passes */
static const char *cfg_tx_refusal_text(int32_t f, char *b, size_t n) { (void)f; (void)b; (void)n; return NULL; }
static bool base_silent;    /* the base sends no data (#152): the PTT refused */
static bool radio_no_data(void) { return base_silent; }
static pthread_mutex_t sess_mux = PTHREAD_MUTEX_INITIALIZER;
static int  sess_find(const char *token);
static void sess_touch(int i, const char *ip, bool funnel) { (void)i; (void)ip; (void)funnel; }
static int  funnel_refused;     /* wrong keys over Funnel counted */
static void remote_server_funnel_refused(const char *addr) { (void)addr; funnel_refused++; }
static int  sess_new(const char *name, const char *ip, char *token);
static void sess_revoke(int i);
/* the TCI programs allowed to transmit always (tci_server.c), listed in Sessions and forgotten by "revoke tci ADDR":
 * none here */
static __attribute__((unused)) bool tci_server_allowed_get(int i, char *addr, size_t an, char *name, size_t nn,
                                                           uint64_t *last, bool *online) {
    (void)i; (void)addr; (void)an; (void)name; (void)nn; (void)last; (void)online; return false;
}
static __attribute__((unused)) bool tci_server_forget(const char *addr) { (void)addr; return false; }
/* the radio's screen: what it showed last, and how many codes */
static char shown[256];
static int  codes_shown;
static void msg_schedule_text_ms(uint32_t ms, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void msg_schedule_text_ms(uint32_t ms, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(shown, sizeof(shown), fmt, ap); va_end(ap); (void)ms;
    printf("%7.3f  radio's screen: %s\n", (fake_ms - 1000000) / 1000.0, shown);
}
static void pair_msg_apply(void *arg);
static bool scheduler_put_noargs(void (*fn)(void *)) { if (fn == pair_msg_apply) codes_shown++; fn(NULL); return true; }
static atomic_int  npanel, nclients;
static atomic_bool spots_resend;
/* TUNE for an external tuner (ext_tune.h): the radio's side stood in for; tune_no is why the radio would not tune */
#define TUNE_BY_RADIO 0
#define TUNE_BY_PANEL 1
static int         tune_who = -1, tune_starts, tune_stops;     /* who the tune on the air is for, -1 none */
static int         tune_gone = -1;     /* the last stop of a page's own: 1 the page went, 0 it asked */
static const char *tune_no;
static const char *ext_tune_refusal(void) { return tune_no; }
static const char *ext_tune_start(int who) {
    if (tune_no) return tune_no;
    if (tune_who < 0) {
        tune_who = who;
        tune_starts++;
        printf("%7.3f  radio: TUNE on, for %s\n", (fake_ms - 1000000) / 1000.0, who ? "a page" : "the radio");
    }
    return NULL;
}
static void ext_tune_stop(void) {
    if (tune_who >= 0) {
        tune_stops++;
        printf("%7.3f  radio: TUNE stopped\n", (fake_ms - 1000000) / 1000.0);
    }
    tune_who = -1;
}
static bool ext_tune_stop_owner(int who, bool gone) {
    if (tune_who < 0 || tune_who != who) return false;
    tune_gone = gone;
    ext_tune_stop();
    return true;
}
'''
post = r'''
static void client_close(client_t *c);
static bool queue_full;
static struct { void (*fn)(void *); union { acmd_t app; pcmd_t panel; tcmd_t tune; } arg; } jobs[64];
static int  njobs;
static bool scheduler_put(void (*fn)(void *), void *arg, size_t n) {
    if (queue_full || njobs == 64 || n > sizeof(jobs[0].arg)) return false;
    jobs[njobs].fn = fn;
    memcpy(&jobs[njobs].arg, arg, n);
    njobs++;
    return true;
}
static void panel_apply(void *arg) { (void)arg; }
static void gui_run(void) { for (int i = 0; i < njobs; i++) jobs[i].fn(&jobs[i].arg); njobs = 0; }
static char said[MAX_CLIENTS][4096];
static int  quiet;      /* what the pages are told is kept, not printed (a scenario's waits) */
static void client_text(client_t *c, const char *t) {
    int i = (int)(c - clients);
    if (!quiet)
        printf("%7.3f  -> page %d: %s\n", (fake_ms - 1000000) / 1000.0, i, t);
    strncat(said[i], t, sizeof(said[i]) - strlen(said[i]) - 2);
    strcat(said[i], "\n");
}
static void client_textf(client_t *c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void client_textf(client_t *c, const char *fmt, ...) {
    char b[256]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap); client_text(c, b);
}
static void sessions_tell(client_t *c) { (void)c; }
static void panel_conditions(client_t *c, unsigned *seen) {}
static void psd_reply(client_t *c) {}
static void clock_from_phone(client_t *c, const char *ms, const char *rtt) {}
'''
(p / 'remote-commands.c').write_text(pre.replace('@SETTINGS_TARGETS@', targets[0]) + '\n'.join(parts) + post + '\n'.join(fn(n) for n in names)
                                    + '\n#include "remote-scenarios.c"\n')
(p / 'radio.h').write_text('#pragma once\ntypedef enum { RADIO_RX = 0, RADIO_TX } radio_state_t;\nradio_state_t radio_get_state(void);\n')
(p / 'control_owner.c').write_text(Path('src/control_owner.c').read_text())    # the real one, with the stand-in radio.h
