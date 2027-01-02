// SPDX-License-Identifier: LGPL-2.1-or-later
//
// Xiegu X6100 LVGL GUI - NavTex app: NAVTEX / SITOR-B messages, kept and put into French or English with rules (navtex/),
// and DSC (ITU-R M.493, receive only) on the same demodulator
//
// Copyright (c) 2026 Giovanni Ricciardi IU1WXY
//
// NAVTEX has four views, one step apart: the list of messages (newest heard first), a message (its French or English,
// chosen on the message's "Text:" button, or its original), its positions on the map, and the live text as it is decoded. The MFK turned goes to the next line,
// text or point; pressed, it opens (list, message, map); the VOL press goes one step back; the main knob tunes,
// except on the map, where it zooms. A message that comes while reading shows as "n new" over the list: the screen
// never moves by itself. Search goes round the frequencies, those that gave messages first, 15 s on each, and stays
// on the first one where characters are read; receive only, any key stops it.

#define _GNU_SOURCE   /* strcasestr */
#include "navtex_window.h"
#include "board.h"
#include "navtex/sitorb.h"
#include "navtex/dsc.h"
#include "navtex/navmsg.h"
#include "navtex/navstore.h"
#include "navtex/navfu.h"
#include "navtex/navtr.h"
#include "navtex_map.h"
#include "ft8/decode_list.h"
#include "flags.h"
#include "cJSON.h"
#include "app_window.h"
#include "gui_styles.h"
#include "theme.h"
#include "button_bar.h"
#include "key_input.h"
#include "radio.h"          /* radio_change_vol */
#include "freq_list.h"
#include "freq_strip.h"
#include "app_frame.h"
#include "cfg/cfg_api.h"
#include "dsp.h"
#include "gui_events.h"
#include "msg_box.h"
#include "voice.h"
#include "voice_text.h"
#include "i18n.h"
#include "station.h"
#include "qth/qth.h"

#include <pthread.h>        /* rx_lock */
#include <stdio.h>          /* snprintf, the Save file */
#include <stdlib.h>         /* free */
#include <string.h>         /* memcpy, strcmp */
#include <sys/stat.h>
#include <time.h>

#define NAVTEX_SAVE_DIR BOARD_DATA "/navtex"   /* navtex-YYYYMMDD-HHMMSS.txt, on the web Files page (idea from 1KO125) */
#define NAVTEX_STORE    NAVTEX_SAVE_DIR "/messages.txt"   /* the messages kept (navtex/navstore.h) */
#define NAVTEX_AUTO     NAVTEX_SAVE_DIR "/auto.txt"       /* the Pi's machine translation (tools/navtex_tr/navauto.c) */
#define NAVTEX_LANG     NAVTEX_SAVE_DIR "/lang"           /* "fr" or "en": the messages translated into (the Pi reads it) */

#define TEXT_SIZE   65536   /* the text on screen; whole lines go from the top when it is full */
#define RX_CHARS    512     /* characters waiting for the UI timer */
#define UI_TICK_MS  50
#define SCROLL_PX   36      /* one MFK step */

#define ROWS        4       /* messages on the list's screen */
#define STRIP_H     30      /* the line over the list, the message, the map */
#define SYNC_MS     3000    /* characters read within that: the signal is being read */
#define SEARCH_MS   15000   /* each frequency, searching */
#define SEARCH_SETTLE_MS 1500   /* after tuning, before characters count */
#define SEARCH_CHARS 8      /* read that many: found */

#define DSC_ROWS_MAX 100
#define DSC_PENDING_MAX 8
#define DSC_REPEAT_S 120      /* a distress alert is repeated: the same call again within this is skipped */

static navtex_decoder_t *decoder;

/* What the audio thread hands over (under rx_lock): characters, and DSC calls */
static pthread_mutex_t rx_lock = PTHREAD_MUTEX_INITIALIZER;
static char            rx_chars[RX_CHARS];
static size_t          rx_nchars;

/* DSC: the mode, and the calls from the audio thread (under rx_lock) to the UI */
static volatile bool dsc_mode = false;
static volatile bool dsc_reset = true;
static dsc_rx_t dsc_rx;
static dsc_call_t dsc_pending[DSC_PENDING_MAX];
static int dsc_npending = 0;
static lv_obj_t *dsc_list = NULL;
static lv_font_t dsc_font;    /* sony_18 with Montserrat behind it for the degree sign and the arrow */

/* NAVTEX text, a plain C string for the label */
static char   screen_text[TEXT_SIZE];
static size_t screen_len;
static bool   follow;         /* the view stays on the newest line */

/* The messages */
typedef enum { V_LIST, V_MSG, V_MAP, V_LIVE } view_t;

static navstore_t   *store;
static navmsg_asm_t *assem;
static int32_t       asm_freq;        /* the signal's frequency the assembler collects on */
static view_t        view_now = V_LIST;
static navent_t     *sel_e;           /* the message selected in the list, open in the message and the map */
static navent_t     *top_e;           /* the first row of the list */
static int           new_count;       /* come in above the list's top since it was last there */
static bool          orig_only;       /* the message in its original */
static uint32_t      last_char_ms;    /* the last character read */
static bool          have_me;
static double        my_lat, my_lon;

/* Search */
static bool     searching;
static int      search_order[32], search_n, search_at;
static uint32_t search_t0;
static int      search_chars;

static lv_obj_t   *body;
static lv_obj_t   *scroll;            /* the live text (and DSC's list) */
static lv_obj_t   *label;
static lv_obj_t   *strip, *strip_left, *strip_badge, *strip_dot, *strip_right;
static lv_obj_t   *list_box;
static struct {
    lv_obj_t *obj, *kind, *time, *dot, *title, *sub, *km, *st;
} rows[ROWS];
static lv_obj_t   *msg_box, *msg_title, *msg_badges, *msg_info, *msg_text;
static lv_obj_t   *map_obj, *map_info;
static lv_coord_t  body_w, body_h;
static lv_timer_t *ui_timer;
static app_frame_t frame;

static void app_open(lv_obj_t *parent);
static void app_close(void);
static void audio_in(unsigned int n, float *samples);
static void rotary_cb(int32_t diff);
static bool rotary_only(void);
static void body_key_cb(lv_event_t *e);
static void body_press_cb(lv_event_t *e);
static void page_cb(button_data_t *data);
static void freq_cb(button_data_t *data);
static void mode_cb(button_data_t *data);
static void clear_btn_cb(button_data_t *btn);
static void close_btn_cb(button_data_t *btn);
static void save_cb(button_data_t *data);
static void open_cb(button_data_t *data);
static void live_cb(button_data_t *data);
static void search_cb(button_data_t *data);
static void list_cb(button_data_t *data);
static void prev_cb(button_data_t *data);
static void next_cb(button_data_t *data);
static void orig_cb(button_data_t *data);
static void map_cb(button_data_t *data);
static void point_prev_cb(button_data_t *data);
static void point_next_cb(button_data_t *data);
static void zoom_out_cb(button_data_t *data);
static void zoom_in_cb(button_data_t *data);
static const char *mode_label(void);
static const char *page1_label(void);
static const char *page2_label(void);
static const char *search_label(void);
static const char *orig_label(void);
static void        lang_load(void);
static void view_set(view_t v);
static void search_stop(const char *why);
static void strip_update(void);

/* NAVTEX: the list (two pages), the message, the map, the live text; DSC: as before, two pages */
static button_data_t btn_page   = {.type = BTN_TEXT_FN, .label_fn = page1_label, .press = page_cb, .hold = page_cb};
static button_data_t btn_freq   = {.type = BTN_TEXT, .label = "Freq.", .press = freq_cb};
static button_data_t btn_mode   = {.type = BTN_TEXT_FN, .label_fn = mode_label, .press = mode_cb};
static button_data_t btn_clear  = {.type = BTN_TEXT, .label = "Clear", .press = clear_btn_cb};
static button_data_t btn_close  = {.type = BTN_TEXT, .label = "Close", .press = close_btn_cb};
static button_data_t btn_page_2 = {.type = BTN_TEXT_FN, .label_fn = page2_label, .press = page_cb, .hold = page_cb};
static button_data_t btn_save   = {.type = BTN_TEXT, .label = "Save", .press = save_cb};
static button_data_t btn_open   = {.type = BTN_TEXT, .label = "Open", .press = open_cb};
static button_data_t btn_live   = {.type = BTN_TEXT, .label = "Live\ntext", .press = live_cb};
static button_data_t btn_search = {.type = BTN_TEXT_FN, .label_fn = search_label, .press = search_cb};
static button_data_t btn_list   = {.type = BTN_TEXT, .label = "List", .press = list_cb};
static button_data_t btn_prev   = {.type = BTN_TEXT, .label = "Prev", .press = prev_cb};
static button_data_t btn_next   = {.type = BTN_TEXT, .label = "Next", .press = next_cb};
static button_data_t btn_orig   = {.type = BTN_TEXT_FN, .label_fn = orig_label, .press = orig_cb};
static button_data_t btn_map    = {.type = BTN_TEXT, .label = "Map", .press = map_cb};
static button_data_t btn_back   = {.type = BTN_TEXT, .label = "Message", .press = open_cb};
static button_data_t btn_pt_prev = {.type = BTN_TEXT, .label = "Prev\npoint", .press = point_prev_cb};
static button_data_t btn_pt_next = {.type = BTN_TEXT, .label = "Next\npoint", .press = point_next_cb};
static button_data_t btn_zoom_out = {.type = BTN_TEXT, .label = "Zoom -", .press = zoom_out_cb};
static button_data_t btn_zoom_in  = {.type = BTN_TEXT, .label = "Zoom +", .press = zoom_in_cb};
static button_data_t btn_list_2 = {.type = BTN_TEXT, .label = "List", .press = list_cb};
static button_data_t btn_freq_2 = {.type = BTN_TEXT, .label = "Freq.", .press = freq_cb};
static button_data_t btn_search_2 = {.type = BTN_TEXT_FN, .label_fn = search_label, .press = search_cb};
static button_data_t btn_clear_2 = {.type = BTN_TEXT, .label = "Clear", .press = clear_btn_cb};
static button_data_t btn_save_2 = {.type = BTN_TEXT, .label = "Save", .press = save_cb};

