/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  Xiegu X6100 LVGL GUI - Field Ops: the activation log
 */

#define _GNU_SOURCE

#include "flog.h"
#include "../board.h"
#include "../radio_types.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static const struct {
    int64_t     lo, hi;
    const char *name;
} bands[] = {
    {1800000, 2000000, "160m"},   {3500000, 4000000, "80m"},    {5060000, 5450000, "60m"},
    {7000000, 7300000, "40m"},    {10100000, 10150000, "30m"},  {14000000, 14350000, "20m"},
    {18068000, 18168000, "17m"},  {21000000, 21450000, "15m"},  {24890000, 24990000, "12m"},
    {28000000, 29700000, "10m"},  {50000000, 54000000, "6m"},   {144000000, 148000000, "2m"},
    {430000000, 440000000, "70cm"}, {2300000000, 2450000000, "13cm"}, {10000000000, 10500000000, "3cm"},
};

/* A record at its longest, each field_qso_t and field_station_t field full and a satellite's besides */
#define REC_MAX 1024

const char *field_band(int64_t hz) {
    for (size_t i = 0; i < sizeof(bands) / sizeof(bands[0]); i++)
        if (hz >= bands[i].lo && hz <= bands[i].hi)
            return bands[i].name;
    return "";
}

static size_t field(char *buf, size_t size, size_t len, const char *tag, const char *val) {
    if (!val[0] || len >= size)
        return len;
    int n = snprintf(buf + len, size - len, "<%s:%zu>%s ", tag, strlen(val), val);
    return n > 0 ? len + (size_t)n : len;
}

/* The log's modes that ADIF has as a SUBMODE, with their MODE (ADIF 3.1.8: JTTY came in 3.1.8, FT2 in 3.1.7).
 * FT8, RTTY, OLIVIA, CONTESTI (so spelled in ADIF), SSTV, WSPR and the others stand on their own */
static const struct {
    const char *sub, *mode;
} submodes[] = {
    {"FT4", "MFSK"}, {"FT2", "MFSK"}, {"JS8", "MFSK"}, {"JTTY", "MFSK"}, {"PSK31", "PSK"}, {"PSK63", "PSK"},
};

/* The ADIF MODE of a log mode that is a SUBMODE, NULL when the mode stands on its own */
static const char *adif_mode_of(const char *sub) {
    for (size_t i = 0; i < sizeof(submodes) / sizeof(submodes[0]); i++)
        if (!strcasecmp(sub, submodes[i].sub))
            return submodes[i].mode;
    return NULL;
}

/* FT8 and FT4 dial frequencies, kHz: in USB, LSB or a data mode on one of them (500 Hz below to 3.5 kHz above)
 * the mode is that */
static const char *ftx_by_freq(int32_t hz) {
    static const int ft8[] = {1840, 3573, 5357, 7074, 10136, 14074, 18100, 21074, 24915, 28074, 50313};
    static const int ft4[] = {3575, 7047, 10140, 14080, 18104, 21140, 24919, 28180, 50318};

    for (size_t i = 0; i < sizeof(ft8) / sizeof(ft8[0]); i++)
        if (hz >= ft8[i] * 1000 - 500 && hz <= ft8[i] * 1000 + 3500)
            return "FT8";
    for (size_t i = 0; i < sizeof(ft4) / sizeof(ft4[0]); i++)
        if (hz >= ft4[i] * 1000 - 500 && hz <= ft4[i] * 1000 + 3500)
            return "FT4";
    return NULL;
}

