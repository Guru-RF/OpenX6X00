// SPDX-License-Identifier: LGPL-2.1-or-later
//
// Xiegu X6100 LVGL GUI - named channel lists (channel_list.h).
//
// The file, as cJSON prints it (tabs, one key per line, a newline at the end):
//
//   { "version": 1, "channels": [ { "name": "NAVTEX MF", "frequency": 517000, "mode": "USB-D",
//     "agc": "SLOW", "pre": false, "att": false, "app": "NAVTEX" }, ... ] }
//
// An entry with a missing field, a wrong type, a frequency out of 1..4294967295 Hz or an
// unknown mode or AGC is left out, as the web configurator does. "app" (#346) is the one key
// that may be missing: the app a recall opens, written only for a channel that has one. An
// "app" that is no string, empty or longer than 11 bytes is read as none and the channel kept;
// a word this version does not know is kept as it is and opens nothing. Writes go through a .tmp
// file and a rename, since the web configurator may read the file at any moment.
//
// Copyright (c) 2026 Giovanni Ricciardi IU1WXY, own code of the IU1WXY firmware

#include "channel_list.h"
#include "board.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "cJSON.h"
#include "cfg/cfg_api.h"

#define CHANNELS_FILE   BOARD_DATA "/channels.json"
#define LIST_DIR        BOARD_DATA "/channel-lists"
#define LIST_INDEX      LIST_DIR "/index.json"
#define ACTIVE_FILE     LIST_DIR "/active"
#define DEFAULT_ID      "default"
#define COUNT(a)        (sizeof(a) / sizeof((a)[0]))

/* Only the radio changes active. The page can rename any list and delete inactive ones.
 * The original file stays in place, including on cards with no channel-lists directory. */
static char active[CHANNEL_LIST_ID_MAX];
static char list_path[sizeof(LIST_DIR "/.json") + CHANNEL_LIST_ID_MAX];

static channel_t        list[CHANNELS_MAX];
static uint16_t         list_len;
static struct timespec  file_time;     /* mtime when this GUI last read or wrote the file */
static void           (*changed)(void);

void channels_on_change(void (*cb)(void)) {
    changed = cb;
}

/* What a new radio starts with: weather and navigation broadcasts worth a listen. The RTTY, WEFAX and NAVTEX ones
 * open their app when recalled (#346) */
static const channel_t presets[] = {
    { "NAVTEX MF",       517000,   radio_mode_usb_dig, radio_agc_slow, .app = "NAVTEX" },
    { "NAVTEX HF",       4208500,  radio_mode_usb_dig, radio_agc_slow, .app = "NAVTEX" },
    { "SHANNON VOLMET",  3413000,  radio_mode_usb,     radio_agc_fast },
    { "SHANNON VOLMET",  5505000,  radio_mode_usb,     radio_agc_fast },
    { "SHANNON VOLMET",  8957000,  radio_mode_usb,     radio_agc_fast },
    { "SHANNON VOLMET",  13264000, radio_mode_usb,     radio_agc_fast },
    { "RTTY DWD DDK2",   4582200,  radio_mode_usb_dig, radio_agc_fast, .app = "RTTY" },
    { "RTTY DWD DDH7",   7645200,  radio_mode_usb_dig, radio_agc_fast, .app = "RTTY" },
    { "RTTY DWD DDK9",   10100000, radio_mode_usb_dig, radio_agc_fast, .app = "RTTY" },
    { "RTTY DWD DDH9",   11038200, radio_mode_usb_dig, radio_agc_fast, .app = "RTTY" },
    { "RTTY DWD DDH8",   14466500, radio_mode_usb_dig, radio_agc_fast, .app = "RTTY" },
    { "WEFAX DWD DDH3",  3853500,  radio_mode_usb_dig, radio_agc_slow, .app = "WEFAX" },
    { "WEFAX DWD DDK3",  7878470,  radio_mode_usb_dig, radio_agc_slow, .app = "WEFAX" },
    { "WEFAX DWD DDK6",  13881000, radio_mode_usb_dig, radio_agc_slow, .app = "WEFAX" },
    { "WEFAX GYA",       11085000, radio_mode_usb_dig, radio_agc_slow, .app = "WEFAX" },
    { "WEFAX GYA",       8038500,  radio_mode_usb_dig, radio_agc_slow, .app = "WEFAX" },
    { "WEFAX GYA",       4608500,  radio_mode_usb_dig, radio_agc_slow, .app = "WEFAX" },
    { "WEFAX GYA",       2617000,  radio_mode_usb_dig, radio_agc_slow, .app = "WEFAX" },
};