static buttons_page_t page_1 = {.items = {&btn_page, &btn_freq, &btn_open, &btn_live, &btn_close}};
static buttons_page_t page_2 = {.items = {&btn_page_2, &btn_search, &btn_mode, &btn_save, &btn_clear}};
static buttons_page_t page_msg = {.items = {&btn_list, &btn_prev, &btn_next, &btn_orig, &btn_map}};
static buttons_page_t page_map = {.items = {&btn_back, &btn_pt_prev, &btn_pt_next, &btn_zoom_out, &btn_zoom_in}};
static buttons_page_t page_live = {.items = {&btn_list_2, &btn_freq_2, &btn_search_2, &btn_clear_2, &btn_save_2}};
/* DSC */
static button_data_t btn_dpage   = {.type = BTN_TEXT_FN, .label_fn = page1_label, .press = page_cb, .hold = page_cb};
static button_data_t btn_dpage_2 = {.type = BTN_TEXT_FN, .label_fn = page2_label, .press = page_cb, .hold = page_cb};
static button_data_t btn_dfreq   = {.type = BTN_TEXT, .label = "Freq.", .press = freq_cb};
static button_data_t btn_dmode   = {.type = BTN_TEXT_FN, .label_fn = mode_label, .press = mode_cb};
static button_data_t btn_dclear  = {.type = BTN_TEXT, .label = "Clear", .press = clear_btn_cb};
static button_data_t btn_dclose  = {.type = BTN_TEXT, .label = "Close", .press = close_btn_cb};
static button_data_t btn_dsave   = {.type = BTN_TEXT, .label = "Save", .press = save_cb};
static buttons_page_t page_dsc_1 = {.items = {&btn_dpage, &btn_dfreq, &btn_dmode, &btn_dclear, &btn_dclose}};
static buttons_page_t page_dsc_2 = {.items = {&btn_dpage_2, &btn_dsave, NULL, NULL, NULL}};

static dialog_t dialog = {.construct_cb = app_open, .destruct_cb = app_close, .audio_cb = audio_in,
                          .rotary_cb = rotary_cb, .rotary_only = rotary_only,
                          .btn_page = &page_1, .restore_radio = true};

dialog_t *dialog_navtex = &dialog;     /* the APP menu opens it */

/* Official NAVTEX frequencies, plus the HF MSI ones (same SITOR-B mode), then the
 * MF/HF DSC distress and safety channels (DSC mode, NAVTEX_N on).
 * The decoder is centred on 1000 Hz: B (0) is the higher tone, Y (1) the lower. */
#define NAVTEX_N 13
#define DSC_N    7
static const freq_list_item_t navtex_freqs[NAVTEX_N + DSC_N] = {
    { .group = "NAVTEX" },
    { .freq_hz = 518000,   .name = "NAVTEX",    .note = "International, English" },
    { .freq_hz = 490000,   .name = "NAVTEX",    .note = "National, local language" },
    { .freq_hz = 4209500,  .name = "NAVTEX HF", .note = "Tropical areas" },
    { .group = "HF MSI (NBDP)" },
    { .freq_hz = 4210000,  .name = "HF MSI" },
    { .freq_hz = 6314000,  .name = "HF MSI" },
    { .freq_hz = 8416500,  .name = "HF MSI" },
    { .freq_hz = 12579000, .name = "HF MSI" },
    { .freq_hz = 16806500, .name = "HF MSI" },
    { .freq_hz = 19680500, .name = "HF MSI" },
    { .freq_hz = 22376000, .name = "HF MSI" },
    { .freq_hz = 26100500, .name = "HF MSI" },
    { .group = "DSC distress / safety" },
    { .freq_hz = 2187500,  .name = "DSC", .note = "MF distress / safety" },
    { .freq_hz = 4207500,  .name = "DSC", .note = "HF distress / safety" },
    { .freq_hz = 6312000,  .name = "DSC", .note = "HF distress / safety" },
    { .freq_hz = 8414500,  .name = "DSC", .note = "HF distress / safety" },
    { .freq_hz = 12577000, .name = "DSC", .note = "HF distress / safety" },
    { .freq_hz = 16804500, .name = "DSC", .note = "HF distress / safety" },
};

#define DSC_DEFAULT (NAVTEX_N + 4)   /* 8414.5 kHz */

/* The NAVTEX part with the last message heard on each, made when the list opens */
static freq_list_item_t navtex_shown[NAVTEX_N];
static char             navtex_notes[NAVTEX_N][72];

/* The mode's part of navtex_freqs */
static const freq_list_item_t *mode_freqs(int *n)
{
    *n = dsc_mode ? DSC_N : NAVTEX_N;
    return dsc_mode ? navtex_freqs + NAVTEX_N : navtex_freqs;
}

/* The info bar keeps the station's short name ("DSC", "HF MSI"): with the note it ran
 * under the frequency */
static const char *view_hint(void);

static void short_label(void)
{
    int n;
    int32_t dial = 0, vfo = cparam_i_get(cfg_fg_freq);
    const freq_list_item_t *list = mode_freqs(&n);
    const freq_list_item_t *it = freq_list_base(list, n, 1000, vfo, &dial);

    if (it && dial == vfo)
        freq_strip_set_label(it->name, dial);
    if (frame.status && !dsc_mode) lv_label_set_text(frame.status, view_hint());   /* the list closed: the view's hint again */
}

static void tune(const freq_list_item_t *it)
{
    freq_list_tune(it, 1000);
    short_label();
}

bool dialog_navtex_is_active(void) { return dialog.run; }

/* The signal's frequency now: USB, the decoder centred on 1000 Hz */
static int32_t signal_freq(void) { return cparam_i_get(cfg_fg_freq) + 1000; }

/* The body to y; LV_COORD_MAX is the newest line */
static void body_scroll(lv_coord_t y)
{
    lv_obj_scroll_to_y(scroll, y, LV_ANIM_OFF);
}

/* New text at the end; a chunk longer than the whole buffer keeps only its tail */
static void text_add(const char *s, size_t n)
{
    size_t cut = 0;

    if (n > TEXT_SIZE - 1) {
        s += n - (TEXT_SIZE - 1);
        n = TEXT_SIZE - 1;
        screen_len = 0;
    }
    while (screen_len - cut + n > TEXT_SIZE - 1) {
        const char *nl = memchr(screen_text + cut, '\n', screen_len - cut);

        cut = nl ? (size_t)(nl - screen_text) + 1 : screen_len;
    }
    memmove(screen_text, screen_text + cut, screen_len - cut);
    screen_len -= cut;
    memcpy(screen_text + screen_len, s, n);
    screen_len += n;
    screen_text[screen_len] = '\0';
}

static void text_clear(void)
{
    pthread_mutex_lock(&rx_lock);
    rx_nchars = 0;
    pthread_mutex_unlock(&rx_lock);
    screen_len = 0;
    screen_text[0] = '\0';
    follow = true;
}

/* Audio thread: a decoded character, kept for the UI (NAVTEX mode only) */
static void char_cb(int c, void *user)
{
    (void)user;
    if (!dsc_mode && c != '\r') {
        pthread_mutex_lock(&rx_lock);
        if (rx_nchars < RX_CHARS - 1)
            rx_chars[rx_nchars++] = (char)c;
        pthread_mutex_unlock(&rx_lock);
    }
}

/* Audio thread: a DSC call to the UI */
static void dsc_call_cb(const dsc_call_t *call, void *userdata)
{
    (void)userdata;

    pthread_mutex_lock(&rx_lock);
    if (dsc_npending < DSC_PENDING_MAX)
        dsc_pending[dsc_npending++] = *call;
    pthread_mutex_unlock(&rx_lock);
}

/* Audio thread: the demodulated bits, in DSC mode; the higher tone is B (0) */
static void bit_cb(int mark, void *userdata)
{
    (void)userdata;

    if (!dsc_mode)
        return;
    if (dsc_reset) {
        dsc_rx_init(&dsc_rx, dsc_call_cb, NULL);
        dsc_reset = false;
    }
    dsc_rx_bit(&dsc_rx, !mark);
}

/* Station and frequency on the left; the right side always says RX */
static void header_update(void)
{
    char         l[80];
    int32_t      f = signal_freq();
    const char  *name = dsc_mode ? "DSC" : "NAVTEX", *note = NULL;

    for (size_t i = 0; i < sizeof(navtex_freqs) / sizeof(navtex_freqs[0]); i++) {
        if (!navtex_freqs[i].group && navtex_freqs[i].freq_hz == f && (i >= NAVTEX_N) == dsc_mode) {
            name = navtex_freqs[i].name;
            note = navtex_freqs[i].note;
        }
    }
    if (dsc_mode && note)
        snprintf(l, sizeof(l), "%s   %.1f kHz   %s", name, f / 1000.0, note);
    else
        snprintf(l, sizeof(l), "%s   %.1f kHz", name, f / 1000.0);
    if (strcmp(l, lv_label_get_text(frame.head_left))) {
        lv_label_set_text(frame.head_left, l);
        if (dsc_mode) strip_update();
    }
}

/* DSC rows: the format's name for the remote */
static const char *fmt_name(int fmt)
{
    switch (fmt) {
        case 102: return "area";
        case 112: return "distress";
        case 114: return "group";
        case 116: return "all ships";
        case 120: return "individual";
        default: return "automatic";
    }
}

