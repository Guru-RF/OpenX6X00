// SPDX-License-Identifier: LGPL-2.1-or-later
#include "feld_hell.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Independent fixture in the printed order (bottom first), including
 * both spacing columns. Fig. 56, original Feld Hell character drum
 * https://www.hellschreiber.com/misc-hell/hell-keyboard-encoding.txt */
static const struct {
    char letter;
    const char *bits;
} reference[] = {
    {'H', "00000000000000-00111111111100-00000011000000-00000011000000-00000011000000-00111111111100-00000000000000"},
    {'E', "00000000000000-00111111111100-00110011001100-00110011001100-00110000001100-00110000001100-00000000000000"},
    {'L', "00000000000000-00111111111100-00110000000000-00110000000000-00110000000000-00110000000000-00000000000000"},
    {'O', "00000000000000-00111111111100-00110000001100-00110000001100-00110000001100-00111111111100-00000000000000"},
    {' ', "00000000000000-00000000000000-00000000000000-00000000000000-00000000000000-00000000000000-00000000000000"},
};

/* Only the test knows the character boundaries. On air the operator
 * reads the continuous, double-height printout. */
static char read_letter(const uint16_t *columns) {
    char bits[7 * 15];
    for (int c = 0; c < 7; c++) {
        for (int r = 0; r < 14; r++) bits[15 * c + r] = columns[c] & (1u << r) ? '1' : '0';
        bits[15 * c + 14] = c == 6 ? 0 : '-';
    }
    for (size_t i = 0; i < sizeof(reference) / sizeof(reference[0]); i++)
        if (!strcmp(bits, reference[i].bits)) return reference[i].letter;
    return '?';
}

#define MAX_COLS 70
static uint16_t received[MAX_COLS];
static size_t printed;

static void collect(const uint8_t ink[HELL_ROWS], void *ctx) {
    (void)ctx;
    assert(printed < MAX_COLS);
    uint16_t column = 0;
    for (int r = 0; r < 14; r++)
        if (ink[r] >= 128) column |= 1u << r;
    received[printed++] = column;
}

static void loopback(const uint16_t *columns, size_t count) {
    hell_tx_t tx = {.columns = columns, .count = count};
    hell_rx_t rx = {0};
    int16_t block[997];
    float audio[113];
    size_t samples = 0, used = 0, n;
    printed = 0;

    while ((n = hell_tx_fill(block, 997, &tx))) {
        for (size_t i = 0; i < n; i++, samples++) {
            /* 44.1 kHz, 17.5 columns/s, 245 half dots/s. Check every
             * unpainted sample, even in the middle of a player block. */
            assert(samples < count * 2520);
            if (!(columns[samples / 2520] & (1u << (samples / 180 % 14)))) assert(block[i] == 0);

            if (samples % 4 == 0) audio[used++] = block[i] / 32768.0f;
            if (used == 113) {
                hell_rx_audio(&rx, audio, used, collect, NULL);
                used = 0;
            }
        }
    }
    hell_rx_audio(&rx, audio, used, collect, NULL);
    assert(samples == count * 2520);
    assert(printed == count);
    assert(!memcmp(received, columns, count * sizeof(*columns)));
}

static void round_trip(const char *text) {
    size_t len = strlen(text);
    uint16_t columns[MAX_COLS] = {0};
    char decoded[MAX_COLS / 7 + 1];
    size_t count = hell_encode(text, columns, MAX_COLS);
    assert(count == 7 * len);
    for (size_t i = 0; i < len; i++) assert(read_letter(columns + 7 * i) == text[i]);
    loopback(columns, count);
    for (size_t i = 0; i < len; i++) decoded[i] = read_letter(received + 7 * i);
    decoded[len] = 0;
    assert(!strcmp(decoded, text));
    printf("Published columns and audio round trip OK [%s]\n", decoded);
}

/* A column is one bounded stroke, with no dips between touching dots.
 * Check the middle against the 1500 Hz tone independently of the RX. */
static void full_column(void) {
    const uint16_t solid = 0x3fff;
    hell_tx_t tx = {.columns = &solid, .count = 1};
    int16_t block[3000];
    assert(hell_tx_fill(block, 3000, &tx) == 2520);
    assert(block[0] == 0 && block[2519] == 0);
    for (int i = 180; i < 2520 - 180; i++) {
        double tone = 30000 * sin(2 * M_PI * 1500 * i / 44100);
        assert(fabs(block[i] - tone) < 1.01);
    }
    assert(hell_tx_fill(block, 3000, &tx) == 0);
}

int main(void) {
    round_trip("HELLO");
    round_trip("HE  LLO");
    uint16_t glyph[7];
    assert(hell_encode("l", glyph, 7) == 7 && read_letter(glyph) == 'L');
    assert(hell_encode("LL", glyph, 7) == 0);
    full_column();
    const uint16_t marks[] = {0x3fff, 0, 0, 0x0003, 0, 0x3fff};
    loopback(marks, sizeof(marks) / sizeof(*marks));
    puts("Full columns, silent gaps and end of stream OK");
}
