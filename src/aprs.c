/* SPDX-License-Identifier: LGPL-2.1-or-later
 * APRS 1.0.1 station positions. Mercury owns the modem frame and CRC. */
#include "aprs.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum {
    FEND  = 0xc0,
    FESC  = 0xdb,
    TFEND = 0xdc,
    TFESC = 0xdd
};

static bool digit(int c) {
    return c >= '0' && c <= '9';
}

static bool call_char(int c) {
    return digit(c) || (c >= 'A' && c <= 'Z');
}

static bool source(uint8_t *p, const char *call) {
    size_t   n    = strcspn(call, "-");
    unsigned ssid = 0;

    if (!n || n > 6)
        return false;
    for (size_t i = 0; i < 6; i++) {
        int c = i < n ? call[i] : ' ';
        if (i < n && !call_char(c))
            return false;
        p[i] = c << 1;
    }
    if (call[n]) {
        const char *s = call + n + 1;
        if (!digit(*s) || strlen(s) > 2)
            return false;
        for (; *s; s++) {
            if (!digit(*s))
                return false;
            ssid = 10 * ssid + (*s - '0');
        }
        if (ssid > 15)
            return false;
    }
    p[6] = 0x61 | (ssid << 1);
    return true;
}

bool aprs_beacon(uint8_t out[APRS_BEACON_SIZE], const char *call, double lat, double lon) {
    if (!call || !source(out + 9, call) || !(fabs(lat) <= 90 && fabs(lon) <= 180))
        return false;

    /* With these addresses, UI/PID and printable position, no byte needs KISS escaping.
     * Round before splitting degrees and minutes, so 59.999' carries into the degrees. */
    out[0] = FEND;
    out[1] = 0;
    for (int i = 0; i < 6; i++)
        out[2 + i] = "APRS  "[i] << 1;
    out[8]  = 0xe0;
    out[16] = 0x03;
    out[17] = 0xf0;
    int a = (int)lround(fabs(lat) * 6000), b = (int)lround(fabs(lon) * 6000);
    int n = snprintf((char *)out + 18, APRS_BEACON_SIZE - 18, "!%02d%02d.%02d%c/%03d%02d.%02d%c-", a / 6000,
                     a / 100 % 60, a % 100, lat < 0 ? 'S' : 'N', b / 6000, b / 100 % 60, b % 100, lon < 0 ? 'W' : 'E');
    out[APRS_BEACON_SIZE - 1] = FEND;
    return n == 20;
}

static bool address(const uint8_t *p, char call[10]) {
    int n = 0;
    for (int i = 0; i < 6; i++) {
        int c = p[i] >> 1;
        if (p[i] & 1)
            return false;
        if (c == ' ')
            continue;
        if (!call_char(c) || n != i)
            return false;
        call[n++] = c;
    }
    unsigned ssid = (p[6] >> 1) & 15;
    call[n]       = 0;
    if (ssid)
        snprintf(call + n, 10 - n, "-%u", ssid);
    return n > 0;
}

/* ddmm.hhN or dddmm.hhE, full precision only */
static bool coordinate(const uint8_t *p, bool lon, double *value) {
    int deg = 0;
    for (int i = 0; i < (lon ? 3 : 2); i++) {
        if (!digit(*p))
            return false;
        deg = deg * 10 + (*p++ - '0');
    }
    if (!digit(p[0]) || p[0] > '5' || !digit(p[1]) || p[2] != '.' || !digit(p[3]) || !digit(p[4]))
        return false;
    int mins = (p[0] - '0') * 1000 + (p[1] - '0') * 100 + (p[3] - '0') * 10 + p[4] - '0';
    *value   = deg + mins / 6000.0;
    if (*value > (lon ? 180 : 90))
        return false;
    if (p[5] == (lon ? 'W' : 'S'))
        *value = -*value;
    else if (p[5] != (lon ? 'E' : 'N'))
        return false;
    return true;
}

