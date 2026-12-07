/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Host test of the QRZ Logbook automatic upload (#64): logs one QSO with the GUI's writer.
 *
 *      qrz_note_tool <field dir> <gen|-> <log name> <call> <unix time> <mode> <station call> [crash]
 *
 *  gen "auto": as the GUI decides (dialog_field.c, qso_file_add): <field dir>/qrz_auto.conf read with
 *  field_upload_gen, then field_log_add_upload with <field dir>/qrz.outbox when it is switched on, field_log_add
 *  when it is not. gen "-": field_log_add. Another gen: field_log_add_upload with it.
 *  crash: the process dies (_exit 9) as the log is opened, that is after the note is on the card and before the
 *  QSO is: what a power cut between the two leaves.
 */

#include "field/flog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *crash_at;

FILE *__real_fopen(const char *path, const char *mode);

FILE *__wrap_fopen(const char *path, const char *mode) {
    if (crash_at && !strcmp(path, crash_at))
        _exit(9);
    return __real_fopen(path, mode);
}

int main(int argc, char **argv) {
    static char     path[512], outbox[512];
    field_qso_t     q  = {0};
    field_station_t st = {0};

    if (argc < 8) {
        fprintf(stderr, "usage: qrz_note_tool <dir> <gen|-> <log> <call> <time> <mode> <station> [crash]\n");
        return 2;
    }
    snprintf(path, sizeof(path), "%s/logs/%s", argv[1], argv[3]);
    snprintf(outbox, sizeof(outbox), "%s/qrz.outbox", argv[1]);
    snprintf(q.call, sizeof(q.call), "%s", argv[4]);
    q.t       = (time_t)atoll(argv[5]);
    q.freq_hz = 14074000;
    snprintf(q.mode, sizeof(q.mode), "%s", argv[6]);
    snprintf(q.rst_s, sizeof(q.rst_s), "59");
    snprintf(q.rst_r, sizeof(q.rst_r), "57");
    snprintf(q.name, sizeof(q.name), "J\xc3\xbcrgen \"Jo\" \\ M");   /* what a JSON line has to escape */
    snprintf(st.call, sizeof(st.call), "%s", argv[7]);
    snprintf(st.grid, sizeof(st.grid), "JO20");
    if (argc > 8 && !strcmp(argv[8], "crash"))
        crash_at = path;
    static char conf[512], gen[40];
    bool        ok;

    snprintf(conf, sizeof(conf), "%s/qrz_auto.conf", argv[1]);
    if (!strcmp(argv[2], "auto"))
        ok = field_upload_gen(conf, gen, sizeof(gen)) ? field_log_add_upload(path, &q, &st, outbox, gen)
                                                      : field_log_add(path, &q, &st);
    else if (!strcmp(argv[2], "-"))
        ok = field_log_add(path, &q, &st);
    else
        ok = field_log_add_upload(path, &q, &st, outbox, argv[2]);
    return ok ? 0 : 1;
}
