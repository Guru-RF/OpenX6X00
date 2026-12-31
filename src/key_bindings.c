// SPDX-License-Identifier: LGPL-2.1-or-later
// Action choices from Settings > Keys, also served to the browser.
#include "key_bindings.h"
#include "board.h"

#include <string.h>

static const key_action_t front_actions[] = {
    {"None", ACTION_NONE, "None"},
    {"Screenshot", ACTION_SCREENSHOT, "Screenshot"},
    {"RX recorder on/off", ACTION_RECORDER, "RX rec"},
    {"RX / SDR", ACTION_RX_SDR, "RX / SDR"},
    {"Screen rec on/off", ACTION_SCREEN_REC, "Screen\nrec"},
    {"Mute", ACTION_MUTE, "Mute"},
    {"Charger Off/On/Shadow", ACTION_CHARGER, "Charger"},    /* General > CONTROLS > Charger to its next state (#276) */
    {"Frequency lock on/off", ACTION_FREQ_LOCK, "Dial lock"},
    {"Speech mode", ACTION_VOICE_MODE, "Speech"},
    {"Step up", ACTION_STEP_UP, "Step up"},
    {"Step down", ACTION_STEP_DOWN, "Step down"},     /* FST's long press until it is changed */
    {"WF mode", ACTION_WF_MODE, "WF mode"},
    {"WF 3D on/off", ACTION_WF_3D, "WF 3D"},
    {"WF full screen on/off", ACTION_WF_FULL, "WF full"},
    {"CW decoder on/off", ACTION_CW_DECODER, "CW\ndecoder"},
    {"CW ZAP", ACTION_CW_ZAP, "CW ZAP"},
    {"SWL panel", ACTION_SWL_PANEL, "SWL"},
    {"SWL: save channel", ACTION_SWL_SAVE, "SWL save"},
    {"ATT on/off", ACTION_ATT_TOGGLE, "ATT"},
    {"PRE on/off", ACTION_PRE_TOGGLE, "PRE"},
    {"Tuner on/off", ACTION_ATU_TOGGLE, "ATU"},
    {"Tuner: tune", ACTION_ATU_TUNE, "ATU tune"},
    {"TUNE ext. tuner on/off", ACTION_EXT_TUNE, "Ext TUNE"},
    /* Digital modes, in the order of the Modes menu */
    {"APP RTTY", ACTION_APP_RTTY, "RTTY"},
    {"APP FT8", ACTION_APP_FT8, "FT8"},
    {"APP WSPR", ACTION_APP_WSPR, "WSPR"},
    {"APP JS8", ACTION_APP_JS8, "JS8"},
    {"APP SSTV", ACTION_APP_SSTV, "SSTV"},
    {"APP WeFax", ACTION_APP_WEFAX, "WeFax"},
    {"APP NavTex", ACTION_APP_NAVTEX, "NavTex"},
    {"APP RADE", ACTION_APP_FREEDV, "RADE"},
    /* Tools */
    {"APP Cluster", ACTION_APP_CLUSTER, "Cluster"},
    {"APP xOTA Hunter", ACTION_APP_XOTA, "xOTA\nHunter"},
    {"APP CW Trainer", ACTION_APP_CWTRAINER, "CW\nTrainer"},
    {"APP Mic Shy", ACTION_APP_MIC_SHY, "Mic Shy"},
    {"APP CW Keyboard", ACTION_APP_CW_KBD, "CW\nKeyboard"},
    {"APP CW Console", ACTION_APP_CW_CONSOLE, "CW\nConsole"},
    {"APP Mail", ACTION_APP_MAIL, "Mail"},
    {"APP Field Ops", ACTION_APP_FIELD, "Field Ops"},
    {"APP Bands", ACTION_APP_BANDS, "Bands"},
    {"APP Propagation", ACTION_APP_PROPAGATION, "Propa-\ngation"},
    {"APP Channels", ACTION_APP_CHANNELS, "Channels"},
    {"APP SWL list", ACTION_APP_SWL, "SWL list"},
    {"APP Scanner", ACTION_APP_SCAN, "Scanner"},
    {"APP Internet radio", ACTION_APP_IRADIO, "Internet\nradio"},
    {"APP Zello", ACTION_APP_ZELLO, "Zello"},
    {"APP SVXConnect", ACTION_APP_SVX, "SVXConnect"},
    {"APP AllStarLink", ACTION_APP_ALLSTAR, "AllStarLink"},
    {"APP EchoLink", ACTION_APP_ECHOLINK, "EchoLink"},
    {"APP DMR", ACTION_APP_DMR, "DMR"},
    {"APP D-Star/Fusion", ACTION_APP_DV, "D-Star/\nFusion"},
    {"APP HFDL", ACTION_APP_HFDL, "HFDL"},
    {"APP Flights", ACTION_APP_FLIGHTS, "Flights"},
    {"APP HF Air Band", ACTION_APP_AERO, "HF Air\nBand"},
    {"APP CB", ACTION_APP_CB, "CB"},
    {"APP Weather", ACTION_APP_METEO, "Weather"},
    {"APP RX recorder", ACTION_APP_RECORDER, "RX\nrecorder"},
    {"APP SWR Scan", ACTION_APP_SWRSCAN, "SWR Scan"},
    {"APP GPS", ACTION_APP_GPS, "GPS"},
    {"APP QTH grid", ACTION_APP_QTH, "QTH grid"},
    {"APP Settings", ACTION_APP_SETTINGS, "Settings"},
};

