/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of DeepCW's narrow model in C (src/deepcw/deepcw_model.c) against ONNX Runtime running e04's
 *  model file itself: fixture.bin (make_fixture.py) has three runs' inputs and ONNX Runtime's log probabilities. The
 *  C code, with the weight file the image ships, has to give the same: the same most likely class in every frame
 *  ONNX Runtime is sure of, the log probabilities within 0.02 of it where they matter (over -10) and 0.002 on
 *  average. And the weight file: a cut or changed one does not load.
 *
 *    deepcw_model_test <narrow.bin> <fixture.bin> [bench]
 *
 *  bench: the time of a run of 8 s (the console's step) on this machine, 20 times.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "deepcw/deepcw_model.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fails;

static void check(int ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        fails++;
    }
}

static int most(const float *p) {
    int top = 0;

    for (int c = 1; c < DEEPCW_CLASSES; c++) {
        top = p[c] > p[top] ? c : top;
    }
    return top;
}

int main(int argc, char **argv) {
    static float spec[DEEPCW_FRAMES * DEEPCW_BINS], want[DEEPCW_FRAMES / 2 * DEEPCW_CLASSES],
        got[DEEPCW_FRAMES / 2 * DEEPCW_CLASSES];

    if (argc < 3) {
        return 2;
    }
    deepcw_model_t *m = deepcw_model_load(argv[1]);
    FILE           *f = fopen(argv[2], "rb");
    uint32_t        runs = 0, n;

    check(m != NULL, "the weight file does not load");
    check(f && fread(&runs, 4, 1, f) == 1 && runs == 3, "the fixture");
    if (fails) {
        return 1;
    }
    for (uint32_t r = 0; r < runs; r++) {
        check(fread(&n, 4, 1, f) == 1 && n <= DEEPCW_FRAMES, "a run's size");
        int rows = deepcw_model_out(n), sure = 0, same = 0, cells = 0;

        check(fread(spec, sizeof(float), n * DEEPCW_BINS, f) == n * DEEPCW_BINS &&
              fread(want, sizeof(float), rows * DEEPCW_CLASSES, f) == (size_t)rows * DEEPCW_CLASSES, "a run's data");
        check(deepcw_model_run(m, spec, n, got) == rows, "the rows of a run");

        double worst = 0, sum = 0;

        for (int t = 0; t < rows; t++) {
            const float *w = want + t * DEEPCW_CLASSES, *g = got + t * DEEPCW_CLASSES;
            int          top = most(w);
            float        second = -1e30f;

            for (int c = 0; c < DEEPCW_CLASSES; c++) {
                if (c != top && w[c] > second) {
                    second = w[c];
                }
                if (w[c] > -10.0f) {
                    double d = fabs(w[c] - g[c]);

                    worst = d > worst ? d : worst;
                    sum  += d;
                    cells++;
                }
            }
            if (w[top] - second > 0.5f) {       /* ONNX Runtime is sure of it */
                sure++;
                same += most(g) == top;
            }
        }
        printf("run %u: %u frames, %d rows, %d of %d sure rows the same class, log probabilities off by %.5f at most, "
               "%.6f on average\n", r + 1, n, rows, same, sure, worst, sum / cells);
        check(same == sure && sure > rows / 2, "a frame's most likely class differs from ONNX Runtime's");
        check(worst < 0.02 && sum / cells < 0.002, "the log probabilities differ from ONNX Runtime's");
    }
    fclose(f);
    check(deepcw_model_run(m, spec, 1, got) == 0 && deepcw_model_run(m, spec, DEEPCW_FRAMES + 1, got) == 0,
          "a run of 1 frame or of too many is taken");

    /* A weight file cut short, one with a byte more, one of another layout, none */
    {
        char  cut[300];
        FILE *in = fopen(argv[1], "rb"), *out;
        static char all[1 << 20];
        size_t      len = fread(all, 1, sizeof(all), in);

        fclose(in);
        snprintf(cut, sizeof(cut), "%s/deepcw_cut_%d.bin", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)getpid());
        out = fopen(cut, "wb");
        fwrite(all, 1, len - 4, out);
        fclose(out);
        check(deepcw_model_load(cut) == NULL, "a weight file cut short loads");
        out = fopen(cut, "wb");
        fwrite(all, 1, len, out);
        fputc(0, out);
        fclose(out);
        check(deepcw_model_load(cut) == NULL, "a weight file with more in it loads");
        all[28] ^= 1;       /* the second tensor's first dimension */
        out = fopen(cut, "wb");
        fwrite(all, 1, len, out);
        fclose(out);
        check(deepcw_model_load(cut) == NULL, "a weight file of another layout loads");
        remove(cut);
        check(deepcw_model_load("/nonexistent/narrow.bin") == NULL, "no weight file loads");
    }

    if (argc > 3) {
        struct timespec a, b;
        int             frames = 8 * 4000 / 60 + 1;

        for (int i = 0; i < frames * DEEPCW_BINS; i++) {
            spec[i] = (i * 7919 % 1000) / 250.0f;
        }
        clock_gettime(CLOCK_MONOTONIC, &a);
        for (int i = 0; i < 20; i++) {
            deepcw_model_run(m, spec, frames, got);
        }
        clock_gettime(CLOCK_MONOTONIC, &b);
        printf("bench: %.1f ms for a run of 8 s (%d frames), one thread\n",
               ((b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6) / 20, frames);
    }
    deepcw_model_free(m);
    printf(fails ? "%d FAILED\n" : "deepcw model: OK\n", fails);
    return fails != 0;
}
