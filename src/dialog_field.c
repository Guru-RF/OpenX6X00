/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - Field Ops
 *
 *  Screens: home (a scrolling row of tiles: Log, NOTA, SOTA, GMA, POTA, WWBOTA, HOTA, WWFF, TOTA, WCA, MOTA, LH, Tiles,
 *  LLOTA, XOTA, Bands, Maps, Competitions), a program (the reference where you are and the nearest ones;
 *  during an activation the activation screen:
 *  frequency, S-meter, CQ, QSO count and time), Bands (activity and who hears you, from RBN) and
 *  the activation log. The dialog covers the whole screen above the buttons; the main
 *  knob still tunes. The network jobs (reference list update, POTA/WWBOTA/HOTA/WWFF spot, QRZ upload) run
 *  x6100-field in a thread; its one-line answer comes back through the scheduler.
 *  What differs between the programmes is in progs[], nowhere else.
 */

#include "dialog_field.h"
#include "log_power.h"
#include "voice.h"
#include "adif.h"
#include "band_plan.h"
#include "board.h"

#include "buttons.h"
#include "cb.h"
#include "cfg/cfg_api.h"
#include "cfg/digital_modes.h"
#include "cluster/client.h"
#include "cluster/spots.h"
#include "cw_encoder.h"
#include "dialog.h"
#include "dialog_msg_voice.h"
#include "events.h"
#include "field/bands.h"
#include "field/contests.h"
#include "field/flog.h"
#include "field/qsy.h"
#include "field/rbn.h"
#include "field/refs.h"
#include "field/sotamat.h"
#include "ft8_udp.h"
#include "jtty_tx.h"
#include "olivia_tx.h"
#include "psk_tx.h"
#include "feld_hell.h"
#include "rtty.h"
#include "clock.h"
#include "gps.h"
#include "cJSON.h"
#include "field_map.h"
#include "field_maps.h"
#include "field_zone.h"
#include "keyboard.h"
#include "knobs.h"
#include "main_screen.h"
#include "meter.h"
#include "msg.h"
#include "units.h"
#include "params/params.h"
#include "qth/qth.h"
#include "radio.h"
#include "scheduler.h"
#include "station.h"
#include "styles.h"
#include "textarea_window.h"
#include "theme.h"
#include "tx_player.h"
#include "util.h"
#include "vol.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <dirent.h>
#include <unistd.h>
#include "fonts/font_select.h"

/* VISION: one size over the other themes here, not VISION_FONT_STEPS (too big for these tables) */
#define VF(n) (theme_shape.vision ? font_down(&sony_##n, VISION_FONT_STEPS - 1) : &sony_##n)

#ifndef FIELD_DIR   /* overridden by the UI harness */
#define FIELD_DIR   BOARD_DATA "/field"
#endif
#ifndef FIELD_ICONS
#define FIELD_ICONS BOARD_SHARE "/field"
#endif
#define REFS_PATH   FIELD_DIR "/refs.tsv"
#define XOTA_PATH   FIELD_DIR "/xota.tsv"   /* XOTA: your own places, never downloaded, never spotted */
#define XOTA_OWN    FIELD_DIR "/xota_perso.tsv"   /* XOTA too: the places made on the phone (Field Operations page) */
#define STATE_PATH  FIELD_DIR "/state"
#define HOTA_KEY    FIELD_DIR "/hota.conf"   /* written by the web page (Field Ops) */
#define WWFF_KEY    FIELD_DIR "/wwff.conf"
#define LOGS_DIR    FIELD_DIR "/logs"
#define HELPER      "x6100-field"
#define UPLOAD_RETRY (5 * 60 * 1000)   /* ms: the next try while QSOs wait for the network */

#define QRZ_AUTO_CONF FIELD_DIR "/qrz_auto.conf"   /* written by the web page (Field Ops): enabled=, gen= */
#define QRZ_OUTBOX   FIELD_DIR "/qrz.outbox"       /* the upload notes x6100-qrz reads (flog.h) */
#define QRZ_SYNC     "x6100-qrz sync%s 2>/dev/null"
#define QRZ_RETRY    (5 * 60 * 1000)   /* ms: the next try while QSOs wait; the helper itself waits longer after
                                        * each failed run */

#define WRL_AUTO_CONF FIELD_DIR "/wrl_auto.conf"
#define WRL_OUTBOX FIELD_DIR "/wrl.outbox"
#define WRL_INBOX FIELD_DIR "/wrl.inbox"

#define W           BOARD_DISP_W
#define HEAD_H      46
#define STATUS_H    34
/* As many as the map draws. The distance is to a place's middle: 30 left out a large WWFF area with many small ones
 * around it (Brdy, OKFF-0038, 15 km from its middle; #434, #479) */
#define MAX_NEAR    FIELD_MAP_PTS
#define MAX_QSO     200
#define GPS_MAX_AGE 600     /* s; the phone's position too */
#define PHONE_MAX_ACC 1000  /* m: coarser than that (a phone placed by its cell), the locator does as well */
#define PHONE_MAX_AGE 1800

typedef enum { SCR_HOME, SCR_PROG, SCR_BANDS, SCR_LOG, SCR_MAPS, SCR_CONTESTS } screen_t;

static void construct_cb(lv_obj_t *parent);
static void destruct_cb(void);
static void key_cb(lv_event_t *e);
static void show(screen_t s);

/* Kept on the SD card */
static struct {
    screen_t    screen;
    int         home_sel;
    char        prog;       /* 'S' SOTA, 'P' POTA, 'B' WWBOTA, 'H' HOTA, 'F' WWFF, 'T' TOTA, 'C' WCA, 'M' MOTA, 'L' LH,
                             * 'G' Tiles, 'K' LLOTA, 'X' XOTA, 'A' GMA; 'N' NOTA, every list at once (its rows open in their own) */
    bool        have_ref;
    field_ref_t ref;
    bool        active;
    time_t      start;
    char        log[160];
    char        spot[40], upload[64];   /* last spot and manual QRZ upload, without helper output */
} st = {.prog = 'S'};
static bool st_loaded;

static dialog_t dialog = {
    .run          = false,
    .construct_cb = construct_cb,
    .destruct_cb  = destruct_cb,
    .key_cb       = key_cb,
};

dialog_t *dialog_field = &dialog;

static lv_obj_t   *title, *head_icon, *head_right, *head_clock, *head_ampm, *head_dot, *head_maps, *body, *list, *status;
#define HEAD_AMPM_W 36  /* PM in VF(22) is 30 px, and a gap to the digits */
static lv_obj_t   *home_row;        /* the home screen's scrolling row of tiles; NULL on the other screens */
static lv_coord_t  home_step;       /* a tile and the gap after it */
static lv_coord_t  body_h;
static lv_timer_t *timer;
static int         sel, rows_n;
/* The units the reference screen shows: the list's title and distances, the map's, the tile hint alike. Taken from
 * Units as a screen is built; the timer follows a change made with the app open, in place (#397, #442) */
static bool        shown_mi;
static lv_obj_t   *dist_head;      /* the list's column titles, NULL without them */
static bool        dist_rows;      /* the list holds near[], a distance in each row's second column */
/* The reference screen's map (field_map.c), with tiles on the card only */
static int         map_view;      /* 0 map + list, 1 map + band, 2 the map alone */
static lv_obj_t   *map_obj;
static bool        map_on_site;   /* the status line says "You are there" */
static char        done_refs[256][16];   /* the references with an activation log (LOGS_DIR), as named there */
static int         done_n;
static bool        view_page3;    /* View was pressed: the rebuilt screen keeps the buttons of page 3 */

static void map_fill(void);
static void maps_selected(void);
static int  maps_view;
static void units_take(void);
static void prog_info_update(void);
static void refresh(void);
static bool map_here(void);
static bool        kbd_open;
static char        sm_text[SOTAMAT_LEN + 1];  /* this activation only */
static lv_obj_t   *sm_box, *sm_message, *sm_freq, *sm_status;

/* Reference screen */
static lv_obj_t *info_ref, *info_name, *info_lines, *info_dot, *info_state;
/* Activation screen */
static lv_obj_t *act_band, *act_freq, *act_mode, *act_smeter[13], *act_sval, *act_text, *act_recent, *act_qsos, *act_time,
                *act_last;

static field_ref_t near[MAX_NEAR];
static int         near_n = -2;     /* -2: not looked up yet, -1: no list */
static double      near_lat = 999, near_lon;
static char        near_prog;

static field_qso_t qsos[MAX_QSO];
static int         qsos_n;          /* in qsos[]: the newest MAX_QSO of the log */
static int         qsos_total;      /* in the log */

/* The activation's log into qsos[]: the newest MAX_QSO, and the whole count */
static void log_load(void) {
    qsos_total = st.log[0] ? field_log_read(st.log, qsos, MAX_QSO) : 0;
    qsos_n     = qsos_total < MAX_QSO ? qsos_total : MAX_QSO;
}

static atomic_bool busy;            /* an x6100-field job runs */
static bool        updating;        /* the reference list downloads */
static lv_timer_t *update_timer;    /* shows x6100-field's progress while updating */
static char        update_text[96];
static bool        end_armed;
static bool        spotted;      /* this activation is on pota.app / wwbota.org / cqhota.app: End posts a QRT spot */
static char        wwbota_id[48]; /* wwbota.org's id of this activation's spot: QSY and QRT update it */
static time_t      end_armed_at;
static bool        spot_armed;   /* Spot asks before posting: a second press within 4 s sends */
static time_t      spot_armed_at;
/* POTA, WWBOTA, HOTA and WWFF auto spot: at the start of the activation, and again after a QSY (frequency 1 kHz away
 * or another mode) once we transmitted there and stayed QSY_SETTLE_S (field/qsy.c) */
static lv_timer_t *qsy_timer;
static int32_t     spot_hz;      /* where the last spot said we are */
static char        spot_mode[16];      /* as field_qso_t.mode */
static field_qsy_t qsy;

/* The programmes */
typedef struct {
    char        prog;           /* the letter in refs.tsv, the state and the log */
    const char *name, *icon;    /* icon: <icon>_96.png on the tile, <icon>_64.png in the header */
    const char *sub;            /* the tile's two lines */
    const char *what;           /* the list's first column */
    int         needs;          /* for a valid activation: QSOs, or different calls */
    bool        calls;          /* counts different calls, not QSOs */
    bool        site;           /* spotted on its own site (with the DX clusters too), automatically at the start
                                 * and after a QSY; otherwise on the DX clusters only, with Spot */
    const char *spot;           /* the DX cluster comment's first words; NULL: the name */
} prog_t;

static const prog_t progs[] = {
    {'S', "SOTA",   "sota",   "Summits\nOn The Air",  "SUMMIT", 4,  false, false},
    {'P', "POTA",   "pota",   "Parks\nOn The Air",    "PARK",   10, false, true},
    {'B', "WWBOTA", "wwbota", "Bunkers\nOn The Air",  "BUNKER", 25, false, true},   /* 10 in S5 and Z3: prog_needs */
    {'H', "HOTA",   "hota",   "History\nOn The Air",  "SITE",   5,  true,  true},
    {'F', "WWFF",   "wwff",   "Nature\nOn The Air",   "AREA",   44, false, true},
    /* No open spot API for these three: the DX clusters, "TOTA OKR-0150 SSB" as the TOTA Cluster relays them */
    {'T', "TOTA",   "tota",   "Towers\nOn The Air",   "TOWER",  13, false, false},   /* HF; 3 on VHF */
    {'C', "WCA",    "wca",    "World Castle\nAward",  "CASTLE", 50, false, false},
    {'M', "MOTA",   "mota",   "Mills\nOn The Air",    "MILL",   4,  true,  false},   /* GMA's rules: 4 stations */
    /* The lighthouses by their ARLHS numbers (BEL 002), as GMA lists them and Belgian activators spot them ("LH
     * BEL 002"); ARLHS just before the number so Spothole reads it. GMA's award: 4 stations, within 1000 m */
    {'L', "LH",     "lh",     "Lighthouses\nOn The Air", "LIGHT", 4, true, false, "LH ARLHS"},
    /* Tiles on the Air: the 6-character locator square you are in (about 5 x 7 km), from the position, no list.
     * One QSO activates it, once per tile and UTC day. Its own spots need an account key: the DX clusters only */
    {'G', "TILES",  "tiles",  "Tiles\nOn The Air",   "TILE",   1,  false, false},
    /* Lakes and Lagoons On The Air (llota.app): 10 QSOs, within 200 m of the water. Spotting on llota.app needs the
     * activator's login there: the DX clusters, "LLOTA LLPL-0001 SSB"; llota.app's spots come in with the others
     * (x6100-pota-spots) */
    {'K', "LLOTA",  "llota",  "Lakes and\nLagoons",  "LAKE",   10, false, false},
    /* Global Mountain Activity (gma.rocks): the mountains SOTA does not have. A SOTA summit counts for GMA too, by its
     * SOTA reference, and is activated in SOTA. 4 QSOs, each with another station. Its spots go on its own site: the DX
     * clusters, "GMA DA/NI-001 SSB" */
    {'A', "GMA",    "gma",    "Mountain\nActivity",  "PEAK",   4,  true,  false},
    /* XOTA: a list of your own places (bunkers, ruins, remains, abandoned places, spots of your own), XOTA-W13ZWYH,
     * in xota.tsv beside refs.tsv, made on a PC and copied to the card: Update list leaves it alone. Nobody else
     * knows these references: never spotted, anywhere. One QSO activates one, as in Tiles */
    {'X', "XOTA",   "xota",   "Your own\nplaces",    "SPOT",   1,  false, false},
    /* NOTA: no programme of its own, every list at once (XOTA too), nearest first, to find the nearest place
     * wherever you are; a row is activated and spotted in its own programme (nota_take) */
    {'N', "NOTA",   "nota",   "All places\nnearby",  "REF",    1,  false, false},
};
#define PROG_LETTERS "SPBHFTCMLGKAXN"

/* The programme of a letter; SOTA for one that is none (a damaged file): DX cluster spots only, never a site's */
static const prog_t *prog_of(char p) {
    for (size_t i = 0; i < sizeof(progs) / sizeof(progs[0]); i++)
        if (progs[i].prog == p)
            return &progs[i];
    return &progs[0];
}

/* Colours */

static lv_color_t prog_color(char p) {
    switch (p) {
        case 'S': return TC(warn);
        case 'P': return TC(ok);
        case 'B': return TC(digi);
        case 'H': return TC(alert);
        case 'F': return TC(vfo);
        case 'T': return lv_color_mix(TC(warn), TC(err), LV_OPA_50);   /* orange */
        case 'C': return TC(text_soft);                                 /* stone */
        case 'M': return lv_color_mix(TC(ok), TC(vfo), LV_OPA_50);     /* teal */
        case 'L': return TC(err);                                       /* the red of the bands */
        case 'G': return lv_color_mix(TC(ok), TC(warn), LV_OPA_50);     /* lime */
        case 'K': return lv_color_mix(TC(vfo), TC(text), LV_OPA_60);    /* water, lighter than WWFF's blue */
        case 'A': return lv_color_mix(TC(warn), TC(text_soft), LV_OPA_50);  /* sand */
        case 'X': return lv_color_mix(TC(alert), TC(digi), LV_OPA_50);   /* mauve */
        case 'N': return TC(text);                                      /* every colour: none of its own */
        default: return TC(text);
    }
}

/* The home tiles, left to right: the log, the programmes, Bands, Maps and Competitions */
static const struct {
    screen_t    scr;            /* what a press opens */
    char        prog;           /* SCR_PROG: the programme, its name, icon and lines from progs[] */
    const char *name, *icon, *sub;
} tiles[] = {
    {SCR_LOG, 0, "LOG", "log", "Activation\nlog"},
    {SCR_PROG, 'N'},
    {SCR_PROG, 'S'}, {SCR_PROG, 'A'}, {SCR_PROG, 'P'}, {SCR_PROG, 'B'}, {SCR_PROG, 'H'}, {SCR_PROG, 'F'},
    {SCR_PROG, 'T'}, {SCR_PROG, 'C'}, {SCR_PROG, 'M'}, {SCR_PROG, 'L'}, {SCR_PROG, 'G'}, {SCR_PROG, 'K'},
    {SCR_PROG, 'X'},
    {SCR_BANDS, 0, "BANDS", "bands", "Activity\nRBN, beacon"},
    {SCR_MAPS, 0, "MAPS", "maps", "Offline maps\naround you"},
    {SCR_CONTESTS, 0, "Competitions", "contests", "Contest\ncalendar"},
};
#define HOME_TILES ((int)(sizeof(tiles) / sizeof(tiles[0])))
#define HOME_PAD   8        /* the row's left and right padding */
#define HOME_GAP   8

static const char *tile_name(int k) {
    return tiles[k].prog ? prog_of(tiles[k].prog)->name : tiles[k].name;
}

static const char *tile_icon(int k) {
    return tiles[k].prog ? prog_of(tiles[k].prog)->icon : tiles[k].icon;
}

static const char *tile_sub(int k) {
    return tiles[k].prog ? prog_of(tiles[k].prog)->sub : tiles[k].sub;
}

static lv_color_t accent(int k) {
    return tiles[k].prog                ? prog_color(tiles[k].prog)
           : tiles[k].scr == SCR_BANDS  ? TC(info)
           : tiles[k].scr == SCR_CONTESTS ? TC(warn)
           : tiles[k].scr == SCR_MAPS   ? lv_color_mix(TC(ok), TC(vfo), LV_OPA_50)   /* teal */
                                        : TC(text_head);
}

/* "home=" in the state: the tile's name. A number is from before LOG moved first: an index into the seven
 * tiles of then */
static int home_index(const char *v) {
    static const char *const old[] = {"SOTA", "POTA", "WWBOTA", "HOTA", "WWFF", "BANDS", "LOG"};

    if (isdigit((unsigned char)*v)) {
        int i = atoi(v);
        v     = i >= 0 && i < (int)(sizeof(old) / sizeof(old[0])) ? old[i] : "";
    }
    for (int k = 0; k < HOME_TILES; k++)
        if (!strcasecmp(tile_name(k), v))
            return k;
    return 0;   /* LOG */
}

static lv_color_t prog_accent(void) {
    return prog_color(st.prog);
}

/* State file: key=value lines */

static void state_save(void) {
    char  tmp[] = STATE_PATH ".tmp";
    FILE *f;

    mkdir(FIELD_DIR, 0755);
    f = fopen(tmp, "w");
    if (!f)
        return;
    fprintf(f, "screen=%d\nhome=%s\nprog=%c\nactive=%d\nstart=%lld\nlog=%s\n", st.screen, tile_name(st.home_sel),
            st.prog,
            st.active, (long long)st.start, st.log);
    fprintf(f, "spot=%s\nupload=%s\n", st.spot, st.upload);
    if (st.have_ref) {
        char pos[48] = "\t";     /* a castle with no position in the list: both empty, as in refs.tsv */
        if (!isnan(st.ref.lat) && !isnan(st.ref.lon))
            snprintf(pos, sizeof(pos), "%.5f\t%.5f", st.ref.lat, st.ref.lon);
        fprintf(f, "ref=%c\t%s\t%s\t%s\t%d\t%d\n", st.ref.type, st.ref.ref, st.ref.name, pos, st.ref.alt_m,
                st.ref.points);
    }
    fflush(f);
    fsync(fileno(f));
    if (fclose(f) == 0)
        rename(tmp, STATE_PATH);
}

static void state_load(void) {
    FILE *f = fopen(STATE_PATH, "r");
    char  line[300];

    if (!f)
        return;
    while (fgets(line, sizeof(line), f)) {
        char *v = strchr(line, '=');

        if (!v)
            continue;
        *v++ = 0;
        v[strcspn(v, "\r\n")] = 0;
        if (!strcmp(line, "screen"))
            st.screen = (screen_t)atoi(v);
        else if (!strcmp(line, "home"))
            st.home_sel = home_index(v);
        else if (!strcmp(line, "prog"))
            st.prog = *v && strchr(PROG_LETTERS, *v) ? *v : 'S';
        else if (!strcmp(line, "active"))
            st.active = atoi(v);
        else if (!strcmp(line, "start"))
            st.start = (time_t)atoll(v);
        else if (!strcmp(line, "log"))
            snprintf(st.log, sizeof(st.log), "%s", v);
        else if (!strcmp(line, "spot"))
            snprintf(st.spot, sizeof(st.spot), "%s", !strcmp(v, "Sending") ? "Unconfirmed" : v);
        else if (!strcmp(line, "upload"))
            snprintf(st.upload, sizeof(st.upload), "%s", !strcmp(v, "Sending") ? "Unconfirmed" : v);
        else if (!strcmp(line, "ref"))
            st.have_ref = field_ref_parse(v, &st.ref);
    }
    fclose(f);
    if ((unsigned)st.screen > SCR_CONTESTS)     /* an edited or damaged file */
        st.screen = SCR_HOME;
    if (st.home_sel < 0 || st.home_sel >= HOME_TILES)
        st.home_sel = 0;
}

/* A Panel submission can arrive before Field Ops has been opened after a restart. */
static void ensure_state(void) {
    if (!st_loaded) {
        state_load();
        st_loaded = true;
        if (st.active && st.log[0])
            log_load();
    }
}

/* Helpers */

static const char *my_call(void) {
    static char call[16];
    const char *c = params.callsign.x;
    size_t      n = 0;

    /* Only what a callsign has: it goes on a command line */
    for (; c && *c && n < sizeof(call) - 1; c++)
        if (isalnum((unsigned char)*c) || *c == '/')
            call[n++] = toupper((unsigned char)*c);
    call[n] = 0;
    return call;
}

static bool ref_ok(const char *r) {
    if (!r[0])
        return false;
    for (; *r; r++)
        if (!isalnum((unsigned char)*r) && *r != '/' && *r != '-')
            return false;
    return true;
}

/* A reference for a DX cluster comment, not a command line: a lighthouse's has a space (BEL 002) */
static bool ref_text_ok(const char *r) {
    if (!r[0] || r[0] == ' ')
        return false;
    for (; *r; r++)
        if (!isalnum((unsigned char)*r) && *r != '/' && *r != '-' && *r != ' ')
            return false;
    return true;
}

/* The mode of a QSO logged here: the digital app open (PSK31, Olivia, JTTY, RTTY...), else the radio's mode and
 * frequency; "" in USB-D or LSB-D with no app, away from FT8 and FT4 (field_qso_mode) */
static const char *adif_mode(void) {
    /* On QO-100 (#394) the dial is its converter's IF: none of FT8's own frequencies */
    return field_qso_mode(main_screen_digital_app(), cparam_i_get(cfg_cur_mode),
                          radio_sat(NULL) ? 0 : cparam_i_get(cfg_fg_freq));
}

/* The mode on the screen and in a spot: the log's, DATA for a data mode it does not know */
static const char *shown_mode(void) {
    const char *m = adif_mode();

    return m[0] ? m : "DATA";
}

static bool is_cw(void) {
    int m = cparam_i_get(cfg_cur_mode);
    return m == radio_mode_cw || m == radio_mode_cwr;
}

/* Manual log from the panel or an activation. Only an open app knows its offset.
 * A mode inferred from a familiar dial frequency has no known offset. On QO-100
 * (#394) where the radio transmits, for log_where. */
static int32_t log_frequency(void) {
    const char *app  = main_screen_digital_app();
    int32_t     dial = radio_tx_freq();

    if (!app || is_cw()) return radio_sat(NULL) ? dial : cparam_i_get(cfg_fg_freq);
    if (!strcmp(app, "RTTY")) return rtty_log_freq();
    if (!strcmp(app, "PSK31") || !strcmp(app, "PSK63")) return dial + psk_tx_get_center();
    if (!strcmp(app, "Olivia") || !strcmp(app, "Contestia")) return dial + olivia_tx_get_center();
    if (!strcmp(app, "JTTY")) return dial + jtty_tx_get_freq();
    if (!strcmp(app, "Feld Hell")) return dial + HELL_TONE_HZ;
    if (!strcmp(app, "FT8") || !strcmp(app, "FT4") || !strcmp(app, "FT2")) return dial + params.ft8_tx_freq.x;
    return radio_sat(NULL) ? dial : cparam_i_get(cfg_fg_freq);
}

/* The QSO's frequency, on QO-100 (#394) the uplink, the downlink and the satellite's name */
static void log_where(field_qso_t *q) {
    radio_qso_t at = radio_qso(log_frequency());

    q->tx_pwr     = log_power(radio_digi_cap() ? tx_player_power() : param_f_get(cfg_pwr));
    q->freq_hz    = at.tx_hz;
    q->freq_rx_hz = at.rx_hz;
    snprintf(q->sat, sizeof(q->sat), "%s", at.sat);
}

/* What a spot says, kHz: on QO-100 the downlink, where the others listen */
static double spot_khz(void) {
    return radio_shown_hz(cparam_i_get(cfg_fg_freq)) / 1000.0;
}

/* The best position: radio GPS, else the phone's (the Panel page's GPS button), else the QTH locator. src: "GPS",
 * "PHONE", "QTH" */
static bool position(double *lat, double *lon, const char **src, int *age) {
    int acc;

    *age = 0;
    if (gps_last_fix(lat, lon, age) && *age < GPS_MAX_AGE) {
        *src = "GPS";
        return true;
    }
    if (gps_phone_fix(lat, lon, age, &acc) && *age < GPS_MAX_AGE && acc <= PHONE_MAX_ACC) {
        *src = "PHONE";
        return true;
    }
    const char *qth = station_qth();
    if (qth && strlen(qth) >= 4) {
        qth_str_to_pos(qth, lat, lon);
        *src = "QTH";
        *age = 0;
        return true;
    }
    *src = "";
    return false;
}

/* A position older than this is shown "(old)": the phone's comes every two minutes standing still */
static int old_s(const char *src) {
    return strcmp(src, "PHONE") ? 60 : 150;
}

static void deg_text(char *buf, size_t size, double lat, double lon) {
    /* Decimal degrees: the fonts have no degree sign */
    snprintf(buf, size, "%.4f %c   %.4f %c", fabs(lat), lat >= 0 ? 'N' : 'S', fabs(lon), lon >= 0 ? 'E' : 'W');
}

