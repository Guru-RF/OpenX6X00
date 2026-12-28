/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of the DeepCW reader as it runs on the radio (src/deepcw): the model in C with the weight
 *  file of the image, fed keyed CW in noise at the receiver's 4 kHz, a step each second.
 *
 *    deepcw_stream_test <narrow.bin>
 *
 *  The signal: a QSO's text keyed at a tone, with a soft key, in white noise; the level is the key-down signal over
 *  the noise in 2.5 kHz, as a receiver's SNR is given. Checked:
 *  - the text comes out exactly at 15, 22 and 32 WPM, at +20 and 0 dB, each character once, in order, though every
 *    second of audio is read eight times (the steps overlap); at -4 dB with one character wrong at most (with this
 *    noise: none at 15 and 22 WPM, one at 32 WPM);
 *  - also with the tone 10 Hz beside the one asked for (the tracker is never exact), and 31 Hz beside it, where the
 *    CW decoder's lock can hold a station for as long as it sends;
 *  - a QSO of two stations 40 Hz apart, the tone asked for the second's as soon as it answers: the first's last
 *    letters, not settled yet, are not lost;
 *  - a stronger station 50 Hz beside ours keys at the same time: ours is read;
 *  - a minute of noise alone gives no text;
 *  - deepcw_flush() gives the end of the text at once (when we start to transmit), and nothing is left after it;
 *  - what is shown ahead (pending) is the text that then comes, at a good signal.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "deepcw/deepcw_stream.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FS 4000

static const char *const QSO = "CQ CQ DE ON6URE ON6URE K UR 5NN 5NN NAME JOE QTH GENT 73 TU";

static const char *morse(char c) {
    static const char *const letters[] = {".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-",
                                          ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-",
                                          ".--", "-..-", "-.--", "--.."};
    static const char *const digits[]  = {"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...",
                                          "---..", "----."};

    return c >= 'A' && c <= 'Z' ? letters[c - 'A'] : c >= '0' && c <= '9' ? digits[c - '0'] : c == '/' ? "-..-." : "";
}

/* Noise the same on every PC: a small generator, two uniform numbers into a normal one */
static uint64_t seed;

static double uniform(void) {
    seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
    return ((seed >> 11) + 0.5) / 9007199254740992.0;
}

static double normal(void) {
    return sqrt(-2.0 * log(uniform())) * cos(2.0 * M_PI * uniform());
}

#define SIGMA 0.05      /* the noise */

/* text keyed into x, which has room for it, from sample n on; the sample after its last pause */
static size_t station(float *x, size_t n, const char *text, double wpm, double hz, double snr_db) {
    int     dit = (int)(FS * 1.2 / wpm);
    size_t  cap = n + strlen(text) * 24 * dit + 1;
    char   *env = calloc(cap, 1);
    double  amp = SIGMA * sqrt(2 * pow(10, snr_db / 10) / 0.8), e = 0;

    for (const char *c = text; *c; c++) {
        if (*c == ' ') {
            n += 4 * dit;
            continue;
        }
        for (const char *m = morse(*c); *m; m++) {
            memset(env + n, 1, (*m == '.' ? 1 : 3) * dit);
            n += (*m == '.' ? 2 : 4) * dit;
        }
        n += 2 * dit;
    }
    for (size_t i = 0; i < n; i++) {
        e    += (env[i] - e) * 0.05;    /* the key's edges: about 5 ms */
        x[i] += (float)(amp * e * sin(2 * M_PI * hz * i / FS));
    }
    free(env);
    return n;
}

/* s of noise */
static float *noise(double s) {
    size_t n = (size_t)(s * FS);
    float *x = malloc(n * sizeof(float));

    for (size_t i = 0; i < n; i++) {
        x[i] = (float)(SIGMA * normal());
    }
    return x;
}

/* text keyed at wpm and hz, a second of noise before it and tail_s after; the count of samples */
static size_t keyed(float **out, const char *text, double wpm, double hz, double snr_db, double tail_s) {
    *out = noise(2 + tail_s + strlen(text) * 24 * 1.2 / wpm);
    return station(*out, FS, text, wpm, hz, snr_db) + (size_t)(tail_s * FS);
}

static int cases, good;

static void check(bool ok, const char *what, const char *got) {
    cases++;
    good += ok;
    printf("  %s %s%s%s%s\n", ok ? "ok " : "BAD", what, ok ? "" : ": [", ok ? "" : got, ok ? "" : "]");
}

/* x through the reader a second at a time; the text into got. ahead_ok (or NULL): every pending text was the start
 * of what then came */
static void run(deepcw_t *d, const float *x, size_t n, double tone, char *got, size_t size, bool *ahead_ok) {
    char   text[512], pend[512], was[512] = "";
    size_t at = strlen(got);

    for (size_t i = 0; i < n; i += FS) {
        deepcw_feed(d, x + i, n - i < FS ? n - i : FS);
        deepcw_step(d, (float)tone, text, sizeof(text), pend, sizeof(pend));
        if (ahead_ok && was[0] && text[0]) {
            /* what was ahead, without its blanks, starts what came, or what came starts it */
            const char *a = was + strspn(was, " "), *b = text + strspn(text, " ");
            size_t      k = strlen(a) < strlen(b) ? strlen(a) : strlen(b);

            if (strncmp(a, b, k)) {
                *ahead_ok = false;
            }
        }
        snprintf(was, sizeof(was), "%s", pend);
        at += snprintf(got + at, size - at, "%s", text);
    }
}