/* The first name of each table is also what an unknown value is written as */
static const struct { radio_mode_t mode; const char *name; } mode_names[] = {
    { radio_mode_usb, "USB" },      { radio_mode_lsb, "LSB" },
    { radio_mode_lsb_dig, "LSB-D" }, { radio_mode_usb_dig, "USB-D" },
    { radio_mode_cw, "CW" },        { radio_mode_cwr, "CWR" },
    { radio_mode_am, "AM" },        { radio_mode_nfm, "NFM" },
    { radio_mode_sam, "SAM" },      { radio_mode_wfm, "WFM" },
};

static const struct { radio_agc_t agc; const char *name; } agc_names[] = {
    { radio_agc_auto, "AUTO" }, { radio_agc_off, "OFF" },
    { radio_agc_slow, "SLOW" }, { radio_agc_fast, "FAST" },
};

const char *channels_mode_name(radio_mode_t mode) {
    for (size_t i = 0; i < COUNT(mode_names); i++)
        if (mode_names[i].mode == mode) return mode_names[i].name;
    return mode_names[0].name;
}

bool channels_mode_parse(const char *value, radio_mode_t *mode) {
    if (!value || !mode) return false;
    for (size_t i = 0; i < COUNT(mode_names); i++)
        if (!strcmp(mode_names[i].name, value)) {
            *mode = mode_names[i].mode;
            return true;
        }
    return false;
}

const char *channels_agc_name(radio_agc_t agc) {
    for (size_t i = 0; i < COUNT(agc_names); i++)
        if (agc_names[i].agc == agc) return agc_names[i].name;
    return agc_names[0].name;
}

bool channels_agc_parse(const char *value, radio_agc_t *agc) {
    if (!value || !agc) return false;
    for (size_t i = 0; i < COUNT(agc_names); i++)
        if (!strcmp(agc_names[i].name, value)) {
            *agc = agc_names[i].agc;
            return true;
        }
    return false;
}

/* The apps a channel may open (#346): the receive apps a broadcast is listened to in */
static const char *const app_ids[] = { "RTTY", "WEFAX", "NAVTEX", "SSTV" };

const char *channels_app_id(uint8_t i) {
    return i < COUNT(app_ids) ? app_ids[i] : NULL;
}

bool channels_app_known(const char *app) {
    for (size_t i = 0; app && i < COUNT(app_ids); i++)
        if (!strcmp(app_ids[i], app)) return true;
    return false;
}

const char *channels_app_next(const char *app) {
    for (size_t i = 0; app && i < COUNT(app_ids); i++)
        if (!strcmp(app_ids[i], app)) return i + 1 < COUNT(app_ids) ? app_ids[i + 1] : "";
    return app_ids[0];
}

static bool file_mtime(struct timespec *t) {
    struct stat st;

    if (stat(list_path, &st) != 0) return false;
    *t = st.st_mtim;
    return true;
}

/* One entry of the file, false when it has to be left out */
static bool parse_entry(const cJSON *it, channel_t *c) {
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "name"));
    const cJSON *freq = cJSON_GetObjectItemCaseSensitive(it, "frequency");
    const cJSON *pre = cJSON_GetObjectItemCaseSensitive(it, "pre");
    const cJSON *att = cJSON_GetObjectItemCaseSensitive(it, "att");
    const char *app = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "app"));

    if (!name || !cJSON_IsNumber(freq) || !cJSON_IsBool(pre) || !cJSON_IsBool(att))
        return false;
    if (freq->valuedouble <= 0 || freq->valuedouble > UINT32_MAX)
        return false;
    if (!channels_mode_parse(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "mode")), &c->mode) ||
        !channels_agc_parse(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "agc")), &c->agc))
        return false;
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->freq = (uint32_t)freq->valuedouble;
    c->pre = cJSON_IsTrue(pre);
    c->att = cJSON_IsTrue(att);
    /* Optional (#346): a file from before it has none. One that does not fit is no app, not a channel left out */
    snprintf(c->app, sizeof(c->app), "%s", app && strlen(app) < sizeof(c->app) ? app : "");
    return true;
}

