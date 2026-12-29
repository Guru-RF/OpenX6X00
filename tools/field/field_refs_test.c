/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of Field Ops' references (src/field/flog.c; issue #81): the programme a reference is taken for by its
 *  shape (field_ref_prog: the other station's reference typed after the call in Log QSO), the tag the log shows for
 *  it, and the ADIF fields an activation and that reference go in as (field_adif_record). An LLOTA lake is LL, the
 *  country's two letters and four or five digits: 1,181 of llota.app's lakes (LLAR, LLTR, LLFR, LLBR, LLPR, LLGR,
 *  LLCR) end their prefix in R as the towers do, the others have a park's shape. The web configurator's Logs page
 *  tells them apart the same way (webserver apps.py ref_prog; docs/audit/repro-2026-10-24/log_checks.py).
 *  And a mode name as long as Contestia's ADIF CONTESTI kept whole in the record and when the log is read (#154).
 *  NOTA's nearest (src/field/refs.c): every programme of a list at once ('*'), and two lists merged by distance
 *  (refs.tsv's and XOTA's xota.tsv), the farthest dropping out, a list that could not be read counted as none.
 */

#include "field/flog.h"
#include "field/refs.h"
#include "radio_types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))

static int bad, cases;

static void check(bool ok, const char *what) {
    cases++;
    if (!ok) {
        printf("WRONG %s\n", what);
        bad++;
    }
}

/* A reference of each programme, the lakes with the prefixes the towers' rule would take */
static void programmes(void) {
    static const struct {
        const char *ref;
        char        want;
    } want[] = {
        {"LLPL-0001", 'K'},  {"LLPL-0914", 'K'}, {"LLAR-0393", 'K'}, {"LLTR-0258", 'K'},  {"LLFR-0227", 'K'},
        {"LLBR-0139", 'K'},  {"LLPR-0110", 'K'}, {"LLGR-0052", 'K'}, {"LLCR-0002", 'K'},  {"LLIE-10001", 'K'},
        {"LLBE-0026", 'K'},  {"LLNZ-1049", 'K'}, {"OKR-0150", 'T'},  {"DLR-0163", 'T'},   {"ONR-0323", 'T'},
        {"9MR-0101", 'T'},   {"K1R-0029", 'T'},  {"US-1234", 'P'},   {"KR-1308", 'P'},    {"FR-10234", 'P'},
        {"K-12345", 'P'},    {"SP-0001", 'P'},   {"DL-01156", 'C'},  {"I-14619", 'C'},    {"3D2-00001", 'C'},
        {"XOTA-W13ZWYH", 'X'}, {"XOTA-N10DRCAE", 'X'}, {"XOTA-P4K2Z9A", 'X'}, {"XOTA-0001", 'X'}, {"XOTA-", 'P'},
        {"X42018", 'M'},     {"BEL 002", 'L'},   {"BEL-002", 'L'},   {"USA 1286", 'L'},   {"DLFF-0123", 'F'},
        {"SPFF-0001", 'F'},  {"RO-H0390", 'H'},  {"I/LO-123", 'S'},  {"SP/BZ-001", 'S'},  {"B/G-0070", 'B'},
        {"JO20ab", 'G'},
    };
    char what[64];

    for (int i = 0; i < LEN(want); i++) {
        char got = field_ref_prog(want[i].ref);

        snprintf(what, sizeof(what), "%s: '%c', not '%c'", want[i].ref, got ? got : '0', want[i].want);
        check(got == want[i].want, what);
    }
}

/* The log's tag for their reference: lake to lake is LL2LL (L2L is the lighthouses') */
static void tags(void) {
    static const struct {
        const char *their, *want;
    } want[] = {
        {"XOTA-W13ZWYH", "X2X"}, {"LLPL-0002", "LL2LL"}, {"LLAR-0393", "LL2LL"}, {"OKR-0150", "T2T"}, {"US-1234", "P2P"}, {"BEL 002", "L2L"},
    };
    char what[64];

    for (int i = 0; i < LEN(want); i++) {
        field_qso_t q = {0};

        snprintf(q.their_ref, sizeof(q.their_ref), "%s", want[i].their);
        snprintf(what, sizeof(what), "tag of %s: %s, not %s", want[i].their, field_qso_tag(&q), want[i].want);
        check(!strcmp(field_qso_tag(&q), want[i].want), what);
    }
}

/* An LLOTA activation's record: MY_SIG LLOTA / MY_SIG_INFO, which llota.app reads from the ADIF upload; their lake as
 * SIG LLOTA / SIG_INFO, never a park's POTA_REF or a tower's SIG TOTA */
static void records(void) {
    static const char *const mine = "<MY_SIG:5>LLOTA <MY_SIG_INFO:9>LLPL-0076 ";
    static const struct {
        const char *their;
        const char *has, *not;  /* in the fields after the activation's own */
    } want[] = {
        {"LLAR-0393", "<SIG:5>LLOTA <SIG_INFO:9>LLAR-0393 ", "TOTA"},
        {"LLPL-0002", "<SIG:5>LLOTA <SIG_INFO:9>LLPL-0002 ", "POTA"},
        {"LLIE-10001", "<SIG:5>LLOTA <SIG_INFO:10>LLIE-10001 ", "POTA"},
        {"US-1234", "<SIG:4>POTA <SIG_INFO:7>US-1234 <POTA_REF:7>US-1234 ", "MY_POTA_REF"},
        {"", "<eor>", "<SIG:"},
    };
    field_station_t sta = {.call = "SQ9SZ", .grid = "JO90", .prog = 'K', .ref = "LLPL-0076"};
    char            rec[768], what[96];

    for (int i = 0; i < LEN(want); i++) {
        field_qso_t q = {.t = 1793000000, .call = "SP9ABC", .freq_hz = 7154000, .mode = "SSB", .rst_s = "59",
                         .rst_r = "57"};
        const char *who = want[i].their[0] ? want[i].their : "no reference";

        snprintf(q.their_ref, sizeof(q.their_ref), "%s", want[i].their);
        field_adif_record(rec, sizeof(rec), &q, &sta);
        const char *theirs = strstr(rec, mine);
        snprintf(what, sizeof(what), "record with %s: no %s", who, mine);
        check(theirs != NULL, what);
        theirs = theirs ? theirs + strlen(mine) : rec;
        snprintf(what, sizeof(what), "record with %s: no %s", who, want[i].has);
        check(strstr(theirs, want[i].has) != NULL, what);
        snprintf(what, sizeof(what), "record with %s: has %s", who, want[i].not);
        check(strstr(theirs, want[i].not) == NULL, what);
    }
}

/* GMA's mountains, told from SOTA summits, lighthouses and parks by the list, not their shape: a QSO with their_prog 'A' is
 * SIG GMA in the record, never SOTA_REF, a lighthouse's ARLHS or POTA_REF, and is the same when the log is read back;
 * without it, the shape's programme as before */
static void gma(void) {
    static const char *const refs[] = {"DA/NI-001", "CEM-1728", "UNM-SH001"};
    const char     *path = "field_refs_test.adi";
    field_station_t sta  = {.call = "OK1DOC", .grid = "JO70", .prog = 'A', .ref = "OL/US-001"};
    char            rec[768], has[64], what[96];

    for (int i = 0; i < LEN(refs); i++) {
        field_qso_t q = {.t = 1793000000, .call = "DL1ABC", .freq_hz = 7154000, .mode = "SSB", .rst_s = "59",
                         .rst_r = "57", .their_prog = 'A'};
        field_qso_t back[1];

        snprintf(q.their_ref, sizeof(q.their_ref), "%s", refs[i]);
        field_adif_record(rec, sizeof(rec), &q, &sta);
        snprintf(has, sizeof(has), " <SIG:3>GMA <SIG_INFO:%zu>%s ", strlen(refs[i]), refs[i]);
        snprintf(what, sizeof(what), "GMA record with %s", refs[i]);
        check(strstr(rec, "<MY_SIG:3>GMA <MY_SIG_INFO:9>OL/US-001 ") && strstr(rec, has) && !strstr(rec, "SOTA_REF")
                  && !strstr(rec, "POTA_REF") && !strstr(rec, "ARLHS"), what);
        check(!strcmp(field_qso_tag(&q), "S2S"), "GMA to GMA: not S2S");
        remove(path);
        memset(back, 'x', sizeof(back));
        check(field_log_add(path, &q, &sta) && field_log_read(path, back, 1) == 1 && field_qso_prog(&back[0]) == 'A'
                  && !strcmp(back[0].their_ref, refs[i]), "GMA QSO read back: not GMA");
        remove(path);
    }

    field_qso_t q = {.t = 1793000000, .call = "DL1ABC", .freq_hz = 7154000, .mode = "SSB", .their_ref = "DL/AL-001"};
    field_qso_t back[1];
    field_adif_record(rec, sizeof(rec), &q, &sta);
    check(strstr(rec, "<SOTA_REF:9>DL/AL-001 ") && !strstr(rec, " <SIG:"), "a SOTA summit in a GMA activation: SOTA_REF");
    remove(path);
    memset(back, 'x', sizeof(back));
    check(field_log_add(path, &q, &sta) && field_log_read(path, back, 1) == 1 && field_qso_prog(&back[0]) == 'S',
          "a SOTA QSO read back: not SOTA");
    remove(path);
    q.their_ref[0] = 0;
    q.their_prog   = 'A';
    check(field_qso_prog(&q) == 0 && !field_qso_tag(&q)[0], "no reference: no programme");
}

/* A mode name of 8 characters, Contestia's CONTESTI, is kept whole in the record and when the log is read back
 * (#154) */
static void modes(void) {
    const char     *path = "field_refs_test.adi";
    field_station_t sta  = {.call = "SQ9SZ", .grid = "JO90", .prog = 'P', .ref = "US-1234"};
    field_qso_t     q    = {.t = 1793000000, .call = "SP9ABC", .freq_hz = 14072500, .rst_s = "599", .rst_r = "579"};
    field_qso_t     back[2];
    char            rec[768];

    check(!strcmp(field_qso_mode("Feld Hell", radio_mode_usb_dig, q.freq_hz), "HELL"), "Feld Hell log mode");
    snprintf(q.mode, sizeof(q.mode), "%s", field_qso_mode("Contestia", radio_mode_usb, q.freq_hz));
    check(!strcmp(q.mode, "CONTESTI"), "Contestia's QSO: mode not CONTESTI");
    field_adif_record(rec, sizeof(rec), &q, &sta);
    check(strstr(rec, "<MODE:8>CONTESTI ") != NULL, "Contestia's record: no <MODE:8>CONTESTI");
    remove(path);
    check(field_log_add(path, &q, &sta), "Contestia's QSO: not logged");
    check(field_log_read(path, back, LEN(back)) == 1 && !strcmp(back[0].mode, "CONTESTI"),
          "Contestia's QSO read back: mode not CONTESTI");
    remove(path);
}

/* What a log box takes after the call and the reports (#195): ", name, QTH LOCATOR, comment" into the QSO, and
 * the comment into the record as COMMENT */
static void extra(void) {
    static const struct {
        const char *text, *name, *qth, *grid, *comment;
    } t[] = {
        {"F4ABC 59 57, Jean, Paris JN18du, Nice signal", "Jean", "Paris", "JN18du", "Nice signal"},
        {"F4ABC 59 57", "", "", "", ""},
        {"F4ABC, Jean", "Jean", "", "", ""},
        {"F4ABC 59 57,Jean,Paris", "Jean", "Paris", "", ""},
        {"F4ABC ,  , jn18DU ,  QSB, then 5/9 ", "", "", "JN18du", "QSB, then 5/9"},
        {"F4ABC, , Saint Malo IN88", "", "Saint Malo", "IN88", ""},
        {"F4ABC, , Saint Malo IN88X", "", "Saint Malo IN88X", "", ""},
        {"F4ABC, , , 73 Jean", "", "", "", "73 Jean"},
        {"F4ABC, A|B, C|D JN18, E|F", "A B", "C D", "JN18", "E F"},
        {"F4ABC, , ZZ99", "", "ZZ99", "", ""},
    };

    for (size_t i = 0; i < LEN(t); i++) {
        field_qso_t q = {0};
        char        what[320];

        field_log_extra(t[i].text, &q);
        snprintf(what, sizeof(what), "\"%s\": name \"%s\" qth \"%s\" grid \"%s\" comment \"%s\"", t[i].text, q.name,
                 q.qth, q.grid, q.comment);
        check(!strcmp(q.name, t[i].name) && !strcmp(q.qth, t[i].qth) && !strcmp(q.grid, t[i].grid) &&
                  !strcmp(q.comment, t[i].comment),
              what);
    }

    /* Only what is given: a locator the words before gave stays when no comma part has one */
    field_qso_t q = {.grid = "JO20"};
    field_log_extra("ON4ABC 59 59, Jan", &q);
    check(!strcmp(q.grid, "JO20") && !strcmp(q.name, "Jan"), "a part not given: the field kept");
    field_log_extra(NULL, &q);
    check(!strcmp(q.name, "Jan"), "no text: nothing changes");

    field_station_t sta = {.call = "PA3XYZ", .grid = "JO21"};
    field_qso_t     r   = {.t = 1793000000, .call = "F4ABC", .freq_hz = 14250000, .mode = "SSB", .rst_s = "59",
                           .rst_r = "57"};
    char            rec[768];

    field_log_extra("F4ABC 59 57, Jean, Paris JN18du, Nice signal", &r);
    field_adif_record(rec, sizeof(rec), &r, &sta);
    check(strstr(rec, "<NAME:4>Jean ") && strstr(rec, "<QTH:5>Paris ") && strstr(rec, "<GRIDSQUARE:6>JN18du ") &&
              strstr(rec, "<COMMENT:11>Nice signal "),
          "the record has NAME, QTH, GRIDSQUARE and COMMENT");
    r.comment[0] = 0;
    field_adif_record(rec, sizeof(rec), &r, &sta);
    check(!strstr(rec, "COMMENT"), "no comment, no COMMENT");
}

/* The kms of a list, "1 2 5" */
static void kms(char *buf, size_t size, const field_ref_t *r, int n) {
    size_t at = 0;

    buf[0] = 0;
    for (int i = 0; i < n && at < size; i++)
        at += snprintf(buf + at, size - at, "%s%g", i ? " " : "", r[i].km);
}

static field_ref_t at_km(char type, float km) {
    field_ref_t r = {.type = type, .km = km};

    snprintf(r.ref, sizeof(r.ref), "%c-%g", type, km);
    return r;
}

static void nearest(void) {
    char  path[] = "/tmp/field_refs_test_XXXXXX", got[160], what[256];
    int   fd     = mkstemp(path);
    FILE *f      = fd >= 0 ? fdopen(fd, "w") : NULL;

    check(f != NULL, "a temporary list");
    if (!f)
        return;
    /* along the equator from 0,0: 0.01 degree is 1.11 km */
    fputs("P\tUS-0001\tPark\t0\t0.03\nS\tW1/AA-001\tSummit\t0\t0.01\nB\tB/G-0001\tBunker\t0\t0.05\n"
          "C\tDL-00001\tCastle\t\t\nT\tONR-0001\tTower\t0\t0.02\n", f);
    fclose(f);

    field_ref_t out[8];
    int         n = field_refs_near(path, '*', 0, 0, out, 8);
    check(n == 4 && out[0].type == 'S' && out[1].type == 'T' && out[2].type == 'P' && out[3].type == 'B',
          "'*': every programme nearest first, the castle with no position left out");
    n = field_refs_near(path, 'P', 0, 0, out, 8);
    check(n == 1 && !strcmp(out[0].ref, "US-0001"), "'P': the parks alone");
    n = field_refs_near(path, '*', 0, 0, out, 2);
    check(n == 2 && out[1].type == 'T', "'*' with room for 2: the 2 nearest");
    unlink(path);
    check(field_refs_near(path, '*', 0, 0, out, 8) == -1, "no file: -1");

    /* merged: refs.tsv's and xota.tsv's */
    static const struct {
        float       a[4], b[4];
        int         na, nb, max;
        int         n;
        const char *want;
    } t[] = {
        {{1, 3, 5}, {2, 4}, 3, 2, 8, 5, "1 2 3 4 5"},
        {{1, 3, 5}, {0.5f, 6}, 3, 2, 3, 3, "0.5 1 3"},          /* full: the farthest drop out, 6 never comes in */
        {{1, 3, 5}, {7}, 3, 1, 3, 3, "1 3 5"},
        {{0}, {2, 4}, -1, 2, 8, 2, "2 4"},                      /* refs.tsv could not be read */
        {{1, 3}, {0}, 2, -1, 8, 2, "1 3"},                      /* no xota.tsv */
        {{0}, {0}, -1, -1, 8, -1, ""},                          /* neither */
        {{0}, {0}, -1, 0, 8, 0, ""},                            /* an empty xota.tsv alone */
        {{2, 2}, {2}, 2, 1, 8, 3, "2 2 2"},
    };
    for (size_t i = 0; i < LEN(t); i++) {
        field_ref_t a[8], b[4];

        for (int k = 0; k < t[i].na; k++) a[k] = at_km('P', t[i].a[k]);
        for (int k = 0; k < t[i].nb; k++) b[k] = at_km('X', t[i].b[k]);
        n = field_refs_merge(a, t[i].na, b, t[i].nb, t[i].max);
        kms(got, sizeof(got), a, n);
        snprintf(what, sizeof(what), "merge %zu: %d \"%s\", not %d \"%s\"", i, n, got, t[i].n, t[i].want);
        check(n == t[i].n && !strcmp(got, t[i].want), what);
    }
}

int main(void) {
    programmes();
    nearest();
    tags();
    records();
    gma();
    modes();
    extra();
    printf("%d cases, %d wrong\n", cases, bad);
    return bad != 0;
}