/* What the call is about, after the country; arrow before an addressed station */
static void dsc_detail(const dsc_call_t *c, const char *arrow, char *out, size_t size)
{
    const char *cat = dsc_cat_name(c), *nature = dsc_nature_name(c->nature);
    const char *tc = dsc_tc_name(c->tc1);
    char        target[48];

    if (c->fmt == 112) {
        snprintf(out, size, "%s%s", c->ecc_ok ? "" : "? ", nature[0] ? nature : "DISTRESS ALERT");
        return;
    }
    if (!strcmp(cat, "ack")) {
        snprintf(out, size, "%s%s %s  distress ack", c->ecc_ok ? "" : "? ", arrow, c->dmmsi);
        return;
    }
    if (c->fmt == 116)
        snprintf(target, sizeof(target), "ALL SHIPS");
    else if (c->fmt == 102)
        snprintf(target, sizeof(target), "AREA %s", c->to);
    else if (c->fmt == 114)
        snprintf(target, sizeof(target), "%s group %s", arrow, c->to);
    else
        snprintf(target, sizeof(target), "%s %s", arrow, c->to);
    if (c->dmmsi[0])   /* distress relay */
        snprintf(out, size, "%s%s  RELAY %s %s", c->ecc_ok ? "" : "? ", target, c->dmmsi, nature);
    else
        snprintf(out, size, "%s%s  %s%s%s", c->ecc_ok ? "" : "? ", target, tc, tc[0] && c->freq[0] ? " " : "",
                 c->freq);
}

/* Distress alerts and relays: position and time on a second line */
static void dsc_where(const dsc_call_t *c, char *out, size_t size)
{
    out[0] = 0;
    if (!c->dmmsi[0] || !strcmp(dsc_cat_name(c), "ack"))
        return;
    snprintf(out, size, "%s%s%s%s", c->pos[0] ? c->pos : "position unknown", c->utc[0] ? "  at " : "", c->utc,
             c->utc[0] ? " UTC" : "");
}

/* "Italy", "Coast, Spain", "" */
static const char *dsc_from_country(const char *mmsi, char *buf, size_t size, int *flag)
{
    const char *prefix = NULL, *name = dsc_country(mmsi, &prefix);

    *flag = -1;
    if (!name)
        return "";
    for (size_t i = 0; i < sizeof(flag_of) / sizeof(flag_of[0]); i++)
        if (!strcmp(flag_of[i].prefix, prefix)) {
            *flag = flag_of[i].flag;
            break;
        }
    if (mmsi[0] == '0' && mmsi[1] == '0') {
        snprintf(buf, size, "Coast, %s", name);
        return buf;
    }
    return name;
}

static void row_delete_cb(lv_event_t *e)
{
    free(lv_obj_get_user_data(lv_event_get_target(e)));
}