static char *read_all(FILE *f) {
    if (fseek(f, 0, SEEK_END) != 0) return NULL;

    long size = ftell(f);

    if (size < 0 || fseek(f, 0, SEEK_SET) != 0) return NULL;

    char *buf = malloc(size + 1);

    if (buf && fread(buf, 1, size, f) != (size_t)size) {
        free(buf);
        return NULL;
    }
    if (buf) buf[size] = '\0';
    return buf;
}

static bool valid_id(const char *id) {
    return !strcmp(id, DEFAULT_ID) || (strlen(id) == CHANNEL_LIST_ID_MAX - 1 &&
                                      strspn(id, "0123456789abcdef") == CHANNEL_LIST_ID_MAX - 1);
}

size_t channels_catalog(channel_list_info_t **out) {
    FILE *f = fopen(LIST_INDEX, "rb");

    *out = NULL;
    if (!f) {
        if (errno != ENOENT) return 0;
        *out = malloc(sizeof(**out));
        if (!*out) return 0;
        **out = (channel_list_info_t){DEFAULT_ID, "Default"};
        return 1;
    }
    char *text = read_all(f);
    fclose(f);
    cJSON *index = text ? cJSON_Parse(text) : NULL;
    free(text);
    size_t n = 0;
    const cJSON *item;

    if (cJSON_IsObject(index)) *out = calloc(cJSON_GetArraySize(index), sizeof(**out));
    if (*out) {
        cJSON_ArrayForEach(item, index) {
            if (!valid_id(item->string) || !cJSON_IsString(item) || !item->valuestring[0] ||
                strlen(item->valuestring) >= CHANNEL_NAME_MAX) {
                n = 0;
                break;
            }
            strcpy((*out)[n].id, item->string);
            strcpy((*out)[n].name, item->valuestring);
            n++;
        }
    }
    cJSON_Delete(index);
    if (!n) {
        free(*out);
        *out = NULL;
    }
    return n;
}

const char *channels_active_id(void) {
    return active;
}

static void path_for(const char *id, char *path) {
    if (!strcmp(id, DEFAULT_ID))
        strcpy(path, CHANNELS_FILE);
    else
        snprintf(path, sizeof(list_path), LIST_DIR "/%s.json", id);
}

static bool write_file(const char *path, const char *text) {
    char tmp[sizeof(list_path) + 5];

    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");

    if (!f) return false;

    /* On the card before the rename: /mnt is FAT, written out about 30 s later, and a power cut in between
     * left a short or empty list. A card error is a failed save */
    bool ok = fputs(text, f) != EOF && fputc('\n', f) != EOF && fflush(f) == 0 && fsync(fileno(f)) == 0;

    ok = fclose(f) == 0 && ok;
    if (ok && rename(tmp, path) == 0) {
        int dfd = open(!strcmp(path, CHANNELS_FILE) ? BOARD_DATA : LIST_DIR, O_RDONLY | O_DIRECTORY);

        if (dfd >= 0) {
            fsync(dfd);
            close(dfd);
        }
        return true;
    }
    remove(tmp);
    return false;
}

void channels_reload_if_changed(void) {
    struct timespec t;

    if (!active[0] || (file_mtime(&t) && (t.tv_sec != file_time.tv_sec || t.tv_nsec != file_time.tv_nsec)))
        channels_load();
}

/* Check the new document before committing the selection. Only then replace the rows and
 * notify the rest of the GUI, so a failed read or a full card leaves the old list intact. */