static const char *prog_name_of(char p) {
    return prog_of(p)->name;
}

static const char *prog_name(void) {
    return prog_name_of(st.prog);
}

/* "sota", "pota"...: the header icon <name>_64.png */
static const char *prog_icon(void) {
    return prog_of(st.prog)->icon;
}

/* What the activation needs (progs[]): QSOs, or (HOTA, MOTA, LH, GMA) different calls; WWBOTA 10 in S5 and Z3 */
static int prog_needs(void) {
    if (st.ref.type == 'B' && (!strncmp(st.ref.ref, "B/S5-", 5) || !strncmp(st.ref.ref, "B/Z3-", 5)))
        return 10;
    return prog_of(st.ref.type)->needs;
}

/* The activation's count: QSOs, or different calls (HOTA, MOTA, LH, GMA) */
static int act_count(void) {
    int n = 0;

    if (!prog_of(st.ref.type)->calls)
        return qsos_total;
    for (int i = 0; i < qsos_n; i++) {
        int k = 0;
        while (k < i && strcasecmp(qsos[k].call, qsos[i].call))
            k++;
        n += k == i;
    }
    return n;
}

static void freq_text(char *buf, size_t size, int64_t hz) {
    snprintf(buf, size, "%d.%03d.%03d", (int)(hz / 1000000), (int)(hz / 1000 % 1000), (int)(hz % 1000));
}

/* x6100-field jobs */

static void update_done(const char *line);
static void contests_done(const char *line);
typedef void (*job_done_t)(const char *line);

typedef struct {
    job_done_t done;
    time_t     start;
    char       line[160];
} job_result_t;

typedef struct {
    job_done_t done;
    time_t     start;
    char       cmd[400];
} job_t;

static void job_result_cb(void *arg) {
    job_result_t *r = arg;
    /* A spot or QRZ result from a previous activation must not follow us into the next. */
    if (r->done == update_done || r->done == contests_done || r->start == st.start)
        r->done(r->line);
}

static void *job_thread(void *arg) {
    job_t       *j = arg;
    job_result_t r = {.done = j->done, .start = j->start, .line = "error no answer"};
    FILE        *p = popen(j->cmd, "r");

    if (p) {
        if (!fgets(r.line, sizeof(r.line), p))
            snprintf(r.line, sizeof(r.line), "error no answer");
        pclose(p);
    }
    r.line[strcspn(r.line, "\r\n")] = 0;
    free(j);
    atomic_store(&busy, false);
    scheduler_put(job_result_cb, &r, sizeof(r));
    return NULL;
}

static bool job_start(job_done_t done, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static bool job_start(job_done_t done, const char *fmt, ...) {
    pthread_t t;
    va_list   ap;
    job_t    *j;
    bool      idle = false;

    if (!atomic_compare_exchange_strong(&busy, &idle, true)) {
        msg_update_text_fmt("Field: wait, still busy");
        return false;
    }
    j        = calloc(1, sizeof(*j));
    j->done  = done;
    j->start = st.start;
    va_start(ap, fmt);
    vsnprintf(j->cmd, sizeof(j->cmd), fmt, ap);
    va_end(ap);
    strncat(j->cmd, " 2>/dev/null", sizeof(j->cmd) - strlen(j->cmd) - 1);
    if (pthread_create(&t, NULL, job_thread, j) != 0) {
        free(j);
        atomic_store(&busy, false);
        return false;
    }
    pthread_detach(t);
    return true;
}

/* Wavelog, eQSL and GMA read the day and activation logs. Each enabled service has its own worker
 * and retry timer so a slow server never holds up another upload or the GUI. */
typedef struct {
    const char *name, *conf, *cmd;
    unsigned    delay;
    atomic_bool busy, again, loud;
    lv_timer_t *timer;
} log_upload_t;

static log_upload_t wavelog = {.name = "Wavelog", .conf = FIELD_DIR "/wavelog.conf",
                               .cmd = "x6100-wavelog sync 2>/dev/null"};
static log_upload_t eqsl = {.name = "eQSL", .conf = FIELD_DIR "/eqsl.conf",
                            .cmd = "x6100-eqsl sync 2>/dev/null", .delay = 3};
#ifdef HOST_BUILD
#define GMA_LIVE BOARD_DATA "/run/x6100-gma.live"
#else
#define GMA_LIVE "/run/x6100-gma.live"
#endif
static log_upload_t gma = {.name = "GMA", .conf = GMA_LIVE,
                           .cmd = "x6100-gma sync 2>/dev/null", .delay = 3};

typedef struct {
    log_upload_t *upload;
    bool          loud;
    char          line[160];
} upload_result_t;

static void upload_kick(log_upload_t *upload, bool loud);

static void upload_retry_cb(lv_timer_t *t) {
    log_upload_t *upload = t->user_data;
    upload->timer = NULL;    /* one shot: LVGL deletes it after this call */
    upload_kick(upload, false);
}

/* "ok", "ok <n> <message>", "retry <n> <message>", "error <message>" or "off". What
 * was sent is always shown; a retry or an error only on the QSO that met it. */
static void upload_done_cb(void *arg) {
    upload_result_t *result = arg;
    log_upload_t    *upload = result->upload;
    const char      *line = result->line, *text = strchr(line, ' ');
    bool             sent = !strncmp(line, "ok ", 3), retry = !strncmp(line, "retry ", 6);

    if (text && (sent || retry))
        text = strchr(text + 1, ' ');   /* past the count */
    if (text && (sent || result->loud))
        msg_schedule_long_text_fmt("%s", text + 1);
    if (retry && !upload->timer) {
        upload->timer = lv_timer_create(upload_retry_cb, UPLOAD_RETRY, upload);
        lv_timer_set_repeat_count(upload->timer, 1);
    }
}

static void *upload_thread(void *arg) {
    log_upload_t *upload = arg;
    upload_result_t result = {.upload = upload};

    do {    /* a QSO logged while the helper runs: once more, it reads the logs again */
        if (upload->delay)
            sleep(upload->delay);
        atomic_store(&upload->again, false);
        result.loud = atomic_exchange(&upload->loud, false);
        FILE *p = popen(upload->cmd, "r");
        if (!p || !fgets(result.line, sizeof(result.line), p))
            snprintf(result.line, sizeof(result.line), "error %s: no answer", upload->name);
        if (p)
            pclose(p);
        result.line[strcspn(result.line, "\r\n")] = 0;
        scheduler_put(upload_done_cb, &result, sizeof(result));
    } while (atomic_load(&upload->again));
    atomic_store(&upload->busy, false);
    if (atomic_load(&upload->again))     /* asked for between the last run and now */
        upload_kick(upload, false);
    return NULL;
}

/* Any thread: loud for a QSO just logged, quiet for the retries */
static void upload_kick(log_upload_t *upload, bool loud) {
    pthread_t t;
    bool      idle = false;
    char      line[256];
    bool      on = false;
    FILE     *f = fopen(upload->conf, "r");

    if (!f)
        return;
    while (!on && fgets(line, sizeof(line), f))
        on = !strncmp(line, "enabled=1", 9);
    fclose(f);
    if (!on)   /* off: no Python after every QSO */
        return;
    if (loud)
        atomic_store(&upload->loud, true);
    atomic_store(&upload->again, true);
    if (!atomic_compare_exchange_strong(&upload->busy, &idle, true))
        return;
    if (pthread_create(&t, NULL, upload_thread, upload) != 0) {
        atomic_store(&upload->busy, false);
        return;
    }
    pthread_detach(t);
}

static void upload_logs(bool loud) {
    upload_kick(&wavelog, loud);
    upload_kick(&eqsl, loud);
    upload_kick(&gma, loud);
}

static void uploads_start_cb(lv_timer_t *t) {
    upload_logs(false);    /* what waited at the last switch off */
}

/* Save atomically replaces the live switch in /run. Resume a paused queue even if
 * the operator logs no more contacts. The normal worker owns subsequent retries. */
static void gma_switch_cb(lv_timer_t *t) {
    static ino_t seen;
    struct stat  sb;

    if (stat(GMA_LIVE, &sb) != 0) {
        seen = 0;
    } else if (seen != sb.st_ino) {
        seen = sb.st_ino;
        upload_kick(&gma, false);
    }
}

void dialog_field_uploads_start(void) {
    unlink(GMA_LIVE);   /* a GUI restart also ends live logging */
    lv_timer_create(gma_switch_cb, 5000, NULL);
    lv_timer_set_repeat_count(lv_timer_create(uploads_start_cb, 60000, NULL), 1);
}

/* QRZ Logbook automatic upload (#64): x6100-qrz sends the QSOs logged here to the QRZ.com logbook of their station
 * callsign, once the web page (Field Ops) switched it on. Each QSO gets its upload note as it is logged (qso_file_add),
 * so only QSOs logged on the radio while it is on ever go: not the logs from before, not an imported log. Runs as
 * Wavelog's upload does, in a thread of its own: after each QSO, a minute after the start and every 5 minutes
 * while some wait */

static atomic_bool qz_busy, qz_again, qz_loud, qz_now;
static lv_timer_t *qz_timer;

static void qrz_kick(bool loud);

static void qrz_retry_cb(lv_timer_t *t) {
    qz_timer = NULL;    /* one shot: LVGL deletes it after this call */
    qrz_kick(false);
}

/* x6100-qrz's line, as x6100-wavelog's: what was sent is always shown; a retry or an error only on the QSO that
 * met it, not at every try. "alert <n> <message>" is always shown too: a QSO was sent and QRZ's answer never
 * came, so it is set aside for the operator and not sent again, which is said once; n QSOs still wait */
static void qrz_done_cb(void *arg) {
    const char *line  = arg, *text = strchr(line, ' ');
    bool        sent  = !strncmp(line, "ok ", 3), retry = !strncmp(line, "retry ", 6);
    bool        alert = !strncmp(line, "alert ", 6);
    bool        loud  = atomic_exchange(&qz_loud, false);

    if (alert && atoi(line + 6) > 0)
        retry = true;
    if (text && (sent || retry || alert))
        text = strchr(text + 1, ' ');   /* past the count */
    if (text && (sent || alert || loud))
        msg_schedule_long_text_fmt("%s", text + 1);
    if (retry && !qz_timer) {
        qz_timer = lv_timer_create(qrz_retry_cb, QRZ_RETRY, NULL);
        lv_timer_set_repeat_count(qz_timer, 1);
    }
}

static void *qrz_thread(void *arg) {
    char  line[240], cmd[64];
    FILE *p;

    do {    /* a QSO logged while the helper runs: once more, it reads the notes again */
        atomic_store(&qz_again, false);
        /* a QSO just logged is tried at once; the timer's run leaves the helper its wait after a failed one */
        snprintf(cmd, sizeof(cmd), QRZ_SYNC, atomic_exchange(&qz_now, false) ? "" : " retry");
        snprintf(line, sizeof(line), "error QRZ: no answer");
        if ((p = popen(cmd, "r"))) {
            if (!fgets(line, sizeof(line), p))
                snprintf(line, sizeof(line), "error QRZ: no answer");
            pclose(p);
        }
    } while (atomic_load(&qz_again));
    line[strcspn(line, "\r\n")] = 0;
    atomic_store(&qz_busy, false);
    scheduler_put(qrz_done_cb, line, sizeof(line));
    if (atomic_load(&qz_again))     /* asked for between the last run and now */
        qrz_kick(false);
    return NULL;
}

/* Any thread: loud for a QSO just logged, quiet for the retries */
static void qrz_kick(bool loud) {
    pthread_t t;
    bool      idle = false;

    if (!field_upload_gen(QRZ_AUTO_CONF, NULL, 0))   /* off: no Python after every QSO */
        return;
    if (loud) {
        atomic_store(&qz_loud, true);
        atomic_store(&qz_now, true);
    }
    atomic_store(&qz_again, true);
    if (!atomic_compare_exchange_strong(&qz_busy, &idle, true))
        return;
    if (pthread_create(&t, NULL, qrz_thread, NULL) != 0) {
        atomic_store(&qz_busy, false);
        return;
    }
    pthread_detach(t);
}

static void qrz_start_cb(lv_timer_t *t) {
    qrz_kick(false);    /* what waited at the last switch off */
}

void dialog_field_qrz_start(void) {
    lv_timer_set_repeat_count(lv_timer_create(qrz_start_cb, 75000, NULL), 1);
}

/* A new QSO wakes the WRL helper in its own thread. The minute timer also drains work after a
 * reboot or a QSO logged as the previous worker finishes. x6100-wrl enforces the persisted due
 * time on every invocation, including a wake for a new QSO. Status is on the Field Ops page. */
static atomic_bool wrl_busy;

static void *wrl_thread(void *arg) {
    (void)arg;
    if (system("x6100-wrl sync >/dev/null 2>&1") == -1)
        fprintf(stderr, "Could not start WRL upload helper\n");
    atomic_store(&wrl_busy, false);
    return NULL;
}

static void wrl_kick(void) {
    pthread_t t;
    bool idle = false;
    if (!atomic_compare_exchange_strong(&wrl_busy, &idle, true))
        return;
    if (pthread_create(&t, NULL, wrl_thread, NULL) == 0)
        pthread_detach(t);
    else
        atomic_store(&wrl_busy, false);
}

static void wrl_timer_cb(lv_timer_t *t) {
    (void)t;
    /* Also collect notes left by an interrupted/disabled generation for the operator. */
    if (field_upload_gen(WRL_AUTO_CONF, NULL, 0) || access(WRL_OUTBOX, F_OK) == 0 || access(WRL_INBOX, F_OK) == 0)
        wrl_kick();
}

void dialog_field_wrl_start(void) {
    lv_timer_create(wrl_timer_cb, 60000, NULL);
}

/* Only the radio's day and activation log carry intent. Each switch has its own generation. */
static bool qso_file_add(const char *path, const field_qso_t *q, const field_station_t *sta) {
    char qrz_gen[40], wrl_gen[40];
    const char *qrz_outbox = field_upload_gen(QRZ_AUTO_CONF, qrz_gen, sizeof(qrz_gen)) ? QRZ_OUTBOX : NULL;

    if (field_upload_gen(WRL_AUTO_CONF, wrl_gen, sizeof(wrl_gen))) {
        bool receipted;
        bool saved = field_log_add_wrl(path, q, sta, qrz_outbox, qrz_gen, WRL_OUTBOX, wrl_gen, &receipted);
        if (saved && !receipted)
            msg_schedule_long_text_fmt("QSO saved. WRL upload note could not be confirmed on the card. Check Field Ops.");
        if (saved)
            wrl_kick();
        return saved;
    }
    return field_log_add_upload(path, q, sta, qrz_outbox, qrz_gen);
}

/* The nearest references, looked up in a thread (the list has ~260000 lines) */

typedef struct {
    char        prog;
    double      lat, lon;
    int         n;
    field_ref_t refs[MAX_NEAR];
} near_result_t;

static void near_result_cb(void *arg) {
    near_result_t *r = arg;

    near_n    = r->n;
    near_prog = r->prog;
    near_lat  = r->lat;
    near_lon  = r->lon;
    memcpy(near, r->refs, sizeof(near));
    /* The nearest one is the reference while none is chosen. Tiles: the tile we are in follows a move while it is
     * the automatic one, "here (...)" (the name is in the state file, so a tile chosen around it or typed in stays
     * chosen after a restart too); a GPS or phone tile is not given up for the locator's when the fix gets old */
    bool follow = r->prog == 'G' && near_n > 0 && st.have_ref && st.ref.type == 'G' && !strncmp(st.ref.name, "here (", 6)
                  && (!strcmp(st.ref.name, "here (locator)") || strcmp(near[0].name, "here (locator)"));
    if (!st.active && near_n > 0 && r->prog != 'N' && (!st.have_ref || st.ref.type != r->prog || follow)) {
        st.ref      = near[0];
        st.have_ref = true;
    }
    state_save();
    if (dialog.run && st.screen == SCR_PROG && !st.active) {
        sel = 0;
        show(SCR_PROG);
    }
}

static void *near_thread(void *arg) {
    near_result_t *r = arg;

    if (r->prog == 'N') {
        /* NOTA: every programme of refs.tsv and XOTA's own file, merged by distance */
        field_ref_t x[MAX_NEAR];
        int         a = field_refs_near(REFS_PATH, '*', r->lat, r->lon, r->refs, MAX_NEAR);
        int         b = field_refs_near(XOTA_PATH, 'X', r->lat, r->lon, x, MAX_NEAR);

        r->n = field_refs_merge(r->refs, a, x, b, MAX_NEAR);
        b    = field_refs_near(XOTA_OWN, 'X', r->lat, r->lon, x, MAX_NEAR);
        r->n = field_refs_merge(r->refs, r->n, x, b, MAX_NEAR);
    } else if (r->prog == 'X') {
        /* The list made on a PC and the places made on the phone, as one */
        field_ref_t x[MAX_NEAR];
        int         a = field_refs_near(XOTA_PATH, 'X', r->lat, r->lon, r->refs, MAX_NEAR);
        int         b = field_refs_near(XOTA_OWN, 'X', r->lat, r->lon, x, MAX_NEAR);

        r->n = field_refs_merge(r->refs, a, x, b, MAX_NEAR);
    } else {
        r->n = field_refs_near(REFS_PATH, r->prog, r->lat, r->lon, r->refs, MAX_NEAR);
    }
    scheduler_put(near_result_cb, r, sizeof(*r));
    free(r);
    return NULL;
}

/* Tiles: the tile at the position and the eight around it, nearest first; km: how far to its nearest edge. None
 * when the position is a locator of 4 characters, which tells no tile */
static int tiles_near(double lat, double lon, const char *src, field_ref_t *out, int max) {
    static const char *const dirs[3][3] = {{"south-west", "south", "south-east"},
                                           {"west", NULL, "east"},
                                           {"north-west", "north", "north-east"}};
    const double h = 2.5 / 60, w = 5.0 / 60;    /* a tile: 2.5' of latitude by 5' of longitude */
    const char  *qth = station_qth();
    char         g[9];
    double       clat, clon;
    int          n = 0;

    if (!strcmp(src, "QTH") && (!qth || strlen(qth) < 6))
        return 0;
    qth_pos_to_str(lat, lon, g);
    g[6] = 0;
    qth_str_to_pos(g, &clat, &clon);            /* its centre */
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1 && n < max; dx++) {
            double tlat = clat + dy * h, tlon = clon + dx * w;
            if (tlat <= -90 || tlat >= 90)
                continue;
            tlon = tlon >= 180 ? tlon - 360 : tlon < -180 ? tlon + 360 : tlon;
            field_ref_t *r = &out[n++];
            *r      = (field_ref_t){.type = 'G', .lat = tlat, .lon = tlon};
            qth_pos_to_str(tlat, tlon, g);
            g[6] = 0;
            field_ref_tile(g, r->ref, sizeof(r->ref));
            if (dx || dy) {
                double nlat = fmin(fmax(lat, tlat - h / 2), tlat + h / 2), nlon = fmin(fmax(lon, tlon - w / 2), tlon + w / 2);
                r->km = (float)qth_pos_dist(lat, lon, nlat, nlon);
                snprintf(r->name, sizeof(r->name), "%s", dirs[dy + 1][dx + 1]);
            } else {
                snprintf(r->name, sizeof(r->name), "here (%s)", !strcmp(src, "QTH") ? "locator" : src);
            }
        }
    for (int i = 1; i < n; i++)                 /* by distance; here first, at 0 */
        for (int k = i; k > 0 && out[k].km < out[k - 1].km; k--) {
            field_ref_t t = out[k];
            out[k]        = out[k - 1];
            out[k - 1]    = t;
        }
    return n;
}

static void near_lookup(bool force) {
    double      lat, lon;
    const char *src;
    int         age;
    pthread_t   t;

    if (!position(&lat, &lon, &src, &age))
        return;
    if (st.prog == 'G') {
        /* No list to read: at once, through the scheduler as the thread's answer (show() must not run in a build) */
        if (!force && near_prog == 'G' && near_n != -2 && fabs(lat - near_lat) < 0.003 && fabs(lon - near_lon) < 0.004)
            return;
        near_result_t r = {.prog = 'G', .lat = lat, .lon = lon};
        r.n       = tiles_near(lat, lon, src, r.refs, MAX_NEAR);
        near_prog = 'G';
        near_lat  = lat;
        near_lon  = lon;
        scheduler_put(near_result_cb, &r, sizeof(r));
        return;
    }
    /* Again when the list was replaced (the radio's update), the program changed or we moved 300 m */
    static time_t refs_mtime;
    static ino_t  refs_ino;
    struct stat   sb;
    if (stat(REFS_PATH, &sb) == 0 && (sb.st_mtime != refs_mtime || sb.st_ino != refs_ino)) {
        refs_mtime = sb.st_mtime;
        refs_ino   = sb.st_ino;
        force      = true;
    }
    static time_t xota_mtime;       /* xota.tsv too: copied in by hand, Update list never writes it */
    static ino_t  xota_ino;
    if (stat(XOTA_PATH, &sb) == 0 && (sb.st_mtime != xota_mtime || sb.st_ino != xota_ino)) {
        xota_mtime = sb.st_mtime;
        xota_ino   = sb.st_ino;
        force      = true;
    }
    static time_t own_mtime;        /* and our own places, written by the web page at each change (a new file) */
    static ino_t  own_ino;
    if (stat(XOTA_OWN, &sb) == 0 && (sb.st_mtime != own_mtime || sb.st_ino != own_ino)) {
        own_mtime = sb.st_mtime;
        own_ino   = sb.st_ino;
        force     = true;
    }
    if (!force && near_prog == st.prog && near_n != -2 && fabs(lat - near_lat) < 0.003 && fabs(lon - near_lon) < 0.004)
        return;
    near_result_t *r = calloc(1, sizeof(*r));
    r->prog = st.prog;
    r->lat  = lat;
    r->lon  = lon;
    near_prog = st.prog;
    near_lat  = lat;
    near_lon  = lon;
    if (pthread_create(&t, NULL, near_thread, r) == 0)
        pthread_detach(t);
    else
        free(r);
}

/* NOTA: the row MFK is on becomes the reference, in its own programme (its rules, spots and log); false with no row */
static bool nota_take(void) {
    if (st.prog != 'N' || near_prog != 'N' || sel < 0 || sel >= near_n)
        return false;
    st.ref      = near[sel];
    st.have_ref = true;
    st.prog     = near[sel].type;
    state_save();
    return true;
}

/* Widgets */

/* True for text with our colour markup, "#rrggbb ...#": only such labels get recolouring, so a
 * '#' in a reference's name (Bunker #12) shows instead of starting a colour command */
static bool has_markup(const char *text) {
    for (const char *p = strchr(text, '#'); p; p = strchr(p + 1, '#')) {
        int i = 1;
        while (i <= 6 && isxdigit((unsigned char)p[i])) i++;
        if (i == 7 && p[7] == ' ') return true;
    }
    return false;
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, lv_coord_t x, lv_coord_t y,
                       lv_coord_t w) {
    lv_obj_t *l = lv_label_create(parent);

    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_recolor(l, true);
    lv_obj_set_pos(l, x, y);
    if (w > 0) {
        lv_obj_set_width(l, w);
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    }
    lv_label_set_text(l, "");
    return l;
}

static lv_obj_t *panel(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
    lv_obj_t *p = lv_obj_create(parent);

    lv_obj_remove_style_all(p);
    lv_obj_set_pos(p, x, y);
    lv_obj_set_size(p, w, h);
    lv_obj_set_style_bg_color(p, TC(panel), 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(p, TC(panel_border), 0);
    lv_obj_set_style_border_width(p, 1, 0);
    lv_obj_set_style_radius(p, 8, 0);
    lv_obj_clear_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    return p;
}

static lv_obj_t *icon(lv_obj_t *parent, const char *name, int size, lv_coord_t x, lv_coord_t y) {
    char                path[sizeof(FIELD_ICONS) + 32];
    const lv_img_dsc_t *d;

    snprintf(path, sizeof(path), FIELD_ICONS "/%s_%d.png", name, size);
    d = theme_png(path);
    if (!d)
        return NULL;
    lv_obj_t *img = lv_img_create(parent);
    lv_img_set_src(img, d);
    lv_obj_set_pos(img, x, y);
    if (theme_shape.codec) {    /* the colour artwork in the theme's phosphor green */
        lv_obj_set_style_img_recolor(img, TC(accent), 0);
        lv_obj_set_style_img_recolor_opa(img, LV_OPA_80, 0);
    }
    return img;
}

static lv_obj_t *dot(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t d, lv_color_t c) {
    lv_obj_t *o = lv_obj_create(parent);

    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, d, d);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, c, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    return o;
}

/* A list of rows, one selected; the columns of a row are separated by tabs */
static const lv_coord_t *cols;
static int               cols_n;

static void row_click_cb(lv_event_t *e);

/* One of our own places, made on the phone: XOTA-P and its number (the web page's, and construire_xota's own corners) */
#define OWN_COLOR 0xff9100    /* drawn amber, in the list and on the map (field_map.c), as on the page */
static bool ref_own(const field_ref_t *r) {
    return r->type == 'X' && !strncmp(r->ref, "XOTA-P", 6);
}

static void list_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                        const lv_coord_t *widths, int n) {
    list = panel(parent, x, y, w, h);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list, 4, 0);
    lv_obj_set_style_pad_row(list, 2, 0);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    cols   = widths;
    cols_n = n;
    rows_n = 0;
    dist_head = NULL;
    dist_rows = false;
}