/* APRS 1.0.1 chapter 9. Table, two four-character base-91 numbers, symbol, csT. */
static bool compressed(const uint8_t *p, aprs_station_t *s) {
    if (p[0] != '/' && p[0] != '\\' && !(p[0] >= 'A' && p[0] <= 'Z') && !(p[0] >= 'a' && p[0] <= 'j'))
        return false;
    int y = 0, x = 0;
    for (int i = 1; i <= 8; i++) {
        if (p[i] < '!' || p[i] > '{')
            return false;
        if (i <= 4)
            y = y * 91 + p[i] - '!';
        else
            x = x * 91 + p[i] - '!';
    }
    s->lat = 90 - y / 380926.0;
    s->lon = x / 190463.0 - 180;
    return s->lat >= -90 && s->lon <= 180 && p[9] >= '!' && p[9] <= '~';
}

static bool timestamp(const uint8_t *p) {
    for (int i = 0; i < 6; i++)
        if (!digit(p[i]))
            return false;
    int a = 10 * (p[0] - '0') + p[1] - '0';
    int b = 10 * (p[2] - '0') + p[3] - '0';
    int c = 10 * (p[4] - '0') + p[5] - '0';
    if (p[6] == 'h')
        return a < 24 && b < 60 && c < 60;
    return (p[6] == 'z' || p[6] == '/') && a >= 1 && a <= 31 && b < 24 && c < 60;
}

static bool position(const uint8_t *p, size_t len, aprs_station_t *s) {
    char other[10];

    if (!len || *p++ != 0) /* standard KISS data only */
        return false;
    len--;
    for (int i = 0;; i++) {
        if (i >= 10 || len < 7 || !address(p, i == 1 ? s->call : other))
            return false;
        bool last = p[6] & 1;
        p += 7;
        len -= 7;
        if (last) {
            if (!i)
                return false;
            break;
        }
    }
    if (len < 3 || p[0] != 0x03 || p[1] != 0xf0)
        return false;
    uint8_t type = p[2];
    p += 3;
    len -= 3;
    if (type == '/' || type == '@') {
        if (len < 7 || !timestamp(p))
            return false;
        p += 7;
        len -= 7;
    } else if (type != '!' && type != '=') {
        return false;
    }
    if (len < 13)
        return false;
    if (!digit(p[0]))
        return compressed(p, s);
    return len >= 19 && (p[8] == '/' || p[8] == '\\' || call_char(p[8])) && p[18] >= '!' && p[18] <= '~' &&
           coordinate(p, false, &s->lat) && coordinate(p + 9, true, &s->lon);
}

bool aprs_receive(aprs_rx_t *rx, const uint8_t *data, size_t len, time_t now) {
    bool changed = false;
    while (len--) {
        uint8_t c = *data++;
        if (c == FEND) {
            aprs_station_t s = {.at = now};
            if (rx->in_frame && !rx->escaped && position(rx->bytes, rx->used, &s)) {
                int i = 0;
                while (i < rx->count && strcmp(rx->heard[i].call, s.call))
                    i++;
                if (i == rx->count && i < APRS_HEARD)
                    rx->count++;
                if (i == APRS_HEARD)
                    i--;
                memmove(rx->heard + 1, rx->heard, i * sizeof(s));
                rx->heard[0] = s;
                changed      = true;
            }
            rx->in_frame = true;
            rx->used     = 0;
            rx->escaped  = false;
        } else if (rx->in_frame) {
            if (rx->escaped) {
                if (c != TFEND && c != TFESC) {
                    rx->in_frame = false;
                    continue;
                }
                c           = c == TFEND ? FEND : FESC;
                rx->escaped = false;
            } else if (c == FESC) {
                rx->escaped = true;
                continue;
            }
            if (rx->used < sizeof(rx->bytes))
                rx->bytes[rx->used++] = c;
            else
                rx->in_frame = false; /* discard the whole oversized frame */
        }
    }
    return changed;
}