static bool load_list(const char *id, bool selecting) {
    char path[sizeof(list_path)];
    path_for(id, path);
    FILE *f = fopen(path, "rb");

    if (!f) {
        if (errno != ENOENT || selecting || strcmp(id, DEFAULT_ID)) return false;
        strcpy(active, DEFAULT_ID);
        strcpy(list_path, path);
        memcpy(list, presets, sizeof(presets));
        list_len = COUNT(presets);
        return channels_save();
    }

    struct stat st;
    char *text = fstat(fileno(f), &st) == 0 ? read_all(f) : NULL;
    fclose(f);
    if (!text) return false;
    cJSON *json = cJSON_Parse(text);
    free(text);
    const cJSON *arr = cJSON_GetObjectItemCaseSensitive(json, "channels");
    if (!cJSON_IsArray(arr) || (selecting && !write_file(ACTIVE_FILE, id))) {
        cJSON_Delete(json);
        return false;
    }

    if (!active[0] || selecting) strcpy(active, id);
    strcpy(list_path, path);
    file_time = st.st_mtim;
    const cJSON *it;
    list_len = 0;
    cJSON_ArrayForEach(it, arr) {
        if (list_len == CHANNELS_MAX) break;
        if (cJSON_IsObject(it) && parse_entry(it, &list[list_len])) list_len++;
    }
    cJSON_Delete(json);
    if (changed) changed();
    return true;
}

bool channels_load(void) {
    if (active[0]) return load_list(active, false);

    FILE *f = fopen(ACTIVE_FILE, "rb");
    if (!f) return errno == ENOENT && load_list(DEFAULT_ID, false);

    char id[sizeof(active) + 1];
    bool ok = fgets(id, sizeof(id), f) != NULL;
    fclose(f);
    if (!ok) return false;
    id[strcspn(id, "\n")] = 0;
    return valid_id(id) && load_list(id, false);
}

bool channels_select(const char *id) {
    if (!id || !valid_id(id)) return false;
    if (!strcmp(id, active)) return channels_load();

    /* Serialize with Delete on the page, including a selection from an already open picker. */
    int fd = open(LIST_DIR, O_RDONLY | O_DIRECTORY);
    if (fd < 0) return false;
    bool ok = false;
    if (flock(fd, LOCK_EX) == 0) {
        channel_list_info_t *items;
        size_t n = channels_catalog(&items);
        for (size_t i = 0; i < n; i++)
            if (!strcmp(items[i].id, id)) {
                ok = load_list(id, true);
                break;
            }
        free(items);
    }
    close(fd);
    return ok;
}

bool channels_save(void) {
    if (!active[0]) return false;
    cJSON *json = cJSON_CreateObject();
    bool ok = cJSON_AddNumberToObject(json, "version", 1) != NULL;
    cJSON *arr = cJSON_AddArrayToObject(json, "channels");

    ok = ok && arr;

    for (uint16_t i = 0; ok && i < list_len; i++) {
        const channel_t *c = &list[i];
        cJSON *o = cJSON_CreateObject();

        ok = o && cJSON_AddItemToArray(arr, o);
        if (!ok) {
            cJSON_Delete(o);
            break;
        }
        cJSON_AddStringToObject(o, "name", c->name);
        cJSON_AddNumberToObject(o, "frequency", c->freq);
        cJSON_AddStringToObject(o, "mode", channels_mode_name(c->mode));
        cJSON_AddStringToObject(o, "agc", channels_agc_name(c->agc));
        cJSON_AddBoolToObject(o, "pre", c->pre);
        cJSON_AddBoolToObject(o, "att", c->att);
        if (c->app[0]) cJSON_AddStringToObject(o, "app", c->app);
    }

    char *text = ok ? cJSON_Print(json) : NULL;

    cJSON_Delete(json);
    ok = text && write_file(list_path, text);
    if (ok) file_mtime(&file_time);
    cJSON_free(text);
    if (ok && changed) changed();
    return ok;
}

bool channels_delete(uint16_t i) {
    if (i >= list_len) return false;

    channel_t gone = list[i];
    size_t tail = (list_len - i - 1) * sizeof(channel_t);

    memmove(&list[i], &list[i + 1], tail);
    list_len--;
    if (channels_save()) return true;

    memmove(&list[i + 1], &list[i], tail);
    list[i] = gone;
    list_len++;
    return false;
}

