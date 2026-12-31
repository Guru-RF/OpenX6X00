// SPDX-License-Identifier: LGPL-2.1-or-later
// Check the transmitted picture against the receiver's scan timing (#745).

#include "sstv_png.h"
#include "sstv_tx.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define RATE 44100

/* Count both zero crossings per cycle over 5 ms, allowing one for phase. */
static void check_tone(const int16_t *pcm, double ms, int hz)
{
    long start = lround(ms * RATE / 1000);
    long end = lround((ms + 5.0) * RATE / 1000);
    int crossings = 0;
    for (long i = start + 1; i < end; i++)
        crossings += (pcm[i - 1] < 0) != (pcm[i] < 0);
    assert(abs(crossings - hz / 100) <= 1);
}

/* A one-pixel-wide PNG with alternating black and white rows. */
static int16_t *frame(sstv_mode_t mode, int rows, unsigned duration_ms)
{
    char path[] = "/tmp/sstv-tx-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0);
    close(fd);

    uint8_t rgb[SSTV_MAX_H * 3];
    for (int y = 0; y < rows; y++) memset(rgb + y * 3, y % 2 ? 255 : 0, 3);
    assert(sstv_png_write(path, rgb, 1, rows));

    int16_t *pcm;
    size_t count;
    int rc = sstv_tx_pcm(mode, path, RATE, &pcm, &count);
    unlink(path);
    assert(rc == 0);
    assert(count == (size_t)lround(duration_ms * RATE / 1000.0));
    assert(sstv_mode_info(mode)->tx_ms == duration_ms);
    return pcm;
}

int main(void)
{
    /* VIS 910 ms, then 120 lines of 7 ms sync and 59.9 ms video. */
    int16_t *pcm = frame(SSTV_ROBOT8, 120, 8938);
    for (int y = 0; y < 120; y++) {
        double line = 910.0 + y * 66.9;
        int hz = y % 2 ? 2300 : 1500;
        check_tone(pcm, line + 1.0, 1200);
        check_tone(pcm, line + 7.0, hz);
        check_tone(pcm, line + 61.9, hz);
    }
    free(pcm);

    /* Robot 36 has 240 lines, with neutral chroma after each grey scan. */
    pcm = frame(SSTV_ROBOT36, 240, 36910);
    for (int y = 0; y < 240; y++) {
        double line = 910.0 + y * 150.0;
        check_tone(pcm, line + 1.0, 1200);
        check_tone(pcm, line + 12.0, y % 2 ? 2300 : 1500);
        check_tone(pcm, line + 145.0, 1900);
    }
    free(pcm);
    puts("PASS: Robot 8 and Robot 36 through the last scan");
    return 0;
}