static lv_obj_t *row_create(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y) {
    lv_obj_t *row = lv_obj_create(parent);
    char      buf[200];
    char     *cell = buf;

    lv_obj_remove_style_all(row);
    if (parent != list)
        lv_obj_set_pos(row, x, y);
    lv_obj_set_size(row, parent == list ? lv_pct(100) : W - 24, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_ver(row, 4, 0);
    lv_obj_set_style_pad_hor(row, 8, 0);
    lv_obj_set_style_radius(row, 4, 0);
    lv_obj_set_style_text_font(row, VF(22), 0);
    lv_obj_set_style_text_color(row, TC(text), 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    snprintf(buf, sizeof(buf), "%s", text);
    for (int c = 0; c < cols_n && cell; c++) {
        char     *next = strchr(cell, '\t');
        lv_obj_t *l    = lv_label_create(row);

        if (next)
            *next++ = 0;
        lv_label_set_recolor(l, st.screen != SCR_CONTESTS && has_markup(cell));
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_width(l, cols[c]);
        lv_label_set_text(l, cell);
        cell = next;
    }
    return row;
}

/* The column titles above the list */
static lv_obj_t *list_head(const char *text, lv_coord_t x, lv_coord_t y) {
    lv_obj_t *head = row_create(body, text, x, y);

    lv_obj_set_style_text_font(head, VF(18), 0);
    lv_obj_set_style_text_color(head, TC(text_dim), 0);
    return head;
}

static lv_obj_t *list_add(const char *text) {
    lv_obj_t *row = row_create(list, text, 0, 0);

    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(row, row_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)rows_n);
    rows_n++;
    return row;
}

/* The selected row: black on the program's colour, as a highlighted line on an LCD */
static void list_select(int k) {
    if (!list || rows_n == 0)
        return;
    sel = k < 0 ? 0 : k >= rows_n ? rows_n - 1 : k;
    for (int i = 0; i < rows_n; i++) {
        lv_obj_t *row = lv_obj_get_child(list, i);
        bool      on  = i == sel;

        lv_obj_set_style_bg_color(row, st.screen == SCR_PROG ? prog_accent()
                                       : st.screen == SCR_MAPS ? lv_color_mix(TC(ok), TC(vfo), LV_OPA_50)
                                                               : TC(warn), 0);
        lv_obj_set_style_bg_opa(row, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        bool      own = st.screen == SCR_PROG && near_prog == st.prog && i < near_n && ref_own(&near[i]);

        lv_obj_set_style_text_color(row, on ? lv_color_black() : own ? lv_color_hex(OWN_COLOR) : TC(text), 0);
    }
    lv_obj_scroll_to_view(lv_obj_get_child(list, sel), LV_ANIM_OFF);
    if (st.screen == SCR_MAPS)
        maps_selected();
    if (map_obj) {
        map_fill();
        prog_info_update();
    }
    {
        static char said[300];
        char        text[300];
        size_t      n   = 0;
        lv_obj_t   *row = lv_obj_get_child(list, sel);

        text[0] = 0;
        for (uint32_t c = 0; row && c < lv_obj_get_child_cnt(row) && n + 4 < sizeof(text); c++) {
            const char *t = lv_label_get_text(lv_obj_get_child(row, c));

            if (t && t[0]) n += snprintf(text + n, sizeof(text) - n, "%s%s", n ? ", " : "", t);
        }
        if (n + 20 < sizeof(text)) snprintf(text + n, sizeof(text) - n, ", %i of %i", sel + 1, rows_n);
        if (strcmp(text, said) && voice_auto_active()) {
            snprintf(said, sizeof(said), "%s", text);
            voice_say_clean(text, true);
        }
    }
}

/* Buttons */

static void page_cb(button_data_t *b);
static void page_back_cb(button_data_t *b);
static void open_cb(button_data_t *b);
static void boot_cb(button_data_t *b);
static void respot_cb(button_data_t *b);
static const char *respot_label(void);
static void exit_cb(button_data_t *b);
static void back_cb(button_data_t *b);
static void activate_cb(button_data_t *b);
static void spot_cb(button_data_t *b);
static void log_cb(button_data_t *b);
static void ref_cb(button_data_t *b);
static void update_cb(button_data_t *b);
static void beacon_cb(button_data_t *b);
static void tune_cb(button_data_t *b);
static void qrz_cb(button_data_t *b);
static void qrz_prof_cb(button_data_t *b);
static const char *qrz_prof_label(void);
static void cq_cb(button_data_t *b);
static void bands_cb(button_data_t *b);
static void logbook_cb(button_data_t *b);
static void rec_cq_cb(button_data_t *b);
static const char *rec_cq_label(void);
static void cq_level_cb(button_data_t *b);
static const char *cq_level_label(void);
static const char *boot_label(void);
static const char *activate_label(void);

static button_data_t b_home   = {.type = BTN_TEXT, .label = "FIELD OPS"};
static button_data_t b_reccq  = {.type = BTN_TEXT_FN, .label_fn = rec_cq_label, .press = rec_cq_cb};
static button_data_t b_open   = {.type = BTN_TEXT, .label = "Select", .press = open_cb};
static button_data_t b_boot   = {.type = BTN_TEXT_FN, .label_fn = boot_label, .press = boot_cb};
static button_data_t b_respot = {.type = BTN_TEXT_FN, .label_fn = respot_label, .press = respot_cb};
static button_data_t b_exit   = {.type = BTN_TEXT, .label = "Radio", .press = exit_cb};
static button_data_t b_back   = {.type = BTN_TEXT, .label = "Back", .press = back_cb};
static const char   *ref1_label(void);
static const char   *ref2_label(void);
static button_data_t b_ref1   = {.type = BTN_TEXT_FN, .label_fn = ref1_label, .press = page_cb, .hold = page_back_cb};
static button_data_t b_ref2   = {.type = BTN_TEXT_FN, .label_fn = ref2_label, .press = page_cb, .hold = page_back_cb};
static button_data_t b_ref3   = {.type = BTN_TEXT, .label = "(3:3)", .press = page_cb, .hold = page_back_cb};
static button_data_t b_act1   = {.type = BTN_TEXT, .label = "(1:2)", .press = page_cb, .hold = page_back_cb};
static button_data_t b_act2   = {.type = BTN_TEXT, .label = "(2:2)", .press = page_cb, .hold = page_back_cb};
static void sm_text_cb(button_data_t *b);
static void sm_band_cb(button_data_t *b);
static void sm_prev_cb(button_data_t *b);
static void sm_send_cb(button_data_t *b);
static void sm_page(bool open);
static button_data_t b_act3   = {.type = BTN_TEXT, .label = "(3:3)", .press = page_cb, .hold = page_back_cb};
static button_data_t b_smtext = {.type = BTN_TEXT, .label = "SOTAmat\nText", .press = sm_text_cb};
static button_data_t b_smband = {.type = BTN_TEXT, .label = "FT8\nBand", .press = sm_band_cb, .hold = sm_prev_cb};
static button_data_t b_smsend = {.type = BTN_TEXT, .label = "Send 3x", .press = sm_send_cb};
static button_data_t b_act    = {.type = BTN_TEXT_FN, .label_fn = activate_label, .press = activate_cb};
static const char *spot_label(void);
static button_data_t b_spot   = {.type = BTN_TEXT_FN, .label_fn = spot_label, .press = spot_cb};
static button_data_t b_log    = {.type = BTN_TEXT, .label = "Log\nQSO", .press = log_cb};
static button_data_t b_ref    = {.type = BTN_TEXT, .label = "Ref...", .press = ref_cb};
static button_data_t b_update = {.type = BTN_TEXT, .label = "Update\nlist", .press = update_cb};
static button_data_t b_cq     = {.type = BTN_TEXT, .label = "CQ", .press = cq_cb, .hold = cq_level_cb};
static button_data_t b_cqlvl  = {.type = BTN_TEXT_FN, .label_fn = cq_level_label, .press = cq_level_cb};
static button_data_t b_band   = {.type = BTN_TEXT, .label = "Bands", .press = bands_cb};
static button_data_t b_book __attribute__((unused)) = {.type = BTN_TEXT, .label = "Log\nbook", .press = logbook_cb};
static button_data_t b_bands  = {.type = BTN_TEXT, .label = "BANDS"};
static void view_cb(button_data_t *b);
static void zoom_cb(button_data_t *b);
static const char *view_label(void);
static button_data_t b_view   = {.type = BTN_TEXT_FN, .label_fn = view_label, .press = view_cb};
static button_data_t b_zout   = {.type = BTN_TEXT, .label = "Zoom\n-", .press = zoom_cb};
static button_data_t b_zin    = {.type = BTN_TEXT, .label = "Zoom\n+", .press = zoom_cb};
static button_data_t b_beacon = {.type = BTN_TEXT, .label = "Test\nbeacon", .press = beacon_cb};
static button_data_t b_tune   = {.type = BTN_TEXT, .label = "Use\nband", .press = tune_cb};
static button_data_t b_logpg  = {.type = BTN_TEXT, .label = "LOGBOOK"};
static button_data_t b_qrz    = {.type = BTN_TEXT, .label = "Upload\nQRZ", .press = qrz_cb};
static button_data_t b_qrzprof = {.type = BTN_TEXT_FN, .label_fn = qrz_prof_label, .press = qrz_prof_cb};

static buttons_page_t page_home  = {.items = {&b_home, &b_open, &b_boot, &b_respot, &b_exit}};
static buttons_page_t page_ref1  = {.items = {&b_ref1, &b_act, &b_spot, &b_ref, &b_back}};
static buttons_page_t page_ref2  = {.items = {&b_ref2, &b_update, &b_reccq, &b_cqlvl, &b_back}};
static buttons_page_t page_ref3  = {.items = {&b_ref3, &b_view, &b_zout, &b_zin, &b_back}};
static buttons_page_t page_act1  = {.items = {&b_act1, &b_cq, &b_log, &b_spot, &b_back}};
static buttons_page_t page_act2  = {.items = {&b_act2, &b_act, &b_band, &b_reccq, &b_back}};   /* b_book: LOG hidden */
static buttons_page_t page_act3  = {.items = {&b_act3, &b_smtext, &b_smband, &b_smsend, &b_back}};
static buttons_page_t page_bands = {.items = {&b_bands, &b_beacon, &b_tune, NULL, &b_back}};
static buttons_page_t page_log   = {.items = {&b_logpg, &b_log, &b_qrz, &b_qrzprof, &b_back}};

static const char *boot_label(void) {
    return param_i_get(cfg_field_boot) ? "Start here\nOn" : "Start here\nOff";
}

static const char *rec_cq_label(void) {
    return dialog_msg_voice_get_state() == MSG_VOICE_RECORD ? "Stop\nrec" : "Rec\nCQ";
}

/* The voice CQ's level: CQ held or CQ level, then MFK or VOL; a press ends it */
static bool cq_level_adj;

static const char *cq_level_label(void) {
    static char s[24];
    snprintf(s, sizeof(s), "CQ level\n%+d dB", (int)param_i_get(cfg_voice_msg_gain));
    return s;
}

static void cq_level_show(void) {
    msg_update_text_fmt("CQ level %+d dB: MFK or VOL to change, press to finish", (int)param_i_get(cfg_voice_msg_gain));
    buttons_refresh(&b_cqlvl);
}

static void cq_level_cb(button_data_t *b) {
    cq_level_adj = !cq_level_adj;
    if (cq_level_adj)
        cq_level_show();
    else
        msg_update_text_fmt("CQ level %+d dB", (int)param_i_get(cfg_voice_msg_gain));
}

static void cq_level_change(int d) {
    int v = param_i_get(cfg_voice_msg_gain) + d;
    param_i_set(cfg_voice_msg_gain, v < -20 ? -20 : v > 10 ? 10 : v);
    cq_level_show();
}

static const char *activate_label(void) {
    return !st.active ? "Start" : end_armed ? "End?" : "End";
}

static const char *spot_label(void) {
    return spot_armed ? "Spot?" : "Spot";
}

/* The reference screen has a third page, the map's, when there is a map */
static const char *ref1_label(void) {
    return map_here() ? "(1:3)" : "(1:2)";
}

static const char *ref2_label(void) {
    return map_here() ? "(2:3)" : "(2:2)";
}

static bool has_sotamat(void) {
    return st.prog == 'S' || st.prog == 'P';
}

static void change_page(buttons_page_t *page) {
    if (kbd_open) return;
    if (sm_box || page == &page_act3) sm_page(page == &page_act3);
    buttons_unload_page();
    buttons_load_page(page);
}

static void page_cb(button_data_t *b) {
    buttons_page_t *next = b == &b_ref1   ? &page_ref2
                           : b == &b_ref2 ? (map_here() ? &page_ref3 : &page_ref1)
                           : b == &b_ref3 ? &page_ref1
                           : b == &b_act1 ? &page_act2
                           : b == &b_act2 ? (has_sotamat() ? &page_act3 : &page_act1)
                                          : &page_act1;

    change_page(next);
}

/* Held: the page before (#317) */
static void page_back_cb(button_data_t *b) {
    buttons_page_t *prev = b == &b_ref1   ? (map_here() ? &page_ref3 : &page_ref2)
                           : b == &b_ref2 ? &page_ref1
                           : b == &b_ref3 ? &page_ref2
                           : b == &b_act1 ? (has_sotamat() ? &page_act3 : &page_act2)
                           : b == &b_act3 ? &page_act2
                                          : &page_act1;

    change_page(prev);
}

static void view_cb(button_data_t *b) {
    map_view = (map_view + 1) % 3;
    view_page3 = true;
    refresh();
}

static const char *view_label(void) {
    static const char *names[] = {"View:\nmap+list", "View:\nmap+info", "View:\nmap only"};
    return names[map_view];
}

static void zoom_cb(button_data_t *b) {
    field_map_zoom(b == &b_zin ? 1 : -1);
}

static void boot_cb(button_data_t *b) {
    param_i_set(cfg_field_boot, !param_i_get(cfg_field_boot));
    buttons_refresh(&b_boot);
}

/* POTA, WWBOTA, HOTA, WWFF: spot again after a QSY once we transmitted there */
static const char *respot_label(void) {
    return param_i_get(cfg_field_respot) ? "Re-spot\nOn" : "Re-spot\nOff";
}

static void respot_cb(button_data_t *b) {
    param_i_set(cfg_field_respot, !param_i_get(cfg_field_respot));
    buttons_refresh(&b_respot);
}

static void exit_cb(button_data_t *b) {
    main_screen_close_app();
}

static void back_cb(button_data_t *b) {
    if (sm_box && kbd_open) return;
    show(SCR_HOME);
}

static void bands_cb(button_data_t *b) {
    show(SCR_BANDS);
}

static void logbook_cb(button_data_t *b) {
    show(SCR_LOG);
}

/* Header */

static void head_set(const char *icon_name, const char *text) {
    if (head_icon) {
        lv_obj_del(head_icon);
        head_icon = NULL;
    }
    if (icon_name)
        head_icon = icon(lv_obj_get_parent(title), icon_name, 64, 84, -9);
    if (head_icon) {
        lv_img_set_zoom(head_icon, 128);   /* 32 px */
        lv_obj_set_pos(title, 154, 10);
    } else {
        lv_obj_set_pos(title, 104, 10);
    }
    lv_label_set_text(title, text);
}

/* Home */

static void home_open(int k) {
    st.home_sel = k;
    if (tiles[k].prog) {
        st.prog = tiles[k].prog;
        /* The activation keeps its program */
        if (st.active && st.have_ref)
            st.prog = st.ref.type;
    }
    if (tiles[k].scr == SCR_MAPS)
        maps_view = 0;          /* the plan, or the download when one runs */
    show(tiles[k].scr);
}

static void open_cb(button_data_t *b) {
    home_open(sel);
}

/* The row scrolled so the tile and its neighbours are in view; it moves only when the selection comes within
 * a tile of an edge. lv_obj_scroll_to_x stops at both ends (no snap: LVGL 8.3 snaps past them) */
static void home_reveal(int k) {
    lv_coord_t x    = lv_obj_get_scroll_x(home_row);   /* the content at the view's left edge */
    lv_coord_t view = W - 2 * HOME_PAD;                /* a constant: the row may not have had its layout yet */
    lv_coord_t l    = (k - 1) * home_step;             /* the left neighbour's left edge */
    lv_coord_t r    = (k + 2) * home_step - HOME_GAP;  /* the right neighbour's right edge */

    if (l < x)
        x = l;
    else if (r > x + view)
        x = r - view;
    else
        return;
    lv_obj_scroll_to_x(home_row, x, LV_ANIM_OFF);
}

static void home_select(int k) {
    if (!home_row)
        return;
    sel = (k + HOME_TILES) % HOME_TILES;
    for (int i = 0; i < HOME_TILES; i++) {
        lv_obj_t *t  = lv_obj_get_child(home_row, i);
        bool      on = i == sel;

        lv_obj_set_style_border_width(t, on ? 4 : 2, 0);
        lv_obj_set_style_border_opa(t, on ? LV_OPA_COVER : LV_OPA_60, 0);
        lv_obj_set_style_bg_color(t, lv_color_mix(accent(i), TC(panel), on ? 80 : 30), 0);
        lv_obj_set_style_bg_grad_color(t, TC(panel), 0);
    }
    home_reveal(sel);
    {
        static int said = -1;

        if (sel != said && voice_auto_active()) {
            char text[160];

            snprintf(text, sizeof(text), "%s, %s, %i of %i", tile_name(sel), tile_sub(sel), sel + 1, HOME_TILES);
            voice_say_clean(text, said >= 0);   /* the first one at once (the screen opening) */
        }
        said = sel;
    }
}

static void tile_click_cb(lv_event_t *e) {
    int k = (int)(intptr_t)lv_event_get_user_data(e);

    home_select(k);
    home_open(k);
}

/* The name on one line: the biggest that fits */
static const lv_font_t *tile_font(const char *name, lv_coord_t w) {
    const lv_font_t *f[] = {VF(32), VF(30), VF(28), VF(26), VF(24), VF(22), VF(20), VF(18), VF(16), VF(14)};

    for (size_t i = 0; i < sizeof(f) / sizeof(f[0]); i++)
        if (lv_txt_get_width(name, strlen(name), f[i], 0, LV_TEXT_FLAG_NONE) <= w)
            return f[i];
    return f[sizeof(f) / sizeof(f[0]) - 1];
}

static void build_home(void) {
    /* 6.5 tiles in view, VISION 5.5 (its bigger type): the cut tile at the edge says the row goes on */
    int        halves = theme_shape.vision ? 11 : 13;
    lv_coord_t tw     = 2 * (W - HOME_PAD - halves / 2 * HOME_GAP) / halves;   /* 114, VISION 136 */
    lv_coord_t th     = body_h - STATUS_H - 30;

    head_set(NULL, "FIELD OPERATIONS");
    list      = NULL;
    dist_head = NULL;
    dist_rows = false;
    rows_n    = HOME_TILES;
    home_step = tw + HOME_GAP;

    /* The row: dragged on the PC (a drag never opens a tile), scrolled by home_reveal for the MFK */
    home_row = lv_obj_create(body);
    lv_obj_remove_style_all(home_row);
    lv_obj_set_size(home_row, W, 16 + th + 14);     /* the tiles where they were, the bar under them */
    lv_obj_set_style_pad_hor(home_row, HOME_PAD, 0);
    lv_obj_set_style_pad_top(home_row, 16, 0);
    lv_obj_set_scroll_dir(home_row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(home_row, LV_SCROLLBAR_MODE_AUTO);   /* always there: the row is wider than the screen */
    lv_obj_set_style_width(home_row, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(home_row, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(home_row, TC(text_dim), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(home_row, LV_OPA_50, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(home_row, LV_OPA_COVER, LV_PART_SCROLLBAR | LV_STATE_SCROLLED);
    lv_obj_set_style_pad_bottom(home_row, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_hor(home_row, HOME_PAD + 4, LV_PART_SCROLLBAR);

    for (int k = 0; k < HOME_TILES; k++) {
        lv_obj_t *t = panel(home_row, k * home_step, 0, tw, th);

        lv_obj_set_style_border_color(t, accent(k), 0);
        lv_obj_set_style_radius(t, 10, 0);
        lv_obj_set_style_bg_grad_dir(t, LV_GRAD_DIR_VER, 0);
        lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(t, tile_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)k);

        icon(t, tile_icon(k), 96, (tw - 96) / 2 - 2, 24);
        lv_coord_t space = tw - (tiles[k].scr == SCR_CONTESTS ? 14 : 4);
        lv_obj_t *n = label(t, tile_font(tile_name(k), space), accent(k), 0, 140, tw - 4);
        lv_obj_t *s = label(t, VF(20), lv_color_mix(accent(k), TC(text), 160), 0, 186, tw - 4);

        lv_label_set_recolor(n, false);
        lv_label_set_text(n, tile_name(k));
        lv_label_set_text(s, tile_sub(k));
        lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_align(s, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_label_set_text(status, "MFK: choose, press to open.   GEN: back to the radio");
    buttons_load_page(&page_home);
}

/* A program: the reference */

/* A map on the reference screen: the card has tiles (field_map.c), and the programme has places (Tiles has no list) */
static bool map_here(void) {
    return st.prog != 'G' && field_map_available();
}

/* The map goes with the screen: the body's child with it, the full-screen one (on the window) by itself */
static void map_drop(void) {
    if (map_obj && lv_obj_get_parent(map_obj) == dialog.obj) lv_obj_del(map_obj);
    map_obj = NULL;
    field_map_gone();
}

/* A place's marker on the map (field_map_pt_t): an XOTA place's kind from the word its name starts with ("Bunker:
 * casemate"), in English or as the French lists of the fork it came from write it; WWBOTA's bunkers square, the other
 * programmes' places a dot (a MOTA mill is no memorial) */
static char ref_kind(const field_ref_t *r) {
    static const struct {
        const char *pre;
        char        k;
    } kinds[] = {
        {"Bunker:", 'B'},   {"Ruin:", 'R'},     {"Ruine:", 'R'},      {"Remains:", 'V'}, {"Vestige:", 'V'},
        {"Memorial:", 'M'}, {"Memoire:", 'M'},  {"Abandoned:", 'A'},  {"Abandonne:", 'A'},
    };

    if (r->type == 'X')
        for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
            if (!strncmp(r->name, kinds[i].pre, strlen(kinds[i].pre)))
                return kinds[i].k;
    return r->type == 'B' ? 'B' : 'o';
}

/* An XOTA name without its kind ("Bunker: casemate" -> "casemate"): the map shows the kind by its marker */
static const char *ref_bare_name(const field_ref_t *r) {
    const char *c = r->type == 'X' ? strstr(r->name, ": ") : NULL;
    return c ? c + 2 : r->name;
}

/* The references with an activation log: LOGS_DIR/YYYYMMDD-HHMM_<ref>.adi, '/' and ' ' as '_' (activate_start) */
static void done_load(void) {
    DIR           *d = opendir(LOGS_DIR);
    struct dirent *e;

    done_n = 0;
    if (!d) return;
    while ((e = readdir(d)) && done_n < (int)(sizeof(done_refs) / sizeof(done_refs[0]))) {
        const char *u = strchr(e->d_name, '_');
        const char *dot = strrchr(e->d_name, '.');
        if (!u || !dot || dot <= u + 1 || strcmp(dot, ".adi")) continue;
        snprintf(done_refs[done_n], sizeof(done_refs[0]), "%.*s", (int)(dot - u - 1), u + 1);
        done_n++;
    }
    closedir(d);
}

static bool ref_done(const char *ref) {
    char name[16];

    snprintf(name, sizeof(name), "%s", ref);
    for (char *p = name; *p; p++)
        if (*p == '/' || *p == ' ') *p = '_';
    for (int i = 0; i < done_n; i++)
        if (!strcmp(done_refs[i], name)) return true;
    return false;
}

/* The reference the map is on: the row MFK is on, else the one in use */
static const field_ref_t *map_target(void) {
    if (near_n > 0 && near_prog == st.prog && sel >= 0 && sel < near_n && isfinite(near[sel].lat)) return &near[sel];
    if (st.have_ref && st.ref.type == st.prog && isfinite(st.ref.lat)) return &st.ref;
    return NULL;
}

static double bearing(double la1, double lo1, double la2, double lo2) {
    double r = M_PI / 180, dl = (lo2 - lo1) * r;
    double y = sin(dl) * cos(la2 * r), x = cos(la1 * r) * sin(la2 * r) - sin(la1 * r) * cos(la2 * r) * cos(dl);
    return fmod(atan2(y, x) / r + 360, 360);
}

static const char *compass(double b) {
    static const char *n[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return n[(int)((b + 22.5) / 45) % 8];
}

/* The radio on the map: GPS or the phone (with its accuracy); the locator square is no position for a map */
static bool map_me(double *lat, double *lon, int *acc) {
    const char *src;
    int         age, pacc;
    double      plat, plon;

    if (!position(lat, lon, &src, &age) || !strcmp(src, "QTH")) return false;
    *acc = !strcmp(src, "PHONE") && gps_phone_fix(&plat, &plon, &age, &pacc) ? pacc : 10;
    return true;
}

static void units_take(void) {
    shown_mi = units_us(false);
    field_map_miles(shown_mi);
}

/* The distance and the heading to the map's reference, "" without a position */
static void map_dist(char *buf, size_t size) {
    const field_ref_t *t = map_target();
    double             lat, lon;
    int                acc;

    buf[0] = 0;
    if (!t || !map_me(&lat, &lon, &acc)) return;
    double km = qth_pos_dist(lat, lon, t->lat, t->lon), b = bearing(lat, lon, t->lat, t->lon);
    int    l  = units_dist_fmt(buf, size, km, 2, shown_mi);            /* km or mi: Units (#397) */

    if (l > 0 && (size_t)l < size)
        snprintf(buf + l, size - l, "  %s %.0f", compass(b), b);   /* no degree sign in the fonts */
}

static void map_fill(void) {
    field_map_pt_t     p[MAX_NEAR];
    int                n = 0;
    const field_ref_t *t = map_target();
    double             lat, lon;
    int                acc;
    char               d[48];

    if (!map_obj) return;
    memset(p, 0, sizeof(p));    /* field_map_points compares them whole, padding too */
    if (near_prog == st.prog)
        for (int k = 0; k < near_n; k++)
            if (isfinite(near[k].lat) && isfinite(near[k].lon)) {
                p[n].lat  = near[k].lat;
                p[n].lon  = near[k].lon;
                p[n].kind = ref_kind(&near[k]);
                p[n].done = ref_done(near[k].ref);
                p[n].own  = ref_own(&near[k]);
                n++;
            }
    field_map_points(p, n);
    field_map_target(t != NULL, t ? t->lat : 0, t ? t->lon : 0, t ? ref_bare_name(t) : "");
    bool have = map_me(&lat, &lon, &acc);
    field_map_me(have, lat, lon, acc);
    map_dist(d, sizeof(d));
    if (map_view == 2 && t)
        field_map_overlay(t->ref, d);
    else
        field_map_overlay("", "");
    field_map_tick();
}

static void prog_info_update(void) {
    char        buf[200], deg[48], grid[16] = "";
    double      lat, lon;
    const char *src;
    int         age;

    if (!info_ref)
        return;
    bool have_pos = position(&lat, &lon, &src, &age);
    if (st.prog == 'N' && near_n > 0 && near_prog == 'N' && sel >= 0 && sel < near_n) {
        /* NOTA: the row MFK is on, in its programme's colour; the name as it is (a '#' in it is no markup) */
        lv_obj_set_style_text_color(info_ref, prog_color(near[sel].type), 0);
        lv_label_set_text(info_ref, near[sel].ref);
        lv_label_set_recolor(info_name, false);
        lv_label_set_text_fmt(info_name, "%s: %s", prog_name_of(near[sel].type), near[sel].name);
    } else if (st.have_ref && st.ref.type == st.prog) {
        lv_obj_set_style_text_color(info_ref, prog_accent(), 0);
        lv_label_set_text(info_ref, st.ref.ref);
        lv_label_set_recolor(info_name, false);
        lv_label_set_text(info_name, st.ref.name);
    } else {
        lv_label_set_text(info_ref, "------");
        lv_label_set_text(info_name, near_n == -1 && st.prog != 'G'       ? "No reference list"
                                     : !have_pos                          ? "No position"
                                     : near_n == 0 && near_prog == 'G' && st.prog == 'G' ? "Ref...: type your tile"
                                     : near_n == 0 && near_prog == 'X' && st.prog == 'X' ? "No place yet: add them on the phone"
                                     : near_n == 0 && near_prog == st.prog ? "None in the list: Update list"
                                                                          : "Looking...");
    }
    if (have_pos) {
        qth_pos_to_str(lat, lon, grid);
        grid[6] = 0;
        deg_text(deg, sizeof(deg), lat, lon);
    }
    char alt[48] = "";
    if (st.have_ref && st.ref.type == 'S' && st.prog == 'S')
        snprintf(alt, sizeof(alt), "#%06x ALT#  %d m     #%06x PTS#  %d\n", theme_hex(TC_text_dim), st.ref.alt_m,
                 theme_hex(TC_text_dim), st.ref.points);
    else if (st.have_ref && st.ref.type == 'A' && st.prog == 'A' && st.ref.alt_m)
        snprintf(alt, sizeof(alt), "#%06x ALT#  %d m\n", theme_hex(TC_text_dim), st.ref.alt_m);
    if (map_obj) {      /* the map shows where: the distance and the heading to the chosen row instead */
        char d[48];

        map_dist(d, sizeof(d));
        /* one line, the status under it */
        snprintf(buf, sizeof(buf), "%s  #%06x %s%s#", d[0] ? d : have_pos ? grid : "-", theme_hex(TC_text_dim),
                 have_pos ? src : "", have_pos && age > old_s(src) ? " (old)" : "");
    } else {
        snprintf(buf, sizeof(buf), "%s%s\n%s\n#%06x Position from %s%s#", alt, have_pos ? grid : "-",
                 have_pos ? deg : "GPS, phone or locator needed", theme_hex(TC_text_dim), have_pos ? src : "-",
                 have_pos && age > old_s(src) ? " (old)" : "");
    }
    lv_label_set_text(info_lines, buf);
    lv_obj_set_style_bg_color(info_dot, TC(err), 0);
    lv_label_set_text(info_state, "NOT ACTIVE");
}

/* The reference screen's status line */
static const char *ref_hint(void) {
    return updating ? (update_text[0] ? update_text : "Downloading the reference lists...")
           : st.prog == 'G' ? (near_n == 0 && near_prog == 'G'
                                   ? "4-character locator: Ref... your tile, or GPS"
                                   : shown_mi ? "MFK: a tile (mi: to its edge).  Ref...: any tile"
                                              : "MFK: a tile (km: to its edge).  Ref...: any tile")
           : st.prog == 'X' && (near_n == -1 || (near_n == 0 && near_prog == 'X'))
               ? "XOTA is your own list: add places on the phone (Field Operations), or copy a xota.tsv"
           : near_n == -1 || (near_n == 0 && near_prog == st.prog)
               ? "No reference list yet: Update list (page 2), with WiFi"
           : st.prog == 'C' ? "MFK: choose the castle.  Ref...: any castle by its number (most have no position)"
           : st.prog == 'N' ? "Every programme, nearest first.  Press: open it in its own.  Start: activate it"
                            : "MFK: choose the reference, press to use it.  Start: begin the activation";
}

static void build_ref(void) {
    lv_coord_t h = body_h - STATUS_H - 10;
    char       row[120];
    char       t[32];

    snprintf(t, sizeof(t), "%s MODE", prog_name());
    head_set(prog_icon(), t);
    bool with_map = map_here();

    map_on_site = false;

    if (!with_map || map_view == 0) {
        lv_obj_t *p = panel(body, 8, 6, 384, h);
        if (with_map) {
            /* the map on top, the reference under it */
            map_obj    = field_map_create(p, 4, 4, 376, 196);
            info_ref   = label(p, VF(24), prog_accent(), 12, 206, 360);
            info_name  = label(p, VF(20), TC(text), 12, 236, 360);
            info_lines = label(p, VF(20), TC(text), 12, 262, 360);
        } else {
            icon(p, prog_icon(), 64, 12, 12);
            info_ref   = label(p, VF(36), prog_accent(), 88, 10, 284);
            info_name  = label(p, VF(24), TC(text), 88, 54, 284);
            info_lines = label(p, VF(22), TC(text), 16, 100, 352);
        }
        lv_label_set_long_mode(info_lines, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_line_space(info_lines, 6, 0);
        if (!with_map) {
            lv_obj_t *s = label(p, VF(18), TC(text_dim), 16, h - 70, 0);
            lv_label_set_text(s, "STATUS");
        }
        info_dot   = dot(p, 18, h - 40, 16, TC(err));
        info_state = label(p, VF(26), TC(err), 44, h - 46, 0);
    } else {
        /* the map over the width, the reference in a band under it; the list, hidden, keeps MFK's choice */
        lv_obj_t *p = panel(body, 8, 6, W - 16, h);
        map_obj    = field_map_create(p, 4, 4, W - 24, h - 74);
        info_ref   = label(p, VF(24), prog_accent(), 12, h - 66, 300);
        info_name  = label(p, VF(20), TC(text), 300, h - 66, 300);
        info_lines = label(p, VF(18), TC(text), 300, h - 38, 440);
        info_dot   = dot(p, 14, h - 30, 14, TC(err));
        info_state = label(p, VF(20), TC(err), 36, h - 36, 0);
        if (map_view == 2) {
            /* the map alone, over the window's title too; the reference in its corner */
            lv_obj_del(map_obj);
            field_map_gone();
            map_obj = field_map_create(dialog.obj, 0, 0, W, HEAD_H + body_h);
        }
    }

    static const lv_coord_t widths[] = {130, 88, 150};
    list_create(body, 400, 38, W - 408, h - 32, widths, 3);
    if (with_map && map_view != 0)
        lv_obj_add_flag(list, LV_OBJ_FLAG_HIDDEN);
    char head[32];
    snprintf(head, sizeof(head), "%s\t%s\tNAME", prog_of(st.prog)->what, shown_mi ? "MI" : "KM");
    if (!with_map || map_view == 0)
        dist_head = list_head(head, 404, 8);
    if (near_n > 0 && near_prog == st.prog) {
        for (int k = 0; k < near_n; k++) {
            /* XOTA's references without "XOTA-": 13 characters did not fit the column, the title says XOTA */
            const char *shown = (st.prog == 'X' || st.prog == 'N') && !strncmp(near[k].ref, "XOTA-", 5)
                                    ? near[k].ref + 5 : near[k].ref;

            char dist[16];

            units_dist_num(dist, sizeof(dist), near[k].km, 1, shown_mi);            /* km or mi: Units (#397) */
            if (st.prog == 'N')     /* NOTA: each row's programme before its name */
                snprintf(row, sizeof(row), "%s\t%s\t%s %s", shown, dist, prog_name_of(near[k].type), near[k].name);
            else
                snprintf(row, sizeof(row), "%s\t%s\t%s", shown, dist, near[k].name);
            list_add(row);
            if (st.have_ref && !strcmp(near[k].ref, st.ref.ref))
                sel = k;
        }
        dist_rows = true;
        list_select(sel);
    }
    prog_info_update();
    lv_label_set_text(status, ref_hint());
    done_load();
    map_fill();
    buttons_load_page(view_page3 && with_map ? &page_ref3 : &page_ref1);
    view_page3 = false;
    near_lookup(false);
}

/* A program: the activation */

static void act_update(void) {
    char    buf[64];
    int64_t hz = radio_shown_hz(cparam_i_get(cfg_fg_freq));

    if (!act_freq)
        return;
    const char *band = field_band(hz);
    lv_label_set_text(act_band, band[0] ? band : "--");
    freq_text(buf, sizeof(buf), hz);
    lv_label_set_text(act_freq, buf);
    lv_label_set_text(act_mode, sotamat_active() ? "FT8" : shown_mode());

    /* S-meter: 9 S units of 6 dB, then +10 .. +40 */
    int db = meter_get_raw_db();
    int n  = db <= S1 ? 0 : db <= S9 ? 1 + (db - S1) / 6 : 9 + (db - S9) / 10;
    for (int i = 0; i < 13; i++)
        lv_obj_set_style_bg_color(act_smeter[i], i >= n ? TC(chip) : i < 9 ? TC(ok) : TC(err), 0);
    if (db <= S9)
        snprintf(buf, sizeof(buf), "S%d", db <= S1 ? 0 : 1 + (db - S1) / 6);
    else
        snprintf(buf, sizeof(buf), "S9+%d", db - S9);
    lv_label_set_text(act_sval, buf);

    int s = (int)(time(NULL) - st.start);
    lv_label_set_text_fmt(act_qsos, "%d", act_count());
    lv_label_set_text_fmt(act_time, "%d:%02d", s / 3600, s / 60 % 60);
    lv_label_set_text(act_last, qsos_n ? qsos[qsos_n - 1].call : "-");
    {
        /* Spoken: each QSO logged, its count and call ("QSO 5, K 1 A B C"); the rest of the screen by the power key */
        static int said_count = -1;
        int        count      = act_count();

        if (said_count >= 0 && count > said_count && qsos_n && voice_auto_active()) {
            char call[48];

            voice_spell_calls(qsos[qsos_n - 1].call, call, sizeof(call));
            voice_say_text_fmt("Q S O %d, %s", count, call);
        }
        said_count = count;
    }

    /* The last three QSOs, the newest at the bottom */
    char      recent[200] = "", line[64];
    struct tm tm;
    for (int k = qsos_n > 3 ? qsos_n - 3 : 0; k < qsos_n; k++) {
        char hm[16];
        localtime_r(&qsos[k].t, &tm);
        snprintf(line, sizeof(line), "%s%s  %-10s  %s / %s  %s %s", recent[0] ? "\n" : "", clock_hm(&tm, hm, sizeof(hm)),
                 qsos[k].call, qsos[k].rst_s, qsos[k].rst_r, qsos[k].mode, field_qso_tag(&qsos[k]));
        strncat(recent, line, sizeof(recent) - strlen(recent) - 1);
    }
    lv_label_set_text(act_recent, recent);
}

static void build_act(void) {
    lv_coord_t h = body_h - STATUS_H - 10;
    char       t[48];

    snprintf(t, sizeof(t), "%s - ACTIVATION (%s)", prog_name(), shown_mode());
    head_set(prog_icon(), t);

    lv_obj_t *p = panel(body, 8, 6, 584, h);
    act_band    = label(p, VF(28), lv_color_black(), 14, 8, 0);
    lv_obj_set_style_bg_color(act_band, prog_accent(), 0);
    lv_obj_set_style_bg_opa(act_band, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(act_band, 10, 0);
    lv_obj_set_style_pad_ver(act_band, 4, 0);
    lv_obj_set_style_radius(act_band, 6, 0);
    act_freq = label(p, VF(60), TC(text), 120, 4, 0);
    act_mode = label(p, VF(36), TC(text), 480, 16, 0);

    /* S-meter segments */
    for (int i = 0; i < 13; i++) {
        act_smeter[i] = lv_obj_create(p);
        lv_obj_remove_style_all(act_smeter[i]);
        lv_obj_set_pos(act_smeter[i], 124 + i * 28, 70);
        lv_obj_set_size(act_smeter[i], 24, 24);
        lv_obj_set_style_radius(act_smeter[i], 2, 0);
        lv_obj_set_style_bg_opa(act_smeter[i], LV_OPA_COVER, 0);
    }
    lv_obj_t *s = label(p, VF(28), TC(text_dim), 102, 67, 0);   /* right before the first segment */
    lv_label_set_text(s, "S");
    act_sval = label(p, VF(28), TC(text), 494, 67, 0);

    lv_obj_t *box = panel(p, 12, 104, 558, h - 120);
    lv_obj_set_style_border_color(box, TC(text_dim), 0);
    act_text = label(box, VF(28), TC(text), 14, 10, 530);
    lv_label_set_long_mode(act_text, LV_LABEL_LONG_WRAP);
    lv_label_set_text_fmt(act_text, "CQ CQ CQ DE %s\n%s %s", my_call(), prog_name(), st.ref.ref);
    lv_obj_t *name = label(box, VF(34), TC(text_dim), 14, 72, 530);   /* the summit or park, big */
    lv_label_set_recolor(name, false);
    lv_label_set_text(name, st.ref.name);
    act_recent = label(box, VF(22), TC(text_dim), 14, h - 120 - 3 * 24 - 12, 530);

    lv_obj_t *r = panel(body, 600, 6, W - 608, h);
    char               need[24];
    const char        *names[] = {need, "TIME", "LAST"};
    lv_obj_t         **vals[]  = {&act_qsos, &act_time, &act_last};
    const lv_font_t   *fonts[] = {VF(60), VF(44), VF(32)};
    lv_coord_t         ys[]    = {8, 124, 222};
    snprintf(need, sizeof(need), "%s / %d", prog_of(st.ref.type)->calls ? "CALLS" : "QSOs", prog_needs());
    for (int k = 0; k < 3; k++) {
        lv_obj_t *n = label(r, VF(22), TC(text_dim), 0, ys[k], W - 610);
        lv_label_set_text(n, names[k]);
        lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
        *vals[k] = label(r, fonts[k], k == 0 ? prog_accent() : TC(text), 0, ys[k] + 28, W - 610);
        lv_obj_set_style_text_align(*vals[k], LV_TEXT_ALIGN_CENTER, 0);
    }
    act_update();
    lv_label_set_text(status, is_cw() ? "CQ calls in CW.  Log QSO: call [rst sent [rst rcvd]]"
                                      : "CQ sends your voice CQ (Rec CQ: page 2).  Log QSO: call [rst...]");
    b_act1.label = has_sotamat() ? "(1:3)" : "(1:2)";
    b_act2.label = has_sotamat() ? "(2:3)" : "(2:2)";
    buttons_load_page(&page_act1);
}

static void build_prog(void) {
    if (st.active && st.log[0])
        log_load();
    if (st.active && st.have_ref && st.ref.type == st.prog)
        build_act();
    else
        build_ref();
}

/* Bands: field/bands.c */

static void bands_fill(void) {
    field_bands_t fb;

    field_bands(&fb);
    lv_obj_clean(list);
    rows_n = 0;
    for (int b = 0; b < FIELD_RBN_BANDS; b++) {
        int         level = fb.level[b];
        const char *word  = field_band_word(level);
        uint32_t    color = level >= 4 ? theme_hex(TC_ok) : level >= 2 ? theme_hex(TC_warn) : theme_hex(TC_err);
        char        row[160], heard_txt[40] = "";

        if (fb.heard[b])
            snprintf(heard_txt, sizeof(heard_txt), "#%06x %d  %+d dB#", theme_hex(TC_ok), fb.heard[b], fb.best_snr[b]);
        snprintf(row, sizeof(row), "%s\t\t#%06x %s#\t%d\t%d\t%s\t%s", field_band_name(b), color, word, fb.spots[b],
                 fb.rbn[b], heard_txt, b == fb.best ? "BEST" : "");
        lv_obj_t *r = list_add(row);

        /* The activity bar, in the empty second column */
        lv_obj_t *cell = lv_obj_get_child(r, 1);
        lv_obj_t *bar  = lv_obj_create(cell);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, 20 + level * 18, 14);
        lv_obj_align(bar, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_set_style_radius(bar, 3, 0);
        lv_obj_set_style_bg_color(bar, (level ? lv_color_hex(color) : TC(chip)), 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_grad_color(bar, lv_color_mix((level ? lv_color_hex(color) : TC(chip)), lv_color_black(), 140), 0);
        lv_obj_set_style_bg_grad_dir(bar, LV_GRAD_DIR_HOR, 0);
    }
    list_select(sel);

    field_rbn_hit_t hits[6];
    int             n = field_rbn_heard(FIELD_HEARD_S, hits, 6), p = 0;
    char            line[200];

    p = snprintf(line, sizeof(line), "RBN %s.  ", field_rbn_state());
    if (!n)
        p += snprintf(line + p, sizeof(line) - p, "Nobody heard you in the last 10 min: Test beacon (CW)");
    else
        p += snprintf(line + p, sizeof(line) - p, "Heard by ");
    for (int k = 0; k < n && p < (int)sizeof(line); k++)
        p += snprintf(line + p, sizeof(line) - p, "%s %+d dB  ", hits[k].skimmer, hits[k].snr);
    lv_label_set_text(status, line);
}

static void build_bands(void) {
    static const lv_coord_t widths[] = {72, 150, 100, 80, 90, 160, 90};

    head_set("bands", "BAND OVERVIEW");
    list_create(body, 8, 36, W - 16, body_h - STATUS_H - 64, widths, 7);
    lv_label_set_text(label(body, VF(18), TC(text_dim), 14, body_h - STATUS_H - 24, W - 28),
                      "Skimmer data: Reverse Beacon Network (reversebeacon.net)");
    list_head("BAND\tACTIVITY\t\tSPOTS\tRBN\tHEARD YOU\t", 13, 6);
    lv_obj_set_style_text_font(list, VF(22), 0);
    sel = field_band_of(cparam_i_get(cfg_fg_freq));
    bands_fill();
    buttons_load_page(&page_bands);
}

/* MAPS: the offline maps round the radio (x6100-maps through field_maps.c). Three views: the plan (B in the mockups:
 * the zone, each radius's tiles, MB and minutes), the download (C) and the zones on the card (D). The plan is counted
 * by x6100-maps on a thread, a radius at a time as each comes; a download runs on its own, Field Ops open or not */

enum { MV_PLAN, MV_RUN, MV_ZONES };
static const int maps_radii[] = {10, 25, 50, 100, 200, 500};
#define MAPS_RADII   6
#define MAPS_ZONES   16
#define MAPS_ASK_MB  100        /* more than that downloaded: a second press to start, on the phone's data */
static const char *const maps_details[] = {"light", "normal", "fine"};

static int  maps_km_i = 1;      /* 25 km */
static int  maps_detail = 1;    /* Normal */
static struct {
    bool valid;
    int  tiles, missing, dl_mb, sd_mb, min, places;
} maps_rows[MAPS_RADII];
static char      maps_src[48], maps_credit[64];
static bool      maps_light_only, maps_have_src;
static bool      maps_dl_ok = true;             /* x6100-maps may download here: false, maps_why says why (#506) */
static char      maps_why[96];
static int       maps_free_mb = -1;
static double    maps_lat = 999, maps_lon;     /* where the plan was counted */
static int       maps_plan_detail = -1;
static unsigned  maps_gen;                     /* the plan asked for last: lines of an older one are dropped */
static bool      maps_counting;
static field_zone_pt_t maps_pts[400];
static int       maps_npts;
static bool      maps_armed;                   /* Download pressed once on a big zone */
static time_t    maps_armed_at;
static struct {
    char id[48], name[48], date[12], state[8];
    int  km, mb;
    double lat, lon;
} maps_zones[MAPS_ZONES];
static int       maps_nzones = -1;             /* -1 not read yet */
static int       maps_zones_mb;
static bool      maps_del_armed;
static time_t    maps_del_armed_at;
static bool      maps_run_page_set;           /* the download's view has its buttons */
static char      maps_run_zone[48];           /* the zone the download's view was made for */
static lv_obj_t *maps_obj, *maps_note, *maps_card, *maps_pc, *maps_bar, *maps_kv, *maps_where, *maps_what;

static void maps_cb(button_data_t *b);
static void maps_radius_cb(button_data_t *b);
static void maps_detail_cb(button_data_t *b);
static void maps_zones_cb(button_data_t *b);
static void maps_go_cb(button_data_t *b);
static void maps_pause_cb(button_data_t *b);
static void maps_stop_cb(button_data_t *b);
static void maps_back_cb(button_data_t *b);
static void maps_update_cb(button_data_t *b);
static void maps_delete_cb(button_data_t *b);
static const char *maps_go_label(void);
static const char *maps_radius_label(void);
static const char *maps_detail_label(void);
static const char *maps_pause_label(void);
static const char *maps_delete_label(void);

static button_data_t b_maps_go     = {.type = BTN_TEXT_FN, .label_fn = maps_go_label, .press = maps_go_cb};
static button_data_t b_maps_radius = {.type = BTN_TEXT_FN, .label_fn = maps_radius_label, .press = maps_radius_cb};
static button_data_t b_maps_detail = {.type = BTN_TEXT_FN, .label_fn = maps_detail_label, .press = maps_detail_cb};
static button_data_t b_maps_zones  = {.type = BTN_TEXT, .label = "Zones", .press = maps_zones_cb};
static button_data_t b_maps_pause  = {.type = BTN_TEXT_FN, .label_fn = maps_pause_label, .press = maps_pause_cb};
static button_data_t b_maps_stop   = {.type = BTN_TEXT, .label = "Stop", .press = maps_stop_cb};
static button_data_t b_maps_back   = {.type = BTN_TEXT, .label = "Back", .press = maps_back_cb};
static button_data_t b_maps_update = {.type = BTN_TEXT, .label = "Update", .press = maps_update_cb};
static button_data_t b_maps_delete = {.type = BTN_TEXT_FN, .label_fn = maps_delete_label, .press = maps_delete_cb};
static button_data_t b_maps_new    = {.type = BTN_TEXT, .label = "New\nzone", .press = maps_cb};

static buttons_page_t page_maps       = {.items = {&b_maps_go, &b_maps_radius, &b_maps_detail, &b_maps_zones, &b_back}};
static buttons_page_t page_maps_run   = {.items = {&b_maps_pause, &b_maps_stop, NULL, NULL, &b_maps_back}};
static buttons_page_t page_maps_end   = {.items = {&b_maps_new, NULL, NULL, &b_maps_zones, &b_maps_back}};
static buttons_page_t page_maps_zones = {.items = {&b_maps_update, &b_maps_delete, NULL, &b_maps_new, &b_maps_back}};

static lv_color_t maps_color(void) {
    return lv_color_mix(TC(ok), TC(vfo), LV_OPA_50);   /* teal, the tile's */
}

static const char *maps_go_label(void) {
    return maps_armed ? "Download?" : "Download";
}

static const char *maps_radius_label(void) {
    static char s[24];
    snprintf(s, sizeof(s), "Radius\n%d km", maps_radii[maps_km_i]);
    return s;
}

static const char *maps_detail_label(void) {
    static const char *const names[] = {"Detail\nLight", "Detail\nNormal", "Detail\nFine"};
    return maps_light_only ? "Detail\nLight only" : names[maps_detail];
}

static const char *maps_pause_label(void) {
    return field_maps_paused() ? "Go on" : "Pause";
}

static const char *maps_delete_label(void) {
    return maps_del_armed ? "Delete?" : "Delete";
}

static void maps_mb(char *s, size_t n, int mb) {
    if (mb < 1000)
        snprintf(s, n, "%d", mb);
    else
        snprintf(s, n, "%.1f G", mb / 1024.0);
}

/* ---- the plan: x6100-maps plan, its lines as they come */

typedef struct {
    unsigned gen;
    char    *line;              /* NULL: the end */
} maps_line_t;

static void maps_plan_fill(void);

static void maps_line_cb(void *arg) {
    maps_line_t *m = arg;
    char        *l = m->line;

    if (m->gen != maps_gen) {
        free(l);
        return;
    }
    if (!l) {
        maps_counting = false;
        if (dialog.run && st.screen == SCR_MAPS && maps_view == MV_PLAN)
            maps_plan_fill();
        return;
    }
    cJSON *o = !strncmp(l, "src ", 4) || !strncmp(l, "row ", 4) || !strncmp(l, "pts ", 4) ? cJSON_Parse(l + 4) : NULL;
    if (o && !strncmp(l, "src ", 4)) {
        const cJSON *s = cJSON_GetObjectItemCaseSensitive(o, "source");
        const cJSON *n = cJSON_GetObjectItemCaseSensitive(s, "name"), *c = cJSON_GetObjectItemCaseSensitive(s, "credit");
        snprintf(maps_src, sizeof(maps_src), "%s", cJSON_IsString(n) ? n->valuestring : "");
        snprintf(maps_credit, sizeof(maps_credit), "%s", cJSON_IsString(c) ? c->valuestring : "");
        maps_light_only = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, "light_only"));
        const cJSON *w = cJSON_GetObjectItemCaseSensitive(o, "why");
        maps_dl_ok = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(o, "download"));
        snprintf(maps_why, sizeof(maps_why), "%s", cJSON_IsString(w) ? w->valuestring : "");
        const cJSON *f = cJSON_GetObjectItemCaseSensitive(o, "free_mb");
        maps_free_mb = cJSON_IsNumber(f) ? f->valueint : -1;
        maps_have_src = true;
    } else if (o && !strncmp(l, "pts ", 4)) {
        const cJSON *p;
        maps_npts = 0;
        cJSON_ArrayForEach(p, o) {
            if (maps_npts >= (int)(sizeof(maps_pts) / sizeof(maps_pts[0])) || cJSON_GetArraySize(p) < 3) break;
            const cJSON *k = cJSON_GetArrayItem(p, 2);
            maps_pts[maps_npts++] = (field_zone_pt_t){
                .lat   = (float)cJSON_GetArrayItem(p, 0)->valuedouble,
                .lon   = (float)cJSON_GetArrayItem(p, 1)->valuedouble,
                .color = prog_color(cJSON_IsString(k) && k->valuestring[0] ? k->valuestring[0] : 'S'),
            };
        }
    } else if (o) {
        int km = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "km"));
        for (int i = 0; i < MAPS_RADII; i++)
            if (maps_radii[i] == km) {
                maps_rows[i].valid   = true;
                maps_rows[i].tiles   = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "tiles"));
                maps_rows[i].missing = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "missing"));
                maps_rows[i].dl_mb   = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "dl_mb"));
                maps_rows[i].sd_mb   = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "sd_mb"));
                maps_rows[i].min     = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "min"));
                maps_rows[i].places  = (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(o, "places"));
            }
    }
    cJSON_Delete(o);
    free(l);
    if (dialog.run && st.screen == SCR_MAPS && maps_view == MV_PLAN)
        maps_plan_fill();
}

