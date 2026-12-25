/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *
 *  Xiegu X6100 LVGL GUI - WSPR transmit helpers
 */

#include "wspr.h"

#include "../qth/qth.h"
#include "wsprd.h"
#include "wsprsim_utils.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* pack_call aligns the district digit in column three. Only letters (then
 * padding) fit in the remaining three columns. */
static bool plain_call(const char *call, size_t len) {
    if (len < 4 || len > 6) {
        return false;
    }
    size_t digit = isdigit((unsigned char)call[2]) ? 2 : 1;
    if (!isdigit((unsigned char)call[digit]) || len > digit + 4) {
        return false;
    }
    bool letter = false;
    for (size_t i = 0; i < digit; i++) {
        if (!isalnum((unsigned char)call[i])) {
            return false;
        }
        letter |= isalpha((unsigned char)call[i]) != 0;
    }
    for (size_t i = digit + 1; i < len; i++) {
        if (!isalpha((unsigned char)call[i])) {
            return false;
        }
    }
    return letter;
}

bool wspr_call_valid(const char *call) {
    const char *slash = strchr(call, '/');
    if (!slash) {
        return plain_call(call, strlen(call));
    }

    size_t left = slash - call;
    const char *right = slash + 1;
    size_t len = strlen(right);
    if (left >= 1 && left <= 3) {
        for (size_t i = 0; i < left; i++) {
            if (!isalnum((unsigned char)call[i])) {
                return false;
            }
        }
        return plain_call(right, len);
    }
    /* Suffix codes for 00..09 would decode as letters. */
    return plain_call(call, left) &&
           ((len == 1 && isalnum((unsigned char)right[0])) ||
            (len == 2 && right[0] >= '1' && right[0] <= '9' && isdigit((unsigned char)right[1])));
}

static bool encode_frame(const char *call, const char *grid, int dbm, bool locator, uint8_t *symbols) {
    char msg[23];   /* wsprsim's longest message: "<XX0/XX0XXX> FN42AB 37" */
    if (!wspr_call_valid(call) || strlen(grid) < 4 || !qth_grid_check(grid) ||
        dbm < 0 || dbm > 60 || (dbm % 10 != 0 && dbm % 10 != 3 && dbm % 10 != 7)) {
        return false;
    }
    if (locator) {
        if (!strchr(call, '/') || strlen(grid) < 6) {
            return false;
        }
        snprintf(msg, sizeof(msg), "<%s> %.6s %d", call, grid, dbm);
    } else if (strchr(call, '/')) {
        snprintf(msg, sizeof(msg), "%s %d", call, dbm);
    } else {
        snprintf(msg, sizeof(msg), "%s %.4s %d", call, grid, dbm);
    }
    for (char *p = msg; *p; p++) {
        *p = toupper((unsigned char)*p);
    }
    /* It unpacks the message again to check it, with the hash tables */
    char *hashtab = calloc(HASHTAB_SIZE, HASHTAB_ENTRY_LEN);
    char *loctab  = calloc(HASHTAB_SIZE, LOCTAB_ENTRY_LEN);
    bool  ok      = hashtab && loctab && get_wspr_channel_symbols(msg, hashtab, loctab, symbols) != 0;

    free(hashtab);
    free(loctab);
    return ok;
}

bool wspr_encode(const char *call, const char *grid, int dbm, uint8_t symbols[WSPR_SYMBOLS]) {
    return encode_frame(call, grid, dbm, false, symbols);
}

bool wspr_encode_locator(const char *call, const char *grid, int dbm, uint8_t symbols[WSPR_SYMBOLS]) {
    return encode_frame(call, grid, dbm, true, symbols);
}

int16_t *wspr_synth(const uint8_t symbols[WSPR_SYMBOLS], float f0, uint32_t rate, uint32_t *n) {
    double   spsym = rate * WSPR_SYMBOL_S;
    uint32_t len   = (uint32_t)(spsym * WSPR_SYMBOLS);
    uint32_t ramp  = rate / 100;    /* 10 ms on and off */
    int16_t *out   = malloc(sizeof(int16_t) * len);
    double   phi   = 0.0;

    if (!out) {
        return NULL;
    }
    for (uint32_t k = 0; k < len; k++) {
        int    sym = symbols[(uint32_t)(k / spsym)];
        double f   = f0 + (sym - 1.5) * WSPR_TONE_HZ;
        float  a   = 32767.0f * 0.8f;

        if (k < ramp) {
            a *= (float)k / ramp;
        } else if (len - k < ramp) {
            a *= (float)(len - k) / ramp;
        }
        out[k] = (int16_t)(sin(phi) * a);
        phi = fmod(phi + 2.0 * M_PI * f / rate, 2.0 * M_PI);
    }
    *n = len;
    return out;
}

int wspr_dbm(float watts) {
    static const int levels[] = {0, 3, 7, 10, 13, 17, 20, 23, 27, 30, 33, 37, 40, 43, 47, 50, 53, 57, 60};
    float dbm  = 10.0f * log10f(fmaxf(watts, 0.001f) * 1000.0f);
    int   best = 0;

    for (size_t k = 1; k < sizeof(levels) / sizeof(levels[0]); k++) {
        if (fabsf(levels[k] - dbm) < fabsf(levels[best] - dbm)) {
            best = k;
        }
    }
    return levels[best];
}
