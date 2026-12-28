/* Issue #46: letters beyond ASCII in the log fields a browser sends, from its text to the day's ADIF log and back:
 * parse_log_text() as src/dialog_field.c has it (run.py cuts it out: parse_log_text.inc) and the production
 * src/field/flog.c, linked whole. ADIF counts bytes: with a length counted in letters a reader loses the field's end
 * and what follows it.
 *   log-unicode whole FILE   fields with room on the radio: in the file as sent, each with its length in bytes
 *   log-unicode long         fields longer than the radio keeps: cut, but never in the middle of a letter */
#include "src/field/flog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "parse_log_text.inc"

static field_qso_t from_browser(const char *text) {
    field_qso_t q = {.t = 1793000000, .freq_hz = 14200000, .mode = "SSB"};
    char        call[32] = "", rs[8] = "", rr[8] = "";

    parse_log_text(text, call, sizeof(call), rs, rr, &q);
    snprintf(q.call, sizeof(q.call), "%s", call);
    snprintf(q.rst_s, sizeof(q.rst_s), "%s", rs);
    snprintf(q.rst_r, sizeof(q.rst_r), "%s", rr);
    return q;
}

/* tag is in the log with want for its value, its length want's in bytes, and the next field after it */
static bool in_log(const char *log, const char *tag, const char *want) {
    char field[256];

    snprintf(field, sizeof(field), "<%s:%zu>%s <", tag, strlen(want), want);
    return strstr(log, field) != NULL;
}

/* s ends with a whole UTF-8 character */
static bool whole(const char *s) {
    size_t n = strlen(s), k = n;

    while (k && (s[k - 1] & 0xC0) == 0x80) k--;     /* back over the last one's following bytes, to its first */
    if (!k) return !n;
    unsigned char c = s[k - 1];
    return n - k == (c >= 0xF0 ? 3u : c >= 0xE0 ? 2u : c >= 0xC0 ? 1u : 0u);
}

int main(int argc, char **argv) {
    if (argc == 3 && !strcmp(argv[1], "whole")) {
        field_station_t st = {.call = "ON6URE"};
        field_qso_t     q = from_browser("DL1ABC|59|57|J\xc3\xbcrgen|\xc5\x81\xc3\xb3" "d\xc5\xba|JO91|\xc3\x96sterreich|"
                                         "73 \xe2\x9c\x93 \xe6\x9d\xb1\xe4\xba\xac");
        field_qso_t     next = from_browser("OK1CCC|59|59|Cyril|Praha|JO70|Czech Republic|"), got[3];
        static char     log[4096];

        if (!field_log_add(argv[2], &q, &st) || !field_log_add(argv[2], &next, &st)) return 2;
        FILE *f = fopen(argv[2], "r");
        if (!f || !fread(log, 1, sizeof(log) - 1, f)) return 2;
        fclose(f);
        fputs(strstr(log, "<CALL:"), stdout);
        int n = field_log_read(argv[2], got, 3);
        printf("in the log as sent: name=%d QTH=%d country=%d comment=%d; the radio reads %d QSOs, the one after it %s\n",
               in_log(log, "NAME", "J\xc3\xbcrgen"), in_log(log, "QTH", "\xc5\x81\xc3\xb3" "d\xc5\xba"),
               in_log(log, "COUNTRY", "\xc3\x96sterreich"),
               in_log(log, "COMMENT", "73 \xe2\x9c\x93 \xe6\x9d\xb1\xe4\xba\xac"), n, n == 2 ? got[1].call : "-");
        return 0;
    }
    if (argc != 2 || strcmp(argv[1], "long")) return 2;

    /* 40 letters of two bytes in each of the four, then of three: an odd number of bytes fits */
    static const char *const letters[] = {"\xc3\xbc", "\xe6\x9d\xb1"};
    int                      cut = 0;
    for (int i = 0; i < 2; i++) {
        for (int field = 3; field < 8; field++) {
            char text[256] = "DL1ABC|59|59";

            if (field == 5) continue;   /* the locator */
            for (int k = 3; k <= field; k++) strcat(text, "|");
            for (int k = 0; k < 40; k++) strcat(text, letters[i]);
            field_qso_t q = from_browser(text);
            const char *f = field == 3 ? q.name : field == 4 ? q.qth : field == 6 ? q.country : q.comment;
            printf("40 letters of %zu bytes, the %s: %zu bytes kept%s\n", strlen(letters[i]), field == 3 ? "name" :
                   field == 4 ? "QTH" : field == 6 ? "country" : "comment", strlen(f), whole(f) ? "" : ", cut inside a letter");
            cut += !whole(f);
        }
    }
    return cut != 0;
}