typedef struct {
    unsigned gen;
    char     cmd[700];
} maps_job_t;

static void *maps_plan_thread(void *arg) {
    maps_job_t *j = arg;
    FILE       *p = popen(j->cmd, "r");
    char       *line = NULL;
    size_t      n = 0;

    while (p && getline(&line, &n, p) > 0) {
        line[strcspn(line, "\r\n")] = 0;
        maps_line_t m = {.gen = j->gen, .line = strdup(line)};
        scheduler_put(maps_line_cb, &m, sizeof(m));
    }
    free(line);
    if (p) pclose(p);
    maps_line_t end = {.gen = j->gen, .line = NULL};
    scheduler_put(maps_line_cb, &end, sizeof(end));
    free(j);
    return NULL;
}

/* Count again: another position (1 km away), another detail, or the tiles changed (a download ended) */
static void maps_plan(bool force) {
    double      lat, lon;
    const char *src;
    int         age;
    pthread_t   t;

    if (!position(&lat, &lon, &src, &age))
        return;
    if (!force && maps_plan_detail == maps_detail && qth_pos_dist(lat, lon, maps_lat, maps_lon) < 1)
        return;
    maps_lat         = lat;
    maps_lon         = lon;
    maps_plan_detail = maps_detail;
    maps_counting    = true;
    maps_have_src    = false;
    memset(maps_rows, 0, sizeof(maps_rows));
    maps_job_t *j = calloc(1, sizeof(*j));
    j->gen = ++maps_gen;
    snprintf(j->cmd, sizeof(j->cmd), "%s plan %.5f %.5f --detail %s 2>/dev/null", field_maps_shell(), lat, lon,
             maps_details[maps_detail]);
    if (pthread_create(&t, NULL, maps_plan_thread, j) == 0)
        pthread_detach(t);
    else
        free(j);
}

