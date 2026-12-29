// SPDX-License-Identifier: LGPL-2.1-or-later
//
// Plain Feld Hell. Murray Greenman, Hellschreiber Modes, section 2
// https://www.qsl.net/zl1bpu/DOCS/Hellspec.pdf

#include "feld_hell.h"

#include <math.h>
#include <string.h>

/* Historical character drum, Fig. 56 of "Hellschreiber fonts"
 * https://www.hellschreiber.com/misc-hell/hell-keyboard-encoding.txt
 * The leftmost digit of each group is sent first (bit zero here).
 * Keep both blank columns, including for space. */
static const uint16_t drum[][HELL_COLS] = {
    [' '] = {0},
    ['A'] = {0, 0x07fc, 0x0e60, 0x0c60, 0x0e60, 0x07fc, 0},
    ['B'] = {0, 0x0c0c, 0x0ffc, 0x0ccc, 0x0ccc, 0x0738, 0},
    ['C'] = {0, 0x0ffc, 0x0c0c, 0x0c0c, 0x0c0c, 0x0c0c, 0},
    ['D'] = {0, 0x0c0c, 0x0ffc, 0x0c0c, 0x0c0c, 0x07f8, 0},
    ['E'] = {0, 0x0ffc, 0x0ccc, 0x0ccc, 0x0c0c, 0x0c0c, 0},
    ['F'] = {0, 0x0ffc, 0x0cc0, 0x0cc0, 0x0c00, 0x0c00, 0},
    ['G'] = {0, 0x0ffc, 0x0c0c, 0x0c0c, 0x0ccc, 0x0cfc, 0},
    ['H'] = {0, 0x0ffc, 0x00c0, 0x00c0, 0x00c0, 0x0ffc, 0},
    ['I'] = {0, 0x0000, 0x0000, 0x0ffc, 0x0000, 0x0000, 0},
    ['J'] = {0, 0x003c, 0x000c, 0x000c, 0x000c, 0x0ffc, 0},
    ['K'] = {0, 0x0ffc, 0x00c0, 0x01e0, 0x0330, 0x0e1c, 0},
    ['L'] = {0, 0x0ffc, 0x000c, 0x000c, 0x000c, 0x000c, 0},
    ['M'] = {0, 0x0ffc, 0x0600, 0x0300, 0x0600, 0x0ffc, 0},
    ['N'] = {0, 0x0ffc, 0x0700, 0x01c0, 0x0070, 0x0ffc, 0},
    ['O'] = {0, 0x0ffc, 0x0c0c, 0x0c0c, 0x0c0c, 0x0ffc, 0},
    ['P'] = {0, 0x0c0c, 0x0ffc, 0x0ccc, 0x0cc0, 0x0fc0, 0},
    ['Q'] = {0, 0x07f8, 0x0c0c, 0x0c0c, 0x07fc, 0x0007, 0},
    ['R'] = {0, 0x0ffc, 0x0cc0, 0x0cc0, 0x0cf0, 0x079c, 0},
    ['S'] = {0, 0x078c, 0x0ccc, 0x0ccc, 0x0ccc, 0x0c78, 0},
    ['T'] = {0, 0x0c00, 0x0c00, 0x0ffc, 0x0c00, 0x0c00, 0},
    ['U'] = {0, 0x0ffc, 0x000c, 0x000c, 0x000c, 0x0ffc, 0},
    ['V'] = {0, 0x0ffc, 0x0038, 0x00e0, 0x0380, 0x0e00, 0},
    ['W'] = {0, 0x0ff8, 0x000c, 0x00f8, 0x000c, 0x0ff8, 0},
    ['X'] = {0, 0x0e1c, 0x0330, 0x01e0, 0x0330, 0x0e1c, 0},
    ['Y'] = {0, 0x0e00, 0x0380, 0x00fc, 0x0380, 0x0e00, 0},
    ['Z'] = {0, 0x0c1c, 0x0c7c, 0x0ccc, 0x0f8c, 0x0e0c, 0},
    ['1'] = {0, 0x0000, 0x0300, 0x0600, 0x0ffc, 0x0000, 0},
    ['2'] = {0, 0x061c, 0x0c3c, 0x0ccc, 0x078c, 0x000c, 0},
    ['3'] = {0, 0x0003, 0x0c03, 0x0cc6, 0x0fcc, 0x0078, 0},
    ['4'] = {0, 0x1fe0, 0x0060, 0x0060, 0x0ffc, 0x0060, 0},
    ['5'] = {0, 0x000c, 0x000c, 0x1f8c, 0x1998, 0x18f0, 0},
    ['6'] = {0, 0x0ff8, 0x18cc, 0x318c, 0x018c, 0x00f8, 0},
    ['7'] = {0, 0x0c0e, 0x0c38, 0x0ce0, 0x0f80, 0x0e00, 0},
    ['8'] = {0, 0x0f3c, 0x19e6, 0x18c6, 0x19e6, 0x0f3c, 0},
    ['9'] = {0, 0x07c0, 0x0c63, 0x0c66, 0x0c0c, 0x07f8, 0},
    ['0'] = {0, 0x07f8, 0x0c0c, 0x0c0c, 0x0c0c, 0x07f8, 0},
    ['+'] = {0, 0x00c0, 0x00c0, 0x07f8, 0x00c0, 0x00c0, 0},
    ['-'] = {0, 0x0000, 0x00c0, 0x00c0, 0x00c0, 0x0000, 0},
    ['?'] = {0, 0x0c00, 0x0c00, 0x0fcc, 0x00c0, 0x00c0, 0},
    ['/'] = {0, 0x000e, 0x0038, 0x00e0, 0x0380, 0x0e00, 0},
};