const char *field_qso_mode(const char *app, int mode, int32_t hz) {
    /* The apps a QSO is made with, by their names on the frequency strip, and their log modes. WeFax and NavTex
     * receive only: the radio's mode, as with no app */
    static const char *const apps[][2] = {
        {"FT8", "FT8"},     {"FT4", "FT4"},       {"FT2", "FT2"},   {"JS8", "JS8"},   {"PSK31", "PSK31"},
        {"PSK63", "PSK63"}, {"Olivia", "OLIVIA"}, {"JTTY", "JTTY"}, {"RTTY", "RTTY"}, {"SSTV", "SSTV"},
        {"WSPR", "WSPR"},   {"Contestia", "CONTESTI"}, {"Feld Hell", "HELL"},
    };
    const char *ftx = ftx_by_freq(hz);

    /* CW is CW, app or not: RTTY and SSTV leave the radio's mode free, and no app sends in CW */
    if (mode == radio_mode_cw || mode == radio_mode_cwr)
        return "CW";
    for (size_t i = 0; app && i < sizeof(apps) / sizeof(apps[0]); i++)
        if (!strcasecmp(app, apps[i][0]))
            return apps[i][1];
    switch (mode) {
        case radio_mode_am:
        case radio_mode_sam:
            return "AM";
        case radio_mode_nfm:
        case radio_mode_wfm:
            return "FM";
        case radio_mode_lsb_dig:
        case radio_mode_usb_dig:
            return ftx ? ftx : "";      /* PSK, Olivia, RTTY... from a program on TCI: not known, and not FT8 (#92) */
        default:
            return ftx ? ftx : "SSB";
    }
}

size_t field_adif_record(char *buf, size_t size, const field_qso_t *q, const field_station_t *st) {
    char      date[16], tm_on[16], freq[24];
    struct tm tm;
    size_t    n = 0;

    gmtime_r(&q->t, &tm);
    strftime(date, sizeof(date), "%Y%m%d", &tm);
    strftime(tm_on, sizeof(tm_on), "%H%M%S", &tm);
    snprintf(freq, sizeof(freq), "%.6f", q->freq_hz / 1e6);
    buf[0] = 0;
    n = field(buf, size, n, "CALL", q->call);
    n = field(buf, size, n, "QSO_DATE", date);
    n = field(buf, size, n, "TIME_ON", tm_on);
    n = field(buf, size, n, "BAND", field_band(q->freq_hz));
    n = field(buf, size, n, "FREQ", freq);
    if (q->freq_rx_hz) {
        snprintf(freq, sizeof(freq), "%.6f", q->freq_rx_hz / 1e6);
        n = field(buf, size, n, "BAND_RX", field_band(q->freq_rx_hz));
        n = field(buf, size, n, "FREQ_RX", freq);
    }
    n = field(buf, size, n, "PROP_MODE", q->sat[0] ? "SAT" : "");
    n = field(buf, size, n, "SAT_NAME", q->sat);
    /* ADIF has FT4, JS8, FT2 and JTTY as submodes of MFSK, PSK31 and PSK63 of PSK (FT8 is a mode of its own); a
     * mode not known goes as no MODE at all */
    const char *parent = adif_mode_of(q->mode);
    n = field(buf, size, n, "MODE", parent ? parent : q->mode);
    n = field(buf, size, n, "SUBMODE", parent ? q->mode : "");
    n = field(buf, size, n, "RST_SENT", q->rst_s);
    n = field(buf, size, n, "RST_RCVD", q->rst_r);
    if (q->tx_pwr > 0) {
        char watts[24];
        snprintf(watts, sizeof(watts), "%g", q->tx_pwr);
        n = field(buf, size, n, "TX_PWR", watts);
    }
    n = field(buf, size, n, "NAME", q->name);
    n = field(buf, size, n, "QTH", q->qth);
    /* A tile they gave (tile to tile) is where they are, closer than a logbook's locator */
    char their = field_qso_prog(q);
    n = field(buf, size, n, "GRIDSQUARE", their == 'G' ? q->their_ref : q->grid);
    n = field(buf, size, n, "COUNTRY", q->country);
    n = field(buf, size, n, "COMMENT", q->comment);
    n = field(buf, size, n, "STATION_CALLSIGN", st->call);
    n = field(buf, size, n, "OPERATOR", st->call);
    /* Tiles: the tile is where the activation was, whatever the station's locator says; Tiles reads it here */
    n = field(buf, size, n, "MY_GRIDSQUARE", st->prog == 'G' ? st->ref : st->grid);
    /* TOTA, WCA, MOTA and Tiles have no ADIF field of their own: MY_SIG / MY_SIG_INFO, as their rules and GMA ask */
    if (st->prog == 'S') {
        n = field(buf, size, n, "MY_SOTA_REF", st->ref);
    } else if (field_prog_sig(st->prog)) {
        n = field(buf, size, n, "MY_SIG", field_prog_sig(st->prog));
        n = field(buf, size, n, "MY_SIG_INFO", st->ref);
        if (st->prog == 'P')
            n = field(buf, size, n, "MY_POTA_REF", st->ref);
    }
    /* The other station's reference: park to park, summit to summit... */
    if (their == 'S') {
        n = field(buf, size, n, "SOTA_REF", q->their_ref);
    } else if (field_prog_sig(their)) {
        n = field(buf, size, n, "SIG", field_prog_sig(their));
        n = field(buf, size, n, "SIG_INFO", q->their_ref);
        if (their == 'P')
            n = field(buf, size, n, "POTA_REF", q->their_ref);
    }
    if (n < size)
        n += (size_t)snprintf(buf + n, size - n, "<eor>\n");
    return n < size ? n : size - 1;
}

