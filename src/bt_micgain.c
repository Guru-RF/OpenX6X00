/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI
 *
 *  The headset mic's gain kept for each headset: see bt_micgain.h
 */

#include "bt_micgain.h"

#include "board.h"
#include "bt_dev.h"
#include "params/params.h"
#include "cfg/cfg_api.h"

#include <stdio.h>
#include <string.h>

#define GAINS_FILE  BOARD_DATA "/bt_mic_gains"
#define GAINS_MAX   16

typedef struct {
    char addr[18];
    int  gain;
} kept_t;

static kept_t kept[GAINS_MAX];
static int    kept_n = -1;      /* -1: not read yet */
static char   cur[18];          /* the headset followed last */

static void load(void) {
    FILE *f;
    char  line[64];

    if (kept_n >= 0) return;
    kept_n = 0;
    f = fopen(GAINS_FILE, "r");
    if (!f) return;
    while (kept_n < GAINS_MAX && fgets(line, sizeof(line), f)) {
        kept_t *k = &kept[kept_n];

        if (sscanf(line, "%17s %d", k->addr, &k->gain) == 2 && strlen(k->addr) == 17) {
            if (k->gain < -20) k->gain = -20;
            if (k->gain > 20) k->gain = 20;
            kept_n++;
        }
    }
    fclose(f);
}

static void save(void) {
    FILE *f = fopen(GAINS_FILE ".new", "w");

    if (!f) return;
    for (int i = 0; i < kept_n; i++) fprintf(f, "%s %d\n", kept[i].addr, kept[i].gain);
    if (fclose(f) == 0) rename(GAINS_FILE ".new", GAINS_FILE);
}

static kept_t *find(const char *addr) {
    for (int i = 0; i < kept_n; i++) {
        if (strcmp(kept[i].addr, addr) == 0) return &kept[i];
    }
    return NULL;
}

/* "bluez_source.8A_2D_F0_01_3B_45.handsfree_head_unit" -> "8A:2D:F0:01:3B:45" */
static bool src_addr(const char *src, char addr[18]) {
    const char *p = strchr(src, '.');

    if (!p || strlen(p + 1) < 17) return false;
    for (int i = 0; i < 17; i++) {
        char c = p[1 + i];

        addr[i] = (i % 3 == 2) ? ':' : c;
        if (i % 3 == 2 ? (c != '_' && c != ':') : !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) return false;
    }
    addr[17] = '\0';
    return true;
}

bool micgain_follow(const char *src) {
    char    addr[18];
    kept_t *k;

    if (!src || !src_addr(src, addr)) return false;
    load();
    strcpy(cur, addr);
    k = find(addr);
    if (!k) {
        micgain_keep();
        return false;
    }
    if (k->gain == param_i_get(cfg_bt_mic_gain)) return false;
    param_i_set(cfg_bt_mic_gain, k->gain);
    return true;
}

void micgain_keep(void) {
    int     gain = param_i_get(cfg_bt_mic_gain);
    kept_t *k;

    if (!cur[0]) return;
    load();
    k = find(cur);
    if (k && k->gain == gain) return;
    if (!k) {
        if (kept_n == GAINS_MAX) {      /* full: the oldest goes */
            memmove(&kept[0], &kept[1], sizeof(kept[0]) * (GAINS_MAX - 1));
            kept_n--;
        }
        k = &kept[kept_n++];
        strcpy(k->addr, cur);
    }
    k->gain = gain;
    save();
}

bool micgain_others(char *out, size_t size) {
    size_t len = 0;
    int    shown = 0;

    load();
    out[0] = '\0';
    for (int i = 0; i < kept_n && len + 1 < size; i++) {
        char     name[32];
        bt_dev_t d;

        if (strcmp(kept[i].addr, cur) == 0) continue;
        snprintf(name, sizeof(name), "%.8s", kept[i].addr);     /* the MAC's start where bt_dev has no name */
        for (int j = 0; j < bt_dev_count(); j++) {
            if (bt_dev_get(j, &d) && strcmp(d.addr, kept[i].addr) == 0 && d.name[0]) {
                snprintf(name, sizeof(name), "%.14s", d.name);
                break;
            }
        }
        len += snprintf(out + len, size - len, "%s%s %+d dB", shown ? ", " : "", name, kept[i].gain);
        shown++;
    }
    return shown > 0;
}