/* How many characters to change, add or drop to make a of b */
static int distance(const char *a, const char *b) {
    int la = (int)strlen(a), lb = (int)strlen(b), row[256];

    if (lb > 255) {
        return 999;
    }
    for (int j = 0; j <= lb; j++) {
        row[j] = j;
    }
    for (int i = 1; i <= la; i++) {
        int diag = row[0];

        row[0] = i;
        for (int j = 1; j <= lb; j++) {
            int up = row[j], best = diag + (a[i - 1] != b[j - 1]);

            best   = best < up + 1 ? best : up + 1;
            best   = best < row[j - 1] + 1 ? best : row[j - 1] + 1;
            diag   = up;
            row[j] = best;
        }
    }
    return row[lb];
}

static void trim(char *s) {
    size_t n = strlen(s), lead = strspn(s, " ");

    while (n > lead && s[n - 1] == ' ') {
        s[--n] = 0;
    }
    memmove(s, s + lead, n - lead + 1);
}

int main(int argc, char **argv) {
    deepcw_model_t *m = argc > 1 ? deepcw_model_load(argv[1]) : NULL;
    deepcw_t       *d = m ? deepcw_new(m) : NULL;
    static const double speeds[] = {15, 22, 32}, levels[] = {20, 0, -4};
    char   got[2048], what[96], text[512];
    float *x;
    size_t n;

    if (!d) {
        fprintf(stderr, "deepcw_stream_test <narrow.bin>: the weight file does not load\n");
        return 2;
    }
    for (int s = 0; s < 3; s++) {
        for (int l = 0; l < 3; l++) {
            bool ahead = true;

            seed = 3;
            n    = keyed(&x, QSO, speeds[s], 707, levels[l], 5);
            deepcw_reset(d);
            got[0] = 0;
            run(d, x, n, 707, got, sizeof(got), levels[l] >= 20 ? &ahead : NULL);
            free(x);
            trim(got);
            if (levels[l] >= 0) {
                snprintf(what, sizeof(what), "%2.0f WPM %+3.0f dB: the text, once", speeds[s], levels[l]);
                check(!strcmp(got, QSO), what, got);
            } else {
                snprintf(what, sizeof(what), "%2.0f WPM %+3.0f dB: the text, %d wrong (1 at most)", speeds[s], levels[l],
                         distance(got, QSO));
                check(distance(got, QSO) <= 1, what, got);
            }
            if (levels[l] >= 20) {
                snprintf(what, sizeof(what), "%2.0f WPM: what is shown ahead is what comes", speeds[s]);
                check(ahead, what, "");
            }
        }
    }

    seed = 5;
    n    = keyed(&x, QSO, 22, 717, 6, 5);
    deepcw_reset(d);
    got[0] = 0;
    run(d, x, n, 707, got, sizeof(got), NULL);
    free(x);
    trim(got);
    check(!strcmp(got, QSO), "the tone 10 Hz beside the one read", got);

    seed = 6;
    n    = keyed(&x, QSO, 18, 738, 10, 5);
    deepcw_reset(d);
    got[0] = 0;
    run(d, x, n, 707, got, sizeof(got), NULL);
    free(x);
    trim(got);
    check(!strcmp(got, QSO), "the tone 31 Hz beside the one read", got);

    /* the first station's K ends in the second before the other one answers */
    static const char *const one = "CQ CQ DE ON6URE ON6URE K", *const other = "ON6URE DE G4AAA G4AAA K";

    seed = 8;
    x    = noise(60);
    n    = station(x, FS, one, 20, 690, 10);
    n    = n - n % FS + FS;
    station(x, n, other, 24, 730, 10);
    deepcw_reset(d);
    got[0] = 0;
    run(d, x, n, 690, got, sizeof(got), NULL);
    run(d, x + n, 60 * FS - n, 730, got, sizeof(got), NULL);
    free(x);
    trim(got);
    check(!strcmp(got, "CQ CQ DE ON6URE ON6URE K ON6URE DE G4AAA G4AAA K"), "two stations 40 Hz apart: both whole", got);

    /* it ends before ours: after ours it would be read */
    seed = 4;
    n    = keyed(&x, QSO, 20, 700, 6, 5);
    check(station(x, FS / 2, "TEST TEST DE F5XYZ F5XYZ TEST TEST DE F5XYZ", 17, 750, 12) < n - 6 * FS, "the other one ends first", "");
    deepcw_reset(d);
    got[0] = 0;
    run(d, x, n, 700, got, sizeof(got), NULL);
    free(x);
    trim(got);
    check(!strcmp(got, QSO), "a station 6 dB stronger 50 Hz beside: ours", got);

    seed = 9;
    n    = keyed(&x, "", 22, 700, 0, 60);
    deepcw_reset(d);
    got[0] = 0;
    run(d, x, n, 700, got, sizeof(got), NULL);
    free(x);
    trim(got);
    check(!got[0], "a minute of noise: no text", got);

    /* we start to transmit 0.3 s after the station's last letter: flush gives the rest, then nothing more */
    seed = 7;
    n    = keyed(&x, QSO, 22, 707, 10, 0.3);
    deepcw_reset(d);
    got[0] = 0;
    run(d, x, n - n % FS, 707, got, sizeof(got), NULL);
    deepcw_feed(d, x + n - n % FS, n % FS);
    deepcw_flush(d, 707, text, sizeof(text));
    snprintf(got + strlen(got), sizeof(got) - strlen(got), "%s", text);
    free(x);
    trim(got);
    check(!strcmp(got, QSO), "flush: the end of the text at once", got);
    check(deepcw_waiting(d) == 0 && deepcw_flush(d, 707, text, sizeof(text)) == 0, "flush: nothing left after it", text);

    printf("deepcw stream: %d of %d%s\n", good, cases, good == cases ? ": OK" : ": FAILED");
    deepcw_free(d);
    deepcw_model_free(m);
    return good == cases ? 0 : 1;
}