static const key_action_t mic_actions[] = {
    {"None", ACTION_NONE},
    {"RX recorder on/off", ACTION_RECORDER},
    {"Screen rec on/off", ACTION_SCREEN_REC},
    {"Mute", ACTION_MUTE},
    {"Charger Off/On/Shadow", ACTION_CHARGER},
    {"Step up", ACTION_STEP_UP},
    {"Step down", ACTION_STEP_DOWN},
    {"Frequency lock on/off", ACTION_FREQ_LOCK},
    {"Speech mode", ACTION_VOICE_MODE},
    {"NR toggle", ACTION_NR_TOGGLE},
    {"NB toggle", ACTION_NB_TOGGLE},
    {"WF mode", ACTION_WF_MODE},
    {"WF 3D on/off", ACTION_WF_3D},
    {"WF full screen on/off", ACTION_WF_FULL},
    {"CW decoder on/off", ACTION_CW_DECODER},
    {"CW ZAP", ACTION_CW_ZAP},
    {"SWL panel", ACTION_SWL_PANEL},
    {"SWL: save channel", ACTION_SWL_SAVE},
    {"ATT on/off", ACTION_ATT_TOGGLE},
    {"PRE on/off", ACTION_PRE_TOGGLE},
    {"Tuner on/off", ACTION_ATU_TOGGLE},
    {"Tuner: tune", ACTION_ATU_TUNE},
    {"TUNE ext. tuner on/off", ACTION_EXT_TUNE},
};

/* Only the short presses and the main page have a built-in handler to fall back to.
 * The existing long and mic keys keep their stored names and action numbers. */
#define CUSTOM(name, label, section, key) {name, label, section, key, KEY_DEFAULT, &(uint8_t){KEY_DEFAULT}, &(bool){false}}
#define STORED(field, label, section, initial) {#field, label, section, KEYPAD_UNKNOWN, initial, &params.field, &params.dirty.field}

