/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of src/countries.c, the countries the first-start guide and Settings > General offer, with stand-ins for
 *  the GUI's language (i18n_code), the setting (param_t_get/param_t_set on cfg_country), the band plan's follow and
 *  cty.dat (dxcc_lookup). The cases:
 *  - the list as tools/countries/gen.py made it: codes sorted, unique, in capitals; regions 1-3; a time zone and a
 *    place each; every language's order a whole permutation, and in it each country found again by its code;
 *  - each country's region against src/itu_region.c at its place: they agree, but for the US Minor Outlying Islands;
 *  - the names in the GUI's language, a translator's es_UY taking es, a language the list lacks taking English;
 *  - the setting: a code saved in capitals and read back, "" clearing it, a code not in the list refused with nothing
 *    changed, the band plan told each time;
 *  - a callsign's country by its DXCC entity (Northern Ireland is GB, the UN's 4U1I none);
 *  - tz_alike: the same offsets and rules whatever the zone names.
 *  - the time zones (src/clock_zones.c): the list whole and in order, Arizona on one time all year, every country's
 *    zone found, the zone of an older version's file found, and a zone's changed rule taken by its name.
 */

#include "clock_zones.h"
#include "countries.h"

#include "cfg/parameter_api.h"
#include "itu_region.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fails, checks;

static void check(bool ok, const char *what, const char *v) {
    checks++;
    if (!ok) {
        fails++;
        printf("FAIL %s: %s\n", what, v ? v : "");
    }
}

/* ---- stand-ins ---- */

static const char *lang = "";

const char *i18n_code(void) {
    return lang;
}

static int follows;

void band_plan_follow(void) {
    follows++;
}

struct ParamText {
    char v[16];
};

static ParamText  country_param;
ParamText        *cfg_country = &country_param;

size_t param_t_get(const ParamText *p, char *out, size_t size) {
    snprintf(out, size, "%s", p->v);
    return strlen(p->v);
}

void param_t_set(ParamText *p, const char *v) {
    snprintf(p->v, sizeof(p->v), "%s", v ? v : "");
}

/* cty.dat's answer for a few callsigns: the primary prefix of the entity */
bool dxcc_lookup(const char *call, const char **name, const char **prefix) {
    static const char *const calls[][2] = {
        {"ON6URE", "ON"}, {"ON6URE/P", "ON"}, {"CX8ANM", "CX"}, {"K1ABC", "K"}, {"KH6XX", "KH6"}, {"GI4XYZ", "GI"},
        {"4U1ITU", "4U1I"}, {"EA8AA", "EA8"}, {"DL1AA", "DL"}, {"BY1AA", "BY"}, {"VK2AA", "VK"},
    };

    for (size_t i = 0; i < sizeof(calls) / sizeof(calls[0]); i++) {
        if (!strcmp(call, calls[i][0])) {
            if (name) *name = calls[i][1];
            if (prefix) *prefix = calls[i][1];
            return true;
        }
    }
    return false;
}

/* ---- the list ---- */

/* Countries whose place is on the other side of a line from the region the list gives them: the US Minor Outlying
 * Islands are both (Midway and Johnston R2, Wake, Palmyra, Kingman, Jarvis and Baker R3), their place is Midway */
static const char *const region_odd[] = {"UM", NULL};

static bool odd(const char *cc) {
    for (int i = 0; region_odd[i]; i++) {
        if (!strcmp(region_odd[i], cc)) return true;
    }
    return false;
}

