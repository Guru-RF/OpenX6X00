/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of Field Ops' Log QSO box (src/dialog_field.c log_ok, taken out as it is): "CALL [sent [rcvd]] [their
 *  ref]". A GMA mountain is told by the reference list, before the shapes: most look like a SOTA summit (DA/NI-001),
 *  Chile's like a lighthouse (CEM-001). The references of the other programmes stay what they were (#435).
 */

#include "field/flog.h"
#include "field/refs.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char REFS_PATH[] = "/tmp/log_box_test_XXXXXX";

static struct {
    field_ref_t ref;
} st;
static const char *typed;
static char        got_call[32], got_rs[8], got_rr[8];
static field_qso_t got;

static const char *textarea_window_get(void) { return typed; }
static void        kbd_end(void) {}
#define msg_update_text_fmt(...) ((void)0)

static bool log_add(const char *call, const char *rs, const char *rr, const field_qso_t *more) {
    snprintf(got_call, sizeof(got_call), "%s", call);
    snprintf(got_rs, sizeof(got_rs), "%s", rs);
    snprintf(got_rr, sizeof(got_rr), "%s", rr);
    got = *more;
    return true;
}

#include "log_box.inc"

int main(void) {
    static const struct {
        char        activation;
        const char *text, *rs, *rr, *ref;
        char        prog;
    } t[] = {
        {'A', "OK1DOC 59 57 DA/NI-001", "59", "57", "DA/NI-001", 'A'},
        {'S', "ok1doc da/ni-001", "", "", "DA/NI-001", 'A'},
        {'A', "OK1DOC 59 CEM-001", "59", "", "CEM-001", 'A'},
        {'L', "OK1DOC CEM-001 59 57", "59", "57", "CEM-001", 'A'},
        {'P', "OK1DOC UNM-SH001", "", "", "UNM-SH001", 'A'},
        {'A', "OK1DOC 59 57 DM/NS-001", "59", "57", "DM/NS-001", 'S'},
        {'A', "OK1DOC 59 57 DA/NI-999", "59", "57", "DA/NI-999", 'S'},      /* not in the list: by its shape */
        {'A', "OK1DOC 59 57 BEL-002", "59", "57", "BEL 002", 'L'},
        {'A', "OK1DOC LH BEL 002", "", "", "BEL 002", 'L'},
        {'A', "OK1DOC US-1234", "", "", "US-1234", 'P'},
        {'A', "OK1DOC DLFF-0123", "", "", "DLFF-0123", 'F'},
        {'A', "OK1DOC DA/NI-001 DM/NS-001", "", "", "DM/NS-001", 'S'},      /* two: the last one */
        {'A', "OK1DOC 59 57", "59", "57", "", 0},
    };
    int   bad = 0;
    int   fd  = mkstemp(REFS_PATH);
    FILE *f   = fd >= 0 ? fdopen(fd, "w") : NULL;

    if (!f)
        return 1;
    fputs("P\tUS-1234\tPark\t1\t1\t\t\nS\tDM/NS-001\tSummit\t51\t10\t900\t8\nL\tBEL 002\tLight\t51\t3\t\t\n"
          "A\tDA/NI-001\tWolfswarte\t51.8\t10.5\t918\t\nA\tCEM-001\tCerro\t-35.6\t-70.8\t3953\t\n"
          "A\tUNM-SH001\tPeak\t50\t30\t\t\n", f);
    fclose(f);
    for (size_t i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        st.ref.type = t[i].activation;
        typed       = t[i].text;
        memset(&got, 0, sizeof(got));
        log_ok();
        if (strcmp(got_call, "OK1DOC") || strcmp(got_rs, t[i].rs) || strcmp(got_rr, t[i].rr)
            || strcmp(got.their_ref, t[i].ref) || field_qso_prog(&got) != t[i].prog) {
            printf("WRONG \"%s\": %s \"%s\" \"%s\" \"%s\" '%c'\n", t[i].text, got_call, got_rs, got_rr, got.their_ref,
                   field_qso_prog(&got) ? field_qso_prog(&got) : '0');
            bad++;
        }
    }
    unlink(REFS_PATH);
    printf("log box: %zu cases, %d wrong\n", sizeof(t) / sizeof(t[0]), bad);
    return bad != 0;
}