static int maps_inner_km(int km) {
    return maps_light_only || maps_detail == 0 ? 0 : maps_detail == 2 ? km : LV_MIN(10, km);
}

static void maps_plan_fill(void) {
    char row[96], mb[16], mn[16];

    if (!list)
        return;
    for (int i = 0; i < MAPS_RADII; i++) {
        lv_obj_t *r = lv_obj_get_child(list, i);
        if (!r) break;
        if (maps_rows[i].valid) {
            maps_mb(mb, sizeof(mb), maps_rows[i].dl_mb);
            if (maps_rows[i].min < 120)
                snprintf(mn, sizeof(mn), "%d", maps_rows[i].min);
            else
                snprintf(mn, sizeof(mn), "%d h", (maps_rows[i].min + 30) / 60);
            snprintf(row, sizeof(row), "%d km\t%d\t%s\t%s", maps_radii[i], maps_rows[i].missing, mb, mn);
        } else {
            snprintf(row, sizeof(row), "%d km\t%s\t\t", maps_radii[i], maps_counting ? "..." : "-");
        }
        char *c = row;
        for (int k = 0; k < 4 && c; k++) {
            char *next = strchr(c, '\t');
            if (next) *next++ = 0;
            lv_label_set_text(lv_obj_get_child(r, k), c);
            c = next;
        }
        /* more than a gigabyte: amber, better at home on WiFi */
        bool big = maps_rows[i].valid && maps_rows[i].dl_mb > 1000;
        lv_obj_set_style_text_color(lv_obj_get_child(r, 2), i == sel ? lv_color_black() : big ? TC(warn) : TC(text), 0);
    }
    int km = maps_radii[maps_km_i];
    field_zone_set(maps_lat, maps_lon, km, maps_inner_km(km));
    field_zone_points(maps_pts, maps_npts);
    static const char *const notes[] = {
        "Detail #ffffff LIGHT#: z13 on the whole radius.",
        "Detail #ffffff NORMAL#: z13 on the whole radius, z15 within 10 km and 1 km of each place, z17 within 2 km and 150 m.",
        "Detail #ffffff FINE#: z13 and z15 on the whole radius, z17 within 2 km and 150 m of each place.",
    };
    if (maps_note)
        lv_label_set_text(maps_note, maps_have_src && !maps_dl_ok ? maps_why
                                     : maps_light_only            ? "No national photo here: the satellite picture, z13 only (Light)."
                                                                  : notes[maps_detail]);
    if (maps_card) {
        const typeof(maps_rows[0]) *r = &maps_rows[maps_km_i];
        if (r->valid)
            lv_label_set_text_fmt(maps_card, "%d places.  Card: %d MB more, %d MB free", r->places, r->sd_mb,
                                  maps_free_mb);
        else
            lv_label_set_text(maps_card, maps_counting ? "Counting the tiles..." : "");
    }
    lv_label_set_text_fmt(status, "MFK: radius, press: download.   %s", maps_credit);
    buttons_refresh(&b_maps_detail);
}

static void build_maps_plan(void) {
    static const lv_coord_t widths[] = {100, 100, 80, 70};
    lv_coord_t              h = body_h - STATUS_H - 12;
    double                  lat, lon;
    const char             *src;
    int                     age;
    char                    g[9] = "-";

    head_set("maps", "OFFLINE MAPS");
    lv_obj_t *p = panel(body, 8, 6, 384, h);
    maps_obj = field_zone_create(p, 4, 4, 376, h - 46);
    maps_where = label(p, VF(22), TC(text), 12, h - 36, 150);
    lv_obj_set_height(maps_where, 26);
    maps_what  = label(p, VF(18), TC(text_dim), 160, h - 33, 214);
    lv_obj_set_style_text_align(maps_what, LV_TEXT_ALIGN_RIGHT, 0);
    if (position(&lat, &lon, &src, &age)) {
        qth_pos_to_str(lat, lon, g);
        g[6] = 0;
        if (!strcmp(src, "QTH"))    /* the locator's square: the middle may be 5 km off */
            lv_label_set_text_fmt(maps_what, "#%06x locator only: within 5 km#", theme_hex(TC_warn));
        else
            lv_label_set_text_fmt(maps_what, "%.4f %c  %.4f %c", fabs(lat), lat < 0 ? 'S' : 'N', fabs(lon), lon < 0 ? 'W' : 'E');
    } else {
        lv_label_set_text(maps_what, "GPS, phone or locator needed");
    }
    lv_label_set_text(maps_where, g);

    lv_obj_t *r = panel(body, 400, 6, W - 408, h);
    (void)r;
    list_create(body, 404, 38, W - 416, 6 * 31 + 10, widths, 4);
    list_head("RADIUS\tTO GET\tMB\tMIN", 408, 10);     /* what is not on the card yet */
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    for (int i = 0; i < MAPS_RADII; i++)
        list_add("\t\t\t");
    maps_note = label(body, VF(18), TC(text_soft), 412, 38 + 6 * 31 + 14, W - 432);
    lv_label_set_long_mode(maps_note, LV_LABEL_LONG_WRAP);
    maps_card = label(body, VF(18), TC(text_dim), 412, h - 22, W - 432);
    sel = maps_km_i;
    list_select(sel);
    maps_plan(false);
    maps_plan_fill();
    buttons_load_page(&page_maps);
}

/* ---- the download */

static void maps_run_fill(void) {
    field_maps_progress_t p;
    char                  a[16], b[16];

    field_maps_read(&p);
    if (!maps_pc)
        return;
    int pc = p.total ? p.done * 100 / p.total : 0;
    lv_label_set_text_fmt(maps_pc, "%d %%", pc);
    lv_obj_set_width(maps_bar, (W - 448) * pc / 100);
    maps_mb(a, sizeof(a), (int)(p.bytes / 1048576));
    /* the zone came after the view was made (x6100-maps had not said yet): the view again, with its map */
    if (strcmp(p.zone, maps_run_zone)) {
        show(SCR_MAPS);
        return;
    }
    const char *what = p.running ? (p.tx ? "Paused: the radio transmits" : !strcmp(p.state, "prep") ? "Preparing: the card's tiles"
                                    : !strcmp(p.state, "pause") ? "Paused"
                                    : !strcmp(p.state, "wait") ? "No internet: trying again" : "Downloading")
                     : !strcmp(p.state, "done") ? "Done" : !strcmp(p.state, "error") ? "Stopped: error" : "Stopped";
    if (p.left_s < 0 || !p.running)
        snprintf(b, sizeof(b), "-");
    else if (p.left_s < 90)
        snprintf(b, sizeof(b), "%d s", p.left_s);
    else
        snprintf(b, sizeof(b), "about %d min", (p.left_s + 30) / 60);
    lv_label_set_text_fmt(maps_kv,
                          "#%06x State#  %s\n#%06x Tiles#  %d / %d\n#%06x Data#  %s MB\n#%06x Speed#  %.1f tiles/s\n"
                          "#%06x Left#  %s\n#%06x Already on the card#  %d\n#%06x Nothing there#  %d",
                          theme_hex(TC_text_dim), what, theme_hex(TC_text_dim), p.done, p.total, theme_hex(TC_text_dim), a,
                          theme_hex(TC_text_dim), p.running ? p.rate : 0, theme_hex(TC_text_dim), b,
                          theme_hex(TC_text_dim), p.have, theme_hex(TC_text_dim), p.none);
    field_zone_done(p.total ? (float)p.done / p.total : 0);
    static int n;
    if (p.running && ++n % 10 == 0)
        field_zone_reload();    /* the tiles come in: the map fills */
    if (p.why[0] && !p.running)
        lv_label_set_text_fmt(status, "%s", p.why);
    else
        lv_label_set_text(status, p.running ? "You can leave this page: the download goes on, MAPS % stays in the header"
                                            : "Back: the plan.  Download again goes on where it stopped");
    buttons_refresh(&b_maps_pause);
    static bool ended;      /* the buttons follow: Pause and Stop while it runs */
    if (ended != !p.running || !maps_run_page_set) {
        ended = !p.running;
        maps_run_page_set = true;
        buttons_unload_page();
        buttons_load_page(ended ? &page_maps_end : &page_maps_run);
    }
}