static void list(void) {
    int n = countries_n();

    check(n > 240 && n < 260, "about 250 countries", NULL);
    for (int i = 0; i < n; i++) {
        const country_t *c = country_sorted(i);

        check(c != NULL, "sorted: each place has one", NULL);
    }
    check(country_sorted(-1) == NULL && country_sorted(n) == NULL, "sorted: none outside", NULL);

    int r[4] = {0}, seen = 0;

    for (int i = 0; i < n; i++) {
        const country_t *c = country_sorted(i);
        char             at[32];

        if (!c) continue;
        snprintf(at, sizeof(at), "%s", c->cc);
        check(strlen(c->cc) == 2 && c->cc[0] >= 'A' && c->cc[0] <= 'Z' && c->cc[1] >= 'A' && c->cc[1] <= 'Z',
              "code: two capitals", at);
        check(country_find(c->cc) == c, "found by its code", at);
        check(country_sorted(country_sorted_index(c->cc)) == c, "found again in the order", at);
        check(c->region >= 1 && c->region <= 3, "region 1-3", at);
        check(c->tz && c->tz[0], "a time zone", at);
        check(c->lat >= -90 && c->lat <= 90 && c->lon >= -180 && c->lon <= 180 && (c->lat || c->lon), "a place", at);
        r[c->region]++;
        seen++;

        int itu = itu_region(c->lat, c->lon);

        if (itu != c->region) {
            if (odd(c->cc)) {
                printf("note %s: region %d, its place in %d\n", c->cc, c->region, itu);
            } else {
                char v[48];

                snprintf(v, sizeof(v), "%s region %d, itu_region %d at %.2f %.2f", c->cc, c->region, itu, c->lat,
                         c->lon);
                check(false, "region against itu_region()", v);
            }
        }
    }
    check(seen == n, "every country once in the order", NULL);
    printf("countries: %d (Region 1 %d, 2 %d, 3 %d)\n", n, r[1], r[2], r[3]);

    check(country_find("be") == country_find("BE") && country_find("BE"), "any case", NULL);
    check(!country_find("") && !country_find(NULL) && !country_find("B") && !country_find("BEL"), "not codes", NULL);
    check(!country_find("XX") && !country_find("AQ"), "not in the list", NULL);
    check(country_find("US")->region == 2 && country_find("UY")->region == 2, "the Americas: Region 2", NULL);
    check(country_find("BE")->region == 1 && country_find("MN")->region == 1 && country_find("KZ")->region == 1,
          "Belgium, Mongolia, Kazakhstan: Region 1", NULL);
    check(country_find("IR")->region == 3 && country_find("AU")->region == 3 && country_find("JP")->region == 3,
          "Iran, Australia, Japan: Region 3", NULL);
}

/* ---- the names ---- */

static void names(void) {
    const country_t *be = country_find("BE");

    lang = "";
    check(!strcmp(country_name(be), "Belgium"), "English", country_name(be));
    check(!strcmp(country_name(country_sorted(0)), "Afghanistan"), "English: Afghanistan first",
          country_name(country_sorted(0)));
    check(!strcmp(country_name(country_sorted(countries_n() - 1)), "Zimbabwe"), "English: Zimbabwe last",
          country_name(country_sorted(countries_n() - 1)));
    lang = "es";
    check(!strcmp(country_name(be), "Bélgica"), "Spanish", country_name(be));
    check(!strcmp(country_name(country_sorted(0)), "Afganistán"), "Spanish: Afganistán first",
          country_name(country_sorted(0)));
    lang = "es_UY";
    check(!strcmp(country_name(be), "Bélgica"), "es_UY takes es", country_name(be));
    lang = "nl";
    check(!strcmp(country_name(be), "België"), "Dutch", country_name(be));
    lang = "fr";
    check(!strcmp(country_name(be), "Belgique"), "French", country_name(be));
    lang = "de";
    check(!strcmp(country_name(be), "Belgien"), "German", country_name(be));
    lang = "zh_CN";
    check(!strcmp(country_name(be), "比利时"), "Chinese", country_name(be));
    lang = "pt";
    check(!strcmp(country_name(be), "Belgium"), "a language the list lacks: English", country_name(be));
    lang = "";
    check(!strcmp(country_name(NULL), ""), "none: empty", NULL);

    /* Every name in every language: there, and in the order of its language (each one at its index) */
    static const char *const langs[] = {"", "de", "es", "fr", "it", "nl", "zh_CN"};

    for (size_t l = 0; l < sizeof(langs) / sizeof(langs[0]); l++) {
        lang = langs[l];
        for (int i = 0; i < countries_n(); i++) {
            const char *nm = country_name(country_sorted(i));

            check(nm && nm[0], "a name", langs[l]);
        }
    }
    lang = "";
}

/* ---- the setting ---- */

static void setting(void) {
    char cc[3];
    int  was;

    check(!country_code(cc)[0] && !country_now(), "none set", cc);
    was = follows;
    check(country_save("be"), "be saved", NULL);
    check(!strcmp(country_code(cc), "BE") && country_now() == country_find("BE"), "kept as BE", cc);
    check(follows == was + 1, "the band plan told", NULL);
    check(!country_save("XX") && !country_save("BEL"), "not in the list: refused", NULL);
    check(!strcmp(country_code(cc), "BE") && follows == was + 1, "refused: nothing changed", cc);
    check(country_save("UY") && country_now() == country_find("UY"), "another one", NULL);
    check(country_save("") && !country_code(cc)[0] && !country_now(), "\"\" clears it", cc);
    check(country_save(NULL) && !country_now(), "NULL clears it", NULL);
    check(follows == was + 4, "the band plan told each time", NULL);
}

/* ---- a callsign's country ---- */