int field_adif_header(FILE *f, const char *title) {
    const char *ver = getenv("X6100_FW");

    if (!ver || !ver[0])
        return fprintf(f, "%s\n<ADIF_VER:5>3.1.8 <PROGRAMID:9>OpenX6X00 <eoh>\n", title);
    return fprintf(f, "%s\n<ADIF_VER:5>3.1.8 <PROGRAMID:9>OpenX6X00 <PROGRAMVERSION:%zu>%s <eoh>\n", title,
                   strlen(ver), ver);
}

/* s as the inside of a JSON string: quotes, backslashes and control characters escaped, UTF-8 as it is */
static size_t json_escape(char *out, size_t size, const char *s) {
    size_t n = 0;

    for (; *s && n + 7 < size; s++) {
        unsigned char c = (unsigned char)*s;

        if (c == '"' || c == '\\') {
            out[n++] = '\\';
            out[n++] = (char)c;
        } else if (c < 0x20) {
            n += (size_t)snprintf(out + n, size - n, "\\u%04x", c);
        } else {
            out[n++] = (char)c;
        }
    }
    out[n] = 0;
    return n;
}

/* Both provider outboxes are appended under the log-directory lock. A short write is a torn line,
 * recoverable at the next leading newline. */
static bool append_line(const char *path, const char *line, size_t len) {
    int fd = open(path, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0)
        return false;
    int err = 0;
    ssize_t n = write(fd, line, len);
    if (n != (ssize_t)len)
        err = n < 0 ? errno : EIO;
    if (!err && fsync(fd) != 0)
        err = errno;
    if (close(fd) != 0 && !err)
        err = errno;
    errno = err;
    return !err;
}

/* The upload note of a QSO about to be logged (rootfs/usr/sbin/x6100-qrz reads them): one JSON object on a line of
 * its own, on the card before the QSO is. The line starts with a line break, so that a note cut short by a power
 * cut does not take the next one with it. false with errno when the card did not take it */
static bool upload_note(const char *outbox, const char *gen, const char *path, const char *rec, const char *wrl_id) {
    char          note[6 * REC_MAX + 512], adif[6 * REC_MAX], g[200], log[400], id[40];
    unsigned char rnd[8] = {0};
    const char   *base = strrchr(path, '/');
    size_t        len  = strlen(rec);
    char          one[REC_MAX];

    while (len && (rec[len - 1] == '\n' || rec[len - 1] == '\r'))   /* the record's own line end */
        len--;
    snprintf(one, sizeof(one), "%.*s", (int)len, rec);
    json_escape(adif, sizeof(adif), one);
    json_escape(g, sizeof(g), gen);
    json_escape(log, sizeof(log), base ? base + 1 : path);
    if (!wrl_id) {
        int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            if (read(fd, rnd, sizeof(rnd)) != (ssize_t)sizeof(rnd))
                memset(rnd, 0, sizeof(rnd));
            close(fd);
        }
        snprintf(id, sizeof(id), "%08lx%02x%02x%02x%02x%02x%02x%02x%02x", (unsigned long)time(NULL), rnd[0], rnd[1],
                 rnd[2], rnd[3], rnd[4], rnd[5], rnd[6], rnd[7]);
    }
    int n = snprintf(note, sizeof(note), "\n{\"v\":1,\"id\":\"%s\",\"gen\":\"%s\",\"log\":\"%s\",\"adif\":\"%s\"}\n",
                     wrl_id ? wrl_id : id, g, log, adif);
    if (n <= 0 || (size_t)n >= sizeof(note)) {
        errno = EMSGSIZE;
        return false;
    }
    return append_line(outbox, note, (size_t)n);
}

