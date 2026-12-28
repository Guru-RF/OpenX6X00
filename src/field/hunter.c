/*
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * xOTA Hunter reads the same spots as Cluster, including the sites' spots.
 */

#include "hunter.h"
#include "flog.h"
#include "../cluster/client.h"

#include <ctype.h>
#include <string.h>

/* Field Ops also posts programmes without an Activity button. Require
 * the tag alongside the reference: a locator alone is no Tiles spot,
 * and a GMA mountain can have the same shape as a SOTA summit. */
static const char *field_spot(const cluster_spot_t *s, hunter_row_t *row) {
    char text[sizeof(s->comment)];
    for (size_t i = 0; i < sizeof(text); i++) {
        text[i] = (char)toupper((unsigned char)s->comment[i]);
        if (!text[i]) break;
    }
    text[sizeof(text) - 1] = 0;
    const char *sep = " ,;:()[]!?\t";
    char *save, *tag = strtok_r(text, sep, &save);
    while (tag) {
        char *word = strtok_r(NULL, sep, &save);
        if (!word) break;
        char prog = field_ref_prog(word);
        if (prog && strchr("KTCMG", prog) && !strcmp(tag, field_prog_sig(prog))) {
            snprintf(row->ref, sizeof(row->ref), "%s", word);
            return field_prog_sig(prog);
        }
        if (!strcmp(tag, "GMA") && (prog == 'S' || prog == 'L')) {
            snprintf(row->ref, sizeof(row->ref), "%s", word);
            return "GMA";
        }
        if (!strcmp(tag, "ARLHS") || !strcmp(tag, "LH")) {
            if (field_ref_lh(word, row->ref, sizeof(row->ref))) return "LH";
            if (strlen(word) == 3) {
                char *number = strtok_r(NULL, sep, &save);
                if (!number) break;
                char pair[sizeof(text)];
                snprintf(pair, sizeof(pair), "%s %s", word, number);
                if (field_ref_lh(pair, row->ref, sizeof(row->ref))) return "LH";
            }
        }
        tag = word;
    }
    return NULL;
}

bool hunter_row(const cluster_spot_t *spot, uint16_t now_min, hunter_row_t *row) {
    static const char *const modes[] = {
        [CLUSTER_MODE_CW] = "CW", [CLUSTER_MODE_LSB] = "LSB", [CLUSTER_MODE_USB] = "USB",
        [CLUSTER_MODE_DIGI] = "USB-D", [CLUSTER_MODE_AM] = "AM", [CLUSTER_MODE_FM] = "FM",
    };
    uint8_t bits = cluster_spot_details(spot, row->ref, sizeof(row->ref));
    row->type = NULL;
    if (!bits || (bits & CLUSTER_ACT_SOTA)) row->type = field_spot(spot, row);
    if (!row->type && bits) {
        /* On a multi-programme spot keep the type and reference together. */
        char prog = field_ref_prog(row->ref);
        row->type = prog == 'S' ? "SOTA" : field_prog_sig(prog);
        for (int i = 0; !row->type && i < CLUSTER_ACT_COUNT; i++)
            if (bits & (1u << i)) row->type = cluster_act_names[i];
    }
    if (!row->type) return false;
    row->mode = modes[cluster_guess_mode(spot)];
    row->age_min = cluster_age_min(spot->utc_min, now_min);
    if (row->age_min >= 1440 - 5) row->age_min = 0;  /* clock skew allowed by cluster_store_expire */
    return true;
}