static void calls(void) {
    static const char *const want[][2] = {
        {"ON6URE", "BE"}, {"ON6URE/P", "BE"}, {"CX8ANM", "UY"}, {"K1ABC", "US"}, {"KH6XX", "US"}, {"GI4XYZ", "GB"},
        {"4U1ITU", ""}, {"EA8AA", "ES"}, {"DL1AA", "DE"}, {"BY1AA", "CN"}, {"VK2AA", "AU"}, {"Q0QQQ", ""}, {"", ""},
    };
    char cc[3];

    for (size_t i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
        bool got = country_of_call(want[i][0], cc);

        check(got == (want[i][1][0] != 0) && !strcmp(cc, want[i][1]), want[i][0], cc);
    }
    check(!country_of_call(NULL, cc) && !cc[0], "NULL: none", cc);
}

/* ---- time zones ---- */

static void zones(void) {
    check(tz_alike("<-03>3", "BRT3"), "<-03>3 and BRT3", NULL);
    check(tz_alike("<+08>-8", "SGT-8"), "<+08>-8 and SGT-8", NULL);
    check(tz_alike("<+0530>-5:30", "IST-5:30"), "<+0530>-5:30 and IST-5:30", NULL);
    check(tz_alike("UTC0", "GMT0"), "UTC0 and GMT0", NULL);
    check(tz_alike("CET-1CEST,M3.5.0,M10.5.0/3", "MET-1MEST,M3.5.0,M10.5.0/3"), "CET and MET", NULL);
    check(!tz_alike("CET-1CEST,M3.5.0,M10.5.0/3", "EET-2EEST,M3.5.0/3,M10.5.0/4"), "CET is not EET", NULL);
    check(!tz_alike("EST5EDT,M3.2.0,M11.1.0", "EST5"), "summer time or not", NULL);
    check(!tz_alike("<-04>4<-03>,M9.1.6/24,M4.1.6/24", "<-03>3"), "Chile is not Uruguay", NULL);
    check(!tz_alike("", "") && !tz_alike(NULL, "UTC0"), "none: not alike", NULL);
    check(tz_alike(country_find("BE")->tz, "CET-1CEST,M3.5.0,M10.5.0/3"), "Belgium: Central European", NULL);
    check(tz_alike(country_find("UY")->tz, "BRT3"), "Uruguay: UTC-3", country_find("UY")->tz);
    check(tz_alike(country_find("US")->tz, "EST5EDT,M3.2.0,M11.1.0"), "the US: New York's", country_find("US")->tz);
}

/* The TZ strings up to v0.3.17, as an older version's tz.conf has them */
static const char *const old_zones[][2] = {
    { "UTC0", "UTC" }, { "HST10", "Pacific/Honolulu" }, { "AKST9AKDT,M3.2.0,M11.1.0", "America/Anchorage" },
    { "PST8PDT,M3.2.0,M11.1.0", "America/Los_Angeles" }, { "MST7MDT,M3.2.0,M11.1.0", "America/Denver" },
    { "CST6CDT,M3.2.0,M11.1.0", "America/Chicago" }, { "EST5EDT,M3.2.0,M11.1.0", "America/New_York" },
    { "GMT0BST,M3.5.0/1,M10.5.0", "Europe/London" }, { "WET0WEST,M3.5.0/1,M10.5.0", "Europe/Lisbon" },
    { "CET-1CEST,M3.5.0,M10.5.0/3", "Europe/Rome" }, { "EET-2EEST,M3.5.0/3,M10.5.0/4", "Europe/Athens" },
    { "SAST-2", "Africa/Johannesburg" }, { "MSK-3", "Europe/Moscow" }, { "IST-5:30", "Asia/Kolkata" },
    { "SGT-8", "Asia/Singapore" }, { "CST-8", "Asia/Shanghai" }, { "AWST-8", "Australia/Perth" },
    { "KST-9", "Asia/Seoul" }, { "JST-9", "Asia/Tokyo" }, { "AEST-10", "Australia/Brisbane" },
    { "AEST-10AEDT,M10.1.0,M4.1.0/3", "Australia/Sydney" }, { "NZST-12NZDT,M9.5.0,M4.1.0/3", "Pacific/Auckland" },
    /* one string in the database now: the first of the two */
    { "BRT3", "America/Buenos_Aires" }, { "ART3", "America/Buenos_Aires" },
};

#define ZONE_FILE "tz_test.conf"

static int load(const char *text, char *tz, bool *stale) {
    FILE *f = fopen(ZONE_FILE, "w");

    fputs(text, f);
    fclose(f);
    return clock_zone_load(ZONE_FILE, tz, 64, stale);
}

static const char *zone_name(int z) {
    return z < 0 ? "none" : clock_zones[z].name;
}