/* The receipt for a WRL note only exists after a durable log append. Its random identifier must
 * never fall back to a timestamp when the kernel cannot supply random bytes. */
static bool wrl_note_id(char id[33]) {
    unsigned char rnd[16];
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return false;
    ssize_t n = read(fd, rnd, sizeof(rnd));
    int err = n < 0 ? errno : EIO;
    close(fd);
    if (n != sizeof(rnd)) {
        errno = err;
        return false;
    }
    for (size_t i = 0; i < sizeof(rnd); i++)
        snprintf(id + i * 2, 3, "%02x", rnd[i]);
    return true;
}

static bool sync_parent(const char *path) {
    char dir[512];
    const char *slash = strrchr(path, '/');
    if (!slash || (size_t)(slash - path) >= sizeof(dir)) {
        errno = EINVAL;
        return false;
    }
    snprintf(dir, sizeof(dir), "%.*s", (int)(slash - path), path);
    int fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0)
        return false;
    int err = fsync(fd) < 0 ? errno : 0;
    close(fd);
    errno = err;
    return !err;
}

static bool log_append(const char *path, const char *title, const field_qso_t *q, const field_station_t *st,
                       const char *outbox, const char *gen, const char *wrl_outbox, const char *wrl_gen, bool *receipted);

bool field_upload_gen(const char *conf, char *gen, size_t size) {
    char  line[128], g[40] = "";
    bool  on = false;
    FILE *f  = fopen(conf, "r");

    if (gen && size)
        gen[0] = 0;
    if (!f)
        return false;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "enabled=1"))
            on = true;
        else if (!strncmp(line, "enabled=", 8))
            on = false;
        else if (!strncmp(line, "gen=", 4)) {   /* one too long is none: never a cut one, which the helper would not know */
            size_t n = strlen(line + 4);

            memcpy(g, n < sizeof(g) ? line + 4 : "", n < sizeof(g) ? n + 1 : 1);
        }
    }
    fclose(f);
    for (const char *p = g; *p; p++)
        if (!isalnum((unsigned char)*p))
            return false;
    if (!on || !g[0])
        return false;
    if (gen)
        snprintf(gen, size, "%s", g);
    return true;
}

bool field_log_add(const char *path, const field_qso_t *q, const field_station_t *st) {
    return field_log_append(path, BOARD_NAME " Field Ops log", q, st);
}

bool field_log_add_upload(const char *path, const field_qso_t *q, const field_station_t *st, const char *outbox,
                          const char *gen) {
    return log_append(path, BOARD_NAME " Field Ops log", q, st, outbox, gen, NULL, NULL, NULL);
}

bool field_log_add_wrl(const char *path, const field_qso_t *q, const field_station_t *st, const char *qrz_outbox,
                       const char *qrz_gen, const char *wrl_outbox, const char *wrl_gen, bool *receipted) {
    return log_append(path, BOARD_NAME " Field Ops log", q, st, qrz_outbox, qrz_gen, wrl_outbox, wrl_gen, receipted);
}

bool field_log_append(const char *path, const char *title, const field_qso_t *q, const field_station_t *st) {
    return log_append(path, title, q, st, NULL, NULL, NULL, NULL, NULL);
}

