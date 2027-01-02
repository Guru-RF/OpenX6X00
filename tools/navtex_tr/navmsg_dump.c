/* Host check of src/navtex/navmsg.c: cuts the logs of the SDR (lines "[2026-12-31 23:46:59Z] text")
 * or of the radio (navtex-YYYYMMDD-HHMMSS.txt, no times) into messages, one per line:
 * band, id, time, NNNN seen, station, the text with \n and \\ escaped. */
#define _GNU_SOURCE
#include "navtex/navmsg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static navband_t   band;
static const char *band_name;

static void out(const navmsg_t *m, void *u)
{
    (void)u;
    const navstation_t *st = navstation_find(band, m->id[0], m->text);
    char                ts[32] = "-";

    if (m->t) strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", gmtime(&m->t));
    printf("%s\t%s\t%s\t%d\t%s\t", band_name, m->id, ts, m->end, st ? st->name : "?");
    for (size_t i = 0; i < m->len; i++) {
        if (m->text[i] == '\n') fputs("\\n", stdout);
        else if (m->text[i] == '\\') fputs("\\\\", stdout);
        else putchar(m->text[i]);
    }
    putchar('\n');
}

static time_t parse_t(const char *s, const char *fmt)
{
    struct tm tm = {0};
    const char *e = strptime(s, fmt, &tm);

    return e ? timegm(&tm) : 0;
}

/* "[YYYY-MM-DD HH:MM:SSZ] ?" anywhere: gone (the logger's, inside a line) */
static bool stamp_at(const char *p)
{
    static const char pat[] = "[dddd-dd-dd dd:dd:ddZ]";

    for (int i = 0; pat[i]; i++)
        if (pat[i] == 'd' ? !(p[i] >= '0' && p[i] <= '9') : p[i] != pat[i]) return false;
    return true;
}

static void strip_stamps(char *l)
{
    char *w = l;

    for (char *r = l; *r;) {
        if (stamp_at(r)) {
            r += 22;
            if (*r == ' ') r++;
        } else
            *w++ = *r++;
    }
    *w = 0;
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "navmsg_dump sdr|radio 518|490|HF file...\n");
        return 2;
    }
    bool sdr = !strcmp(argv[1], "sdr");

    band_name = argv[2];
    band = !strcmp(argv[2], "518") ? NAVBAND_518 : !strcmp(argv[2], "490") ? NAVBAND_490 : NAVBAND_HF;
    for (int k = 3; k < argc; k++) {
        FILE         *f = fopen(argv[k], "rb");
        char         *l = NULL;
        size_t        cap = 0;
        ssize_t       n;
        time_t        t0 = 0;
        navmsg_asm_t *a = navmsg_asm_create(out, NULL);

        if (!f || !a) return 1;
        if (!sdr) {
            const char *b = strrchr(argv[k], '/');
            char        d[16];

            b = b ? b + 1 : argv[k];
            if (sscanf(b, "navtex-%15[0-9-]", d) == 1) t0 = parse_t(d, "%Y%m%d-%H%M%S");
        }
        while ((n = getline(&l, &cap, f)) >= 0) {
            time_t t = t0;
            char  *p = l;

            if (n && l[n - 1] == '\n') l[--n] = 0;
            if (sdr) {
                t = 0;
                if (stamp_at(l)) {
                    l[21] = 0;
                    t = parse_t(l + 1, "%Y-%m-%d %H:%M:%S");
                    p = l + 22;
                    if (*p == ' ') p++;
                }
                strip_stamps(p);
            }
            navmsg_line(a, p, t);
        }
        navmsg_flush(a);
        navmsg_asm_destroy(a);
        free(l);
        fclose(f);
    }
    return 0;
}