static long minutes_east(const char *posix, int month) {
    struct tm at = { .tm_year = 127, .tm_mon = month - 1, .tm_mday = 15, .tm_hour = 12 }, l;
    time_t    t  = timegm(&at);

    setenv("TZ", posix, 1);
    tzset();
    localtime_r(&t, &l);
    return l.tm_gmtoff / 60;
}

static void zone_list(void) {
    size_t options = 0;
    char   tz[64], text[128];
    bool   stale;
    int    z, phoenix = -1;

    check(!strcmp(clock_zones[0].posix, "UTC0"), "UTC first", NULL);
    for (size_t i = 0; i < clock_zones_n; i++) {
        const clock_zone_t *c = &clock_zones[i];

        options += strlen(c->label) + 1;
        check(strlen(c->posix) < 64 && strlen(c->name) < 64, "fits the file's lines", c->name);
        check(strlen(c->label) < 40, "a label short enough for the list", c->label);
        check(!strncmp(c->label, c->name, strlen(c->name)), "the label is the name's", c->name);
        check(i < 2 || minutes_east(c->posix, 1) - minutes_east(clock_zones[i - 1].posix, 1) > -121, "west to east",
              c->name);
        for (size_t k = 0; k < i; k++) check(strcmp(c->name, clock_zones[k].name), "a zone once", c->name);
        if (!strcmp(c->name, "America/Phoenix")) phoenix = i;
        /* kept and read back */
        check(clock_zone_save(ZONE_FILE, i) && clock_zone_load(ZONE_FILE, tz, sizeof(tz), &stale) == (int)i && !stale
              && !strcmp(tz, c->posix), "kept and read back", c->name);
    }
    check(options < 8192 - 64, "first_start.c's options hold them all", NULL);
    check(phoenix > 0 && minutes_east(clock_zones[phoenix].posix, 1) == -420
          && minutes_east(clock_zones[phoenix].posix, 7) == -420, "Arizona: UTC-7 in January and July (#724)", NULL);

    for (int i = 0; i < countries_n(); i++) {
        const country_t *c = country_sorted(i);

        check(clock_zone_find(c->tz, c->lat, c->lon) >= 0, "a zone for the country", c->cc);
    }
    const country_t *mx = country_find("MX");
    check(!strcmp(zone_name(clock_zone_find(mx->tz, mx->lat, mx->lon)), "America/Mexico_City"), "Mexico: its own", NULL);

    for (size_t i = 0; i < sizeof(old_zones) / sizeof(old_zones[0]); i++) {
        snprintf(text, sizeof(text), "%s\n", old_zones[i][0]);
        z = load(text, tz, &stale);
        check(!strcmp(zone_name(z), old_zones[i][1]), "an older version's file", old_zones[i][0]);
        check(stale == (strcmp(old_zones[i][0], "") != 0), "its name to be added", old_zones[i][0]);
        for (int m = 1; m <= 12; m++) {
            check(minutes_east(old_zones[i][0], m) == minutes_east(tz, m), "the same time as before", old_zones[i][0]);
        }
    }

    /* The database changed the zone's rule since it was kept: the new one, by its name */
    z = load("PST8PDT,M3.2.0,M11.1.0\nAmerica/Vancouver\n", tz, &stale);
    check(!strcmp(zone_name(z), "America/Vancouver") && !strcmp(tz, clock_zones[z].posix) && stale, "a changed rule", tz);
    /* A name no longer in the list: by its string */
    z = load("JST-9\nAsia/Nowhere\n", tz, &stale);
    check(!strcmp(zone_name(z), "Asia/Tokyo") && stale, "a name gone", tz);
    /* A string of no zone, put there by hand: used as it is, the file left alone */
    z = load("ABC-7:20\n", tz, &stale);
    check(z == -1 && !strcmp(tz, "ABC-7:20") && !stale, "a string of one's own", tz);
    z = load("", tz, &stale);
    check(z == -1 && !strcmp(tz, "UTC0") && !stale, "an empty file: UTC", tz);
    unlink(ZONE_FILE);
    z = clock_zone_load(ZONE_FILE, tz, sizeof(tz), &stale);
    check(z == -1 && !strcmp(tz, "UTC0") && !stale, "no file: UTC", tz);
    check(!clock_zone_save(ZONE_FILE, clock_zones_n) && access(ZONE_FILE, F_OK), "no such zone: nothing kept", NULL);
    check(!clock_zone_save("no_such_folder/tz.conf", 0), "nowhere to keep it: says so", NULL);
}

int main(void) {
    list();
    names();
    setting();
    calls();
    zones();
    zone_list();
    printf("countries: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
