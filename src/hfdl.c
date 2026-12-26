/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include "hfdl.h"
#include "cJSON.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Station facts from dumphfdl 1.7.0, etc/systable.conf version 52.
 * Retain frequency order (the indexes are used in ground station reports). */
static const hfdl_station_t stations[] = {
    {1, "San Francisco, California", 38.384587, -121.759647,
     {21934, 17919, 13276, 11327, 10081, 8927, 6559, 5508}},
    {2, "Molokai, Hawaii", 21.184428, -157.186846,
     {21937, 17919, 13324, 13312, 13276, 11348, 11312, 10027, 8936, 8912, 6565, 5514}},
    {3, "Reykjavik, Iceland", 63.847168, -22.455754,
     {17985, 15025, 11184, 8977, 6712, 5720, 3900}},
    {4, "Riverhead, New York", 40.881922, -72.63762,
     {21931, 17919, 13276, 11387, 8912, 6661, 5652}},
    {5, "Auckland, New Zealand", -37.015757, 174.809637,
     {17916, 13351, 10084, 8921, 6535, 5583}},
    {6, "Hat Yai, Thailand", 6.937536, 100.388451,
     {21949, 17928, 13270, 10066, 8825, 6535, 5655}},
    {7, "Shannon, Ireland", 52.744089, -8.926752,
     {11384, 10081, 8942, 8843, 6532, 5547, 3455, 2998}},
    {8, "Johannesburg, South Africa", -26.129658, 28.206078,
     {21949, 17922, 13321, 11321, 8834, 5529, 4681, 3016}},
    {9, "Barrow, Alaska", 71.25849, -156.577447,
     {21937, 21928, 17934, 17919, 11354, 10093, 10027, 8936, 8927, 6646, 5544, 5538, 5529, 4687, 4654, 3497, 3007, 2992, 2944}},
    {10, "Muan, South Korea", 35.032377, 126.238644,
     {21931, 17958, 13342, 10060, 8939, 6619, 5502, 2941}},
    {11, "Albrook, Panama", 9.084681, -79.373969,
     {17901, 13264, 10063, 8894, 6589, 5589}},
    {13, "Santa Cruz, Bolivia", -17.671199, -63.157088,
     {21997, 17916, 13315, 11318, 8957, 6628, 4660}},
    {14, "Krasnoyarsk, Russia", 56.152603, 92.583337,
     {21990, 17912, 13321, 10087, 8886, 6596, 5622}},
    {15, "Al Muharraq, Bahrain", 26.308529, 50.472318,
     {21982, 17967, 13312, 10030, 8885, 6646, 5544, 2986}},
    {16, "Agana, Guam", 13.488833, 144.828233,
     {21928, 17919, 13312, 11306, 8927, 6652, 5451}},
    {17, "Canarias, Spain", 27.960945, -15.405608,
     {21955, 17928, 13303, 11348, 8948, 6529}},
};

hfdl_channel_t hfdl_channel(int row) {
    if (row < 0)
        return (hfdl_channel_t){0};
    for (unsigned i = 0; i < sizeof(stations) / sizeof(*stations); i++) {
        const hfdl_station_t *s = &stations[i];
        for (int j = 0; s->khz[j]; j++)
            if (row-- == 0)
                return (hfdl_channel_t){s, 1000 * s->khz[j]};
    }
    return (hfdl_channel_t){0};
}

void hfdl_expire(hfdl_data_t *data, time_t now) {
    for (int i = data->count - 1; i >= 0; i--)
        if (now < data->tracks[i].seen || now - data->tracks[i].seen >= HFDL_TTL)
            data->tracks[i] = data->tracks[--data->count];
}

static cJSON *field(const cJSON *o, const char *key) {
    return cJSON_GetObjectItemCaseSensitive(o, key);
}

static const char *str(const cJSON *o, const char *key) {
    const char *s = cJSON_GetStringValue(field(o, key));
    return s ? s : "";
}