static lv_obj_t *row_label(lv_obj_t *row, lv_coord_t x, lv_coord_t y, lv_coord_t w, const char *text, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(row);

    lv_obj_set_style_text_font(l, &dsc_font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    lv_obj_set_width(l, w);
    lv_obj_set_pos(l, x, y);
    lv_label_set_text(l, text);
    return l;
}

/* A row at the top of the list: time, category, MMSI, flag and country, detail */
static void dsc_add_row(const dsc_call_t *c, const char *hms, int32_t freq)
{
    static dsc_call_t last;
    static time_t     last_t;
    time_t            now = time(NULL);
    char              detail[96], where[64], cty_buf[48], line[256];
    const char       *cat = dsc_cat_name(c), *pill;
    int               flag;
    bool              distress = !strcmp(cat, "distress");
    lv_color_t        pill_bg, pill_fg = TC(text);

    if (!memcmp(&last, c, sizeof(last)) && now - last_t < DSC_REPEAT_S)
        return;
    last   = *c;
    last_t = now;

    const char *country = dsc_from_country(c->from, cty_buf, sizeof(cty_buf), &flag);
    dsc_detail(c, LV_SYMBOL_RIGHT, detail, sizeof(detail));
    dsc_where(c, where, sizeof(where));

    /* The text Save writes */
    {
        char plain[96];
        dsc_detail(c, "->", plain, sizeof(plain));
        snprintf(line, sizeof(line), "%s %-8s %s %s %s%s%s\n", hms, cat, c->from, country, plain, where[0] ? "  " : "",
                 where);
    }
    if (!dsc_list)
        return;

    if (distress) {
        pill = "DISTRESS"; pill_bg = TC(tx_bg);
    } else if (!strcmp(cat, "ack")) {
        pill = "ACK"; pill_bg = TC(toggle_on);
    } else if (!strcmp(cat, "urgency")) {
        pill = "URGENCY"; pill_bg = TC(warn); pill_fg = TC(panel);
    } else if (!strcmp(cat, "safety")) {
        pill = "SAFETY"; pill_bg = TC(accent); pill_fg = TC(panel);
    } else {
        pill = "ROUTINE"; pill_bg = TC(off);
    }

    lv_obj_t *row = lv_obj_create(dsc_list);
    lv_obj_remove_style_all(row);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(row, lv_pct(100), where[0] ? 54 : 30);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_color(row, TC(row), 0);
    lv_obj_set_user_data(row, strdup(line));
    lv_obj_add_event_cb(row, row_delete_cb, LV_EVENT_DELETE, NULL);
    if (distress) {
        lv_obj_set_style_bg_color(row, TC(err_bg), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_t *edge = lv_obj_create(row);
        lv_obj_remove_style_all(edge);
        lv_obj_set_size(edge, 3, lv_pct(100));
        lv_obj_set_style_bg_color(edge, TC(err_strong), 0);
        lv_obj_set_style_bg_opa(edge, LV_OPA_COVER, 0);
    }

    row_label(row, 8, 4, 76, hms, c->ecc_ok ? TC(text_dim) : TC(warn));

    lv_obj_t *p = row_label(row, 90, 4, 88, pill, pill_fg);
    lv_obj_set_style_text_font(p, &sony_16, 0);
    lv_obj_set_style_text_align(p, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_color(p, pill_bg, 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(p, 4, 0);
    lv_obj_set_style_pad_ver(p, 1, 0);

    row_label(row, 190, 4, 104, c->from, TC(text));
    const lv_img_dsc_t *img = table_view_flag(flag);
    if (img) {
        lv_obj_t *i = lv_img_create(row);
        lv_img_set_src(i, img);
        lv_obj_set_pos(i, 300, 9);
    }
    row_label(row, 322, 4, 150, country, TC(text_dim));
    row_label(row, 480, 4, 270, detail, TC(text));
    if (where[0])
        row_label(row, 190, 28, 560, where, TC(text));

    lv_obj_move_to_index(row, 0);   /* the newest on top */
    if (lv_obj_get_child_cnt(dsc_list) > DSC_ROWS_MAX)
        lv_obj_del(lv_obj_get_child(dsc_list, -1));
}

/* ------------------------------------------------------------------ messages: text for the screen */

/* The fonts have no "⁇" nor "′": "??" and "'" */
static void screen_str(char *out, size_t size, const char *s)
{
    size_t n = 0;

    while (*s && n + 4 < size) {
        if (!strncmp(s, NAVFU_DOUBT, 3)) {
            out[n++] = '?';
            out[n++] = '?';
            s += 3;
        } else if (!strncmp(s, "′", 3)) {
            out[n++] = '\'';
            s += 3;
        } else
            out[n++] = *s++;
    }
    out[n] = 0;
}

static void label_str(lv_obj_t *l, const char *s)
{
    static char buf[2048];

    screen_str(buf, sizeof(buf), s);
    lv_label_set_text(l, buf);
}

/* "22:30" today (UTC), else "23/12" */
static void when(time_t t, char *b, size_t n)
{
    time_t    now = time(NULL);
    struct tm a, c;

    gmtime_r(&t, &a);
    gmtime_r(&now, &c);
    if (a.tm_year == c.tm_year && a.tm_yday == c.tm_yday) strftime(b, n, "%H:%M", &a);
    else strftime(b, n, "%d/%m", &a);
}

static const char *kind_tag(navkind_t k)
{
    switch (k) {
        case NAVKIND_NAV: return "NAV";
        case NAVKIND_MET: return _("WX");
        case NAVKIND_WARN: return _("GALE");
        case NAVKIND_SAR: return "SAR";
        case NAVKIND_ICE: return _("ICE");
        case NAVKIND_NONE: return "QRU";
        default: return "INFO";
    }
}

static lv_color_t kind_color(navkind_t k)
{
    switch (k) {
        case NAVKIND_NAV: return TC(info);
        case NAVKIND_MET: return TC(ok);
        case NAVKIND_WARN: return TC(warn);
        case NAVKIND_SAR: return TC(err);
        default: return TC(text_dim);
    }
}

static int station_km(const navent_t *e)
{
    if (!have_me || !e->npos) return -1;
    return (int)(qth_pos_dist(my_lat, my_lon, e->pos[0].lat, e->pos[0].lon) + 0.5);
}

/* A message caught midway (navstore.h, id "~..."): no id, no station known */
static bool partial_of(const navent_t *e) { return e->id[0] == '~'; }
static const char *msg_id(const navent_t *e) { return partial_of(e) ? "----" : e->id; }

static const char *station_name(const navent_t *e)
{
    static char b[24];

    if (e->st) return _(e->st->name);   /* in English in navmsg.c: "Hamburg", "Hambourg" in French */
    if (!partial_of(e)) return e->id;
    snprintf(b, sizeof(b), "%.1f kHz", e->freq_hz / 1000.0);
    return b;
}

/* ------------------------------------------------------------------ the strip over the views */

static void strip_update(void)
{
    char l[128], r[96];
    int  n = navstore_count(store);

    if (!strip) return;
    if (dsc_mode) {
        snprintf(l, sizeof(l), "%s", lv_label_get_text(frame.head_left));
        if (strcmp(l, lv_label_get_text(strip_left))) lv_label_set_text(strip_left, l);
        lv_obj_add_flag(strip_badge, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(strip_dot, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(strip_right, "");
        return;
    }
    lv_obj_clear_flag(strip_dot, LV_OBJ_FLAG_HIDDEN);
    if (view_now == V_LIST) {
        int top = navstore_index(store, top_e);

        if (top < 0) top = 0;
        if (n) snprintf(l, sizeof(l), _("%.1f kHz  ·  %d messages  ·  %d–%d"), signal_freq() / 1000.0, n, top + 1,
                        top + ROWS < n ? top + ROWS : n);
        else snprintf(l, sizeof(l), _("%.1f kHz  ·  no message yet"), signal_freq() / 1000.0);
    } else if (view_now == V_MSG && sel_e) {
        snprintf(l, sizeof(l), "%s  ·  %d / %d", msg_id(sel_e), navstore_index(store, sel_e) + 1, n);
    } else if (view_now == V_MAP && sel_e) {
        static const char *const zn[NAVTEX_MAP_ZOOMS - NAVTEX_MAP_ZOOM_MIN] = {"region", "wide", "", "×2", "×4"};
        const char              *z = zn[navtex_map_zoom_level() - NAVTEX_MAP_ZOOM_MIN];

        snprintf(l, sizeof(l), _("%s  ·  map%s"), msg_id(sel_e), "");
        if (*z) snprintf(l + strlen(l), sizeof(l) - strlen(l), "  ·  %s", _(z));
    } else
        snprintf(l, sizeof(l), _("%.1f kHz  ·  live text"), signal_freq() / 1000.0);
    if (strcmp(l, lv_label_get_text(strip_left))) lv_label_set_text(strip_left, l);

    /* the new ones over the list */
    if (new_count && view_now == V_LIST) {
        snprintf(r, sizeof(r), LV_SYMBOL_UP " %d %s", new_count, new_count > 1 ? _("new messages") : _("new message"));
        lv_label_set_text(strip_badge, r);
        lv_obj_clear_flag(strip_badge, LV_OBJ_FLAG_HIDDEN);
    } else
        lv_obj_add_flag(strip_badge, LV_OBJ_FLAG_HIDDEN);

    /* reading, searching, or nothing */
    bool       sync = last_char_ms && lv_tick_elaps(last_char_ms) < SYNC_MS;
    lv_color_t c;

    if (searching) {
        int32_t f = navtex_freqs[search_order[search_at]].freq_hz;

        snprintf(r, sizeof(r), _("searching %.1f  ·  %d s"), f / 1000.0,
                 (int)((SEARCH_MS - lv_tick_elaps(search_t0)) / 1000) + 1);
        c = TC(warn);
    } else if (sync) {
        snprintf(r, sizeof(r), "%s", _("reading"));
        c = TC(ok);
    } else {
        snprintf(r, sizeof(r), "%s", _("no signal"));
        c = TC(text_dim);
    }
    if (strcmp(r, lv_label_get_text(strip_right))) lv_label_set_text(strip_right, r);
    lv_obj_set_style_text_color(strip_right, c, 0);
    lv_obj_set_style_bg_color(strip_dot, c, 0);
}

/* ------------------------------------------------------------------ the list */

static void list_fill(void)
{
    int top = navstore_index(store, top_e), si = navstore_index(store, sel_e);

    if (!list_box) return;
    if (top < 0) {
        top = 0;
        top_e = navstore_get(store, 0);
    }
    if (si < 0) {
        sel_e = top_e;
        si = top;
    }
    for (int r = 0; r < ROWS; r++) {
        navent_t *e = navstore_get(store, top + r);
        char      b[200];

        if (!e) {
            lv_obj_add_flag(rows[r].obj, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(rows[r].obj, LV_OBJ_FLAG_HIDDEN);
        navstore_derive(store, e);
        bool sel = e == sel_e;

        lv_obj_set_style_bg_opa(rows[r].obj, sel ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(rows[r].obj, sel ? 2 : 0, 0);
        lv_label_set_text(rows[r].kind, kind_tag(e->kind));
        lv_obj_set_style_text_color(rows[r].kind, kind_color(e->kind), 0);
        when(e->last, b, sizeof(b));
        lv_label_set_text(rows[r].time, b);
        if (e->seen) lv_obj_add_flag(rows[r].dot, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_clear_flag(rows[r].dot, LV_OBJ_FLAG_HIDDEN);
        label_str(rows[r].title, e->title);
        if (e->doubt) {
            snprintf(b, sizeof(b), e->doubt > 1 ? _("?? %d uncertain figures") : _("?? 1 uncertain figure"), e->doubt);
            lv_label_set_text(rows[r].sub, b);
            lv_obj_set_style_text_color(rows[r].sub, TC(warn), 0);
        } else {
            label_str(rows[r].sub, e->sub[0] ? e->sub : e->ref);
            lv_obj_set_style_text_color(rows[r].sub, e->kind == NAVKIND_WARN ? TC(warn) : TC(text_dim), 0);
        }
        int km = station_km(e);

        if (km >= 0) snprintf(b, sizeof(b), "%d km", km);
        else b[0] = 0;
        lv_label_set_text(rows[r].km, b);
        if (e->used > 1) snprintf(b, sizeof(b), "%s  ·  ×%d", station_name(e), e->used);
        else snprintf(b, sizeof(b), "%s", station_name(e));
        lv_label_set_text(rows[r].st, b);
    }
    strip_update();
}

/* MFK on the list: the selection moves, the rows follow it */
static void list_step(int d)
{
    int n = navstore_count(store), si = navstore_index(store, sel_e), top = navstore_index(store, top_e);

    if (!n) return;
    if (si < 0) si = 0;
    if (top < 0) top = 0;
    si += d;
    if (si < 0) si = 0;
    if (si > n - 1) si = n - 1;
    if (si < top) top = si;
    if (si > top + ROWS - 1) top = si - ROWS + 1;
    sel_e = navstore_get(store, si);
    top_e = navstore_get(store, top);
    if (top == 0) new_count = 0;
    list_fill();
}

/* ------------------------------------------------------------------ one message */

static bool pos_line(const navent_t *e, int line)
{
    for (int i = 0; i < e->npos; i++)
        if (e->pos[i].line == line) return true;
    return false;
}

static void text_line(const char *s, lv_color_t c, const lv_font_t *f)
{
    lv_obj_t *l = lv_label_create(msg_text);

    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, strstr(s, NAVFU_DOUBT) ? TC(warn) : c, 0);
    label_str(l, s);
}

static lv_obj_t *badge(const char *s, lv_color_t c, bool box)
{
    lv_obj_t *l = lv_label_create(msg_badges);

    lv_obj_set_style_text_font(l, &sony_16, 0);
    lv_obj_set_style_text_color(l, c, 0);
    if (box) {
        lv_obj_set_style_border_width(l, 1, 0);
        lv_obj_set_style_border_color(l, c, 0);
        lv_obj_set_style_radius(l, 4, 0);
        lv_obj_set_style_pad_hor(l, 5, 0);
    }
    lv_label_set_text(l, s);
    return l;
}

/* ------------------------------------------------------------------ the Pi's translation */

/* auto.txt, written by the Pi when it reaches the radio: a record a line the rules left mostly untranslated, or a
 * sentence of a Turkish notice its model left (navstore_pi_sentences), "\x1e<freq Hz> <id> [<fr|en>]\n<the line>\n<its
 * translation>\n" (no language: French). Shown under the line, or under the model's, in the language chosen, marked,
 * never as sure. Read again when the file changes */
typedef struct {
    int32_t freq;
    char    id[5];
    char    lang[3];
    char   *orig, *fr;
} auto_line_t;

static auto_line_t *autos;
static int          nautos;
static char        *auto_buf;
static time_t       auto_mtime;
static off_t        auto_size;

static void auto_load(void)
{
    struct stat st;

    if (stat(NAVTEX_AUTO, &st) != 0) {
        st.st_mtime = 0;
        st.st_size = 0;
    }
    if (st.st_mtime == auto_mtime && st.st_size == auto_size) return;
    auto_mtime = st.st_mtime;
    auto_size = st.st_size;
    free(autos);
    free(auto_buf);
    autos = NULL;
    auto_buf = NULL;
    nautos = 0;
    if (!st.st_size || st.st_size > 4 << 20) return;

    FILE *f = fopen(NAVTEX_AUTO, "r");

    if (!f) return;
    auto_buf = malloc((size_t)st.st_size + 1);
    size_t len = auto_buf ? fread(auto_buf, 1, (size_t)st.st_size, f) : 0;

    fclose(f);
    if (!auto_buf) return;
    auto_buf[len] = 0;
    int cap = 0;

    for (char *p = auto_buf; (p = strchr(p, '\x1e'));) {
        char *h = ++p, *o = strchr(h, '\n'), *t, *end;
        int   fq;
        char  id[5], lg[3] = "fr";

        if (!o) break;
        *o++ = 0;
        if (!(t = strchr(o, '\n'))) break;
        *t++ = 0;
        end = t + strcspn(t, "\n");   /* the Pi ends each French with a line feed */
        p = *end ? end + 1 : end;
        *end = 0;
        if (sscanf(h, "%d %4s %2s", &fq, id, lg) < 2 || !*t) continue;
        if (nautos == cap) {
            auto_line_t *v = realloc(autos, sizeof(*v) * (size_t)(cap = cap ? cap * 2 : 128));

            if (!v) break;
            autos = v;
        }
        autos[nautos++] = (auto_line_t){.freq = fq, .orig = o, .fr = t};
        memcpy(autos[nautos - 1].id, id, 5);
        memcpy(autos[nautos - 1].lang, lg, 3);
    }
}

static const char *auto_fr(const navent_t *e, const char *line)
{
    for (int i = 0; i < nautos; i++)
        if (!strcmp(autos[i].id, e->id) && abs(autos[i].freq - e->freq_hz) < 300 && !strcmp(autos[i].lang, navtr_target()) &&
            !strcmp(autos[i].orig, line))
            return autos[i].fr;
    return NULL;
}

static void msg_fill(void)
{
    navent_t *e = sel_e;
    char      b[256];
    bool      rules;

    if (!msg_box || !e) return;
    navstore_derive(store, e);
    navstore_seen(store, e);
    label_str(msg_title, orig_only && e->title_i >= 0 && e->title_i < e->norig ? e->orig[e->title_i] : e->title);
    lv_obj_clean(msg_badges);
    badge(kind_tag(e->kind), kind_color(e->kind), false);
    /* the rules' text, when the message is not in the language asked already and they gave some */
    const char *in = e->lang ? e->lang : e->st ? e->st->lang : NULL;

    rules = false;
    if (!in || strcmp(in, navtr_target()))
        for (int i = 0; i < e->nfr && !rules; i++) rules = e->fr[i] != NULL;
    if (orig_only) badge(_("ORIGINAL"), TC(text_dim), true);
    else if (rules) badge(_("RADIO RULES"), TC(text_dim), true);
    if (e->used > 1) {
        snprintf(b, sizeof(b), _("MERGED ×%d"), e->used);
        badge(b, TC(ok), true);
    }
    if (e->doubt) badge(_("?? TO CHECK"), TC(warn), true);
    if (partial_of(e)) badge(_("CAUGHT MIDWAY"), TC(warn), true);   /* its beginning was not heard */
    auto_load();
    bool  pi = false;
    char *sent[16];   /* of a Turkish notice, the sentences its model leaves: the Pi's, when it sent them */
    int   nsent = orig_only ? 0 : navstore_pi_sentences(e, sent, 16);

    for (int i = 0; !orig_only && !e->model && i < e->norig && !pi; i++) pi = auto_fr(e, e->orig[i]) != NULL;
    for (int i = 0; i < nsent && !pi; i++) pi = auto_fr(e, sent[i]) != NULL;
    if (pi) badge(_("AUTO · Pi"), TC(info), true);   /* machine translation: not sure */
    when(e->last, b, sizeof(b));
    char info[256];

    snprintf(info, sizeof(info), "%s%s%s  ·  %s  ·  %d×", station_name(e), e->ref[0] ? "  ·  " : "", e->ref, b, e->ncopies);
    label_str(msg_info, info);

    lv_obj_clean(msg_text);
    if (e->model && !orig_only) {
        int got = 0;

        for (int i = 0; i < e->nfr; i++) text_line(e->fr[i], TC(text), &sony_22);
        for (int i = 0; i < nsent; i++) {
            const char *f = auto_fr(e, sent[i]);

            if (f) {
                char b2[1200];

                snprintf(b2, sizeof(b2), "~ %s", f);
                text_line(b2, TC(info), &sony_18);
                got++;
            }
        }
        if (nsent && !got) text_line(_("The rest of the notice is not translated here: see the original below."),
                                     TC(warn), &sony_16);
        text_line(_("Original:"), TC(text_dim), &sony_16);
        for (int i = 0; i < e->norig; i++) text_line(e->orig[i], TC(text_dim), &sony_18);
    } else
        for (int i = 0; i < e->norig; i++) {
            const char *fr = !orig_only && i < e->nfr ? e->fr[i] : NULL;

            const char *pi_fr = pi ? auto_fr(e, e->orig[i]) : NULL;

            if (navstore_line_kind(e, i)) text_line(fr ? fr : e->orig[i], TC(text_dim), &sony_18);   /* the header's lines */
            else if (fr) text_line(fr, pos_line(e, i) ? TC(text_value) : TC(text), &sony_20);
            else   /* left in its language (no rules, e.g. a French notice read into English): its positions still stand out */
                text_line(e->orig[i], orig_only ? TC(text) : pos_line(e, i) ? TC(text_value) : TC(text_dim), &sony_20);
            if (pi_fr) {   /* under the line, in its colour: the Pi's guess */
                char b2[600];

                snprintf(b2, sizeof(b2), "~ %s", pi_fr);
                text_line(b2, TC(info), &sony_18);
            }
        }
    for (int i = 0; i < nsent; i++) free(sent[i]);
    lv_obj_scroll_to_y(msg_text, 0, LV_ANIM_OFF);
    buttons_disabled(&btn_prev, navstore_index(store, e) <= 0);
    buttons_disabled(&btn_next, navstore_index(store, e) >= navstore_count(store) - 1);
    buttons_disabled(&btn_map, e->npos == 0);
    if (btn_orig.disp_btn) buttons_refresh(&btn_orig);
    strip_update();
}

/* ------------------------------------------------------------------ the map */

static void map_info_update(void)
{
    navent_t *e = sel_e;
    int       i = navtex_map_selected();
    char      b[320], line[220] = "";

    if (!map_info || !e) return;
    if (i >= 0 && i < e->npos && e->pos[i].line >= 0 && e->pos[i].line < e->norig) {
        int         l = e->pos[i].line;
        const char *s = !e->model && l < e->nfr && e->fr[l] ? e->fr[l] : e->orig[l];

        screen_str(line, sizeof(line), s);
    }
    snprintf(b, sizeof(b), "%d / %d  ·  %s%s", i + 1, e->npos, navtex_map_odd(i) ? _("doubtful point  ·  ") : "",
             line[0] ? line : station_name(e));
    lv_label_set_text(map_info, b);
    strip_update();
}

/* The name beside a point: its line's first word when it looks like one (HZB5, EF4), else its number */
static void point_name(const navent_t *e, int i, char *out, size_t size)
{
    out[0] = 0;
    if (e->pos[i].line < 0 || e->pos[i].line >= e->norig) return;
    const char *s = e->orig[e->pos[i].line];
    size_t      n = strcspn(s, " ,:");
    bool        letter = false, digit = false;

    if (n < 2 || n > 7) return;
    for (size_t k = 0; k < n; k++) {
        letter |= s[k] >= 'A' && s[k] <= 'Z';
        digit |= s[k] >= '0' && s[k] <= '9';
        if (!((s[k] >= 'A' && s[k] <= 'Z') || (s[k] >= '0' && s[k] <= '9') || s[k] == '-')) return;
    }
    if (letter && digit) snprintf(out, size, "%.*s", (int)n, s);
}

/* How the points join: an area when the text bounds one ("AREA BOUNDED BY", "ZONA DELIMITATA", "SAHADA"…), a line for a
 * route or a cable laid along points; a new group where a line between two points names the next part ("B)",
 * "2.", "AREA", "ZONE") */
static bool has_any(const char *t, const char *const *w)
{
    for (; *w; w++)
        if (strstr(t, *w)) return true;
    return false;
}

static navtex_map_shape_t map_shape(const navent_t *e, navtex_map_pt_t *pts, int n)
{
    static const char *const area_w[] = {"BOUNDED", "ENCLOSED", "POLYGON", "FOLLOWING POINTS", "DELIMIT", "BEGRENZT", "BEGRENSD",
                                         "OMSLOTEN", "LIMITATA", "LIMITADA", "AREA BETWEEN", "ZONE BETWEEN", "GEBIED TUSSEN",
                                         "SAHADA", "SAHASI", "SAHA ", "BOLGE", "SINIRLI", NULL};   /* the last: Turkish */
    static const char *const line_w[] = {"LINE JOINING", "ALONG THE LINE", "JOINING", "ROUTE", "CABLE", "PIPELINE", "TRACK",
                                         "TRAJECT", "LEIDING", "KABEL", "KABLO", "BORU HATTI", NULL};
    bool                     area = false, line = false;
    uint8_t                  g = 0;

    for (int i = 0; i < e->norig; i++) {
        area |= has_any(e->orig[i], area_w);
        line |= has_any(e->orig[i], line_w);
    }
    for (int i = 0; i < n; i++) {
        int from = i ? e->pos[i - 1].line + 1 : 0, to = e->pos[i].line;

        for (int l = from; i && l <= to && l < e->norig; l++) {
            const char *t = e->orig[l];
            bool        label = (t[0] >= 'A' && t[0] <= 'Z' && (t[1] == ')' || t[1] == '.') && t[2] == ' ') ||
                         (t[0] >= '1' && t[0] <= '9' && (t[1] == ')' || t[1] == '.') && (t[2] == ' ' || !t[2]));

            if (label || (l < to && (strstr(t, "AREA") || strstr(t, "ZONE") || strstr(t, "ZONA") || strstr(t, "GEBIED") ||
                              strstr(t, "SAHA") || strstr(t, "BOLGE")))) {
                g++;
                break;
            }
        }
        pts[i].group = g;
    }
    return n < 2 ? NAVTEX_MAP_DOTS : area && n >= 3 ? NAVTEX_MAP_AREA : line ? NAVTEX_MAP_LINE : NAVTEX_MAP_DOTS;
}

static void map_open(void)
{
    navent_t       *e = sel_e;
    navtex_map_pt_t pts[NAVTEX_MAP_PTS];
    int             n = 0;

    if (!e || !e->npos) return;
    map_obj = navtex_map_create(body, 2, STRIP_H, body_w - 4, body_h - STRIP_H - 2);
    for (int i = 0; i < e->npos && n < NAVTEX_MAP_PTS; i++, n++) {
        int         l = e->pos[i].line;
        const char *fr = l >= 0 && l < e->nfr && !e->model ? e->fr[l] : NULL;

        /* no rules for the line (a French notice read into English): its own words */
        if (!fr && !e->model && l >= 0 && l < e->norig) fr = e->orig[l];

        pts[n].lat = e->pos[i].lat;
        pts[n].lon = e->pos[i].lon;
        point_name(e, i, pts[n].name, sizeof(pts[n].name));
        /* French, English (the rules' or an English notice's own words) */
        pts[n].color = fr && (strstr(fr, "éteint") || strcasestr(fr, "eteint") || strcasestr(fr, "unlit")) ? TC(err)
                     : fr && (strcasestr(fr, "panne") || strstr(fr, "défaut") || strcasestr(fr, "defaut") ||
                              strstr(fr, "retiré") || strcasestr(fr, "retire") || strcasestr(fr, "out of service") ||
                              strcasestr(fr, "not working") || strcasestr(fr, "inoperative") || strcasestr(fr, "removed")) ? TC(warn)
                     : TC(info);
    }
    navtex_map_shape_t shape = map_shape(e, pts, n);

    navtex_map_points(pts, n, have_me, my_lat, my_lon);
    navtex_map_shape(shape);
    map_info = lv_label_create(body);
    lv_obj_set_pos(map_info, 10, STRIP_H + 6);
    lv_obj_set_width(map_info, body_w - 24);
    lv_label_set_long_mode(map_info, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(map_info, &sony_18, 0);
    lv_obj_set_style_text_color(map_info, TC(text), 0);
    lv_obj_set_style_bg_color(map_info, TC(panel), 0);
    lv_obj_set_style_bg_opa(map_info, LV_OPA_80, 0);
    lv_obj_set_style_pad_all(map_info, 4, 0);
    lv_obj_set_style_radius(map_info, 4, 0);
    map_info_update();
}

static void map_close(void)
{
    if (map_obj) lv_obj_del(map_obj);   /* navtex_map_gone() by its delete event */
    if (map_info) lv_obj_del(map_info);
    map_obj = map_info = NULL;
}

static void map_step(int d)
{
    int n = sel_e ? sel_e->npos : 0, i = navtex_map_selected() + d;

    if (n > NAVTEX_MAP_PTS) n = NAVTEX_MAP_PTS;
    if (!n) return;
    if (i < 0) i = n - 1;
    if (i >= n) i = 0;
    navtex_map_select(i);
    map_info_update();
}

static bool rotary_only(void) { return view_now == V_MAP; }

static void rotary_cb(int32_t diff)
{
    if (view_now != V_MAP || !diff) return;
    navtex_map_zoom(diff > 0 ? 1 : -1);
    strip_update();
}

/* ------------------------------------------------------------------ the views */

static void show(lv_obj_t *o, bool on)
{
    if (!o) return;
    if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static const char *view_hint(void)
{
    if (freq_list_is_open()) return _("MFK: next frequency  ·  press: tune  ·  Freq.: close");
    switch (view_now) {
        case V_LIST: return _("MFK: next message  ·  press: open  ·  Search: find a signal");
        case V_MSG: return _("MFK: scroll  ·  press: map  ·  VOL press: list");
        case V_MAP: return _("MFK: next point  ·  main knob: zoom  ·  VOL press: message");
        default: return _("SITOR-B 100 Bd / 170 Hz   MFK: scroll   VOL press: list");
    }
}

static void view_set(view_t v)
{
    if (v == V_MAP && (!sel_e || !sel_e->npos)) v = V_MSG;
    if ((v == V_MSG || v == V_MAP) && !sel_e) v = V_LIST;
    if (view_now == V_MAP && v != V_MAP) map_close();
    view_now = v;
    show(strip, true);
    show(list_box, !dsc_mode && v == V_LIST);
    show(msg_box, !dsc_mode && v == V_MSG);
    show(scroll, dsc_mode || v == V_LIVE);
    lv_obj_set_pos(scroll, 0, STRIP_H);
    lv_obj_set_size(scroll, lv_pct(100), body_h - STRIP_H);
    if (dsc_mode) {
        strip_update();
        lv_label_set_text(frame.status, "DSC 100 Bd / 170 Hz   MFK: scroll   Freq.: channels");
        buttons_load_page(&page_dsc_1);
        return;
    }
    lv_label_set_text(frame.status, view_hint());
    switch (v) {
        case V_LIST:
            list_fill();
            buttons_load_page(&page_1);
            break;
        case V_MSG:
            buttons_load_page(&page_msg);
            msg_fill();
            break;
        case V_MAP:
            map_open();
            buttons_load_page(&page_map);
            break;
        case V_LIVE:
            buttons_load_page(&page_live);
            if (follow) body_scroll(LV_COORD_MAX);
            break;
    }
    strip_update();
}

/* One step back: map -> message -> list; the live text -> list */
static void back(void)
{
    if (dsc_mode) return;
    if (view_now == V_MAP) view_set(V_MSG);
    else if (view_now != V_LIST) view_set(V_LIST);
}

/* ------------------------------------------------------------------ messages in */

/* The assembler's message (UI thread, from ui_timer_cb): kept; the list keeps its top row, the new ones above it
 * are counted */
static void msg_cb(const navmsg_t *m, void *user)
{
    (void)user;
    bool      fresh = false;
    int       before = navstore_index(store, top_e);
    navent_t *e = navstore_add(store, asm_freq, m, &fresh);

    if (!e) return;
    if (!top_e) top_e = e;
    int after = navstore_index(store, top_e);

    if (after > 0 && (fresh || after > before)) new_count++;
    if (after < 0) top_e = navstore_get(store, 0);
    if (!sel_e || navstore_index(store, sel_e) < 0) sel_e = top_e;
    if (view_now == V_LIST) list_fill();
    else strip_update();
    if (voice_auto_active() && fresh) {
        char said[200];

        navstore_derive(store, e);
        snprintf(said, sizeof(said), "NAVTEX, %s", e->title);
        voice_say_clean(said, true);
    }
}

/* ------------------------------------------------------------------ search */

static int by_last(const void *a, const void *b)
{
    time_t ta, tb;

    navstore_on_freq(store, navtex_freqs[*(const int *)a].freq_hz, &ta);
    navstore_on_freq(store, navtex_freqs[*(const int *)b].freq_hz, &tb);
    if (ta != tb) return ta > tb ? -1 : 1;
    return *(const int *)a - *(const int *)b;
}

static void search_tune(void)
{
    search_t0 = lv_tick_get();
    search_chars = 0;
    tune(&navtex_freqs[search_order[search_at]]);
}

static void search_start(void)
{
    search_n = 0;
    for (int i = 0; i < NAVTEX_N; i++)
        if (!navtex_freqs[i].group) search_order[search_n++] = i;
    qsort(search_order, (size_t)search_n, sizeof(int), by_last);   /* those with messages first, the newest first */
    search_at = 0;
    searching = true;
    search_tune();
    if (btn_search.disp_btn) buttons_refresh(&btn_search);
    if (btn_search_2.disp_btn) buttons_refresh(&btn_search_2);
    strip_update();
}

static void search_stop(const char *why)
{
    if (!searching) return;
    searching = false;
    if (why) msg_update_text_fmt("%s", why);
    if (btn_search.disp_btn) buttons_refresh(&btn_search);
    if (btn_search_2.disp_btn) buttons_refresh(&btn_search_2);
    strip_update();
}

static void search_tick(int nchars)
{
    if (!searching) return;
    if (lv_tick_elaps(search_t0) > SEARCH_SETTLE_MS) search_chars += nchars;
    if (search_chars >= SEARCH_CHARS) {
        char b[96];

        snprintf(b, sizeof(b), _("NAVTEX: signal on %.1f kHz"), navtex_freqs[search_order[search_at]].freq_hz / 1000.0);
        search_stop(b);
        return;
    }
    if (lv_tick_elaps(search_t0) >= SEARCH_MS) {   /* the next one, round and round until stopped */
        search_at = (search_at + 1) % search_n;
        search_tune();
    }
}

/* Every UI_TICK_MS while the app is open: the header, then what the audio thread decoded */
static void ui_timer_cb(lv_timer_t *t)
{
    char       chars[RX_CHARS];
    dsc_call_t calls[DSC_PENDING_MAX];
    size_t     nchars;
    int        ncalls;
    static int tick;

    (void)t;
    header_update();

    pthread_mutex_lock(&rx_lock);
    nchars = rx_nchars;
    memcpy(chars, rx_chars, nchars);
    rx_nchars = 0;
    ncalls = dsc_npending;
    memcpy(calls, dsc_pending, ncalls * sizeof(calls[0]));
    dsc_npending = 0;
    pthread_mutex_unlock(&rx_lock);

    if (ncalls) {
        time_t now = time(NULL);
        char   hms[16];
        strftime(hms, sizeof(hms), "%H:%M:%S", gmtime(&now));
        for (int i = 0; i < ncalls; i++) {
            char detail[160], said[180];

            dsc_add_row(&calls[i], hms, signal_freq());
            dsc_detail(&calls[i], "", detail, sizeof(detail));
            snprintf(said, sizeof(said), "D S C call, %s", detail);
            if (voice_auto_active()) voice_say_clean(said, false);
        }
    }
    /* a new frequency: what was being read there is a message of its own */
    if (!dsc_mode && signal_freq() != asm_freq) {
        navmsg_flush(assem);
        asm_freq = signal_freq();
    }
    if (nchars) {
        char   said[RX_CHARS + 1];
        time_t now = time(NULL);

        last_char_ms = lv_tick_get();
        memcpy(said, chars, nchars);
        said[nchars] = '\0';
        if (view_now == V_LIVE || dsc_mode) voice_text_add(said);   /* read aloud as it comes, on the live text */
        text_add(chars, nchars);
        if (view_now == V_LIVE) {
            lv_label_set_text(label, screen_text);
            if (follow) body_scroll(LV_COORD_MAX);
        }
        for (size_t i = 0; i < nchars; i++) navmsg_char(assem, (unsigned char)chars[i], now);
    }
    search_tick((int)nchars);
    if (++tick % 10 == 0 && !dsc_mode) strip_update();   /* the clock of the search, the signal going */
}

static lv_obj_t *plain(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);

    lv_obj_remove_style_all(o);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return o;
}

static lv_obj_t *text_at(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, const lv_font_t *f, lv_color_t c)
{
    lv_obj_t *l = lv_label_create(parent);

    lv_obj_set_pos(l, x, y);
    if (w > 0) {   /* one line, cut with "..." */
        lv_obj_set_size(l, w, lv_font_get_line_height(f));
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
    }
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, "");
    return l;
}

static void build_views(void)
{
    lv_coord_t w = body_w, rh = (body_h - STRIP_H) / ROWS;

    /* the strip */
    strip = plain(body);
    lv_obj_set_size(strip, w, STRIP_H);
    lv_obj_set_style_border_side(strip, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(strip, 1, 0);
    lv_obj_set_style_border_color(strip, TC(row), 0);
    strip_left = text_at(strip, 10, 4, w - 330, &sony_18, TC(text_head));
    strip_badge = text_at(strip, w - 320, 4, 0, &lv_font_montserrat_16, TC(panel));
    lv_obj_set_style_bg_color(strip_badge, TC(warn), 0);
    lv_obj_set_style_bg_opa(strip_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(strip_badge, 4, 0);
    lv_obj_set_style_pad_hor(strip_badge, 6, 0);
    lv_obj_add_flag(strip_badge, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(strip_badge, LV_ALIGN_TOP_RIGHT, -204, 4);   /* grows to the left: "16 new messages" clear of the dot */
    strip_dot = plain(strip);
    lv_obj_set_size(strip_dot, 10, 10);
    lv_obj_set_pos(strip_dot, w - 196, 10);
    lv_obj_set_style_radius(strip_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(strip_dot, LV_OPA_COVER, 0);
    strip_right = text_at(strip, w - 180, 4, 172, &sony_18, TC(text_dim));

    /* the list */
    list_box = plain(body);
    lv_obj_set_pos(list_box, 0, STRIP_H);
    lv_obj_set_size(list_box, w, body_h - STRIP_H);
    for (int r = 0; r < ROWS; r++) {
        lv_obj_t *o = plain(list_box);

        rows[r].obj = o;
        lv_obj_set_pos(o, 4, r * rh + 2);
        lv_obj_set_size(o, w - 8, rh - 4);
        lv_obj_set_style_radius(o, 6, 0);
        lv_obj_set_style_bg_color(o, TC(sel_bg), 0);
        lv_obj_set_style_border_color(o, TC(focus), 0);
        rows[r].kind = text_at(o, 8, 4, 80, &sony_16, TC(info));
        rows[r].time = text_at(o, 8, rh / 2, 80, &sony_16, TC(text_dim));
        rows[r].dot = plain(o);
        lv_obj_set_size(rows[r].dot, 9, 9);
        lv_obj_set_pos(rows[r].dot, 90, 10);
        lv_obj_set_style_radius(rows[r].dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(rows[r].dot, TC(text), 0);
        lv_obj_set_style_bg_opa(rows[r].dot, LV_OPA_COVER, 0);
        rows[r].title = text_at(o, 106, 1, w - 8 - 106 - 170, &sony_22, TC(text));
        rows[r].sub = text_at(o, 106, rh / 2 - 2, w - 8 - 106 - 170, &sony_18, TC(text_dim));
        rows[r].km = text_at(o, w - 8 - 166, 3, 158, &sony_18, TC(text));
        lv_obj_set_style_text_align(rows[r].km, LV_TEXT_ALIGN_RIGHT, 0);
        rows[r].st = text_at(o, w - 8 - 166, rh / 2, 158, &sony_16, TC(text_dim));
        lv_obj_set_style_text_align(rows[r].st, LV_TEXT_ALIGN_RIGHT, 0);
    }

    /* the message */
    msg_box = plain(body);
    lv_obj_set_pos(msg_box, 0, STRIP_H);
    lv_obj_set_size(msg_box, w, body_h - STRIP_H);
    msg_title = text_at(msg_box, 10, 2, w - 20, &sony_24, TC(text));
    msg_badges = plain(msg_box);
    lv_obj_set_pos(msg_badges, 10, 34);
    lv_obj_set_size(msg_badges, LV_SIZE_CONTENT, 24);
    lv_obj_set_flex_flow(msg_badges, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(msg_badges, 8, 0);
    msg_info = text_at(msg_box, 10, 58, w - 20, &sony_16, TC(text_dim));
    msg_text = lv_obj_create(msg_box);
    lv_obj_remove_style_all(msg_text);
    lv_obj_set_pos(msg_text, 10, 82);
    lv_obj_set_size(msg_text, w - 20, body_h - STRIP_H - 84);
    lv_obj_set_flex_flow(msg_text, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(msg_text, 2, 0);
    lv_obj_set_scroll_dir(msg_text, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(msg_text, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_clear_flag(msg_text, LV_OBJ_FLAG_CLICKABLE);

    /* the live text (and DSC's calls) */
    scroll = lv_obj_create(body);
    lv_obj_remove_style_all(scroll);
    lv_obj_set_style_pad_all(scroll, 8, 0);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_clear_flag(scroll, LV_OBJ_FLAG_CLICKABLE);
    label = lv_label_create(scroll);
    lv_obj_set_width(label, lv_pct(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(label, &sony_22, 0);
    lv_obj_set_style_text_color(label, TC(text), 0);
    lv_label_set_text(label, "NAVTEX ready - 100 baud / 170 Hz shift\n");
    dsc_font = sony_18;
    dsc_font.fallback = &lv_font_montserrat_18;
    dsc_list = lv_obj_create(scroll);
    lv_obj_remove_style_all(dsc_list);
    lv_obj_set_size(dsc_list, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(dsc_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(dsc_list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
}

/* The mode's content, status line and buttons */
static void mode_show(void)
{
    if (!body)
        return;
    show(label, !dsc_mode);
    show(dsc_list, dsc_mode);
    view_set(dsc_mode ? V_LIVE : view_now);
    body_scroll(dsc_mode ? 0 : LV_COORD_MAX);
    if (btn_mode.disp_btn) buttons_refresh(&btn_mode);
    if (btn_dmode.disp_btn) buttons_refresh(&btn_dmode);
    header_update();
}

static void app_open(lv_obj_t *parent)
{
    const char *g = station_qth();

    pthread_mutex_lock(&rx_lock);
    dsc_npending = 0;
    pthread_mutex_unlock(&rx_lock);
    text_clear();

    decoder = navtex_decoder_create(0);
    if (decoder) {
        navtex_decoder_set_char_callback(decoder, char_cb, NULL);
        navtex_decoder_set_bit_callback(decoder, bit_cb, NULL);
    } else {
        fprintf(stderr, "NAVTEX: unable to create decoder\n");
    }
    dsc_reset = true;
    mkdir(NAVTEX_SAVE_DIR, 0755);
    lang_load();
    store = navstore_open(NAVTEX_STORE);
    assem = navmsg_asm_create(msg_cb, NULL);
    if (assem) navmsg_asm_keep_partial(assem, true);   /* a search finds messages in progress: kept too */
    asm_freq = signal_freq();
    top_e = sel_e = navstore_get(store, 0);
    new_count = 0;
    orig_only = false;
    searching = false;
    last_char_ms = 0;
    have_me = g && qth_grid_check(g);
    if (have_me) qth_str_to_pos(g, &my_lat, &my_lon);

    /* Full screen in the common app look; the main waterfall is hidden */
    dialog.obj = dialog_init(parent);
    dsp_set_waterfall_enabled(false);
    dsp_set_spectrum_enabled(false);
    app_frame_create(&frame, dialog.obj);
    lv_label_set_text(frame.head_right, "RX");

    body = lv_obj_create(dialog.obj);
    lv_obj_remove_style_all(body);
    app_frame_body(body);
    lv_obj_set_style_pad_all(body, 0, 0);
    lv_obj_clear_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    /* up into the header's place: the strip over the views says the frequency and the state */
    lv_obj_add_flag(frame.head_left, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(frame.head_right, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_y(body, 10);
    lv_obj_set_height(body, APP_FRAME_BODY_H + APP_FRAME_BODY_Y - 10);
    lv_obj_update_layout(dialog.obj);
    body_w = lv_obj_get_content_width(body);
    body_h = lv_obj_get_content_height(body);
    build_views();

    /* The body takes the MFK, its press and the volume knob, see body_key_cb */
    lv_group_add_obj(keyboard_group, body);
    lv_obj_add_event_cb(body, body_key_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(body, body_press_cb, LV_EVENT_CLICKED, NULL);
    lv_group_focus_obj(body);
    lv_group_set_editing(lv_obj_get_group(body), true);

    ui_timer = lv_timer_create(ui_timer_cb, UI_TICK_MS, NULL);
    view_now = V_LIST;
    mode_show();
}

static void app_close(void)
{
    navtex_decoder_t *d = decoder;

    search_stop(NULL);
    freq_list_close();
    lv_timer_del(ui_timer); ui_timer = NULL;
    decoder = NULL;     /* audio_in sees no decoder from here */
    if (d)
        navtex_decoder_destroy(d);
    pthread_mutex_lock(&rx_lock);
    rx_nchars = 0;
    pthread_mutex_unlock(&rx_lock);

    navmsg_flush(assem);      /* the message being read is kept as far as it went */
    navmsg_asm_destroy(assem);
    assem = NULL;
    navstore_close(store);
    store = NULL;
    sel_e = top_e = NULL;
    navtex_map_gone();
    map_obj = map_info = NULL;
    label = scroll = dsc_list = body = NULL;
    strip = strip_left = strip_badge = strip_dot = strip_right = NULL;
    list_box = msg_box = msg_title = msg_badges = msg_info = msg_text = NULL;
    dsp_set_waterfall_enabled(true);
    dsp_set_spectrum_enabled(true);
}

static void audio_in(unsigned int n, float *samples)
{
    navtex_decoder_t *d = decoder;

    if (d)
        navtex_decoder_process(d, samples, n);
}

/* The live text: left goes back and stops following, right forward; a step that no longer moves is the bottom:
 * follow again */
static void live_step(int d)
{
    lv_coord_t y = lv_obj_get_scroll_y(scroll);   /* before the step */

    if (d < 0) {
        follow = false;
        body_scroll(y - SCROLL_PX);
    } else {
        body_scroll(y + SCROLL_PX);
        if (lv_obj_get_scroll_y(scroll) == y) {
            follow = true;
            body_scroll(LV_COORD_MAX);
        }
    }
}

/* The MFK and the VOL knob; with an app open the main screen does not see the volume knob, so it is turned here.
 * The VOL press is the step back (the X6100 has no ESC key) */
static void body_key_cb(lv_event_t *e)
{
    uint32_t key = *(uint32_t *)lv_event_get_param(e);
    bool     vol_down = key == KEY_VOL_LEFT_EDIT || key == KEY_VOL_LEFT_SELECT;
    bool     vol_up = key == KEY_VOL_RIGHT_EDIT || key == KEY_VOL_RIGHT_SELECT;
    int      d = key == LV_KEY_LEFT || key == LV_KEY_UP ? -1 : key == LV_KEY_RIGHT || key == LV_KEY_DOWN ? 1 : 0;

    if (vol_down || vol_up) {
        radio_change_vol(vol_up ? 1 : -1);
        return;
    }
    if (searching) {   /* the key that stops the search does only that */
        search_stop(_("NAVTEX: search stopped"));
        return;
    }
    if (key == LV_KEY_ESC || key == KEY_VOL_PRESS) {
        back();
        return;
    }
    if (!d) return;
    if (dsc_mode || view_now == V_LIVE) live_step(d);
    else if (view_now == V_LIST) list_step(d);
    else if (view_now == V_MSG) lv_obj_scroll_by_bounded(msg_text, 0, -d * SCROLL_PX, LV_ANIM_OFF);
    else if (view_now == V_MAP) map_step(d);
}

/* MFK press: open, one step further */
static void body_press_cb(lv_event_t *e)
{
    (void)e;
    if (searching) {
        search_stop(_("NAVTEX: search stopped"));
        return;
    }
    if (dsc_mode) return;
    if (view_now == V_LIST && sel_e) view_set(V_MSG);
    else if (view_now == V_MSG && sel_e && sel_e->npos) view_set(V_MAP);
}

static void close_btn_cb(button_data_t *btn) { (void)btn; dialog_destruct(); }

/* NAVTEX: the live text and what is still waiting (the messages stay); DSC: the rows */
static void clear_btn_cb(button_data_t *btn)
{
    (void)btn;
    if (dsc_mode) {
        lv_obj_clean(dsc_list);
        return;
    }
    text_clear();
    lv_label_set_text(label, screen_text);   /* empty now */
    body_scroll(0);
}

/* The live text to a file, then cleared; DSC: the calls, oldest first */
static void save_cb(button_data_t *data)
{
    char   name[64];
    time_t now = time(NULL);
    FILE  *f;
    bool   ok = true;
    int    rows_n = dsc_list ? (int)lv_obj_get_child_cnt(dsc_list) : 0;

    if (dsc_mode ? !rows_n : !screen_len) {
        msg_update_text_fmt("Nothing to save");
        return;
    }
    mkdir(NAVTEX_SAVE_DIR, 0755);
    strftime(name, sizeof(name), dsc_mode ? NAVTEX_SAVE_DIR "/dsc-%Y%m%d-%H%M%S.txt"
                                          : NAVTEX_SAVE_DIR "/navtex-%Y%m%d-%H%M%S.txt", gmtime(&now));
    f = fopen(name, "w");
    if (f && dsc_mode) {
        for (int i = rows_n - 1; i >= 0 && ok; i--)
            ok = fputs(lv_obj_get_user_data(lv_obj_get_child(dsc_list, i)), f) >= 0;
    } else if (f) {
        ok = fwrite(screen_text, 1, screen_len, f) == screen_len;
    }
    if (!f || !ok) {
        if (f) fclose(f);
        msg_update_text_fmt("NAVTEX: save failed");
        return;
    }
    fclose(f);
    clear_btn_cb(data);
    msg_update_text_fmt("Saved %s", name + sizeof(NAVTEX_SAVE_DIR));
}

/* The mode's list of stations / channels; NAVTEX's with the last message heard on each */
static void freq_cb(button_data_t *data)
{
    (void)data;
    int n;
    const freq_list_item_t *list = mode_freqs(&n);

    search_stop(NULL);
    if (freq_list_is_open()) {
        freq_list_close();
        return;
    }
    if (!body) return;
    if (!dsc_mode) {
        for (int i = 0; i < NAVTEX_N; i++) {
            time_t last;
            int    k;

            navtex_shown[i] = navtex_freqs[i];
            if (navtex_freqs[i].group) continue;
            k = navstore_on_freq(store, navtex_freqs[i].freq_hz, &last);
            if (k) {
                char w[16];

                when(last, w, sizeof(w));
                snprintf(navtex_notes[i], sizeof(navtex_notes[i]), _("%s%slast %s, %d msg"),
                         navtex_freqs[i].note ? navtex_freqs[i].note : "", navtex_freqs[i].note ? "  ·  " : "", w, k);
                navtex_shown[i].note = navtex_notes[i];
            }
        }
        list = navtex_shown;
    }
    freq_list_open(body, dsc_mode ? "DSC - channels" : "NAVTEX - frequencies", list, n, 1000, short_label);
    lv_label_set_text(frame.status, view_hint());
}

/* NAVTEX <-> DSC; the tuning follows when it was on the other mode's channels */
static void mode_set(bool dsc)
{
    int n;
    const freq_list_item_t *list;
    int32_t dial = 0;

    if (dsc == dsc_mode)
        return;
    search_stop(NULL);
    freq_list_close();
    list = mode_freqs(&n);
    freq_list_base(list, n, 1000, cparam_i_get(cfg_fg_freq), &dial);
    bool on_channel = dial == cparam_i_get(cfg_fg_freq);

    navmsg_flush(assem);
    dsc_mode = dsc;
    dsc_reset = true;
    if (on_channel)
        tune(dsc ? &navtex_freqs[DSC_DEFAULT] : &navtex_freqs[1]);
    if (!dsc) view_now = V_LIST;
    mode_show();
}

static void mode_cb(button_data_t *data)
{
    (void)data;
    mode_set(!dsc_mode);
}

static void page_cb(button_data_t *data)
{
    search_stop(NULL);
    if (data == &btn_dpage) buttons_load_page(&page_dsc_2);
    else if (data == &btn_dpage_2) buttons_load_page(&page_dsc_1);
    else buttons_load_page(data == &btn_page ? &page_2 : &page_1);
}

static void open_cb(button_data_t *data)
{
    (void)data;
    search_stop(NULL);
    view_set(V_MSG);
}

static void live_cb(button_data_t *data)
{
    (void)data;
    search_stop(NULL);
    view_set(V_LIVE);
    lv_label_set_text(label, screen_text[0] ? screen_text : "NAVTEX ready - 100 baud / 170 Hz shift\n");
    body_scroll(LV_COORD_MAX);
}

static void list_cb(button_data_t *data)
{
    (void)data;
    search_stop(NULL);
    view_set(V_LIST);
}

static void search_cb(button_data_t *data)
{
    (void)data;
    if (searching) search_stop(_("NAVTEX: search stopped"));
    else if (!dsc_mode) search_start();
}

/* The message before / after in the list's order; the list follows it */
static void msg_go(int d)
{
    int i = navstore_index(store, sel_e) + d, top = navstore_index(store, top_e);
    navent_t *e = navstore_get(store, i);

    if (!e) return;
    sel_e = e;
    if (i < top) top_e = e;
    if (i > top + ROWS - 1) top_e = navstore_get(store, i - ROWS + 1);
    if (navstore_index(store, top_e) == 0) new_count = 0;
    msg_fill();
}

static void prev_cb(button_data_t *data) { (void)data; msg_go(-1); }
static void next_cb(button_data_t *data) { (void)data; msg_go(1); }

/* The language the messages are translated into, chosen here (not the screen's): kept on the card */
static void lang_load(void)
{
    char  b[8] = "";
    FILE *f = fopen(NAVTEX_LANG, "r");

    if (f) {
        if (!fgets(b, sizeof(b), f)) b[0] = 0;
        fclose(f);
    }
    navtr_set_target(!strncmp(b, "en", 2) ? "en" : "fr");
}

static void lang_set(const char *lang)
{
    FILE *f;

    if (!strcmp(lang, navtr_target())) return;
    navtr_set_target(lang);
    /* written aside then renamed: the radio switched off meanwhile keeps the old choice, never an empty file */
    if ((f = fopen(NAVTEX_LANG ".tmp", "w"))) {
        bool ok = fprintf(f, "%s\n", lang) > 0;

        ok = fclose(f) == 0 && ok;
        if (!ok || rename(NAVTEX_LANG ".tmp", NAVTEX_LANG)) remove(NAVTEX_LANG ".tmp");
    }
    navstore_retranslate(store);   /* the list's titles too */
}

/* Text: French, English, the original, French again: the language stays for the list and the next times */
static void orig_cb(button_data_t *data)
{
    (void)data;
    if (orig_only) {
        orig_only = false;
        lang_set("fr");
    } else if (!strcmp(navtr_target(), "fr"))
        lang_set("en");
    else
        orig_only = true;
    msg_fill();
}

static void map_cb(button_data_t *data) { (void)data; view_set(V_MAP); }
static void point_prev_cb(button_data_t *data) { (void)data; map_step(-1); }
static void point_next_cb(button_data_t *data) { (void)data; map_step(1); }
static void zoom_out_cb(button_data_t *data) { (void)data; navtex_map_zoom(-1); strip_update(); }
static void zoom_in_cb(button_data_t *data) { (void)data; navtex_map_zoom(1); strip_update(); }

static const char *mode_label(void)
{
    return dsc_mode ? "Mode:\nDSC" : "Mode:\nNAVTEX";
}

static const char *page1_label(void)
{
    return dsc_mode ? "(DSC 1:2)" : "(NAVTEX 1:2)";
}

static const char *page2_label(void)
{
    return dsc_mode ? "(DSC 2:2)" : "(NAVTEX 2:2)";
}

static const char *search_label(void)
{
    return searching ? "Stop\nsearch" : "Search";
}

static const char *orig_label(void)
{
    return orig_only ? "Text:\nOriginal" : !strcmp(navtr_target(), "en") ? "Text:\nEnglish" : "Text:\nFrench";
}
