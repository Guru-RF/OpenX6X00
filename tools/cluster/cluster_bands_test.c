/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of the DX cluster's bands (src/cluster/spots.c, src/cluster/client.c; issue #103): 4 m, 2 m and 70 cm
 *  after 6 m, a spot's band and the mode it is tuned in there, and the band filter and the alerts in cluster.conf.
 *  Files of before (filter_bands=40,20,6, alerts on 20,17) read as they were; 2 m and 70 cm saved as 2 and 70, the
 *  numbers the web configurator writes too. The country list is not read: the spotters filter is not tested here.
 *  The call of the spot the dial is on, for the quick QSO log (#245). A CB call logs in to no cluster, unless a login
 *  is set by hand (#286).
 */

#include "cluster/client.h"
#include "cluster/spots.h"
#include "field/flog.h"
#include "field/hunter.h"

#include <stdio.h>
#include <string.h>

#define LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))

static int bad, cases;

/* client.c asks the country list for the spotters filter (filter_spotter_dxcc=): none here */
const char *dxcc_entity(const char *call) {
    (void)call;
    return NULL;
}

bool dxcc_prefix_entity(const char *prefix, const char **entity) {
    (void)prefix;
    (void)entity;
    return false;
}

static void check(bool ok, const char *what) {
    cases++;
    if (!ok) {
        printf("WRONG %s\n", what);
        bad++;
    }
}

static cluster_spot_t spot(int32_t hz, const char *dx, const char *comment) {
    cluster_spot_t s = {.freq_hz = hz, .utc_min = 12 * 60};

    snprintf(s.dx, sizeof(s.dx), "%s", dx);
    snprintf(s.spotter, sizeof(s.spotter), "DL1ABC");
    snprintf(s.comment, sizeof(s.comment), "%s", comment);
    return s;
}

static int band_index(const char *name) {
    for (int b = 0; b < 16; b++)
        if (!strcmp(cluster_band_name(b), name)) return b;
    return -1;
}

static void write_conf(const char *text) {
    FILE *f = fopen(CLUSTER_CONF, "w");

    fputs(text, f);
    fclose(f);
}

/* The line of the file that starts with `key`, "" when there is none */
static const char *conf_line(const char *key) {
    static char line[512];
    FILE       *f = fopen(CLUSTER_CONF, "r");

    while (f && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\n")] = '\0';
        if (!strncmp(line, key, strlen(key))) {
            fclose(f);
            return line;
        }
    }
    if (f) fclose(f);
    return "";
}

static void bands_of_frequencies(void) {
    static const struct {
        int32_t     hz;
        const char *band;
    } want[] = {
        {1840000, "160m"},    {3573000, "80m"},     {5357000, "60m"},     {7074000, "40m"},     {10136000, "30m"},
        {14074000, "20m"},    {18100000, "17m"},    {21074000, "15m"},    {24915000, "12m"},    {28074000, "10m"},
        {40680000, "8m"},     {50313000, "6m"},     {69900000, "4m"},     {70154000, "4m"},     {70450000, "4m"},
        {70500000, "4m"},     {144000000, "2m"},    {144300000, "2m"},    {145500000, "2m"},    {146520000, "2m"},
        {148000000, "2m"},    {420000000, "70cm"},  {432200000, "70cm"},  {439000000, "70cm"},  {446000000, "70cm"},
        {450000000, "70cm"},  {52500000, ""},       {55000000, ""},       {70600000, ""},       {100000000, ""},
        {143999000, ""},      {148001000, ""},      {222100000, ""},      {419999000, ""},      {450001000, ""},
        {1296200000, ""},
    };
    char what[96];
    int  n = 0;

    for (int i = 0; i < LEN(want); i++) {
        const char *got = cluster_band_name(cluster_band_of(want[i].hz));

        snprintf(what, sizeof(what), "%.3f MHz in \"%s\", not \"%s\"", want[i].hz / 1e6, got, want[i].band);
        check(!strcmp(got, want[i].band), what);
    }
    while (n < 16 && cluster_band_name(n)[0]) n++;
    check(n == 15, "15 bands: 160m to 6m, 4m, 2m, 70cm");
    check(band_index("6m") == 11 && band_index("4m") == 12 && band_index("2m") == 13 && band_index("70cm") == 14,
          "4m, 2m and 70cm after 6m, the bands before them where they were");
    check(!strcmp(cluster_band_name(15), "") && !strcmp(cluster_band_name(-1), ""), "no 16th band, no band -1");
}

static void modes_of_spots(void) {
    static const struct {
        int32_t        hz;
        const char    *comment;
        cluster_mode_t mode;
    } want[] = {
        {70050000, "", CLUSTER_MODE_CW},          {70154000, "", CLUSTER_MODE_DIGI},
        {70200000, "", CLUSTER_MODE_USB},         {70450000, "", CLUSTER_MODE_FM},
        {144050000, "", CLUSTER_MODE_CW},         {144174000, "-12 dB", CLUSTER_MODE_DIGI},
        {144300000, "JO40 tnx", CLUSTER_MODE_USB}, {144200000, "", CLUSTER_MODE_USB},
        {144800000, "", CLUSTER_MODE_FM},         {145500000, "", CLUSTER_MODE_FM},
        {146520000, "", CLUSTER_MODE_FM},         {432050000, "", CLUSTER_MODE_CW},
        {432200000, "", CLUSTER_MODE_USB},        {433500000, "", CLUSTER_MODE_FM},
        {439000000, "", CLUSTER_MODE_FM},         {446000000, "", CLUSTER_MODE_FM},
        {431000000, "", CLUSTER_MODE_FM},         {144300000, "FT8 -10", CLUSTER_MODE_DIGI},
        {145500000, "CW 599", CLUSTER_MODE_CW},   {432200000, "SSB 59", CLUSTER_MODE_USB},
        {144300000, "FM", CLUSTER_MODE_FM},       {29600000, "", CLUSTER_MODE_FM},
        {50313000, "", CLUSTER_MODE_DIGI},        {50150000, "", CLUSTER_MODE_USB},
        {14025000, "", CLUSTER_MODE_CW},          {7150000, "", CLUSTER_MODE_LSB},
        {14200000, "OLIVIA 8/250", CLUSTER_MODE_DIGI}, {14200000, "CONTESTIA 4/250", CLUSTER_MODE_DIGI},
    };
    static const char *names[] = {"CW", "LSB", "USB", "DIGI", "AM", "FM"};
    char what[96];

    for (int i = 0; i < LEN(want); i++) {
        cluster_spot_t s   = spot(want[i].hz, "DG1SMD", want[i].comment);
        cluster_mode_t got = cluster_guess_mode(&s);

        snprintf(what, sizeof(what), "%.3f MHz \"%s\" tuned in %s, not %s", want[i].hz / 1e6, want[i].comment,
                 names[got], names[want[i].mode]);
        check(got == want[i].mode, what);
    }
}

/* The Hunter uses the same comment for display and tuning. A plain DX
 * spot must stay out even if its call matches an alert. */
static void hunter_rows(void) {
    static const struct {
        const char *comment, *type, *ref, *mode;
    } cases[] = {
        {"POTA US-23235 SSB", "POTA", "US-23235", "USB"},
        {"[w7w/kg-001] cw", "SOTA", "W7W/KG-001", "CW"},
        {"BOTA b/g-0070 FM", "WWBOTA", "B/G-0070", "FM"},
        {"HOTA RO-H0390 FT8", "HOTA", "RO-H0390", "USB-D"},
        {"ONFF-0123", "WWFF", "ONFF-0123", "USB"},
        {"wwff ref=EA8FF-0001 AM", "WWFF", "EA8FF-0001", "AM"},
        {"DLFF-10001.", "WWFF", "DLFF-10001", "USB"},
        {"POTA/WWFF KFF-1234 US-1234", "WWFF", "KFF-1234", "USB"},
        {"SOTA portable", "SOTA", "", "USB"},
        {"LLOTA LLPL-0123 SSB", "LLOTA", "LLPL-0123", "USB"},
        {"TOTA OKR-0150 CW", "TOTA", "OKR-0150", "CW"},
        {"WCA DL-01156 LSB", "WCA", "DL-01156", "LSB"},
        {"MOTA X42018", "MOTA", "X42018", "USB"},
        {"LH ARLHS BEL 002", "LH", "BEL 002", "USB"},
        {"TILES JO20ab", "TILES", "JO20AB", "USB"},
        {"GMA DA/NI-001", "GMA", "DA/NI-001", "USB"},
        {"FT8 -12DB JO20AB", NULL, NULL, NULL},
        {"RX cutoff-2400 Hz", NULL, NULL, NULL},
        {"https://log.invalid/?ref=ONFF-0123", NULL, NULL, NULL},
    };
    hunter_row_t row;
    for (int i = 0; i < LEN(cases); ++i) {
        cluster_spot_t s = spot(14285000, "K7RAN", cases[i].comment);
        bool show = hunter_row(&s, 720, &row);
        check(cases[i].type ? show && !strcmp(row.type, cases[i].type) && !strcmp(row.ref, cases[i].ref) &&
                              !strcmp(row.mode, cases[i].mode) && !row.age_min : !show, cases[i].comment);
    }
    cluster_spot_t s;
    check(cluster_parse_line("DX de T0RX: 7145.5 W7ABC/P US-23235 SSB 2359Z", &s) &&
          hunter_row(&s, 2, &row) && row.age_min == 3 && !strcmp(row.mode, "LSB") &&
          s.freq_hz == 7145500 && !strcmp(s.dx, "W7ABC/P"), "Hunter across midnight");
    check(hunter_row(&s, 3, &row) && row.age_min == 4, "age advances without a new spot");
    check(hunter_row(&s, 1438, &row) && !row.age_min, "one minute ahead is clock skew");
    cluster_filter_t f = {.alert_count = 1, .alerts = {{.pattern = "T0DX"}}};
    s = spot(14285000, "T0DX", "good signal");
    check(cluster_filter_pass(&f, &s, 720) && !hunter_row(&s, 720, &row), "ordinary alert stays out of Hunter");
}

/* The activity filter's POTA is a park's reference, not the other programmes' that look like one (issue #81: the
 * LLOTA lakes, on the cluster and from llota.app) */
static void activity_of_spots(void) {
    static const struct {
        const char *comment;
        uint8_t     act;
    } want[] = {
        {"LLOTA LLPL-0123 SSB", 0},          {"LLOTA LLAR-0393 CW", 0},     {"llota llie-10001 ssb", 0},
        {"LLPL-0123", 0},                    {"POTA US-1234 SSB", CLUSTER_ACT_POTA},
        {"US-1234 FT8", CLUSTER_ACT_POTA},   {"FR-10234", CLUSTER_ACT_POTA}, {"TOTA OKR-0150 SSB", 0},
        {"LH ARLHS BEL 002 SSB", 0},         {"WCA DL-01156 CW", 0},        {"SOTA I/LO-123", CLUSTER_ACT_SOTA},
    };
    char what[96];

    for (int i = 0; i < LEN(want); i++) {
        cluster_spot_t s = spot(14285000, "SQ9SZ", want[i].comment);

        snprintf(what, sizeof(what), "\"%s\": activity %d, not %d", want[i].comment, cluster_spot_activity(&s),
                 want[i].act);
        check(cluster_spot_activity(&s) == want[i].act, what);
    }
}

/* Exercise the selection by its on-card name, including spots from both DX cluster line formats. */
static void wwff_filter(void) {
    cluster_filter_t f = {0};
    cluster_spot_t s;
    static const struct {
        const char *comment;
        bool shown;
    } comments[] = {
        {"44 de ONFF-0123", true}, {"kff-1234", true}, {"[vkff-0001]", true}, {"(3d2ff-0001)", true},
        {"#WWFF", true}, {"'onff-0123'.", true}, {"#notwwff", false}, {"''", false},
        {"dlff-10001.", true}, {"CW,wwff!", true}, {"SOTA and WWFF", true}, {"tnx 44", false},
        {"wwff.example", false}, {"N0TST/WWFF", false}, {"WWFF-ISH", false},
        {"XWWFF", false}, {"WWFFTEST", false}, {"WWFF_2", false}, {"N0WWFF/P", false},
        {"log.example/ONFF-0123", false}, {"ONFF-12", false}, {"ONFF-1234X", false},
        {"ONFF-123456", false}, {"ONFF-12A4", false}, {"FF-0123", false}, {"TOOLONGFF-0123", false},
        {"RX cutoff-2400 Hz", false}, {"OFF-1200", false}, {"1234FF-12345", false}, {"3A9FF-0001", false},
        {"ref=3A9FF-0001", true}, {"ref=CUTOFF-2400", false}, {"REF:ONFF-0123", true},
        {"POTA/WWFF CW", true}, {"WWFF+SOTA", true}, {"HOTA,WWFF", true}, {"WWBOTA&WWFF", true},
        {"ONFF-0123/ONFF-0456", true}, {"WWFF:3A9FF-0001", true}, {"REF=ONFF-0123X", false},
        {"https://log.invalid/?WWFF", false}, {"https://log.invalid/?ref=ONFF-0123", false},
        {"https://log.invalid/x;WWFF", false}, {"www.test.invalid/#WWFF", false},
        {"TEST1/P/WWFF", false}, {"KFF-1234/P", false}, {"WWFF/POTA/P", false},
        {"CW 1234567890123456789012345678901234 ONFF-0123X", false},
        {"US-1234", false}, {"I/LO-123", false}, {"B/G-0070", false}, {"RO-H0390", false},
    };

    write_conf("filter_activity= wWfF,unknown\n");
    cluster_filter_load(&f);
    check(f.activity != 0, "WWFF selection read from cluster.conf");
    for (int i = 0; i < LEN(comments); i++) {
        char line[160];
        snprintf(line, sizeof(line), i % 2 ? "14285.0 TEST1 10-Dec-2026 1200Z %s <TEST2>" :
                                            "DX de TEST2: 14285.0 TEST1 %s 1200Z", comments[i].comment);
        check(cluster_parse_line(line, &s), line);
        check(cluster_filter_pass(&f, &s, 720) == comments[i].shown, comments[i].comment);
    }
    check(cluster_parse_line("DX de TEST1: 14285.0 TEST2 [ONFF-0123] CW 1200Z", &s) &&
          cluster_filter_pass(&f, &s, 720) && cluster_spot_activity(&s) == f.activity,
          "live WWFF reference matches only WWFF");
    check(cluster_alert_match(&f, &s) < 0, "WWFF selection creates no callsign alert");
    check(cluster_parse_line("14285.0 TEST2 10-Dec-2026 1200Z WWFF and US-1234 <TEST1>", &s) &&
          cluster_spot_activity(&s) == (f.activity | CLUSTER_ACT_POTA), "history spot matches both activities");
    check(cluster_parse_line("DX de N0WWFF: 14285.0 K1WWFF ordinary CW 1200Z", &s) &&
          !cluster_filter_pass(&f, &s, 720), "activity is read only from the comment");

    write_conf("filter_activity=POTA,SOTA,WWBOTA,HOTA,WWFF\n");
    cluster_filter_load(&f);
    check(!cluster_filter_pass(&f, &s, 720), "selecting every program still hides an untagged spot");

    write_conf("filter_activity=POTA,SOTA,WWBOTA,HOTA\nalert=TEST3||\n");
    cluster_filter_load(&f);
    check(f.activity == (CLUSTER_ACT_POTA | CLUSTER_ACT_SOTA | CLUSTER_ACT_WWBOTA | CLUSTER_ACT_HOTA),
          "the four old activity names keep their bits");
    s = spot(14285000, "TEST2", "ONFF-0123 CW");
    check(!cluster_filter_pass(&f, &s, 720), "all four old programs selected excludes a WWFF-only spot");
    check(cluster_filter_save(CLUSTER_FM_CW, 1u << band_index("20m"), cluster_spot_activity(&s) | CLUSTER_ACT_SOTA),
          "radio saves a mixed WWFF selection");
    check(!strcmp(conf_line("filter_activity="), "filter_activity=SOTA,WWFF"), "activity saved by name");
    f = *cluster_filter();
    check(cluster_filter_pass(&f, &s, 720), "WWFF on selected band and mode after reload");
    s = spot(7005000, "TEST2", "WWFF CW");
    check(!cluster_filter_pass(&f, &s, 720), "band filter applies to WWFF");
    s = spot(14285000, "TEST2", "WWFF SSB");
    check(!cluster_filter_pass(&f, &s, 720), "mode filter applies to WWFF");
    s = spot(14285000, "TEST2", "SOTA CW");
    check(cluster_filter_pass(&f, &s, 720), "second selected activity also passes");
    s = spot(14285000, "TEST2", "ordinary CW");
    check(!cluster_filter_pass(&f, &s, 720), "mixed selection hides ordinary spot");
    s = spot(7100000, "TEST3", "ordinary SSB");
    check(cluster_alert_match(&f, &s) == 0 && cluster_filter_pass(&f, &s, 720), "callsign alert still overrides");
    check(cluster_filter_save(CLUSTER_FM_ALL, 0, 0) && !conf_line("filter_activity=")[0],
          "clearing all activities omits the setting");
    s = spot(14285000, "TEST2", "ordinary CW");
    check(cluster_filter_pass(cluster_filter(), &s, 720), "ordinary spot returns after clearing the selection");
}

/* The reference a tuned spot puts into the QSO (#245): the first one of the comment, in capitals, the programme the
 * Field Ops log gives it by its shape the spot's own; none in a comment without one, nor from the shapes the
 * activity filter leaves out (lakes, towers, castles, lighthouses) or a report like -12DB */
static void reference_of_spots(void) {
    static const struct {
        const char *comment, *ref;
        char        prog;
    } want[] = {
        {"POTA US-1234 SSB", "US-1234", 'P'},      {"us-1234 ft8", "US-1234", 'P'},
        {"FR-10234", "FR-10234", 'P'},             {"SOTA G/LD-001 CW", "G/LD-001", 'S'},
        {"sota w7w/kg-001", "W7W/KG-001", 'S'},    {"WWBOTA B/G-0070 SSB", "B/G-0070", 'B'},
        {"HOTA RO-H0390", "RO-H0390", 'H'},        {"WWFF ONFF-0123 CW", "ONFF-0123", 'F'},
        {"KFF-1234", "KFF-1234", 'F'},             {"POTA K-1234 WWFF KFF-1234", "K-1234", 'P'},
        {"LLOTA LLPL-0123 SSB", "", 0},            {"TOTA OKR-0150 SSB", "", 0},
        {"WCA DL-01156 CW", "", 0},                {"LH ARLHS BEL 002 SSB", "", 0},
        {"FT8 -12DB JO20AB", "", 0},               {"tnx QSO 73", "", 0},
        {"", "", 0},
    };
    char what[128], ref[16];

    for (int i = 0; i < LEN(want); i++) {
        cluster_spot_t s     = spot(14285000, "SQ9SZ", want[i].comment);
        bool           found = cluster_spot_ref(&s, ref, sizeof(ref));

        snprintf(what, sizeof(what), "\"%s\": reference \"%s\" (%c), not \"%s\" (%c)", want[i].comment, ref,
                 field_ref_prog(ref) ? field_ref_prog(ref) : '-', want[i].ref, want[i].prog ? want[i].prog : '-');
        check(found == (want[i].ref[0] != 0) && !strcmp(ref, want[i].ref) && field_ref_prog(ref) == want[i].prog,
              what);
    }
    cluster_spot_t s = spot(14285000, "SQ9SZ", "POTA US-1234");
    check(!cluster_spot_ref(&s, ref, 7) && ref[0] == 0, "US-1234 into 7 bytes: none, no part of it");
}

static void spots_from_the_cluster(void) {
    cluster_spot_t s;

    check(cluster_parse_line("DX de DL1ABC:    144300.0  DG1SMD       JO40 tnx QSO              1234Z JO62", &s) &&
              s.freq_hz == 144300000 && !strcmp(s.dx, "DG1SMD"),
          "a live 2 m spot read at 144.300 MHz");
    check(cluster_parse_line("432200.0  PA0ABC      28-Oct-2026 1238Z  JO22 tropo                  <DL1ABC>", &s) &&
              s.freq_hz == 432200000 && cluster_band_of(s.freq_hz) == band_index("70cm"),
          "a sh/dx row on 70 cm read at 432.200 MHz, in 70cm");
}

static void filter_of_before(void) {
    cluster_filter_t f = {0};
    cluster_spot_t   s20 = spot(14074000, "VP8LP", ""), s2 = spot(144300000, "DG1SMD", "");
    cluster_spot_t   s70 = spot(432200000, "PA0ABC", ""), s4 = spot(70200000, "G4ABC", "");

    /* No filter: every band, 2 m too (as before, when 2 m was no band) */
    write_conf("host=dxfun.com\nport=8000\n");
    cluster_filter_load(&f);
    check(f.bands == 0, "no filter_bands= line: no band filter");
    check(cluster_filter_pass(&f, &s20, 12 * 60) && cluster_filter_pass(&f, &s2, 12 * 60) &&
              cluster_filter_pass(&f, &s70, 12 * 60),
          "no band filter: 20 m, 2 m and 70 cm spots shown");

    /* A filter saved before: the same bands, 2 m and 70 cm still hidden */
    write_conf("host=dxfun.com\nport=8000\nfilter_bands=40,20,6\nalert=VP8*|20,17|CW\n");
    cluster_filter_load(&f);
    check(f.bands == (1u << band_index("40m") | 1u << band_index("20m") | 1u << band_index("6m")),
          "filter_bands=40,20,6 of before: 40m, 20m and 6m");
    check(cluster_filter_pass(&f, &s20, 12 * 60) && !cluster_filter_pass(&f, &s2, 12 * 60) &&
              !cluster_filter_pass(&f, &s70, 12 * 60) && !cluster_filter_pass(&f, &s4, 12 * 60),
          "filter_bands=40,20,6: 20 m shown, 4 m, 2 m and 70 cm hidden as before");
    check(f.alert_count == 1 && f.alerts[0].bands == (1u << band_index("20m") | 1u << band_index("17m")),
          "an alert of before on 20,17: 20m and 17m");

    /* 2 m and 70 cm as the web page writes them, and 70cm written by hand */
    write_conf("filter_bands=2,70\n");
    cluster_filter_load(&f);
    check(f.bands == (1u << band_index("2m") | 1u << band_index("70cm")), "filter_bands=2,70: 2m and 70cm");
    check(!cluster_filter_pass(&f, &s20, 12 * 60) && cluster_filter_pass(&f, &s2, 12 * 60) &&
              cluster_filter_pass(&f, &s70, 12 * 60) && !cluster_filter_pass(&f, &s4, 12 * 60),
          "filter_bands=2,70: 2 m and 70 cm shown, 20 m and 4 m hidden");
    write_conf("filter_bands=70cm, 4\n");
    cluster_filter_load(&f);
    check(f.bands == (1u << band_index("70cm") | 1u << band_index("4m")), "filter_bands=70cm, 4: 70cm and 4m");
    write_conf("filter_bands=23,13,222\n");
    cluster_filter_load(&f);
    check(f.bands == 0, "filter_bands=23,13,222: no band known, no filter (as before)");
}

static void filter_saved(void) {
    cluster_filter_t f = {0};
    uint16_t         vhf = 1u << band_index("6m") | 1u << band_index("4m") | 1u << band_index("2m") |
                           1u << band_index("70cm");

    write_conf("host=dxfun.com\nport=8000\nfilter_bands=40\nalert=DG1SMD|2,70|\nlogin=ON6URE-2\n");
    check(cluster_filter_save(CLUSTER_FM_ALL, vhf, 0), "saved");
    check(!strcmp(conf_line("filter_bands="), "filter_bands=6,4,2,70"), "6 m to 70 cm saved as filter_bands=6,4,2,70");
    check(!strcmp(conf_line("alert="), "alert=DG1SMD|2,70|") && !strcmp(conf_line("login="), "login=ON6URE-2") &&
              !strcmp(conf_line("host="), "host=dxfun.com"),
          "the other lines kept");
    cluster_filter_load(&f);
    check(f.bands == vhf, "read back: 6m, 4m, 2m, 70cm");

    cluster_spot_t s2 = spot(144300000, "DG1SMD", ""), s70 = spot(432200000, "DG1SMD", "");
    cluster_spot_t s20 = spot(14074000, "DG1SMD", "");
    check(f.alert_count == 1 && cluster_alert_match(&f, &s2) == 0 && cluster_alert_match(&f, &s70) == 0 &&
              cluster_alert_match(&f, &s20) < 0,
          "an alert on 2,70: DG1SMD on 144.300 and 432.200, not on 14.074");

    check(cluster_filter_save(CLUSTER_FM_ALL, 0, 0) && !conf_line("filter_bands=")[0], "all bands: no line");
}

/* The call of the spot the dial is on, for the quick QSO log, however the dial got there (#245) */
static void spot_on_dial(void) {
    cluster_filter_t f = {.modes = CLUSTER_FM_ALL};
    char             call[16], ref[16];
    cluster_spot_t   one[] = {spot(7158000, "M0RBG/P", "59 in Kent"), spot(7172000, "G4ABC", "")};
    cluster_spot_t   twice[] = {spot(14285000, "EA2ABC", "POTA EA-1234"), spot(14285100, "ea2abc", "still on"),
                                spot(14290000, "DL1XYZ", "")};
    cluster_spot_t   busy[] = {spot(7074000, "VK1AX", "FT8"), spot(7074300, "G6CKK", "FT8"),
                               spot(7074500, "VK1AX", "FT8 again")};
    cluster_spot_t   cw[] = {spot(7011000, "OK1AB", ""), spot(7011300, "SP2XY", "")};

    check(cluster_spot_on_dial(one, LEN(one), &f, 12 * 60, 7158000, 1000, NULL, call, sizeof(call), ref,
                               sizeof(ref)) == 1 && !strcmp(call, "M0RBG/P") && !ref[0],
          "on the dial by the knob: M0RBG/P, no reference");
    check(cluster_spot_on_dial(one, LEN(one), &f, 12 * 60, 7158700, 1000, NULL, call, sizeof(call), ref,
                               sizeof(ref)) == 1 && !strcmp(call, "M0RBG/P"),
          "700 Hz off in SSB: still M0RBG/P");
    check(cluster_spot_on_dial(one, LEN(one), &f, 12 * 60, 7159500, 1000, NULL, call, sizeof(call), ref,
                               sizeof(ref)) == 0 && !call[0] && !ref[0],
          "1.5 kHz off: no call");
    check(cluster_spot_on_dial(twice, LEN(twice), &f, 12 * 60, 14285000, 1000, NULL, call, sizeof(call), ref,
                               sizeof(ref)) == 1 && !strcmp(call, "EA2ABC") && !strcmp(ref, "EA-1234"),
          "a station spotted twice is one call; the reference of the spot with one");
    check(cluster_spot_on_dial(busy, LEN(busy), &f, 12 * 60, 7074000, 1000, NULL, call, sizeof(call), ref,
                               sizeof(ref)) == 2 && !call[0],
          "two calls on the dial (VK1AX twice, G6CKK): none, 2 calls");
    check(cluster_spot_on_dial(busy, LEN(busy), &f, 12 * 60, 7074000, 1000, "g6ckk", call, sizeof(call), ref,
                               sizeof(ref)) == 1 && !strcmp(call, "G6CKK"),
          "two calls, one of them tuned with the MFK: that one");
    check(cluster_spot_on_dial(busy, LEN(busy), &f, 12 * 60, 7074000, 1000, "PA0ABC", call, sizeof(call), ref,
                               sizeof(ref)) == 2 && !call[0],
          "two calls, the one tuned with the MFK not among them: none");
    check(cluster_spot_on_dial(cw, LEN(cw), &f, 12 * 60, 7011000, 1000, NULL, call, sizeof(call), ref,
                               sizeof(ref)) == 2 && !call[0],
          "CW spots 300 Hz apart in a 1 kHz window: none");
    check(cluster_spot_on_dial(cw, LEN(cw), &f, 12 * 60, 7011000, 200, NULL, call, sizeof(call), ref,
                               sizeof(ref)) == 1 && !strcmp(call, "OK1AB"),
          "the same in CW's 200 Hz: OK1AB");
    f.modes = CLUSTER_FM_CW;
    check(cluster_spot_on_dial(one, LEN(one), &f, 12 * 60, 7158000, 1000, NULL, call, sizeof(call), ref,
                               sizeof(ref)) == 0 && !call[0],
          "a spot the filter hides (SSB with only CW shown) is not offered");
}

/* The DX clusters are amateur networks: a CB call (26AT101) is not sent as the login; one set by hand is (#286) */
static void login_of_cb_call(void) {
    char login[CLUSTER_CALL_LEN];

    write_conf("host=dxfun.com\nport=8000\n");
    cluster_config_login(login, sizeof(login), "ON6URE");
    check(!strcmp(login, "ON6URE"), "an amateur call logs in with itself");
    cluster_config_login(login, sizeof(login), "26AT101");
    check(!login[0], "a CB call, no login set: no login");
    cluster_config_login(login, sizeof(login), "999ZZ/ZZ");
    check(!login[0], "a CB call with a stroke: no login");
    write_conf("host=dxfun.com\nport=8000\nlogin=26AT101-1\n");
    cluster_config_login(login, sizeof(login), "26AT101");
    check(!strcmp(login, "26AT101-1"), "a CB call with a login set by hand: that login");
}

int main(void) {
    bands_of_frequencies();
    modes_of_spots();
    hunter_rows();
    activity_of_spots();
    wwff_filter();
    reference_of_spots();
    spots_from_the_cluster();
    filter_of_before();
    filter_saved();
    spot_on_dial();
    login_of_cb_call();
    remove(CLUSTER_CONF);
    printf("%d cases, %d wrong\n", cases, bad);
    return bad != 0;
}