static void track(hfdl_data_t *d, const cJSON *pos, const char *name, time_t now) {
    cJSON *lat = field(pos, "lat"), *lon = field(pos, "lon");
    if (!cJSON_IsNumber(lat) || !cJSON_IsNumber(lon) || fabs(lat->valuedouble) > 90 || fabs(lon->valuedouble) > 180 ||
        !*name || strlen(name) >= sizeof(d->tracks[0].name))
        return;

    int i, oldest = 0;
    for (i = 0; i < d->count; i++) {
        if (!strcmp(name, d->tracks[i].name))
            break;
        if (d->tracks[i].seen < d->tracks[oldest].seen)
            oldest = i;
    }
    if (i == HFDL_TRACKS)
        i = oldest;
    if (i == d->count)
        d->count++;
    hfdl_track_t *t = &d->tracks[i];
    strcpy(t->name, name);
    t->lat  = lat->valuedouble;
    t->lon  = lon->valuedouble;
    t->seen = now;
}

/* Only actual reports, never a predicted waypoint or a ground station. */
static void adsc(hfdl_data_t *d, cJSON *ac, const char *name, time_t now) {
    cJSON *arinc = field(ac, "arinc622"), *ads = field(arinc, "adsc");
    if (!cJSON_IsTrue(field(arinc, "crc_ok")) || !cJSON_IsFalse(field(ads, "err")))
        return;
    cJSON *tags = field(ads, "tags"), *tag;
    cJSON_ArrayForEach(tag, tags) {
        static const char *const reports[] = {"basic_report",   "emerg_basic_report", "lat_dev_change_event",
                                              "vspd_chg_event", "alt_range_event",    "wpt_change_event"};
        for (unsigned i = 0; i < sizeof(reports) / sizeof(*reports); i++)
            if (field(tag, reports[i]))
                track(d, field(tag, reports[i]), name, now);
    }
}

bool hfdl_parse(hfdl_data_t *d, int hz, const char *line, time_t now) {
    cJSON *root  = cJSON_ParseWithOpts(line, NULL, true);
    cJSON *frame = field(root, "hfdl"), *freq = field(frame, "freq");
    cJSON *lp = field(frame, "lpdu"), *np = field(lp, "hfnpdu"), *ac = field(np, "acars");
    bool   valid = cJSON_IsNumber(freq) && freq->valuedouble == hz &&
                   (cJSON_IsFalse(field(lp, "err")) || cJSON_IsFalse(field(field(frame, "spdu"), "err")));
    if (!valid)
        goto done;
    d->frames++;
    if (!cJSON_IsFalse(field(lp, "err")) || !cJSON_IsFalse(field(np, "err")))
        goto done;

    const char *id = str(np, "flight_id");
    if (!*id)
        id = str(field(lp, "ac_info"), "icao");
    if (!*id)
        id = str(field(field(lp, "src"), "ac_info"), "icao");
    track(d, field(np, "pos"), id, now);

    if (cJSON_IsFalse(field(ac, "err")) && cJSON_IsTrue(field(ac, "crc_ok"))) {
        const char *flight = str(ac, "flight"), *reg = str(ac, "reg");
        const char *text = str(ac, "msg_text");
        struct tm   utc;
        gmtime_r(&now, &utc);
        char *msg = d->log[d->messages++ % HFDL_HISTORY];
        snprintf(msg, sizeof(d->log[0]), "%02d:%02d:%02dZ %d kHz  %s %s [%s] %s", utc.tm_hour, utc.tm_min, utc.tm_sec,
                 hz / 1000, flight, reg, str(ac, "label"), *text ? text : "(no text)");
        for (char *p = msg; *p; p++)
            if ((unsigned char)*p < ' ' || (unsigned char)*p >= 127)
                *p = ' ';
        adsc(d, ac, *flight ? flight : reg, now);
    }
done:
    cJSON_Delete(root);
    return valid;
}