static bool log_append(const char *path, const char *title, const field_qso_t *q, const field_station_t *st,
                       const char *outbox, const char *gen, const char *wrl_outbox, const char *wrl_gen, bool *receipted) {
    char  rec[REC_MAX], dir[256], wrl_id[33];
    bool  locked = false, wrl_noted = false;
    int   mk = 0, err = 0;

    if (receipted)
        *receipted = false;

    /* its folders first: a new or rewritten microSD has none */
    snprintf(dir, sizeof(dir), "%s", path);
    for (char *p = strchr(dir + 1, '/'); p; p = strchr(p + 1, '/')) {
        *p = 0;
        if (mkdir(dir, 0755) != 0 && errno != EEXIST)
            mk = errno;
        *p = '/';
    }

    /* The browser's log editor rewrites the file whole: it holds this lock on the folder while it
     * does, so a QSO is never appended to a copy about to be replaced (audit A11, apps.py edit_qso) */
    char *sl   = strrchr(dir, '/');
    int   lock = -1;
    if (sl && sl != dir) {
        *sl  = 0;
        lock = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (lock >= 0)
            locked = flock(lock, LOCK_EX) == 0;
    }

    /* The upload note first, under the same lock: the helper, which takes the lock to read the notes, finds each
     * one with its QSO in the log, or with none because the QSO never got there (it drops that note). The other
     * way round, a power cut between the two would leave a QSO that is never uploaded. A note the card refuses
     * does not stop the QSO from being logged */
    field_adif_record(rec, sizeof(rec), q, st);
    if (outbox && gen && gen[0] && !upload_note(outbox, gen, path, rec, NULL))
        fprintf(stderr, "Upload note not written: %s: %s\n", outbox, strerror(errno));

    if (wrl_outbox && wrl_gen && wrl_gen[0]) {
        wrl_noted = locked && wrl_note_id(wrl_id) && upload_note(wrl_outbox, wrl_gen, path, rec, wrl_id)
                    && sync_parent(wrl_outbox);
        if (!wrl_noted)
            fprintf(stderr, "WRL upload note not saved for %s\n", path);
    }

    bool  is_new = access(path, F_OK) != 0;
    FILE *f      = fopen(path, "a");

    if (!f) {
        err = errno == ENOENT && mk ? mk : errno;   /* a folder that could not be made says why */
        fprintf(stderr, "Log write failed: %s: %s\n", path, strerror(err));
        if (lock >= 0)
            close(lock);
        errno = err;
        return false;
    }
    if (is_new)
        field_adif_header(f, title);
    if (fputs(rec, f) < 0 || fflush(f) != 0)
        err = errno;
    if (!err && fsync(fileno(f)) != 0)   /* a QSO is never lost to a power cut; a card error is told */
        err = errno;
    if (fclose(f) != 0 && !err)
        err = errno;
    if (wrl_noted && !err) {
        char receipt[64];
        int n = snprintf(receipt, sizeof(receipt), "\n{\"commit\":\"%s\"}\n", wrl_id);
        if ((is_new && fsync(lock) != 0) || !append_line(wrl_outbox, receipt, (size_t)n))
            fprintf(stderr, "WRL upload receipt not saved for %s\n", path);
        else if (receipted)
            *receipted = true;
    }
    if (lock >= 0)
        close(lock);
    if (err)
        fprintf(stderr, "Log write failed: %s: %s\n", path, strerror(err));
    errno = err;
    return !err;
}

const char *field_log_error(int err) {
    switch (err) {
        case EROFS:
            return "the microSD has an error and is read-only. Restart the radio; if it happens again, "
                   "back up and rewrite the microSD";
        case ENOSPC:
        case EDQUOT:
            return "the microSD is full";
        case EIO:
            return "the microSD gave a write error. Restart the radio; if it happens again, "
                   "back up and rewrite the microSD";
        default:
            return "the microSD could not be written. Restart the radio; if it happens again, "
                   "send the diagnostics (Settings > Info)";
    }
}

/* The value of <tag:n> in the record, "" when missing */
static void get(const char *rec, const char *tag, char *out, size_t size) {
    size_t tl = strlen(tag);

    out[0] = 0;
    for (const char *p = strchr(rec, '<'); p; p = strchr(p + 1, '<')) {
        if (strncasecmp(p + 1, tag, tl) || p[1 + tl] != ':')
            continue;
        size_t len = strtoul(p + 2 + tl, NULL, 10);
        const char *v = strchr(p, '>');
        if (!v)
            return;
        v++;
        if (len > strlen(v))    /* the field runs past the record: a broken record, not a value (audit B06) */
            return;
        if (len >= size)
            len = size - 1;
        memcpy(out, v, len);
        out[len] = 0;
        return;
    }
}

static void reverse(field_qso_t *a, int lo, int hi) {
    while (lo < hi) {
        field_qso_t t = a[lo];
        a[lo++] = a[hi];
        a[hi--] = t;
    }
}