static void build_maps_run(void) {
    field_maps_progress_t p;
    lv_coord_t            h = body_h - STATUS_H - 12;

    field_maps_read(&p);
    snprintf(maps_run_zone, sizeof(maps_run_zone), "%s", p.zone);
    head_set("maps", "OFFLINE MAPS");
    lv_obj_t *l = panel(body, 8, 6, 384, h);
    maps_obj = field_zone_create(l, 4, 4, 376, h - 46);
    /* the zone's middle and radius are in its id: +44.8420+005.5530_25_n */
    double lat = 0, lon = 0;
    int    km = 25;
    char   d = 'n';
    if (sscanf(p.zone, "%lf%lf_%d_%c", &lat, &lon, &km, &d) >= 3) {
        maps_detail = d == 'l' ? 0 : d == 'f' ? 2 : 1;
        field_zone_set(lat, lon, km, maps_inner_km(km));
        field_zone_points(maps_pts, maps_npts);
    }
    maps_where = label(l, VF(22), TC(text), 12, h - 36, 250);
    lv_obj_set_height(maps_where, 26);
    lv_label_set_text_fmt(maps_where, "%d km  %s", km, p.name);
    maps_what = label(l, VF(18), TC(text_dim), 260, h - 33, 114);
    lv_obj_set_style_text_align(maps_what, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_text(maps_what, p.source);

    lv_obj_t *r = panel(body, 400, 6, W - 408, h);
    maps_pc = label(r, VF(60), maps_color(), 16, 6, 0);
    lv_obj_t *track = lv_obj_create(r);
    lv_obj_remove_style_all(track);
    lv_obj_set_pos(track, 16, 82);
    lv_obj_set_size(track, W - 448, 12);
    lv_obj_set_style_bg_color(track, TC(chip), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(track, 6, 0);
    maps_bar = lv_obj_create(track);
    lv_obj_remove_style_all(maps_bar);
    lv_obj_set_size(maps_bar, 0, 12);
    lv_obj_set_style_bg_color(maps_bar, maps_color(), 0);
    lv_obj_set_style_bg_opa(maps_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(maps_bar, 6, 0);
    maps_kv = label(r, VF(20), TC(text), 16, 104, W - 440);
    lv_obj_set_style_text_line_space(maps_kv, 4, 0);
    maps_run_page_set = false;
    maps_run_fill();
}

/* ---- the zones on the card */

static void maps_zones_fill(void);

typedef struct {
    char *text;
} maps_text_t;

static void maps_zones_cb2(void *arg) {
    maps_text_t *t = arg;
    cJSON       *o = t->text && !strncmp(t->text, "ok ", 3) ? cJSON_Parse(t->text + 3) : NULL;
    const cJSON *z;

    maps_nzones   = 0;
    maps_zones_mb = 0;
    cJSON_ArrayForEach(z, o) {
        if (maps_nzones >= MAPS_ZONES) break;
        typeof(maps_zones[0]) *m = &maps_zones[maps_nzones++];
        const cJSON *v;
#define S(k) (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(z, k)) ? v->valuestring : "")
#define N(k) cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(z, k))
        snprintf(m->id, sizeof(m->id), "%s", S("id"));
        snprintf(m->name, sizeof(m->name), "%s", S("name"));
        snprintf(m->date, sizeof(m->date), "%s", S("date"));
        snprintf(m->state, sizeof(m->state), "%s", S("state"));
        m->km  = isnan(N("km")) ? 0 : (int)N("km");
        m->mb  = isnan(N("mb")) ? 0 : (int)N("mb");
        m->lat = isnan(N("lat")) ? 0 : N("lat");
        m->lon = isnan(N("lon")) ? 0 : N("lon");
#undef S
#undef N
        maps_zones_mb += m->mb;
    }
    cJSON_Delete(o);
    free(t->text);
    if (dialog.run && st.screen == SCR_MAPS && maps_view == MV_ZONES)
        show(SCR_MAPS);
}

/* A command's whole answer (zones is one long line), on a thread */
typedef struct {
    char           cmd[700];
    scheduler_fn_t done;
} maps_cmd_t;

static void *maps_cmd_thread(void *arg) {
    maps_cmd_t *j = arg;
    FILE       *p = popen(j->cmd, "r");
    char       *buf = NULL;
    size_t      n = 0;
    maps_text_t t = {NULL};

    if (p) {
        ssize_t got = getdelim(&buf, &n, 0, p);
        pclose(p);
        if (got > 0) {
            buf[strcspn(buf, "\r\n")] = 0;
            t.text = buf;
        } else {
            free(buf);
        }
    }
    scheduler_put(j->done, &t, sizeof(t));
    free(j);
    return NULL;
}

static void maps_cmd(scheduler_fn_t done, const char *args) {
    pthread_t   t;
    maps_cmd_t *j = calloc(1, sizeof(*j));

    snprintf(j->cmd, sizeof(j->cmd), "%s %s 2>/dev/null", field_maps_shell(), args);
    j->done = done;
    if (pthread_create(&t, NULL, maps_cmd_thread, j) == 0)
        pthread_detach(t);
    else
        free(j);
}

static void maps_zones_read(void) {
    maps_cmd(maps_zones_cb2, "zones");
}

static void maps_zone_show(void) {
    if (maps_nzones <= 0 || sel < 0 || sel >= maps_nzones || !maps_obj)
        return;
    typeof(maps_zones[0]) *z = &maps_zones[sel];
    int km = z->km ? z->km : 25;
    field_zone_set(z->lat, z->lon, km, 0);
    field_zone_points(NULL, 0);
    lv_label_set_text(maps_where, z->name);
    lv_label_set_text(maps_what, z->km ? "" : "elsewhere");
}

static void build_maps_zones(void) {
    static const lv_coord_t widths[] = {170, 50, 70, 60};
    lv_coord_t              h = body_h - STATUS_H - 12;
    char                    row[120], mb[16];

    head_set("maps", "OFFLINE MAPS - ZONES");
    lv_obj_t *p = panel(body, 8, 6, 384, h);
    maps_obj   = field_zone_create(p, 4, 4, 376, h - 46);
    maps_where = label(p, VF(22), TC(text), 12, h - 36, 250);
    lv_obj_set_height(maps_where, 26);
    maps_what  = label(p, VF(18), TC(text_dim), 260, h - 33, 114);
    lv_obj_set_style_text_align(maps_what, LV_TEXT_ALIGN_RIGHT, 0);
    panel(body, 400, 6, W - 408, h);
    list_create(body, 404, 38, W - 416, h - 120, widths, 4);
    list_head("ZONE\tKM\tDATE\tMB", 408, 10);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    for (int i = 0; i < maps_nzones; i++) {
        maps_mb(mb, sizeof(mb), maps_zones[i].mb);
        char km[8] = "-";
        if (maps_zones[i].km)
            snprintf(km, sizeof(km), "%d", maps_zones[i].km);
        snprintf(row, sizeof(row), "%.16s%s\t%s\t%.5s\t%s", maps_zones[i].name, strcmp(maps_zones[i].state, "done") ? " ..." : "",
                 km, maps_zones[i].date[0] ? maps_zones[i].date + 5 : "", mb);
        list_add(row);
    }
    lv_obj_t *n = label(body, VF(18), TC(text_soft), 412, h - 74, W - 432);
    lv_label_set_long_mode(n, LV_LABEL_LONG_WRAP);
    if (maps_nzones < 0)
        lv_label_set_text(n, "Reading the zones...");
    else if (maps_nzones == 0)
        lv_label_set_text(n, "No map on the card yet: New zone.");
    else
        lv_label_set_text_fmt(n, "%d zone%s, %d MB on the card. Update fetches what is missing, and the tiles older than "
                                 "two years.", maps_nzones, maps_nzones == 1 ? "" : "s", maps_zones_mb);
    sel = LV_MIN(sel, LV_MAX(0, maps_nzones - 1));
    if (maps_nzones > 0)
        list_select(sel);
    maps_zone_show();
    lv_label_set_text(status, "MFK: a zone.   Delete asks once more; a tile another zone has stays");
    buttons_load_page(&page_maps_zones);
}

static void build_maps(void) {
    maps_obj = maps_note = maps_card = maps_pc = maps_bar = maps_kv = NULL;
    maps_armed = maps_del_armed = false;
    if (maps_view == MV_PLAN && field_maps_running())
        maps_view = MV_RUN;
    if (maps_view == MV_RUN)
        build_maps_run();
    else if (maps_view == MV_ZONES)
        build_maps_zones();
    else
        build_maps_plan();
}

static void maps_view_set(int v) {
    maps_view = v;
    show(SCR_MAPS);
}

static void maps_cb(button_data_t *b) {
    maps_view_set(MV_PLAN);
}

static void maps_radius_cb(button_data_t *b) {
    list_select((sel + 1) % MAPS_RADII);
}

static void maps_detail_cb(button_data_t *b) {
    if (maps_light_only)
        return;
    maps_detail = (maps_detail + 1) % 3;
    buttons_refresh(b);
    maps_plan(true);
    maps_plan_fill();
}

static void maps_zones_cb(button_data_t *b) {
    maps_nzones = -1;
    sel = 0;
    maps_zones_read();
    maps_view_set(MV_ZONES);
}

static void maps_go_cb(button_data_t *b) {
    const typeof(maps_rows[0]) *r = &maps_rows[maps_km_i];

    if (maps_lat == 999) {
        msg_update_text_fmt("No position: GPS, phone or locator needed");
        return;
    }
    if (maps_have_src && !maps_dl_ok) {     /* x6100-maps would refuse it: no source here may be downloaded from */
        msg_update_text_fmt("%s", maps_why);
        return;
    }
    if (!r->valid) {
        msg_update_text_fmt("Still counting the tiles");
        return;
    }
    if (r->missing == 0) {
        msg_update_text_fmt("All on the card already");
        return;
    }
    if (maps_free_mb >= 0 && r->sd_mb + 200 > maps_free_mb) {
        msg_update_text_fmt("Not enough room on the card: %d MB for %d MB free", r->sd_mb, maps_free_mb);
        return;
    }
    if (r->dl_mb > MAPS_ASK_MB && !maps_armed) {
        maps_armed    = true;
        maps_armed_at = time(NULL);
        msg_update_text_fmt("%d MB to download: press again to start", r->dl_mb);
        buttons_refresh(&b_maps_go);
        return;
    }
    maps_armed = false;
    if (!field_maps_get(maps_lat, maps_lon, maps_radii[maps_km_i], maps_light_only ? "light" : maps_details[maps_detail])) {
        msg_update_text_fmt("A download runs already");
        return;
    }
    maps_view = MV_RUN;
    /* x6100-maps writes its first progress after a moment: the view comes once it has */
    lv_label_set_text(status, "Starting the download...");
}

static void maps_pause_cb(button_data_t *b) {
    if (!field_maps_running())
        return;
    field_maps_pause(!field_maps_paused());
    maps_run_fill();
}

static void maps_stop_cb(button_data_t *b) {
    field_maps_stop();
    msg_update_text_fmt("Stopping: the tiles got stay on the card");
}

static void maps_back_cb(button_data_t *b) {
    maps_lat = 999;             /* the tiles may have changed: counted again */
    maps_view_set(MV_PLAN);
}

static void maps_update_cb(button_data_t *b) {
    if (maps_nzones <= 0 || sel >= maps_nzones)
        return;
    if (!maps_zones[sel].km) {
        msg_update_text_fmt("Made elsewhere: nothing to update it from");
        return;
    }
    if (!field_maps_update(maps_zones[sel].id)) {
        msg_update_text_fmt("A download runs already");
        return;
    }
    maps_view = MV_RUN;
    lv_label_set_text(status, "Starting the update...");
}

static void maps_deleted_cb(void *arg) {
    maps_text_t *t = arg;
    int          files = 0, mb = 0;

    if (t->text && sscanf(t->text, "ok %d %d", &files, &mb) == 2)
        msg_update_text_fmt("Zone deleted: %d tiles, %d MB freed", files, mb);
    else
        msg_update_text_fmt("Not deleted: %s", t->text ? t->text : "no answer");
    free(t->text);
    maps_zones_read();
}

static void maps_delete_cb(button_data_t *b) {
    char args[80];

    if (maps_nzones <= 0 || sel >= maps_nzones)
        return;
    if (field_maps_running()) {
        msg_update_text_fmt("Not while a download runs");
        return;
    }
    if (!maps_del_armed) {
        maps_del_armed    = true;
        maps_del_armed_at = time(NULL);
        msg_update_text_fmt("Delete %s? Press again", maps_zones[sel].name);
        buttons_refresh(b);
        return;
    }
    maps_del_armed = false;
    buttons_refresh(b);
    snprintf(args, sizeof(args), "delete '%s'", maps_zones[sel].id);
    maps_cmd(maps_deleted_cb, args);
}

/* Once a second: the download's progress, its end, the confirmations running out; and the header's MAPS % */
static void maps_tick(time_t now) {
    static bool was_running;
    bool        running = field_maps_running();

    if (maps_armed && now - maps_armed_at > 4) {
        maps_armed = false;
        buttons_refresh(&b_maps_go);
    }
    if (maps_del_armed && now - maps_del_armed_at > 4) {
        maps_del_armed = false;
        buttons_refresh(&b_maps_delete);
    }
    if (st.screen == SCR_MAPS) {
        if (maps_view == MV_RUN && !maps_pc && running)
            show(SCR_MAPS);         /* the download began: its view */
        else if (maps_view == MV_RUN && maps_pc)
            maps_run_fill();
        else if (maps_view == MV_PLAN && !maps_counting)
            maps_plan(false);       /* moved a kilometre */
    }
    if (was_running && !running)
        maps_lat = 999;             /* the tiles changed: count again */
    was_running = running;
}

/* The header's badge: "MAPS 38 %" while a download runs, on every screen of Field Ops */
static void maps_badge(lv_obj_t *l) {
    field_maps_progress_t p;

    if (!field_maps_running() || !field_maps_read(&p) || !p.total) {
        lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_clear_flag(l, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text_fmt(l, "MAPS %d %%", p.done * 100 / p.total);
}

/* MFK on a row: the plan's radius, or the zone shown */
static void maps_selected(void) {
    if (maps_view == MV_PLAN) {
        maps_km_i = sel;
        buttons_refresh(&b_maps_radius);
        maps_plan_fill();
    } else if (maps_view == MV_ZONES) {
        maps_zone_show();
    }
}

/* Competitions: only Sync starts a network job. The clock moves the window
 * over the saved list even when the radio stays on this screen offline. */
static time_t contests_change;
static bool   contests_syncing;

static void contests_fill(time_t now) {
    FILE           *f = fopen(FIELD_DIR "/contests.tsv", "r");
    field_contest_t contest;
    struct stat     sb;
    struct tm       tm;
    char            from[32], to[32], row[200];

    lv_obj_clean(list);
    rows_n = 0;
    contests_change = 0;
    if (f) {
        while (rows_n < 200 && field_contest_next(f, now, &contest, &contests_change)) {
            if (!gmtime_r(&contest.start, &tm) || !strftime(from, sizeof(from), "%d %b %H:%M", &tm) ||
                !gmtime_r(&contest.end, &tm) || !strftime(to, sizeof(to), "%d %b %H:%M", &tm))
                continue;
            snprintf(row, sizeof(row), "%s\t%s\t%s\t%s", contest.start <= now ? _("Now") : "", from, to, contest.name);
            lv_obj_t *name = lv_obj_get_child(list_add(row), 3);
            lv_label_set_long_mode(name, LV_LABEL_LONG_WRAP);
        }
        list_select(sel);
        if (!rows_n)
            lv_label_set_text(label(list, VF(22), TC(text_dim), 0, 0, 0), "No contests saved for the next 8 days");
        if (fstat(fileno(f), &sb) == 0 && gmtime_r(&sb.st_mtime, &tm) && strftime(from, sizeof(from), "%d %b %Y %H:%M", &tm))
            lv_label_set_text_fmt(status, "Last sync %s UTC", from);
        fclose(f);
    } else {
        lv_label_set_text(label(list, VF(22), TC(text_dim), 0, 0, 0), "No calendar saved");
        lv_label_set_text(status, "Press Sync while online");
    }
    if (contests_syncing)
        lv_label_set_text(status, "Syncing contests...");
}

static void contests_done(const char *line) {
    contests_syncing = false;
    if (!dialog.run || st.screen != SCR_CONTESTS)
        return;
    contests_fill(time(NULL));
    if (strncmp(line, "ok ", 3))
        msg_update_text_fmt("Contest sync failed: %s", line);
}

static void contests_sync_cb(button_data_t *b) {
#ifdef X6100_SBIN
    const char *cmd = "X6100_FIELD_DIR='" FIELD_DIR "' '" X6100_SBIN "/" HELPER "' contests";
#else
    const char *cmd = HELPER " contests";
#endif
    if (job_start(contests_done, "%s", cmd)) {
        contests_syncing = true;
        lv_label_set_text(status, "Syncing contests...");
    }
}

static void build_contests(void) {
    static button_data_t  calendar = {.type = BTN_TEXT, .label = "8 DAYS"};
    static button_data_t  sync = {.type = BTN_TEXT, .label = "Sync", .press = contests_sync_cb};
    static buttons_page_t page = {.items = {&calendar, &sync, NULL, NULL, &b_back}};
    static const lv_coord_t widths[] = {70, 166, 166, 346};

    head_set("contests", "Competitions");
    lv_label_set_text(label(body, VF(22), TC(text), 14, 4, 366), "WA7BNM Contest Calendar");
    lv_label_set_text(label(body, VF(20), TC(info), 386, 5, 400), "https://www.contestcalendar.com/");
    list_create(body, 8, 64, W - 16, body_h - STATUS_H - 68, widths, 4);
    list_head("\tSTART UTC\tEND UTC\tCONTEST", 13, 34);
    contests_fill(time(NULL));
    buttons_load_page(&page);
}

/* Logbook */

static void build_log(void) {
    static lv_coord_t widths[] = {52, 90, 180, 80, 100, 140};   /* MODE: room for "SSB LL2LL" */
    char                    row[120], t[80];   /* room for the reference and the red TEST */
    struct tm               tm;

    /* TEST in red in the title: the page and its QRZ upload are experimental (0.127) */
    snprintf(t, sizeof(t), "%s LOGBOOK  %s  #FF2020 TEST#", st.have_ref ? prog_name_of(st.ref.type) : "",
             st.have_ref ? st.ref.ref : "");
    lv_label_set_recolor(title, true);
    head_set("log", t);
    widths[1] = params.clock_12h.x ? 112 : 90;     /* 12:34 PM (#54) */
    list_create(body, 8, 36, W - 16, body_h - STATUS_H - 40, widths, 6);
    list_head("N\tTIME\tCALL\tBAND\tMODE\tRST S / R", 13, 6);
    log_load();
    for (int k = 0; k < qsos_n; k++) {
        char hm[16];
        localtime_r(&qsos[k].t, &tm);
        snprintf(row, sizeof(row), "%d\t%s\t%s\t%s\t%s %s\t%s / %s", qsos_total - qsos_n + k + 1, clock_hm(&tm, hm, sizeof(hm)), qsos[k].call,
                 field_band(qsos[k].freq_hz), qsos[k].mode, field_qso_tag(&qsos[k]), qsos[k].rst_s, qsos[k].rst_r);
        list_add(row);
    }
    list_select(qsos_n - 1);
    lv_label_set_text_fmt(status, "%d QSO%s   %s", qsos_total, qsos_total == 1 ? "" : "s",
                          st.log[0] ? strrchr(st.log, '/') + 1 : "No activation yet");
    buttons_load_page(&page_log);
}

/* VOL and MFK in a bar over the buttons: what each controls, its level and value. A press (choosing
 * what it controls) turns it amber with < >. The activation shows both; the other screens keep their
 * hint line and show VOL beside it (MFK chooses in their lists). */
typedef struct {
    lv_obj_t *box, *tag, *name, *bar, *fill, *val;
    lv_coord_t w;
} knob_chip_t;

static knob_chip_t chips[2];   /* VOL, MFK */

static void chip_create(knob_chip_t *c, const char *tag, lv_coord_t y) {
    c->box = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(c->box);
    lv_obj_set_y(c->box, y);
    lv_obj_set_height(c->box, 30);
    lv_obj_set_style_bg_color(c->box, TC(bg), 0);
    lv_obj_set_style_bg_opa(c->box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(c->box, 1, 0);
    lv_obj_set_style_radius(c->box, 6, 0);
    lv_obj_clear_flag(c->box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    c->tag = label(c->box, VF(20), lv_color_black(), 4, 4, 0);
    lv_label_set_text(c->tag, tag);
    lv_obj_set_style_bg_opa(c->tag, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(c->tag, 5, 0);
    lv_obj_set_style_pad_ver(c->tag, 2, 0);
    lv_obj_set_style_radius(c->tag, 4, 0);
    c->name = label(c->box, VF(24), TC(text_dim), 64, 4, 0);
    c->bar  = lv_obj_create(c->box);
    lv_obj_remove_style_all(c->bar);
    lv_obj_set_style_bg_color(c->bar, TC(chip), 0);
    lv_obj_set_style_bg_opa(c->bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(c->bar, 3, 0);
    c->fill = lv_obj_create(c->bar);
    lv_obj_remove_style_all(c->fill);
    lv_obj_set_style_bg_color(c->fill, TC(btn_mark), 0);
    lv_obj_set_style_bg_opa(c->fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(c->fill, 3, 0);
    c->val = label(c->box, VF(24), TC(text), 0, 4, 90);
    lv_obj_set_style_text_align(c->val, LV_TEXT_ALIGN_RIGHT, 0);
}

static void chip_place(knob_chip_t *c, lv_coord_t x, lv_coord_t w) {
    c->w = w;
    lv_obj_set_x(c->box, x);
    lv_obj_set_width(c->box, w);
    lv_obj_set_pos(c->bar, 190, 12);
    lv_obj_set_size(c->bar, w - 190 - 70, 6);
    lv_obj_set_x(c->val, w - 100);
    lv_obj_clear_flag(c->box, LV_OBJ_FLAG_HIDDEN);
}

static void chip_update(knob_chip_t *c, bool vol) {
    const char *name;
    char        val[32];
    float       level;
    bool        edit;

    if (!c->box || lv_obj_has_flag(c->box, LV_OBJ_FLAG_HIDDEN) || !knobs_info(vol, &name, val, sizeof(val), &level, &edit))
        return;
    lv_obj_set_style_bg_color(c->tag, edit ? TC(btn_mark) : TC(warn), 0);
    lv_obj_set_style_border_color(c->box, edit ? TC(panel_border) : TC(warn), 0);
    lv_obj_set_style_text_color(c->name, edit ? TC(text_dim) : TC(text), 0);
    if (edit) {
        lv_label_set_text(c->name, name);
        lv_label_set_text(c->val, val);
    } else {
        lv_label_set_text_fmt(c->name, "<  %s  >", name);
        lv_label_set_text(c->val, "");
    }
    if (edit && level >= 0) {
        lv_coord_t bw = lv_obj_get_width(c->bar);
        lv_obj_set_size(c->fill, LV_MAX(6, (lv_coord_t)(bw * LV_MIN(level, 1.0f))), 6);
        lv_obj_clear_flag(c->bar, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(c->bar, LV_OBJ_FLAG_HIDDEN);
    }
}

static void chips_update(void) {
    chip_update(&chips[0], true);
    chip_update(&chips[1], false);
}

/* After a screen is built: both knobs on the activation, VOL beside the hint line elsewhere */
static void chips_layout(void) {
    if (act_freq) {
        lv_obj_add_flag(status, LV_OBJ_FLAG_HIDDEN);
        chip_place(&chips[0], 8, 388);
        chip_place(&chips[1], 404, 388);
    } else {
        lv_obj_clear_flag(status, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_width(status, W - 28 - 310);
        chip_place(&chips[0], W - 308, 300);
        lv_obj_add_flag(chips[1].box, LV_OBJ_FLAG_HIDDEN);
    }
    chips_update();
}

static void show(screen_t s) {
    if (sm_box) sm_page(false);
    units_take();       /* what is built from here on in the units of now */
    if (st.screen != s)
        sel = 0;
    st.screen = s;
    state_save();
    end_armed = false;
    spot_armed = false;
    info_ref  = NULL;
    act_freq  = NULL;
    list      = NULL;
    dist_head = NULL;
    dist_rows = false;
    home_row  = NULL;
    map_drop();
    lv_obj_clean(body);
    buttons_unload_page();
    switch (s) {
        case SCR_HOME:
            build_home();
            home_select(st.home_sel);
            break;
        case SCR_PROG:
            build_prog();
            break;
        case SCR_BANDS:
            build_bands();
            break;
        case SCR_LOG:
            build_log();
            break;
        case SCR_CONTESTS:
            build_contests();
            break;
        case SCR_MAPS:
            build_maps();
            break;
    }
    chips_layout();
}

static void refresh(void) {
    if (dialog.run && !sm_box)   /* an updated log must not dismiss the SOTAmat page */
        show(st.screen);
}

/* Actions (also from the companion app) */

static void spot_done(const char *line);

static void spot_to(bool cluster);

static bool hota_key(void) {
    return access(HOTA_KEY, R_OK) == 0;
}

static bool wwff_key(void) {
    return access(WWFF_KEY, R_OK) == 0;
}

/* The spot on the program's site (POTA, WWBOTA, HOTA, WWFF); qrt: the activation ended. False for a programme
 * with no site of its own (progs[].site) */
static bool spot_job(bool qrt) {
    double      khz = spot_khz();
    const char *m   = shown_mode();
    const char *cmd = st.ref.type == 'P' ? "pota-spot" : st.ref.type == 'H' ? "hota-spot" : st.ref.type == 'F' ? "wwff-spot" : NULL;

    if (!ref_ok(st.ref.ref) || !prog_of(st.ref.type)->site)   /* it goes on a command line */
        return false;
    if (cb_callsign(my_call()))     /* the programmes are amateur ones (spot_to says so) */
        return false;
    if (st.ref.type == 'B')
        return job_start(spot_done, HELPER " wwbota-spot --call %s --freq-khz %.1f --ref %s --mode %s --id '%s'%s",
                         my_call(), khz, st.ref.ref, m, wwbota_id, qrt ? " --qrt" : "");
    if (!cmd)
        return false;
    return job_start(spot_done, HELPER " %s --call %s --freq-khz %.1f --ref %s --mode %s%s", cmd, my_call(), khz,
                     st.ref.ref, m, qrt ? " --comments QRT" : "");
}

static void qsy_cb(lv_timer_t *t) {
    bool moved;

    /* The three FT8 slots are not a move of the activation. */
    if (sotamat_active() || !st.active || !prog_of(st.ref.type)->site || !qsy.spot_at) {
        return;
    }
    moved = abs(cparam_i_get(cfg_fg_freq) - spot_hz) >= 1000 || strcmp(shown_mode(), spot_mode);
    /* ponytail: TX polled every 500 ms, a shorter transmission is missed */
    if (field_qsy_step(&qsy, param_i_get(cfg_field_respot), moved, radio_get_state() == RADIO_TX, time(NULL))
        && !atomic_load(&busy)) {
        spot_to(false);         /* pota.app only: a cluster spot can't be withdrawn, the old one would stay */
    }
}

static bool activation_start(void) {
    char      name[40], *p;
    struct tm tm;

    if (st.active)
        return true;
    if (st.prog == 'N' && !nota_take()) {
        msg_update_text_fmt("NOTA: no reference near yet (a position is needed)");
        return false;
    }
    if (!st.have_ref || st.ref.type != st.prog) {
        msg_update_text_fmt("Choose the %s reference first", prog_name());
        return false;
    }
    if (!my_call()[0]) {
        msg_update_text_fmt("Set your callsign in Settings");
        return false;
    }
    sm_text[0] = 0;
    st.active = true;
    st.spot[0] = st.upload[0] = 0;
    st.start  = time(NULL);
    spotted   = false;
    wwbota_id[0] = 0;
    gmtime_r(&st.start, &tm);
    snprintf(name, sizeof(name), "%s", st.ref.ref);
    for (p = name; *p; p++)
        if (*p == '/' || *p == ' ')   /* the file name goes on a command line (the QRZ upload) */
            *p = '_';
    mkdir(FIELD_DIR, 0755);
    mkdir(LOGS_DIR, 0755);
    snprintf(st.log, sizeof(st.log), "%s/%04d%02d%02d-%02d%02d_%s.adi", LOGS_DIR, tm.tm_year + 1900, tm.tm_mon + 1,
             tm.tm_mday, tm.tm_hour, tm.tm_min, name);
    qsos_n = qsos_total = 0;
    st.screen = SCR_PROG;
    state_save();
    msg_update_text_fmt("Activation started: %s", st.ref.ref);
    refresh();
    qsy.spot_at = 0;
    if (prog_of(st.ref.type)->site) {
        spot_to(true);               /* auto spot; QSYs spot again (qsy_cb) */
        if (!qsy_timer) qsy_timer = lv_timer_create(qsy_cb, 500, NULL);
    }
    return true;
}

static void activation_end(void) {
    int s = (int)(time(NULL) - st.start);

    if (!st.active)
        return;
    st.active = false;
    state_save();
    if (qsy_timer) {
        lv_timer_del(qsy_timer);
        qsy_timer = NULL;
    }
    msg_update_text_fmt("Activation complete: %s, %d QSO%s, %d min", st.ref.ref, qsos_total, qsos_total == 1 ? "" : "s", s / 60);
    /* ponytail: spotted is not saved, a restart mid-activation sends no QRT */
    if (spotted && prog_of(st.ref.type)->site && spot_job(true))
        spotted = false;
    if (dialog.run)
        show(SCR_PROG);
}

static void activate_cb(button_data_t *b) {
    if (!st.active) {
        activation_start();
        return;
    }
    if (!end_armed || time(NULL) - end_armed_at > 4) {
        end_armed    = true;
        end_armed_at = time(NULL);
        buttons_refresh(&b_act);
        msg_update_text_fmt("Press End again to end the activation");
        return;
    }
    activation_end();
}

static void spot_result(const char *result) {
    if (st.active) {
        snprintf(st.spot, sizeof(st.spot), "%s", result);
        state_save();
    }
}

static void spot_done(const char *line) {
    if (!strncmp(line, "ok", 2) && (!line[2] || line[2] == ' ')) {
        spotted = st.active;
        /* wwbota.org: "ok <id>", the spot the next QSY or the QRT updates */
        if (st.ref.type == 'B')
            snprintf(wwbota_id, sizeof(wwbota_id), "%.*s", st.active && line[2] ? (int)strspn(line + 3, "0123456789abcdefABCDEF-") : 0,
                     line + 3);   /* it goes on a command line */
        line = "ok";
    }
    spot_result(!strcmp(line, "ok") ? "Posted" : "Unconfirmed");
    msg_update_text_fmt("%s spot: %s", prog_name_of(st.ref.type), line);
}

static void spot_to(bool cluster) {
    /* the screen's programme: a reference left from another one (no tower near, no list yet) is not spotted */
    if (!st.have_ref || st.ref.type != st.prog || !ref_text_ok(st.ref.ref)) {
        if (st.prog == 'N')
            msg_update_text_fmt("NOTA: press the row to open it in its programme first");
        else
            msg_update_text_fmt("Choose the %s reference first", prog_name());
        return;
    }
    if (!my_call()[0]) {
        msg_update_text_fmt("Set your callsign in Settings");
        return;
    }
    if (cb_callsign(my_call())) {
        /* 26AT101 (cb.h): the programmes' sites and the DX clusters are for amateur calls */
        spot_result("No spot with a CB callsign");
        msg_update_text_fmt("No spot with a CB callsign: amateur programmes only");
        return;
    }
    if (st.ref.type == 'X') {
        msg_update_text_fmt("XOTA is a list of your own: no spot");
        return;
    }
    if (!prog_of(st.ref.type)->site) {
        /* On the DX cluster only. SOTA: SOTAwatch's API needs a client approved by SOTA, APRS2SOTA a
         * registration (RBNHole still spots a CW CQ after an alert on SOTAwatch). TOTA: its cluster takes
         * spots from its own app's key only, and relays them to the DX cluster as "TOTA <ref> <mode>"; WCA
         * ("WCA <ref>", as its groups ask) and MOTA have no spot API of their own; llota.app takes spots from
         * a logged-in activator only (its activators spot the DX cluster as well, by hand) */
        char        comment[48];
        const char *p = prog_name_of(st.ref.type);
        snprintf(comment, sizeof(comment), "%s %s %s", prog_of(st.ref.type)->spot ? prog_of(st.ref.type)->spot : p,
                 st.ref.ref, shown_mode());
        bool queued = cluster_client_send_spot(spot_khz(), my_call(), comment);
        spot_result(queued ? "DX cluster queued" : "DX cluster unavailable");
        if (queued)
            msg_update_text_fmt("%s spot on the DX clusters: %s %.1f %s", p, st.ref.ref, spot_khz(), shown_mode());
        else
            msg_update_text_fmt("DX cluster not running: no %s spot", p);
        return;
    }
    char        comment[48];
    const char *p = prog_name_of(st.ref.type);
    spot_hz = cparam_i_get(cfg_fg_freq);
    snprintf(spot_mode, sizeof(spot_mode), "%s", shown_mode());
    qsy.spot_at = time(NULL);
    snprintf(comment, sizeof(comment), "%s %s %s", p, st.ref.ref, shown_mode());
    if (cluster)
        cluster_client_send_spot(spot_khz(), my_call(), comment);   /* the DX clusters too */
    if ((st.ref.type == 'H' && !hota_key()) || (st.ref.type == 'F' && !wwff_key())) {
        /* cqhota.app and the WWFF Spotline take spots with the activator's own key only */
        spot_result("No programme key");
        msg_update_text_fmt(cluster ? "%s spot on the DX clusters only: no %s key (web page, Field Ops)"
                                    : "No %s spot: no %s key (web page, Field Ops)", p, p);
        return;
    }
    if (spot_job(false)) {
        spot_result("Sending");
        msg_update_text_fmt("%s spot: %s %.1f %s...", p, st.ref.ref, spot_khz(), shown_mode());
    } else
        spot_result("Not sent");
}

static void spot(void) {
    spot_to(true);
}

static void spot_cb(button_data_t *b) {
    if (!spot_armed || time(NULL) - spot_armed_at > 4) {
        spot_armed    = true;
        spot_armed_at = time(NULL);
        buttons_refresh(&b_spot);
        msg_update_text_fmt("Press Spot again to post %s %.1f %s", st.have_ref ? st.ref.ref : "", spot_khz(),
                            shown_mode());
        return;
    }
    spot_armed = false;
    buttons_refresh(&b_spot);
    spot();
}

static void rec_cq_cb(button_data_t *b) {
    char name[16];

    snprintf(name, sizeof(name), "CQ %s", prog_name());
    if (msg_voice_rec_toggle(name))
        msg_update_text_fmt("Recording \"%s\": speak, then Stop rec", name);
    else if (dialog_msg_voice_get_state() == MSG_VOICE_OFF && msg_voice_exists(name))
        msg_update_text_fmt("Saved \"%s\": CQ sends it in SSB", name);
    buttons_refresh(b);
}

static void cq_cb(button_data_t *b) {
    char text[80];

    if (!is_cw()) {
        /* The voice CQ recorded with Rec CQ ("CQ SOTA", "CQ POTA"... in /mnt/msg, also in MSG > Voice) */
        snprintf(text, sizeof(text), "CQ %s", prog_name());
        if (msg_voice_send_toggle(text))
            msg_update_text_fmt("CQ: sending \"%s\" (CQ again: stop, hold CQ: level)", text);
        else if (!msg_voice_exists(text))
            msg_update_text_fmt("No voice CQ yet: Rec CQ on page 2, speak, Stop rec");
        return;
    }
    snprintf(text, sizeof(text), "CQ CQ %s DE %s %s K", prog_name(), my_call(), my_call());
    cw_encoder_send(text, false);
}

/* The phone's "CALL|rst sent|rst received[|name|qth|grid|country[|comment]]", any field may be empty; the comment
 * comes from the quick log's box (cw_field_log_qso, #195) */
static bool activation_log_add(const field_qso_t *q, bool udp);

static void parse_log_text(const char *text, char *call, size_t call_size, char *rs, char *rr, field_qso_t *more) {
    char buf[256], *p = buf, *f;
    struct { char *dst; size_t size; } out[] = {
        {call, call_size}, {rs, 8}, {rr, 8}, {more->name, sizeof(more->name)},
        {more->qth, sizeof(more->qth)}, {more->grid, sizeof(more->grid)}, {more->country, sizeof(more->country)},
        {more->comment, sizeof(more->comment)},
    };

    snprintf(buf, sizeof(buf), "%s", text);
    for (size_t i = 0; i < sizeof(out) / sizeof(out[0]) && (f = strsep(&p, "|")); i++)
        snprintf(out[i].dst, out[i].size, "%s", f);
}

/* The QSO to GridTracker, JTAlert and the like as WSJT-X's UDP "QSO Logged" and "Logged ADIF" (#248), the way the
 * FT8 window sends its own; nothing with ft8_udp.conf's enabled=0 */
static void udp_log(const field_qso_t *q, const field_station_t *sta) {
    char rec[1024], pwr[16];

    field_adif_record(rec, sizeof(rec), q, sta);
    snprintf(pwr, sizeof(pwr), "%g", q->tx_pwr);
    ft8_udp_log_record(q->t, q->call, q->grid, (uint64_t)q->freq_hz, q->mode, q->rst_s, q->rst_r, pwr, q->name,
                       sta->call, sta->grid, rec);
}

/* The day's log, LOGS_DIR/YYYYMMDD.adi (UTC date of the QSO): every QSO outside Field Ops. udp: over WSJT-X UDP too */
static bool day_log_add(const field_qso_t *q, const char *me, bool udp) {
    field_station_t sta = {0};
    char            path[sizeof(LOGS_DIR) + 32];
    struct tm       tm;

    snprintf(sta.call, sizeof(sta.call), "%s", me);
    snprintf(sta.grid, sizeof(sta.grid), "%s", station_qth() ? station_qth() : "");
    gmtime_r(&q->t, &tm);
    snprintf(path, sizeof(path), "%s/%04d%02d%02d.adi", LOGS_DIR, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    if (!qso_file_add(path, q, &sta)) {
        msg_schedule_text_ms(9000, "QSO not saved: %s", field_log_error(errno));   /* long: it scrolls */
        return false;
    }
    upload_logs(true);
    qrz_kick(true);
    if (udp)
        udp_log(q, &sta);
    return true;
}

/* 'A' for a GMA mountain, which only the list tells from a SOTA summit (DA/NI-001), a lighthouse (CEM-001) or a park
 * (UNM-SH001); 0 for any other: its shape tells it (field_qso_t.their_prog) */
static char gma_ref(const char *ref) {
    char        shape = field_ref_prog(ref);
    field_ref_t r;

    return (shape == 'S' || shape == 'L' || shape == 'P') && field_refs_find(REFS_PATH, ref, &r) && r.type == 'A' ? 'A' : 0;
}

bool dialog_field_qso_log_ref(const char *text, const char *their_ref) {
    field_qso_t     q   = {.t = time(NULL)};
    const char     *rst = is_cw() ? "599" : "59";
    char            call[32] = "", rs[8] = "", rr[8] = "";

    log_where(&q);
    parse_log_text(text, call, sizeof(call), rs, rr, &q);
    if (their_ref && field_ref_prog(their_ref)) {   /* a shape the log files under a programme, nothing else */
        snprintf(q.their_ref, sizeof(q.their_ref), "%s", their_ref);
        q.their_prog = gma_ref(their_ref);
    }
    if (!ref_ok(call)) {
        msg_update_text_fmt("Log from the phone: \"%s\" not logged", call);
        return false;
    }
    for (char *p = call; *p; p++)
        *p = toupper((unsigned char)*p);
    snprintf(q.call, sizeof(q.call), "%s", call);
    snprintf(q.mode, sizeof(q.mode), "%s", adif_mode());
    snprintf(q.rst_s, sizeof(q.rst_s), "%s", rs[0] ? rs : rst);
    snprintf(q.rst_r, sizeof(q.rst_r), "%s", rr[0] ? rr : rst);
    if (!day_log_add(&q, my_call(), true))
        return false;
    const char *sp = q.their_ref[0] ? " " : "";
    if (q.mode[0])
        msg_update_text_fmt("QSO logged: %s %s %s %s%s%s", q.call, q.rst_s, q.rst_r, q.mode, sp, q.their_ref);
    else    /* long: it scrolls */
        msg_schedule_text_ms(9000, "QSO logged: %s %s %s%s%s, without a mode (no app open): set it on the Logs page",
                             q.call, q.rst_s, q.rst_r, sp, q.their_ref);
    return true;
}

/* Digital QSOs go through the same formatter as ft_log.adi (adif.c). */
bool dialog_field_day_log(const qso_log_record_t *r) {
    field_qso_t q = adif_field_qso(r);
    /* The FT8 window sends its FT8, FT4 and FT2 QSOs over UDP itself, all but a satellite's (#394) */
    bool        udp = r->sat[0] || (r->mode != MODE_FT8 && r->mode != MODE_FT4 && r->mode != MODE_FT2);

    /* An activation going on: the QSO counts for it and goes in its log, as the voice QSOs
     * logged here do; otherwise in the day's log. Not both: the web page lists every log */
    if (st.active)
        return activation_log_add(&q, udp);
    return day_log_add(&q, r->local_call, udp);
}

/* A QSO in the log: false when the call is not a callsign */
/* more: name, QTH, grid and country of the other station (the phone's QRZ lookup), or NULL */
static bool log_add(const char *call_in, const char *rst_s, const char *rst_r, const field_qso_t *more) {
    field_qso_t     q   = {.t = time(NULL)};
    const char     *rst = is_cw() ? "599" : "59";
    char            call[32];

    snprintf(call, sizeof(call), "%s", call_in);
    if (!st.active || !ref_ok(call))
        return false;
    log_where(&q);
    for (char *p = call; *p; p++)
        *p = toupper((unsigned char)*p);
    snprintf(q.call, sizeof(q.call), "%s", call);
    snprintf(q.mode, sizeof(q.mode), "%s", adif_mode());
    snprintf(q.rst_s, sizeof(q.rst_s), "%s", rst_s && rst_s[0] ? rst_s : rst);
    snprintf(q.rst_r, sizeof(q.rst_r), "%s", rst_r && rst_r[0] ? rst_r : rst);
    if (more) {
        memcpy(q.name, more->name, sizeof(q.name));
        memcpy(q.qth, more->qth, sizeof(q.qth));
        memcpy(q.grid, more->grid, sizeof(q.grid));
        memcpy(q.country, more->country, sizeof(q.country));
        memcpy(q.their_ref, more->their_ref, sizeof(q.their_ref));
        q.their_prog = more->their_prog;
        memcpy(q.comment, more->comment, sizeof(q.comment));
    }
    return activation_log_add(&q, true);
}

/* The Panel binds logq (and its receipt) to the activation it shows. Check on the GUI thread
 * immediately before writing. Older clients without a prefix still target the day log. */
bool dialog_field_qso_log(const char *text) {
    if (*text != '@')
        return dialog_field_qso_log_ref(text, NULL);
    ensure_state();
    if (!st.active)
        return text[1] == '|' && dialog_field_qso_log_ref(text + 2, NULL);

    char prefix[64], call[32] = "", rs[8] = "", rr[8] = "";
    field_qso_t more = {0};
    snprintf(prefix, sizeof(prefix), "@%lld:%c:%s|", (long long)st.start, st.ref.type, st.ref.ref);
    if (!st.have_ref || !st.log[0] || strncmp(text, prefix, strlen(prefix)))
        return false;
    parse_log_text(text + strlen(prefix), call, sizeof(call), rs, rr, &more);
    return log_add(call, rs, rr, &more);
}

/* Into the activation's log, with the reference of the activation; the screen follows. udp: over WSJT-X UDP too */
static bool activation_log_add(const field_qso_t *q, bool udp) {
    field_station_t sta;

    snprintf(sta.call, sizeof(sta.call), "%s", my_call());
    snprintf(sta.grid, sizeof(sta.grid), "%s", station_qth() ? station_qth() : "");
    sta.prog = st.ref.type;
    snprintf(sta.ref, sizeof(sta.ref), "%s", st.ref.ref);
    if (!qso_file_add(st.log, q, &sta)) {
        msg_schedule_text_ms(9000, "QSO not saved: %s", field_log_error(errno));   /* long: it scrolls */
        return false;
    }
    upload_logs(true);
    qrz_kick(true);
    if (udp)
        udp_log(q, &sta);
    log_load();
    const char *tag = field_qso_tag(q);
    if (q->mode[0])
        msg_update_text_fmt("QSO %d: %s %s %s %s", qsos_total, q->call, q->rst_s, q->rst_r, tag);
    else    /* USB-D or LSB-D away from FT8 and FT4 (adif_mode); long: it scrolls */
        msg_schedule_text_ms(9000, "QSO %d: %s %s %s%s%s, logged without a mode: set it on the Logs page", qsos_total,
                             q->call, q->rst_s, q->rst_r, tag[0] ? " " : "", tag);
    if (dialog.run && (st.screen == SCR_LOG || act_freq))
        refresh();
    return true;
}

/* Log QSO on the radio: "CALL [rst sent [rst received]]", the order of the main screen's box (cw_field.c); up to
 * v0.3.8 the report received came first */

static void kbd_end(void) {
    textarea_window_close();
    kbd_open = false;
    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);
}

/* A castle's number as the WCA writes it, with the zeros it may be sent without: "DL-1156" is DL-01156. False
 * when ref is not a prefix of 1 to 3 and 1 to 4 digits */
static bool wca_pad(const char *ref, char *out, size_t size) {
    const char *dash = strchr(ref, '-');
    size_t      d    = dash ? strlen(dash + 1) : 0;

    if (!dash || dash == ref || dash - ref > 3 || d < 1 || d > 4 || strspn(dash + 1, "0123456789") != d)
        return false;
    snprintf(out, size, "%.*s-%05d", (int)(dash - ref), ref, atoi(dash + 1));
    return true;
}

static bool log_ok(void) {
    const char *v = textarea_window_get();
    char        text[160], *words[8], *save, call[32] = "", rs[8] = "", rr[8] = "";
    int         nw = 0, n_rst = 0;
    bool        lh_word = false;    /* the word before was LH or ARLHS: a lighthouse's number follows */
    field_qso_t more = {0};

    snprintf(text, sizeof(text), "%s", v ? v : "");
    if (strchr(text, ','))
        *strchr(text, ',') = 0;     /* ", name, QTH LOCATOR, comment" after it, as in the quick log (#195) */
    for (char *t = strtok_r(text, " \t", &save); t && nw < 8; t = strtok_r(NULL, " \t", &save)) {   /* not strtok: other threads use it */
        for (char *p = t; *p; p++) *p = toupper((unsigned char)*p);
        words[nw++] = t;
    }
    /* "CALL [rst sent [rst rcvd]] [their reference]": a word shaped as a reference is theirs */
    if (nw >= 1) {
        snprintf(call, sizeof(call), "%s", words[0]);
        for (int i = 1; i < nw; i++) {
            char        w[16], two[40], lh[16], padded[16];
            field_ref_t r;
            char        prog;

            snprintf(w, sizeof(w), "%s", words[i]);
            if (!strcmp(w, "LH") || !strcmp(w, "ARLHS")) {
                lh_word = true;
                continue;
            }
            if (!lh_word && gma_ref(w)) {   /* before the lighthouses: CEM-001 is not CEM 001 */
                snprintf(more.their_ref, sizeof(more.their_ref), "%s", w);
                more.their_prog = 'A';
                continue;
            }
            snprintf(two, sizeof(two), "%s %s", w, i + 1 < nw ? words[i + 1] : "");
            prog = field_ref_prog(w);
            const char *num = i + 1 < nw ? words[i + 1] : "";
            bool        no_rst = num[0] == '0' || strlen(num) > 3 || (num[0] && isalpha((unsigned char)num[strlen(num) - 1]));
            if (i + 1 < nw && strlen(w) == 3 && field_ref_lh(two, lh, sizeof(lh))
                && (lh_word || (st.ref.type == 'L' && no_rst) || (field_refs_find(REFS_PATH, lh, &r) && r.type == 'L'))) {
                /* A lighthouse in two words, BEL 002: after LH or ARLHS, in a lighthouse activation when the number
                 * can be no report (007, 1286, 079H), or when the list has it */
                snprintf(w, sizeof(w), "%s", lh);
                i++;
            } else if ((prog == 'L' || ((st.ref.type == 'L' || lh_word) && (prog == 0 || prog == 'P')))
                       && field_ref_lh(w, lh, sizeof(lh))) {
                /* BEL-002 as the list writes it, BEL 002; during a lighthouse activation also BEL002, BEL-2 */
                snprintf(w, sizeof(w), "%s", lh);
            } else if (st.ref.type == 'C' && wca_pad(w, padded, sizeof(padded)) && field_ref_prog(padded) == 'C'
                       && (prog == 0
                           || (prog == 'P' && !field_refs_find(REFS_PATH, w, &r)
                               && field_refs_find(REFS_PATH, padded, &r) && r.type == 'C'))) {
                /* Castle to castle, their number sent without its zeros: "I-12" is no report and no park, it
                 * is I-00012; "DL-1156" has a park's shape, and is the castle DL-01156 only when the list has
                 * no such park and has that castle */
                snprintf(w, sizeof(w), "%s", padded);
            }
            if (prog == 'G') {
                char t[8];
                field_ref_tile(w, t, sizeof(t));
                if (st.ref.type != 'G') {   /* a locator they gave, in another activation: where they are, no more */
                    snprintf(more.grid, sizeof(more.grid), "%s", t);
                    lh_word = false;
                    continue;
                }
                snprintf(w, sizeof(w), "%s", t);   /* tile to tile: JO20ab, as Tiles writes it */
            }
            lh_word = false;
            if (field_ref_prog(w))
                snprintf(more.their_ref, sizeof(more.their_ref), "%s", w), more.their_prog = 0;
            else if (n_rst == 0)
                snprintf(rs, sizeof(rs), "%s", w), n_rst++;
            else if (n_rst == 1)
                snprintf(rr, sizeof(rr), "%s", w), n_rst++;
        }
        field_log_extra(v, &more);
        if (!log_add(call, rs, rr, &more))
            msg_update_text_fmt("Log: \"%s\" is not a callsign", call);
    }
    kbd_end();
    return true;
}

static bool kbd_cancel(void) {
    kbd_end();
    return true;
}

/* SOTA and POTA activation, page 3. Cover just the CQ box so the dial and
 * the activation stay visible. The preset is separate from the spot in the text. */
static cfg_digital_preset_t sm_presets[48];
static int sm_count, sm_index;
static int32_t sm_hz = 14074000;

static void sm_ready(void) {
    lv_label_set_text(sm_message, sm_text[0] ? sm_text : "Enter 13 characters");
    if (!sm_count) {
        lv_label_set_text(sm_status, "No FT8 frequencies configured");
        return;
    }
    sm_hz = sm_presets[sm_index].freq;
    lv_label_set_text_fmt(sm_freq, "FT8  %s   %.4f MHz   USB-D", field_band(sm_hz), sm_hz / 1e6);
    lv_label_set_text_fmt(sm_status, "%.1f W    Check the clock before sending", tx_player_power());
}

static void sm_buttons(void) {
    bool active = sotamat_active();
    buttons_disabled(&b_smtext, active);
    buttons_disabled(&b_smband, active || !sm_count);
    b_smsend.label = active ? "Stop" : "Send 3x";
    buttons_disabled(&b_smsend, !sm_count);
    buttons_mark(&b_smsend, active);
}

static void sm_page(bool open) {
    if (!open) {
        sotamat_finish(true);
        lv_obj_del(sm_box);
        sm_box = NULL;
        return;
    }
    sm_count = cfg_digital_list(CFG_DIG_TYPE_FT8, sm_presets, ARRAY_SIZE(sm_presets));
    sm_index = 0;
    for (int i = 1; i < sm_count; i++)
        if (abs(sm_presets[i].freq - sm_hz) < abs(sm_presets[sm_index].freq - sm_hz)) sm_index = i;

    sm_box = panel(body, 21, 111, 558, body_h - STATUS_H - 130);
    lv_obj_set_style_border_color(sm_box, prog_accent(), 0);
    lv_label_set_text(label(sm_box, VF(24), prog_accent(), 14, 8, 526), "SOTAmat message from the phone app");
    sm_message = label(sm_box, VF(40), TC(text), 14, 44, 526);
    sm_freq = label(sm_box, VF(28), TC(text), 14, 104, 526);
    sm_status = label(sm_box, VF(22), TC(text_dim), 14, 154, 526);
    sm_ready();
    sm_buttons();
}

static bool sm_text_ok(void) {
    const char *text = textarea_window_get();
    const char *why = sotamat_check(text);
    if (why) {
        msg_update_text_fmt("%s", why);
        return false;
    }
    memcpy(sm_text, text, sizeof(sm_text));
    kbd_end();
    sm_ready();
    return true;
}

static void sm_text_cb(button_data_t *b) {
    if (kbd_open || sotamat_active()) return;
    kbd_open = true;
    lv_group_remove_obj(dialog.obj);
    textarea_window_open_w_label(sm_text_ok, kbd_cancel, "SOTAmat: ");
    textarea_window_set(sm_text);  /* leave room for a 14th character so it can be refused */
}

static void sm_band_step(int dir) {
    if (kbd_open || sotamat_active() || !sm_count) return;
    sm_index = (sm_index + sm_count + dir) % sm_count;
    sm_ready();
}

static void sm_band_cb(button_data_t *b) {
    sm_band_step(1);
}

static void sm_prev_cb(button_data_t *b) {
    sm_band_step(-1);
}

static void sm_poll(bool stop) {
    bool done = sotamat_finish(stop);
    int sent = sotamat_sent();

    if (done) {
        sm_buttons();
        lv_label_set_text_fmt(sm_status, "%s   %d / %d sent", sent == SOTAMAT_SENDS ? "Finished" : "Stopped",
                              sent, SOTAMAT_SENDS);
    } else {
        lv_label_set_text_fmt(sm_status, "%s   %d / %d sent   %.1f W", radio_get_modem() ? "TX" : "Waiting",
                              sent, SOTAMAT_SENDS, tx_player_power());
    }
}

void dialog_field_stop_sotamat(void) {
    if (sotamat_active()) {
        sm_poll(true);
        act_update();
    }
}

static void sm_send_cb(button_data_t *b) {
    if (kbd_open || !sm_count) return;
    if (sotamat_active()) {
        dialog_field_stop_sotamat();
        return;
    }
    if (dialog_msg_voice_get_state() != MSG_VOICE_OFF || cw_encoder_state() != CW_ENCODER_IDLE) {
        msg_update_text_fmt("Stop voice or CW first");
        return;
    }
    const char *why = sotamat_start(sm_text, sm_hz);
    if (why) {
        msg_update_text_fmt("%s", why);
        return;
    }
    sm_buttons();
    sm_poll(false);
    act_update();
}

static void log_cb(button_data_t *b) {
    if (!st.active) {
        msg_update_text_fmt("Start the activation first");
        return;
    }
    kbd_open = true;
    lv_group_remove_obj(dialog.obj);
    textarea_window_open_w_label(log_ok, kbd_cancel, "Call [sent [rcvd]] [their ref]: ");
}

static bool set_ref(const char *in) {
    field_ref_t r;
    char        ref[16];

    snprintf(ref, sizeof(ref), "%s", in ? in : "");
    for (char *p = ref; *p; p++)
        *p = toupper((unsigned char)*p);
    if (st.active || !ref[0])
        return false;
    char tile[8];
    if (st.prog == 'G') {
        /* Tiles: any tile by its locator; no list to look in */
        if (!field_ref_tile(ref, tile, sizeof(tile))) {
            msg_update_text_fmt("%s: not a tile (a 6-character locator, JO20ab)", ref);
            return false;
        }
        r = (field_ref_t){.type = 'G'};
        snprintf(r.ref, sizeof(r.ref), "%s", tile);
        snprintf(r.name, sizeof(r.name), "Typed in");
        qth_str_to_pos(tile, &r.lat, &r.lon);
        st.ref      = r;
        st.have_ref = true;
        state_save();
        return true;
    }
    bool found = field_ref_prog(ref) == 'X' ? field_refs_find(XOTA_PATH, ref, &r) || field_refs_find(XOTA_OWN, ref, &r)
                                            : field_refs_find(REFS_PATH, ref, &r);
    char lh[16];
    if (!found && field_ref_lh(ref, lh, sizeof(lh)) && strcmp(lh, ref) && field_refs_find(REFS_PATH, lh, &r)) {
        snprintf(ref, sizeof(ref), "%s", lh);   /* a lighthouse as the list writes it: BEL-2 is BEL 002 */
        found = true;
    }
    if (!found) {
        /* WCA: a castle's number may come without its zeros ("DL-1156" is DL-01156), when it is not another
         * programme's reference. The castle list lags the WCA's (new castles are activated before they are in
         * it): a number of the WCA's shape is then taken as it is, with no name or position */
        char typed = field_ref_prog(ref), padded[16];
        if (st.prog == 'C' && (typed == 'P' || typed == 0) && wca_pad(ref, padded, sizeof(padded))) {
            snprintf(ref, sizeof(ref), "%s", padded);
            typed = field_ref_prog(ref);
            found = field_refs_find(REFS_PATH, ref, &r);
        }
        if (!found) {
            if (st.prog != 'C' || typed != 'C') {
                msg_update_text_fmt("%s: not in the reference list", ref);
                return false;
            }
            r = (field_ref_t){.type = 'C', .lat = NAN, .lon = NAN};
            snprintf(r.ref, sizeof(r.ref), "%s", ref);
            msg_update_text_fmt("%s: not in the castle list, taken as it is", ref);
        }
    }
    st.ref      = r;
    st.have_ref = true;
    st.prog     = r.type;
    state_save();
    return true;
}

void dialog_field_choose(const char *ref) {
    ensure_state();
    char prog = st.prog;

    if (st.active) {
        msg_update_text_fmt("From the phone: %s not taken, end the activation first", ref);
        return;
    }
    if (st.prog == 'G')
        st.prog = 'N';      /* not a tile the phone sends: set_ref would read it as one */
    if (!set_ref(ref)) {
        st.prog = prog;
        return;
    }
    st.screen = SCR_PROG;
    state_save();
    msg_update_text_fmt("From the phone: %s, in Field Ops", st.ref.ref);
    refresh();
}

static bool ref_ok_cb(void) {
    set_ref(textarea_window_get());
    kbd_end();
    refresh();
    return true;
}

static void ref_cb(button_data_t *b) {
    if (st.active) {
        msg_update_text_fmt("End the activation to change the reference");
        return;
    }
    kbd_open = true;
    lv_group_remove_obj(dialog.obj);
    textarea_window_open_w_label(ref_ok_cb, kbd_cancel, "Reference: ");
}

/* "<list n> <lists> <bytes> <total> <retry> <name>" in .update.progress (x6100-field) */
static void update_timer_cb(lv_timer_t *t) {
    FILE     *f = fopen(FIELD_DIR "/.update.progress", "r");
    int       n, lists, retry, len;
    long long done, total;
    char      name[16], text[sizeof(update_text)];
    bool      ok;

    if (!f)
        return;
    ok = fscanf(f, "%d %d %lld %lld %d %15s", &n, &lists, &done, &total, &retry, name) == 6;
    fclose(f);
    if (!ok)
        return;
    len = snprintf(text, sizeof(text), "Updating %s (%d/%d)", name, n, lists);
    if (done > 0 && done == total)   /* downloaded: x6100-field reads it (SOTA: about 2 minutes) */
        len += snprintf(text + len, sizeof(text) - len, ": %.1f MB, reading it...", done / 1e6);
    else if (done > 0 && total > 0)
        len += snprintf(text + len, sizeof(text) - len, ": %.1f / %.1f MB", done / 1e6, total / 1e6);
    else if (done > 0)
        len += snprintf(text + len, sizeof(text) - len, ": %.1f MB", done / 1e6);
    if (retry)
        snprintf(text + len, sizeof(text) - len, ", retry %d of 5", retry);
    if (!strcmp(text, update_text))
        return;
    strcpy(update_text, text);
    if (dialog.run && st.screen == SCR_PROG && !st.active)
        lv_label_set_text(status, text);
    else
        msg_update_text_fmt("%s", text);
}

static void update_done(const char *line) {
    updating = false;
    if (update_timer) {
        lv_timer_del(update_timer);
        update_timer = NULL;
    }
    update_text[0] = 0;
    if (!strncmp(line, "ok", 2)) {
        int         p = 0, s = 0, b = 0, h = 0, w = 0, t = 0, c = 0, m = 0, l = 0, k = 0, a = 0;
        const char *partial = strstr(line, " partial ");

        /* x6100-field's LISTS order; named by programme: the message holds 127 characters (some 120 with six
         * digits of summits, and no commas) */
        sscanf(line, "ok %d %d %d %d %d %d %d %d %d %d %d", &p, &s, &b, &h, &w, &t, &c, &m, &l, &k, &a);
        msg_update_text_fmt("Lists: %d POTA %d SOTA %d WWBOTA %d HOTA %d WWFF %d TOTA %d WCA %d MOTA %d LH "
                            "%d LLOTA %d GMA", p, s, b, h, w, t, c, m, l, k, a);
        if (partial)    /* a list that could not be fetched kept its previous entries */
            msg_schedule_text_ms(6000, "Not updated, kept as it was: %s", partial + 9);
        near_lookup(true);
    } else {
        msg_update_text_fmt("Reference list: %s", line);
    }
    if (dialog.run && st.screen == SCR_PROG && !st.active)
        lv_label_set_text(status, line);
}

static void list_update(void) {
    if (job_start(update_done, HELPER " update --call %s", my_call()[0] ? my_call() : "unknown")) {
        updating = true;
        msg_update_text_fmt("Downloading the reference lists: up to half an hour on a slow WiFi");
        if (dialog.run && st.screen == SCR_PROG && !st.active)
            lv_label_set_text(status, "Downloading the reference lists...");
        if (!update_timer)
            update_timer = lv_timer_create(update_timer_cb, 1000, NULL);
    }
}

static void update_cb(button_data_t *b) {
    list_update();
}

/* Test beacon (#135): on the band chosen on the screen, not on the one the radio is on, and never before the operator
 * listened there: the band's CW frequency is a calling one. The first press only takes the radio there (away from its
 * band to the band's CW frequency, Use band's) to listen; a second press within TB_LISTEN_MS sends. No second press in
 * time, tuned or another mode meanwhile: nothing sent, and the radio stays where it is. After a send away from its band
 * it goes back where it was before the first press once the send is over and the radio receives again: it never moves
 * the radio while it transmits. The timer is its own, as the Bands app and Field Ops may close meanwhile */
#define TB_LISTEN_MS    10000   /* the first press, then the second */
#define TB_SETTLE_MS    1000    /* the move, then the key: the base's band filters and the ATU's network switch, and
                                 * the X6200's base brings its output up again from 0 over about 1 s (PR #140) */

typedef enum { TB_OFF = 0, TB_LISTEN, TB_SETTLE, TB_SEND, TB_BACK } tb_phase_t;

static struct {
    lv_timer_t *timer;
    tb_phase_t  phase;
    int         band;
    int32_t     hz;         /* the radio's frequency while it tests */
    int32_t     back_hz;    /* where it was, 0: it tests there */
    int32_t     back_mode;
    uint64_t    key_at;     /* the move and TB_SETTLE_MS */
    uint64_t    listen_end; /* the first press and TB_LISTEN_MS */
    int         left;       /* the seconds shown */
    const char *why;        /* stopped: why, "" asked */
} tb;

/* Why the radio would not send the test on band, NULL: it would. tx: where it transmits */
static const char *tb_no_tx(int band, int32_t *tx) {
    static char why[112];
    char        no[96];
    int32_t     f;

    *tx = radio_tx_freq();
    f   = *tx < 0 ? -*tx : *tx;     /* a TX shift below 0 Hz */
    if (field_band_of(*tx) != band)     /* split or a TX shift: the other VFO, wherever it is */
        snprintf(why, sizeof(why), "it sends on %.3f MHz (split or TX shift)", f / 1e6);
    else if (cfg_tx_refusal_text(*tx, no, sizeof(no)))     /* receive only, outside the amateur bands (#121) */
        snprintf(why, sizeof(why), "no TX on %s", no);
    else if (radio_no_data())       /* none from the base (#152) */
        snprintf(why, sizeof(why), "no data from the base");
    else
        return NULL;
    return why;
}

/* Over: back where the radio was, unless it was moved meanwhile (the knob, a band key, the Panel, CAT) */
static void tb_end(void) {
    bool listened = tb.phase == TB_LISTEN;  /* nothing sent */
    bool moved    = cparam_i_get(cfg_fg_freq) != tb.hz;
    bool back     = tb.back_hz && !moved && !main_screen_freq_locked();

    lv_timer_del(tb.timer);
    tb.timer = NULL;
    tb.phase = TB_OFF;
    if (back) {
        main_screen_set_freq(tb.back_hz);
        if (cparam_i_get(cfg_cur_mode) != tb.back_mode && !main_screen_mode_locked())
            cparam_i_set(cfg_cur_mode, tb.back_mode);
        LV_LOG_USER("Test beacon: back on %i", (int)tb.back_hz);
    }
    /* Short: the message box shows about 30 characters a line */
    if (listened && !tb.why) {  /* Use band, which says where the radio goes */
        LV_LOG_USER("Test beacon: not sent, Use band");
    } else if (listened) {
        LV_LOG_USER("Test beacon: not sent, stays on %i", (int)cparam_i_get(cfg_fg_freq));
        msg_update_text_fmt("Test beacon not sent%s%s\nThe radio stays on %.4f MHz", tb.why[0] ? ": " : "", tb.why,
                            cparam_i_get(cfg_fg_freq) / 1e6);
    } else if (tb.why && tb.why[0])
        msg_update_text_fmt("Test beacon stopped: %s", tb.why);
    else if (back)
        msg_update_text_fmt("Test beacon %s, back on %.3f MHz", tb.why ? "stopped" : "sent", tb.back_hz / 1e6);
    else
        msg_update_text_fmt("Test beacon %s", tb.why ? "stopped" : "sent: watch who hears you");
}

/* Moved meanwhile (the knob, a band key, Use band, another VFO or mode, the Panel, CAT): the key up, and the radio
 * stays as it was put. Going back after another mode undid it, CW again on the band before, and moved the radio at
 * once, in its break-in delay */
static void tb_stay(const char *why) {
    if (tb.phase == TB_SEND)
        cw_encoder_stop();
    tb.back_hz = 0;
    tb.why     = why;
    tb_end();
}

/* Two lines of about 30 characters: the second counts down and says what the second press does, as one press sent
 * up to v0.3.8 and "Test beacon again sends" read as if it would send by itself (#197). In split the first says where
 * the test goes out, the other VFO: the frequency listened on alone hid that the test keys somewhere nobody listened */
static void tb_listen_msg(void) {
    int32_t tx = radio_tx_freq();

    if (tx == tb.hz)
        msg_update_text_fmt("Listen first: %s, %.3f MHz\nPress again to send: %i s", field_band_name(tb.band),
                            tb.hz / 1e6, tb.left);
    else
        msg_update_text_fmt("Listen: %s %.3f, TX %.3f\nPress again to send: %i s", field_band_name(tb.band),
                            tb.hz / 1e6, (tx < 0 ? -tx : tx) / 1e6, tb.left);
}

/* Tuned or another mode since the test began: it ends there (tb_stay) */
static bool tb_moved(void) {
    bool listening = tb.phase == TB_LISTEN;     /* short: the first of two lines */

    if (cparam_i_get(cfg_fg_freq) != tb.hz)
        tb_stay(listening ? "tuned" : "the radio was tuned");
    else if (!is_cw())
        tb_stay(listening ? "new mode" : "the mode changed");
    else
        return false;
    return true;
}

static void tb_timer_cb(lv_timer_t *t) {
    char    text[64];
    int32_t tx;
    int     left;

    if (tb_moved())
        return;
    switch (tb.phase) {
        case TB_LISTEN:
            if (get_time() >= tb.listen_end) {
                tb_stay("");
                return;
            }
            left = (int)((tb.listen_end - get_time() + 999) / 1000);
            if (left != tb.left) {  /* each second: the message box keeps it for 2 s */
                tb.left = left;
                tb_listen_msg();
            }
            break;
        case TB_SETTLE:
            if (get_time() < tb.key_at)
                return;
            /* As it was when asked: in the meantime something may have keyed the radio or set split */
            if (radio_get_state() != RADIO_RX || cw_encoder_state() != CW_ENCODER_IDLE)
                tb.why = "the radio is busy";
            else
                tb.why = tb_no_tx(tb.band, &tx);
            if (tb.why) {
                tb.phase = TB_BACK;
                return;
            }
            snprintf(text, sizeof(text), "TEST DE %s %s %s", my_call(), my_call(), my_call());
            cw_encoder_send(text, false);
            tb.phase = TB_SEND;
            break;
        case TB_SEND:
            if (cw_encoder_state() == CW_ENCODER_IDLE)
                tb.phase = TB_BACK;
            break;
        case TB_BACK:
            /* The break-in delay, or another TX: the move waits for the receiver */
            if (radio_get_state() == RADIO_RX)
                tb_end();
            break;
        default:
            break;
    }
}

void dialog_field_test_beacon(int band) {
    int32_t     here, mode, f, tx, back_hz = 0, back_mode = 0;
    const char *why;

    if (tb.phase == TB_LISTEN && tb_moved())    /* tuned just now, before the timer saw it */
        return;
    if (tb.phase == TB_LISTEN && band == tb.band) {     /* the second press: it sends there */
        tx       = radio_tx_freq();
        tb.phase = TB_SETTLE;
        LV_LOG_USER("Test beacon: %s, sending on %i", field_band_name(band), (int)tx);
        msg_update_text_fmt("Test beacon on %s, %.3f MHz", field_band_name(band), (tx < 0 ? -tx : tx) / 1e6);
        return;
    }
    if (tb.phase == TB_LISTEN) {    /* another band chosen meanwhile: it listens there instead, the way back kept */
        back_hz   = tb.back_hz ? tb.back_hz : tb.hz;
        back_mode = tb.back_mode;
        lv_timer_del(tb.timer);
        tb.timer = NULL;
        tb.phase = TB_OFF;
    } else if (tb.phase != TB_OFF) {    /* again while it sends: stops it, and back */
        if (tb.phase == TB_SEND)
            cw_encoder_stop();
        if (!tb.why)
            tb.why = "";
        tb.phase = TB_BACK;
        return;
    }
    here = cparam_i_get(cfg_fg_freq);
    mode = cparam_i_get(cfg_cur_mode);
    f    = here;
    if (band < 0 || band >= FIELD_RBN_BANDS)
        return;
    if (!my_call()[0]) {
        msg_update_text_fmt("Set your callsign in Settings");
        return;
    }
    if (!is_cw()) {
        msg_update_text_fmt("Test beacon: switch to CW first");
        return;
    }
    if (cw_encoder_state() != CW_ENCODER_IDLE) {    /* MSG > CW sending, or a beacon in its pause or before its start */
        msg_update_text_fmt("Test beacon: a CW message or beacon is on (MSG > CW)");
        return;
    }
    if (radio_get_state() != RADIO_RX) {
        msg_update_text_fmt("Test beacon: the radio is transmitting");
        return;
    }
    if (radio_no_data()) {      /* none from the base (#152): before the dial moves, as QRSS */
        msg_update_text_fmt("Test beacon on %s: no data from the base", field_band_name(band));
        return;
    }
    if (field_band_of(here) != band) {
        if (main_screen_freq_locked() || main_screen_band_locked()) {
            msg_update_text_fmt("Test beacon on %s: the frequency is locked", field_band_name(band));
            return;
        }
        main_screen_set_freq(field_band_freq(band, true, band_plan_region()));
        f = cparam_i_get(cfg_fg_freq);
        /* The band's own mode came with it: the test goes in the CW or CW-R the radio was in */
        if (cparam_i_get(cfg_cur_mode) != mode && !main_screen_mode_locked())
            cparam_i_set(cfg_cur_mode, mode);
        why = cparam_i_get(cfg_cur_mode) != mode ? "the mode is locked" : tb_no_tx(band, &tx);
        if (why) {
            main_screen_set_freq(here);
            if (cparam_i_get(cfg_cur_mode) != mode && !main_screen_mode_locked())
                cparam_i_set(cfg_cur_mode, mode);
            msg_update_text_fmt("Test beacon on %s: %s", field_band_name(band), why);
            return;
        }
        tb.back_hz = here;
        LV_LOG_USER("Test beacon: %s on %i, from %i", field_band_name(band), (int)f, (int)here);
    } else {
        why = tb_no_tx(band, &tx);
        if (why) {
            msg_update_text_fmt("Test beacon on %s: %s", field_band_name(band), why);
            return;
        }
        tb.back_hz = 0;
    }
    tb.band      = band;
    tb.hz        = f;
    tb.back_mode = mode;
    tb.why       = NULL;
    tb.key_at    = get_time() + (tb.back_hz ? TB_SETTLE_MS : 0);
    if (back_hz) {
        tb.back_hz   = back_hz;
        tb.back_mode = back_mode;
    }
    /* Only there to listen: the second press sends */
    tb.listen_end = get_time() + TB_LISTEN_MS;
    tb.left       = TB_LISTEN_MS / 1000;
    tb.phase      = TB_LISTEN;
    tb.timer      = lv_timer_create(tb_timer_cb, 100, NULL);
    tb_listen_msg();
}

static void beacon_cb(button_data_t *b) {
    dialog_field_test_beacon(sel);
}

void dialog_field_tune_band(int band) {
    if (band < 0 || band >= FIELD_RBN_BANDS)
        return;
    if (main_screen_freq_locked()) {
        msg_update_text_fmt("The frequency is locked");
        return;
    }
    /* During a test: the band to stay on. On the band tested the frequency is the test's, so the test took it for no
     * move, sent on and went back to the band before. Only listening: nothing to say, Use band says where it goes */
    if (tb.phase != TB_OFF)
        tb_stay(tb.phase == TB_LISTEN ? NULL : "Use band");
    int32_t mode = cparam_i_get(cfg_cur_mode);
    bool    cw   = is_cw();
    int32_t f    = field_band_freq(band, cw, band_plan_region());

    main_screen_set_freq(f);
    /* The band brought its own mode: in CW the CW or CW-R the radio was in, else the frequency's sideband (USB on
     * 60 m). From CW, 15 m last left in USB gave its CW frequency in USB */
    mode = cw ? mode : cfg_default_mode(f);
    if (cparam_i_get(cfg_cur_mode) != mode && !main_screen_mode_locked())
        cparam_i_set(cfg_cur_mode, mode);
    msg_update_text_fmt("%s: %.3f MHz", field_band_name(band), f / 1e6);
}

static void tune_cb(button_data_t *b) {
    dialog_field_tune_band(sel);
}

static void qrz_done(const char *line) {
    int  sent = 0, dup = 0, bad = 0;
    char reason[80] = "";

    if (sscanf(line, "ok %d %d %d %79[^\n]", &sent, &dup, &bad, reason) >= 2) {
        snprintf(st.upload, sizeof(st.upload), "%d sent, %d already there, %d refused", sent, dup, bad);
        msg_update_text_fmt("QRZ: %d sent, %d already there%s", sent, dup, bad ? ", some refused" : "");
        if (bad)    /* QRZ took the others; the first reason it gave */
            msg_schedule_text_ms(6000, "QRZ refused %d: %s", bad, reason);
    }
    else if (!strcmp(line, "error no QRZ key")) {
        /* the message holds 127 characters: the notice goes in two steps */
        strcpy(st.upload, "No QRZ profile");
        msg_update_text_fmt("No QRZ profile: add it on the web page, Field Ops");
        msg_schedule_text_ms(8000, "Uploading needs a QRZ.com Logbook API key, which QRZ.com only gives with a paid "
                                   "QRZ.com subscription (XML level or higher).");
    } else {
        strcpy(st.upload, "Unconfirmed");
        msg_update_text_fmt("QRZ: %s", line);
    }
    state_save();
}

static void qrz_cb(button_data_t *b) {
    if (!st.log[0] || access(st.log, R_OK) != 0) {
        msg_update_text_fmt("No log to upload");
        return;
    }
    if (job_start(qrz_done, HELPER " qrz-upload '%s'", st.log)) {
        strcpy(st.upload, "Sending");
        state_save();
        msg_update_text_fmt("Uploading the log to QRZ...");
    }
}

/* The QRZ Logbook profiles (qrz.conf, written on the web page: call1/key1 .. call3/key3, active=N;
 * an old single key= is profile 1). The button shows the active one and turns to the next with a key. */
#define QRZ_PROFILES 3
#define QRZ_CONF     FIELD_DIR "/qrz.conf"

typedef struct {
    int  active;
    char call[QRZ_PROFILES][20];
    bool key[QRZ_PROFILES];
} qrz_conf_t;

static void qrz_conf_read(qrz_conf_t *c) {
    char  line[256];
    bool  legacy = false;
    FILE *f = fopen(QRZ_CONF, "r");

    memset(c, 0, sizeof(*c));
    c->active = 1;
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *v = strchr(line, '=');
        int   n;

        if (!v) continue;
        *v++ = 0;
        v[strcspn(v, "\r\n")] = 0;
        if (!strcmp(line, "active"))
            c->active = atoi(v);
        else if (!strcmp(line, "key"))
            legacy = *v != 0;
        else if (sscanf(line, "call%d", &n) == 1 && n >= 1 && n <= QRZ_PROFILES)
            snprintf(c->call[n - 1], sizeof(c->call[0]), "%s", v);
        else if (sscanf(line, "key%d", &n) == 1 && n >= 1 && n <= QRZ_PROFILES)
            c->key[n - 1] = *v != 0;
    }
    fclose(f);
    if (legacy && !c->key[0] && !c->key[1] && !c->key[2]) c->key[0] = true;
    if (c->active < 1 || c->active > QRZ_PROFILES || !c->key[c->active - 1]) {
        c->active = 0;
        for (int i = 0; i < QRZ_PROFILES && !c->active; i++)
            if (c->key[i]) c->active = i + 1;
    }
}

/* active=N replaced (or added), the rest of the file as it is */
static bool qrz_conf_set_active(int active) {
    char  lines[16][256];
    int   n = 0;
    bool  seen = false;
    FILE *f = fopen(QRZ_CONF, "r");

    if (!f) return false;
    while (n < 16 && fgets(lines[n], sizeof(lines[0]), f)) {
        if (!strncmp(lines[n], "active=", 7)) {
            if (seen) continue;
            snprintf(lines[n], sizeof(lines[0]), "active=%d\n", active);
            seen = true;
        }
        n++;
    }
    fclose(f);
    f = fopen(QRZ_CONF ".tmp", "w");
    if (!f) return false;
    if (!seen) fprintf(f, "active=%d\n", active);
    for (int i = 0; i < n; i++) fputs(lines[i], f);
    fclose(f);
    return rename(QRZ_CONF ".tmp", QRZ_CONF) == 0;
}

static const char *qrz_prof_label(void) {
    static char s[32];
    qrz_conf_t  c;

    qrz_conf_read(&c);
    if (!c.active)
        snprintf(s, sizeof(s), "QRZ:\nnone");
    else if (c.call[c.active - 1][0])
        snprintf(s, sizeof(s), "QRZ:\n%s", c.call[c.active - 1]);
    else
        snprintf(s, sizeof(s), "QRZ:\nprofile %d", c.active);
    return s;
}

static void qrz_prof_cb(button_data_t *b) {
    qrz_conf_t c;
    int        n = 0, next = 0;

    qrz_conf_read(&c);
    for (int i = 0; i < QRZ_PROFILES; i++) n += c.key[i];
    if (n == 0) {
        msg_update_text_fmt("No QRZ profile: add it on the web page, Field Ops");
        return;
    }
    if (n == 1) {
        msg_update_text_fmt("Only one QRZ profile");
        return;
    }
    for (int i = 1; i <= QRZ_PROFILES && !next; i++) {
        int k = (c.active - 1 + i) % QRZ_PROFILES;
        if (c.key[k]) next = k + 1;
    }
    if (!qrz_conf_set_active(next)) {
        msg_update_text_fmt("QRZ profile not saved");
        return;
    }
    msg_update_text_fmt("QRZ profile: %s", c.call[next - 1][0] ? c.call[next - 1] : "no callsign");
    buttons_refresh(b);
}

/* Keys, touch and timer */

/* MFK press or Enter: open the tile, take the reference, tune the band */
static void press(void) {
    if (kbd_open)
        return;
    if (st.screen == SCR_HOME) {
        home_open(sel);
    } else if (st.screen == SCR_PROG && !st.active && st.prog == 'N') {
        if (nota_take())        /* the row opens in its own programme */
            show(SCR_PROG);
    } else if (st.screen == SCR_PROG && !st.active && sel < near_n && near_prog == st.prog) {
        st.ref      = near[sel];
        st.have_ref = true;
        state_save();
        prog_info_update();
    } else if (st.screen == SCR_BANDS) {
        tune_cb(NULL);
    } else if (st.screen == SCR_MAPS && maps_view == MV_PLAN) {
        maps_go_cb(NULL);
    }
}

static void click_cb(lv_event_t *e) {
    lv_indev_t *indev = lv_indev_get_act();
    bool        mfk   = indev && lv_indev_get_type(indev) == LV_INDEV_TYPE_ENCODER;   /* the MFK press, not a tap */

    if (mfk && cq_level_adj) {
        cq_level_cb(NULL);
    } else if (mfk && act_freq) {
        main_screen_mfk(0);
        chips_update();
    } else {
        press();
    }
}

static void row_click_cb(lv_event_t *e) {
    list_select((int)(intptr_t)lv_event_get_user_data(e));
    press();
}

static void key_cb(lv_event_t *e) {
    uint32_t key = *((uint32_t *)lv_event_get_param(e));

    if (kbd_open)
        return;
    if (cq_level_adj) {
        switch (key) {
            case LV_KEY_UP:
            case LV_KEY_LEFT:
            case KEY_VOL_LEFT_EDIT:
            case KEY_VOL_LEFT_SELECT:
                cq_level_change(-1);
                return;
            case LV_KEY_DOWN:
            case LV_KEY_RIGHT:
            case KEY_VOL_RIGHT_EDIT:
            case KEY_VOL_RIGHT_SELECT:
                cq_level_change(1);
                return;
            case LV_KEY_ENTER:
            case LV_KEY_ESC:
                cq_level_cb(NULL);
                return;
        }
    }
    switch (key) {
        case KEY_VOL_PRESS:
        case LV_KEY_ESC:   /* as on the main screen (Back and Radio leave) */
            main_screen_vol_press();
            break;
        case LV_KEY_UP:
        case LV_KEY_LEFT:
            if (act_freq)   /* the activation has no list: MFK as on the main screen */
                main_screen_mfk(-1);
            else if (st.screen == SCR_HOME)
                home_select(sel - 1);
            else
                list_select(sel - 1);
            break;
        case LV_KEY_DOWN:
        case LV_KEY_RIGHT:
            if (act_freq)
                main_screen_mfk(1);
            else if (st.screen == SCR_HOME)
                home_select(sel + 1);
            else
                list_select(sel + 1);
            break;
        case LV_KEY_ENTER:
            if (act_freq)
                main_screen_mfk(0);
            else
                press();
            break;
        /* VOL as on the main screen: volume, squelch, RF gain... with its label over the screen */
        case KEY_VOL_LEFT_EDIT:
            vol_update(-1);
            break;
        case KEY_VOL_RIGHT_EDIT:
            vol_update(1);
            break;
        case KEY_VOL_LEFT_SELECT:
            vol_change_ctrl(-1);
            break;
        case KEY_VOL_RIGHT_SELECT:
            vol_change_ctrl(1);
            break;
    }
    chips_update();
}

/* A QSO edited or deleted from the phone rewrites the log: read it again, so the count, the last call
 * and the logbook follow. */
static void log_watch(void) {
    static char        seen_log[sizeof(st.log)];
    static struct stat seen;
    struct stat        sb;

    if (!st.log[0])
        return;
    if (stat(st.log, &sb) != 0)
        memset(&sb, 0, sizeof(sb));   /* deleted: no QSOs */
    if (!strcmp(seen_log, st.log) && sb.st_size == seen.st_size && sb.st_mtim.tv_sec == seen.st_mtim.tv_sec &&
        sb.st_mtim.tv_nsec == seen.st_mtim.tv_nsec)
        return;
    bool first = strcmp(seen_log, st.log) != 0;
    snprintf(seen_log, sizeof(seen_log), "%s", st.log);
    seen = sb;
    if (first)
        return;   /* read where the log is opened or written */
    log_load();
    if (dialog.run && (st.screen == SCR_LOG || act_freq))
        refresh();
}

/* Units changed with the app open (from Settings on the web): the reference list's title and distances, the tile
 * hint and the map change together and in place. Nothing is built again: the selected row, the scroll position and
 * the map's view stay */
static void units_follow(void) {
    if (units_us(false) == shown_mi) return;
    const char *hint = ref_hint();      /* as the status line may show it, in the units of before */
    bool        hinted = status && !strcmp(lv_label_get_text(status), i18n_tr(hint));

    units_take();
    if (list && dist_head) lv_label_set_text(lv_obj_get_child(dist_head, 1), shown_mi ? "MI" : "KM");
    for (int k = 0; list && dist_rows && k < rows_n && k < near_n; k++) {
        char dist[16];

        units_dist_num(dist, sizeof(dist), near[k].km, 1, shown_mi);
        lv_label_set_text(lv_obj_get_child(lv_obj_get_child(list, k), 1), dist);
    }
    if (hinted) lv_label_set_text(status, ref_hint());
    prog_info_update();
    if (map_obj) map_fill();
}

static void timer_cb(lv_timer_t *t) {
    static int  ticks;
    double      lat, lon;
    const char *src;
    int         age;
    time_t      now = time(NULL);
    struct tm   tm;

    localtime_r(&now, &tm);
    position(&lat, &lon, &src, &age);
    lv_label_set_text(head_right, src[0] ? src : "NO POS");
    units_follow();
    /* The 12-hour clock (#54): the AM or PM in a small label after the big digits, which move left for it */
    const char *ampm;
    int         h    = clock_hour(tm.tm_hour, &ampm);
    bool        am12 = ampm[0] != 0;

    lv_label_set_text_fmt(head_clock, am12 ? "%d:%02d" : "%02d:%02d", h, tm.tm_min);
    lv_obj_set_x(head_clock, am12 ? 670 - HEAD_AMPM_W : 670);
    lv_label_set_text(head_ampm, ampm + am12);
    /* Green: a real position (GPS, phone); yellow: the locator square */
    lv_obj_set_style_bg_color(head_dot, !src[0] ? TC(err) : !strcmp(src, "QTH") ? TC(warn) : TC(ok), 0);
    if (end_armed && now - end_armed_at > 4) {
        end_armed = false;
        buttons_refresh(&b_act);
    }
    if (spot_armed && now - spot_armed_at > 4) {
        spot_armed = false;
        buttons_refresh(&b_spot);
    }
    if (map_obj) {
        /* the map follows the position; within 50 m of the reference the status line says so */
        const field_ref_t *t = map_target();
        double             mlat, mlon;
        int                macc;
        bool here = t && !st.active && map_me(&mlat, &mlon, &macc) && qth_pos_dist(mlat, mlon, t->lat, t->lon) < 0.05;

        map_fill();
        if (ticks % 5 == 0)
            prog_info_update();
        if (here != map_on_site && status && !updating) {
            map_on_site = here;
            lv_label_set_text(status, here ? "You are there: Start to activate it" : ref_hint());
        }
    }
    maps_tick(now);
    maps_badge(head_maps);
    if (sotamat_active()) sm_poll(false);
    msg_voice_poll(false);
    log_watch();
    chips_update();   /* the app or the radio's own keys may change them too */
    buttons_refresh(&b_reccq);   /* a recording stops by itself at 60 s */
    ticks++;
    if (act_freq) {
        act_update();
    } else if (st.screen == SCR_PROG) {
        prog_info_update();
        if (ticks % 10 == 0)
            near_lookup(false);
    } else if (st.screen == SCR_CONTESTS && contests_change && now >= contests_change) {
        contests_fill(now);
    } else if (st.screen == SCR_BANDS && ticks % 5 == 0 && list) {
        int keep = sel;
        bands_fill();
        list_select(keep);
    }
}

static void construct_cb(lv_obj_t *parent) {
    lv_coord_t h = BOARD_DISP_H - BUTTONS_H;

    ensure_state();
    dialog.obj = dialog_init(parent);
    /* The whole screen above the buttons */
    lv_obj_set_pos(dialog.obj, 0, 0);
    lv_obj_set_size(dialog.obj, W, h);
    lv_obj_set_style_radius(dialog.obj, 0, 0);
    lv_obj_set_style_border_width(dialog.obj, 0, 0);
    lv_obj_set_style_bg_color(dialog.obj, TC(bg), 0);
    lv_obj_set_style_bg_opa(dialog.obj, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(dialog.obj, 0, 0);
    lv_obj_move_foreground(dialog.obj);

    lv_obj_t *head = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, W, HEAD_H);
    lv_obj_set_style_bg_color(head, TC(bar), 0);
    lv_obj_set_style_bg_grad_color(head, TC(bar_grad), 0);
    lv_obj_set_style_bg_grad_dir(head, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(head, LV_OPA_COVER, 0);
    lv_obj_set_style_border_side(head, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(head, 1, 0);
    lv_obj_set_style_border_color(head, TC(panel_border), 0);
    lv_obj_clear_flag(head, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *x = label(head, VF(26), TC(text), 14, 9, 0);
    lv_label_set_text(x, BOARD_NAME);
    head_icon  = NULL;
    title      = label(head, VF(24), TC(text), 104, 10, 440);
    head_dot   = dot(head, 556, 17, 12, TC(err));
    head_right = label(head, VF(22), TC(text), 572, 11, 100);
    head_clock = label(head, VF(38), TC(text), 670, 4, 118);   /* big: read at a glance outdoors */
    lv_obj_set_style_text_align(head_clock, LV_TEXT_ALIGN_RIGHT, 0);
    head_ampm  = label(head, VF(22), TC(text), 788 - HEAD_AMPM_W + 4, 17, HEAD_AMPM_W - 4);
    /* a map download running: its share, wherever Field Ops is (maps_badge) */
    head_maps  = label(head, VF(20), lv_color_black(), 430, 10, 0);
    lv_obj_set_style_bg_color(head_maps, lv_color_mix(TC(ok), TC(vfo), LV_OPA_50), 0);
    lv_obj_set_style_bg_opa(head_maps, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(head_maps, 5, 0);
    lv_obj_set_style_pad_hor(head_maps, 8, 0);
    lv_obj_set_style_pad_ver(head_maps, 2, 0);
    lv_obj_add_flag(head_maps, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_text_align(head_ampm, LV_TEXT_ALIGN_RIGHT, 0);

    body = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(body);
    lv_obj_set_pos(body, 0, HEAD_H);
    body_h = h - HEAD_H;
    lv_obj_set_size(body, W, body_h);
    lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    status = label(dialog.obj, VF(20), TC(text_dim), 14, h - STATUS_H + 4, W - 28);
    lv_label_set_long_mode(status, LV_LABEL_LONG_SCROLL_CIRCULAR);   /* one line: a long hint scrolls, never under the buttons */
    chip_create(&chips[0], "VOL", h - STATUS_H + 1);
    chip_create(&chips[1], "MFK", h - STATUS_H + 1);

    lv_group_add_obj(keyboard_group, dialog.obj);
    lv_obj_add_event_cb(dialog.obj, key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(dialog.obj, click_cb, LV_EVENT_CLICKED, NULL);
    lv_group_focus_obj(dialog.obj);
    lv_group_set_editing(keyboard_group, true);

    if (my_call()[0])
        field_rbn_start(my_call());
    kbd_open = false;
    show(st.screen);
    timer_cb(NULL);
    timer = lv_timer_create(timer_cb, 1000, NULL);
}

static void destruct_cb(void) {
    cq_level_adj = false;
    if (sm_box) sm_page(false);
    msg_voice_poll(true);   /* never leaves a recording open or the radio keyed */
    if (kbd_open) {
        textarea_window_close();
        kbd_open = false;
    }
    if (timer) {
        lv_timer_del(timer);
        timer = NULL;
    }
    /* Not on the phone's data while out of Field Ops; the activity of the last minutes stays */
    field_rbn_stop();
    state_save();
    list      = NULL;
    dist_head = NULL;
    dist_rows = false;
    info_ref  = NULL;
    act_freq  = NULL;
    head_icon = NULL;
    home_row  = NULL;
    map_drop();
}