size_t hell_encode(const char *text, uint16_t *columns, size_t capacity) {
    size_t len = strlen(text);
    if (len > capacity / HELL_COLS) return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = text[i];
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c != ' ' && !(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
            c != '+' && c != '-' && c != '/' && c != '?') c = '?';
        memcpy(columns + i * HELL_COLS, drum[c], sizeof(drum[c]));
    }
    return len * HELL_COLS;
}

/* 122.5 baud, 245 half dots/s, 17.5 columns/s. Both clocks divide
 * exactly, so even long gaps and short audio blocks keep column phase. */
#define TX_HALF (HELL_TX_RATE / 245)
#define RX_HALF (HELL_RX_RATE / 245)
#define EDGE (HELL_TX_RATE * 3 / 1000)
#define TAU (2.0 * M_PI)

size_t hell_tx_fill(int16_t *audio, size_t n, void *ctx) {
    hell_tx_t *tx = ctx;
    size_t out = 0;
    while (out < n && tx->count) {
        unsigned row = tx->sample / TX_HALF;
        unsigned k = tx->sample % TX_HALF;
        uint16_t bit = 1u << row;
        uint16_t col = *tx->columns & ((1u << HELL_ROWS) - 1);
        float gain = 0;

        /* Join adjacent marks within a column. Round only the outside
         * edges of the stroke, entirely inside its allotted time. */
        if (col & bit) {
            unsigned edge = EDGE;
            if (!(col & (bit >> 1)) && k < EDGE) edge = k;
            if (!(col & (bit << 1)) && TX_HALF - 1 - k < EDGE) edge = TX_HALF - 1 - k;
            gain = edge == EDGE ? 1.0f : 0.5f - 0.5f * cosf(M_PI * edge / EDGE);
        }
        audio[out++] = (int16_t)(30000.0f * gain * sin(tx->phase));
        tx->phase += TAU * HELL_TONE_HZ / HELL_TX_RATE;
        if (tx->phase >= TAU) tx->phase -= TAU;
        if (++tx->sample == HELL_ROWS * TX_HALF) {
            tx->sample = 0;
            tx->columns++;
            tx->count--;
        }
    }
    return out;
}

void hell_rx_audio(hell_rx_t *rx, const float *audio, size_t n, hell_print_fn print, void *ctx) {
    for (size_t j = 0; j < n; j++) {
        /* Integrate both quadratures over a half dot. The envelope is
         * independent of the station's carrier phase. */
        rx->i += audio[j] * cosf(rx->phase);
        rx->q += audio[j] * sinf(rx->phase);
        rx->phase += TAU * HELL_TONE_HZ / HELL_RX_RATE;
        if (rx->phase >= TAU) rx->phase -= TAU;
        if (++rx->sample < RX_HALF) continue;

        float level = hypotf(rx->i, rx->q);
        rx->i = rx->q = 0;
        rx->sample = 0;

        /* Fast attack, slow decay through the spaces. Leave intermediate
         * shades for weak signals and marks straddling a sample boundary. */
        rx->peak = fmaxf(level, 0.995f * rx->peak);
        float shade = level / fmaxf(rx->peak, 0.001f);
        rx->ink[rx->row++] = (uint8_t)(255 * fminf(1, fmaxf(0, (shade - 0.3f) * 2)));
        if (rx->row == HELL_ROWS) {
            print(rx->ink, ctx);
            rx->row = 0;
        }
    }
}