const key_binding_t key_bindings[] = {
    CUSTOM("tap_fst", "FST", KEYS_SHORT, KEYPAD_FST),
    CUSTOM("tap_atu", "ATU", KEYS_SHORT, KEYPAD_ATU),
    CUSTOM("tap_ab", "A/B", KEYS_SHORT, KEYPAD_AB),
    CUSTOM("tap_band_up", "BAND UP", KEYS_SHORT, KEYPAD_BAND_UP),
    CUSTOM("tap_band_down", "BAND DOWN", KEYS_SHORT, KEYPAD_BAND_DOWN),
    CUSTOM("tap_am", "AM", KEYS_SHORT, KEYPAD_MODE_AM),
    CUSTOM("tap_cw", "CW", KEYS_SHORT, KEYPAD_MODE_CW),
    CUSTOM("tap_ssb", "SSB", KEYS_SHORT, KEYPAD_MODE_SSB),
    CUSTOM("main_f1", "F1", KEYS_MAIN, KEYPAD_F1),
    CUSTOM("main_f2", "F2", KEYS_MAIN, KEYPAD_F2),
    CUSTOM("main_f3", "F3", KEYS_MAIN, KEYPAD_F3),
    CUSTOM("main_f4", "F4", KEYS_MAIN, KEYPAD_F4),
    CUSTOM("main_f5", "F5", KEYS_MAIN, KEYPAD_F5),
    STORED(long_gen, "GEN", KEYS_LONG, ACTION_SCREENSHOT),
    STORED(long_app, "APP", KEYS_LONG, ACTION_APP_RECORDER),
    STORED(long_key, "KEY", KEYS_LONG, ACTION_NONE),
    STORED(long_msg, "MSG", KEYS_LONG, ACTION_RECORDER),
    STORED(long_dfn, "DFN", KEYS_LONG, ACTION_VOICE_MODE),
    STORED(long_dfl, "DFL", KEYS_LONG, ACTION_WF_FULL),
    STORED(long_fst, "FST", KEYS_LONG, ACTION_STEP_DOWN),
    STORED(press_f1, "F1", KEYS_MIC, ACTION_STEP_UP),
    STORED(press_f2, "F2", KEYS_MIC, ACTION_NONE),
#ifdef BOARD_X6200
    STORED(press_f3, "F3", KEYS_MIC, ACTION_NONE),   /* H-22 only */
#endif
    STORED(long_f1, "F1 long", KEYS_MIC, ACTION_STEP_DOWN),
    STORED(long_f2, "F2 long", KEYS_MIC, ACTION_NONE),
#ifdef BOARD_X6200
    STORED(long_f3, "F3 long", KEYS_MIC, ACTION_NONE),
#endif
};

const size_t key_binding_count = sizeof(key_bindings) / sizeof(key_bindings[0]);

const key_action_t *key_actions(key_section_t section, size_t *count) {
    if (section == KEYS_MIC) {
        *count = sizeof(mic_actions) / sizeof(mic_actions[0]);
        return mic_actions;
    }
    *count = sizeof(front_actions) / sizeof(front_actions[0]);
    return front_actions;
}

static const key_action_t *find_action(key_section_t section, int action) {
    size_t count;
    const key_action_t *list = key_actions(section, &count);

    for (size_t i = 0; i < count; i++)
        if (list[i].action == action) return &list[i];
    return NULL;
}

const key_binding_t *key_by_name(const char *name) {
    for (size_t i = 0; i < key_binding_count; i++)
        if (!strcmp(key_bindings[i].name, name)) return &key_bindings[i];
    return NULL;
}

const key_action_t *key_override(keypad_key_t key) {
    for (size_t i = 0; i < key_binding_count; i++) {
        const key_binding_t *b = &key_bindings[i];
        if (b->key == key && b->initial == KEY_DEFAULT && *b->value != KEY_DEFAULT)
            return find_action(b->section, *b->value);
    }
    return NULL;
}

bool key_assign(const key_binding_t *b, int action) {
    if (!b || (action != b->initial && !find_action(b->section, action))) return false;
    params_lock();
    *b->value = action;
    params_unlock(b->dirty);
    return true;
}

/* Once before loading the DB, or explicitly from either editor. */
void key_defaults(bool save) {
    if (save) params_lock();
    for (size_t i = 0; i < key_binding_count; i++) {
        const key_binding_t *b = &key_bindings[i];
        *b->value = b->initial;
        if (save) *b->dirty = true;
    }
    if (save) params_unlock(NULL);
}