int field_log_read(const char *path, field_qso_t *out, int max) {
    FILE *f = fopen(path, "r");
    char  line[REC_MAX];
    int   n = 0;

    if (!f)
        return 0;
    /* field_log_add writes one record per line. Past max the oldest make room (a ring), so a
     * long activation shows its newest QSOs; the count returned is the whole file's */
    while (fgets(line, sizeof(line), f)) {
        char        v[32];
        struct tm   tm = {0};
        field_qso_t *q = &out[n % max];

        if (!strcasestr(line, "<eor>"))
            continue;
        get(line, "CALL", q->call, sizeof(q->call));
        if (!q->call[0])
            continue;
        get(line, "QSO_DATE", v, sizeof(v));
        sscanf(v, "%4d%2d%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday);
        get(line, "TIME_ON", v, sizeof(v));
        sscanf(v, "%2d%2d%2d", &tm.tm_hour, &tm.tm_min, &tm.tm_sec);
        tm.tm_year -= 1900;
        tm.tm_mon -= 1;
        q->t = timegm(&tm);
        get(line, "FREQ", v, sizeof(v));
        q->freq_hz = (int64_t)(atof(v) * 1e6 + 0.5);
        get(line, "FREQ_RX", v, sizeof(v));
        q->freq_rx_hz = (int64_t)(atof(v) * 1e6 + 0.5);
        get(line, "SAT_NAME", q->sat, sizeof(q->sat));
        get(line, "TX_PWR", v, sizeof(v));
        q->tx_pwr = strtof(v, NULL);
        get(line, "MODE", q->mode, sizeof(q->mode));
        /* the submode names it: FT4, JS8, FT2, JTTY, PSK31, PSK63 */
        if (!strcasecmp(q->mode, "MFSK") || !strcasecmp(q->mode, "PSK")) {
            char sub[8];
            get(line, "SUBMODE", sub, sizeof(sub));
            if (sub[0])
                snprintf(q->mode, sizeof(q->mode), "%s", sub);
        }
        get(line, "RST_SENT", q->rst_s, sizeof(q->rst_s));
        get(line, "RST_RCVD", q->rst_r, sizeof(q->rst_r));
        get(line, "SOTA_REF", q->their_ref, sizeof(q->their_ref));
        if (!q->their_ref[0])
            get(line, "SIG_INFO", q->their_ref, sizeof(q->their_ref));
        get(line, "SIG", v, sizeof(v));
        q->their_prog = strcasecmp(v, "GMA") ? 0 : 'A';
        n++;
    }
    fclose(f);
    if (n > max) {   /* the ring starts at n % max: turned so the oldest kept comes first */
        int start = n % max;
        reverse(out, 0, start - 1);
        reverse(out, start, max - 1);
        reverse(out, 0, max - 1);
    }
    return n;
}

/* A Maidenhead locator of 4 or 6 characters: JN18, JN18du */
static bool locator_shape(const char *w) {
    size_t n = strlen(w);

    return (n == 4 || n == 6) && toupper((unsigned char)w[0]) >= 'A' && toupper((unsigned char)w[0]) <= 'R' &&
           toupper((unsigned char)w[1]) >= 'A' && toupper((unsigned char)w[1]) <= 'R' && isdigit((unsigned char)w[2]) &&
           isdigit((unsigned char)w[3]) &&
           (n == 4 || (toupper((unsigned char)w[4]) >= 'A' && toupper((unsigned char)w[4]) <= 'X' &&
                       toupper((unsigned char)w[5]) >= 'A' && toupper((unsigned char)w[5]) <= 'X'));
}

/* s without the spaces around it, into out, a '|' as a space */
static void part_copy(char *out, size_t size, const char *s, size_t len) {
    while (len && isspace((unsigned char)*s))
        s++, len--;
    while (len && isspace((unsigned char)s[len - 1]))
        len--;
    if (len >= size)
        len = size - 1;
    for (size_t i = 0; i < len; i++)
        out[i] = s[i] == '|' ? ' ' : s[i];
    out[len] = 0;
}

void field_log_extra(const char *text, field_qso_t *q) {
    const char *p = text ? strchr(text, ',') : NULL;
    char        part[128];

    for (int k = 0; p && k < 3; k++) {
        const char *s = p + 1, *e = k < 2 ? strchr(s, ',') : NULL;
        size_t      len = e ? (size_t)(e - s) : strlen(s);

        part_copy(part, sizeof(part), s, len);
        if (k == 0 && part[0]) {
            part_copy(q->name, sizeof(q->name), part, strlen(part));
        } else if (k == 1 && part[0]) {
            char *last = strrchr(part, ' ');
            char *word = last ? last + 1 : part;

            if (locator_shape(word)) {
                /* JN18du: the square in capitals, the subsquare in small letters */
                for (int i = 0; word[i]; i++)
                    word[i] = i < 2 ? toupper((unsigned char)word[i]) : tolower((unsigned char)word[i]);
                part_copy(q->grid, sizeof(q->grid), word, strlen(word));
                if (last) {
                    *last = 0;
                    part_copy(part, sizeof(part), part, strlen(part));
                } else {
                    part[0] = 0;
                }
            }
            if (part[0])
                part_copy(q->qth, sizeof(q->qth), part, strlen(part));
        } else if (k == 2 && part[0]) {
            part_copy(q->comment, sizeof(q->comment), part, strlen(part));
        }
        p = e;
    }
}

/* n digits from p, and nothing after them */
static bool digits_end(const char *p, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (p[i] < '0' || p[i] > '9')
            return false;
    return p[n] == 0;
}

/* 3 to 4 digits, an optional letter, and nothing after: an ARLHS number's (079, 1286, 079H) */
static bool lh_number(const char *p) {
    size_t d = strspn(p, "0123456789");

    return d >= 3 && d <= 4 && (!p[d] || (p[d] >= 'A' && p[d] <= 'Z' && !p[d + 1]));
}

static bool three_letters(const char *p) {
    return p[0] >= 'A' && p[0] <= 'Z' && p[1] >= 'A' && p[1] <= 'Z' && p[2] >= 'A' && p[2] <= 'Z';
}

bool field_ref_lh(const char *in, char *out, size_t size) {
    char        s[24];
    size_t      i = 0;
    const char *p;

    for (; in && *in && i < sizeof(s) - 1; in++)
        s[i++] = (char)toupper((unsigned char)*in);
    s[i] = 0;
    p = s;
    if (!strncmp(p, "ARLHS", 5) && (p[5] == ' ' || p[5] == '-' || p[5] == '_'))
        p += 6;
    else if (!strncmp(p, "LH", 2) && (p[2] == ' ' || p[2] == '-'))
        p += 3;
    if (!three_letters(p))
        return false;
    const char *num = p + 3 + (p[3] == ' ' || p[3] == '-');
    size_t      d   = strspn(num, "0123456789");
    if (d < 1 || d > 4 || (num[d] && (num[d] < 'A' || num[d] > 'Z' || num[d + 1])))
        return false;
    snprintf(out, size, "%.3s %03d%s", p, atoi(num), num + d);
    return true;
}

/* A 6-character locator, in either case: JO20ab, JO20AB */
static bool tile(const char *p) {
    for (int i = 0; i < 6; i++) {
        char c = (char)toupper((unsigned char)p[i]);
        if (!(i >= 2 && i <= 3 ? c >= '0' && c <= '9' : c >= 'A' && c <= (i < 2 ? 'R' : 'X')))
            return false;
    }
    return p[6] == 0;
}

bool field_ref_tile(const char *in, char *out, size_t size) {
    if (!in || !tile(in))
        return false;
    snprintf(out, size, "%c%c%c%c%c%c", toupper((unsigned char)in[0]), toupper((unsigned char)in[1]), in[2], in[3],
             tolower((unsigned char)in[4]), tolower((unsigned char)in[5]));
    return true;
}

char field_ref_prog(const char *ref) {
    size_t      n = ref ? strlen(ref) : 0;
    const char *dash = n ? strchr(ref, '-') : NULL;

    if (n >= 7 && n <= 15 && !strncmp(ref, "XOTA-", 5) && strspn(ref + 5, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ") == n - 5)
        return 'X';     /* your own: XOTA-W13ZWYH from a map's way (N... a node, R... a relation), XOTA-P... a spot */
    if (n == 6 && ref[0] == 'X' && digits_end(ref + 1, 5))               /* X42018 */
        return 'M';
    if (n == 6 && tile(ref))                                             /* JO20ab: a Tiles tile */
        return 'G';
    if (n >= 7 && n <= 9 && three_letters(ref) && ref[3] == ' ' && lh_number(ref + 4))   /* BEL 002, USA 1286 */
        return 'L';
    if (n < 5 || n > 15 || !dash)
        return 0;
    for (const char *p = ref; *p; p++)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '/' || *p == '-'))
            return 0;
    size_t pre = (size_t)(dash - ref);
    if (ref[0] == 'B' && ref[1] == '/')                                   /* B/G-0070 */
        return 'B';
    if (strchr(ref, '/'))                                                 /* I/LO-123, W7W/KG-001 */
        return 'S';
    if (dash[1] == 'H' && pre == 2)                                       /* RO-H0390 */
        return 'H';
    if (pre >= 3 && dash[-1] == 'F' && dash[-2] == 'F')                   /* DLFF-0123 */
        return 'F';
    /* LLPL-0001, LLIE-10001: LL and two letters, which no POTA prefix has; before the towers (LLAR-0001 ends in R) */
    if (pre == 4 && ref[0] == 'L' && ref[1] == 'L' && ref[2] >= 'A' && ref[2] <= 'Z' && ref[3] >= 'A' && ref[3] <= 'Z'
        && (digits_end(dash + 1, 4) || digits_end(dash + 1, 5)))
        return 'K';
    /* OKR-0150, 9MR-0101, K1R-0029: 2 to 4 before the R, which no POTA prefix has (KR-1308 is a park) */
    if (pre >= 3 && pre <= 5 && dash[-1] == 'R' && digits_end(dash + 1, 4))
        return 'T';
    /* DL-01156, I-14619, 3D2-00001: five digits after a prefix of 1 to 3. POTA's five-digit parks (FR-10234,
     * US-12345) never start with 0 and have no 1-letter prefix; the WCA's only castles past 09999 are Italy's */
    if (pre >= 1 && pre <= 3 && digits_end(dash + 1, 5) && (dash[1] == '0' || (pre == 1 && ref[0] == 'I')))
        return 'C';
    /* BEL-002, USA-1286: three letters, which no POTA prefix has; the towers ending in R come first */
    if (pre == 3 && three_letters(ref) && lh_number(dash + 1))
        return 'L';
    return 'P';                                                           /* US-1234, IT-0123, FR-10234 */
}

const char *field_prog_sig(char prog) {
    switch (prog) {
        case 'P': return "POTA";
        case 'B': return "WWBOTA";
        case 'H': return "HOTA";
        case 'F': return "WWFF";
        case 'T': return "TOTA";
        case 'C': return "WCA";
        case 'M': return "MOTA";
        case 'L': return "ARLHS";   /* the lighthouses' numbering; GMA takes the reference from its upload form */
        case 'G': return "TILES";   /* Tiles reads the tile from MY_GRIDSQUARE; MY_SIG names the activation here */
        case 'K': return "LLOTA";   /* llota.app finds the lake by MY_SIG LLOTA / MY_SIG_INFO in the upload */
        case 'X': return "XOTA";
        case 'A': return "GMA";     /* GMA takes the reference from its upload form */
        default:  return NULL;
    }
}

char field_qso_prog(const field_qso_t *q) {
    return q->their_ref[0] && q->their_prog ? q->their_prog : field_ref_prog(q->their_ref);
}

const char *field_qso_tag(const field_qso_t *q) {
    switch (field_qso_prog(q)) {
        case 'A':                   /* mountain to mountain: GMA's rules call it S2S too */
        case 'S': return "S2S";
        case 'P': return "P2P";
        case 'F': return "F2F";
        case 'B': return "B2B";
        case 'H': return "H2H";
        case 'T': return "T2T";
        case 'C': return "C2C";
        case 'M': return "M2M";
        case 'L': return "L2L";
        case 'G': return "T3";      /* Tiles' own name for tile to tile */
        case 'K': return "LL2LL";   /* lake to lake: L2L is the lighthouses' */
        case 'X': return "X2X";
        default:  return "";
    }
}