bool channels_set_name(uint16_t i, const char *name) {
    if (i >= list_len || !name) return false;

    char old[CHANNEL_NAME_MAX];

    memcpy(old, list[i].name, sizeof(old));
    snprintf(list[i].name, sizeof(list[i].name), "%s", name);
    if (channels_save()) return true;

    memcpy(list[i].name, old, sizeof(old));
    return false;
}

bool channels_set_app(uint16_t i, const char *app) {
    if (i >= list_len || (app && strlen(app) >= CHANNEL_APP_MAX)) return false;

    char old[CHANNEL_APP_MAX];

    memcpy(old, list[i].app, sizeof(old));
    snprintf(list[i].app, sizeof(list[i].app), "%s", app ? app : "");
    if (channels_save()) return true;

    memcpy(list[i].app, old, sizeof(old));
    return false;
}

const char *channels_display_name(uint16_t i) {
    static char numbered[CHANNEL_NAME_MAX];

    if (i >= list_len) return "";
    if (list[i].name[0]) return list[i].name;
    snprintf(numbered, sizeof(numbered), "CHANNEL %u", i + 1);
    return numbered;
}

/* Saving and recognising a channel use exactly the same VFO settings. */
static void read_vfo(channel_t *c) {
    /* The carrier's: the dial, but in RTTY with the dial on the mark (#495) */
    c->freq = cparam_i_get(cfg_fg_freq) + cparam_i_get(cfg_carrier_offset);
    c->mode = cparam_i_get(cfg_cur_mode);
    c->agc = cparam_i_get(cfg_cur_agc);
    c->pre = cparam_i_get(cfg_cur_pre) != 0;
    c->att = cparam_i_get(cfg_cur_att) != 0;
}

const char *channels_current_name(void) {
    channel_t vfo;

    read_vfo(&vfo);
    for (uint16_t i = 0; i < list_len; i++) {
        const channel_t *c = &list[i];

        if (c->freq == vfo.freq && c->mode == vfo.mode && c->agc == vfo.agc &&
            c->pre == vfo.pre && c->att == vfo.att)
            return channels_display_name(i);
    }
    return NULL;
}

bool channels_add_current(void) {
    if (list_len == CHANNELS_MAX) return false;

    channel_t *c = &list[list_len];

    memset(c, 0, sizeof(*c));
    read_vfo(c);
    list_len++;
    if (channels_save()) return true;
    list_len--;
    return false;
}

bool channels_add_named(const char *name) {
    if (!channels_load() || !channels_add_current()) return false;
    if (name && *name && !channels_set_name(channels_count() - 1, name)) {
        channels_delete(channels_count() - 1);  /* written without its name: out again */
        return false;
    }
    return true;
}

bool channels_move(uint16_t from, uint16_t to) {
    if (from >= list_len || to >= list_len) return false;

    channel_t c = list[from];

    if (from < to)
        memmove(&list[from], &list[from + 1], (to - from) * sizeof(channel_t));
    else
        memmove(&list[to + 1], &list[to], (from - to) * sizeof(channel_t));
    list[to] = c;
    return true;
}

int16_t channels_relative(int16_t recalled, int8_t step) {
    if (!step || !channels_load() || !list_len) return -1;
    if (recalled < 0 || recalled >= list_len) return step < 0 ? list_len - 1 : 0;
    return (recalled + (step < 0 ? list_len - 1 : 1)) % list_len;
}

/* The scanner takes a snapshot when it builds its Channels source. */
void channels_for_scan(void (*add)(int32_t freq, radio_mode_t mode, const char *name)) {
    if (!channels_load()) return;
    for (uint16_t i = 0; i < list_len; i++)
        add(list[i].freq, list[i].mode, list[i].name);
}

uint16_t channels_count(void) {
    return list_len;
}

const channel_t *channels_get(uint16_t i) {
    return i < list_len ? &list[i] : NULL;
}
