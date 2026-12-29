// SPDX-License-Identifier: LGPL-2.1-or-later
// System Fusion DN (V/D mode 2). The vocoder supplies the 49 information
// bits directly, so no conversion to or from DMR code words is necessary.
#include "protocol.h"
#include <string.h>

static const uint8_t sync_word[] = {0xd4, 0x71, 0xc9, 0x63, 0x4d};

static unsigned bit(const uint8_t *p, int i) {
    return (p[i / 8] >> (7 - i % 8)) & 1;
}

// All output buffers start clear.
static void put(uint8_t *p, int i, unsigned b) {
    p[i / 8] |= (b & 1) << (7 - i % 8);
}

static unsigned whiten(unsigned *state) {
    unsigned b = *state & 1;
    *state = (*state >> 1) | ((b ^ ((*state >> 4) & 1)) << 8);
    return b;
}

static uint16_t crc(const uint8_t *p, int n) {
    uint16_t r = 0;
    for (int i = 0; i < n * 8; i++) {
        unsigned feedback = (r >> 15) ^ bit(p, i);
        r <<= 1;
        if (feedback) r ^= 0x1021;
    }
    return ~r;
}

static unsigned golay(unsigned data) {
    unsigned remainder = data << 11;
    for (int i = 11; i >= 0; i--)
        if (remainder & (0x800u << i)) remainder ^= 0xc75u << i;
    unsigned word = (data << 11) | remainder;
    return (word << 1) | __builtin_parity(word);
}

// Rate 1/2 convolutional code with four trailing zeros, interleaved by dibit.
static void code(uint8_t *out, const uint8_t *in, int width) {
    unsigned reg = 0;
    for (int i = 0; i < 20 * width; i++) {
        reg = (reg << 1) | bit(in, i);
        int k = (i % width) * 40 + (i / width) * 2;
        put(out, k, __builtin_parity(reg & 0x19));
        put(out, k + 1, __builtin_parity(reg & 0x17));
    }
}

static void fich(uint8_t *out, int kind, unsigned fn) {
    uint8_t info[6] = {kind << 6, (fn << 3) | 6, 2, 0}; // FT=6, DN, DG-ID 0
    uint8_t words[13] = {0};
    uint16_t check = crc(info, 4);
    info[4] = check >> 8;
    info[5] = check;
    for (int i = 0; i < 4; i++) {
        unsigned data = 0;
        for (int j = 0; j < 12; j++) data = (data << 1) | bit(info, i * 12 + j);
        unsigned word = golay(data);
        for (int j = 0; j < 24; j++) put(words, i * 24 + j, word >> (23 - j));
    }
    code(out, words, 5);
}

// Reflector frames are already demodulated. Invert the first generator and
// check the second, the systematic Golay words and CRC. Drop damaged FICH.
static bool voice_header(const uint8_t *in) {
    uint8_t info[6] = {0};
    unsigned reg = 0, word = 0;
    for (int i = 0; i < 100; i++) {
        int k = i % 5 * 40 + i / 5 * 2;
        reg <<= 1;
        reg |= bit(in, k) ^ __builtin_parity(reg & 0x18);
        if (bit(in, k + 1) != (unsigned)__builtin_parity(reg & 0x17)) return false;
        if (i >= 96) {
            if (reg & 1) return false;
            continue;
        }
        word = (word << 1) | (reg & 1);
        if (i % 24 < 12) put(info, i / 24 * 12 + i % 24, reg);
        if (i % 24 == 23) {
            if (golay(word >> 12) != word) return false;
            word = 0;
        }
    }
    return info[0] >> 6 == YSF_VOICE && (info[2] & 3) == 2 && crc(info, 4) == (info[4] << 8 | info[5]);
}

static void data_channel(uint8_t *out, const uint8_t *data, int n) {
    unsigned state = 0x1c9;
    uint8_t block[23] = {0}, coded[45] = {0};
    for (int i = 0; i < n * 8; i++) put(block, i, bit(data, i) ^ whiten(&state));
    uint16_t check = crc(block, n);
    block[n] = check >> 8;
    block[n + 1] = check;
    int width = n == 10 ? 5 : 9;
    code(coded, block, width);
    for (int i = 0; i < 5; i++) memcpy(out + 18 * i, coded + width * i, width);
}

// The first 27 bits have three copies, the next 22 have one. Bit 103 is spare.
static int position(int i) {
    return i % 26 * 4 + i / 26;
}

void ysf_pack(uint8_t *out, int kind, unsigned fn, const uint8_t *calls, const char voice[5][49]) {
    uint8_t fields[40];
    memset(fields, ' ', sizeof(fields));
    memcpy(fields, calls + 10, 10); // destination, then source
    memcpy(fields + 10, calls, 10);
    memset(out, 0, 120);
    memcpy(out, sync_word, 5);
    fich(out + 5, kind, fn);
    if (kind != YSF_VOICE) {
        data_channel(out + 30, fields, 20);
        data_channel(out + 39, fields + 20, 20);
        return;
    }
    data_channel(out + 30, fields + (fn < 4 ? (fn % 2) * 10 : 20), 10);
    for (int row = 0; row < 5; row++) {
        unsigned state = 0x1c9;
        for (int i = 0; i < 104; i++) {
            unsigned b = i == 103 ? 0 : voice[row][i < 81 ? i / 3 : i - 54];
            put(out + 35 + 18 * row, position(i), b ^ whiten(&state));
        }
    }
}

bool ysf_unpack(const uint8_t *p, char voice[5][49]) {
    if (memcmp(p, sync_word, 5) || !voice_header(p + 5)) return false;
    for (int row = 0; row < 5; row++) {
        unsigned state = 0x1c9;
        int i = 0;
        for (int j = 0; j < 49; j++) {
            unsigned votes = 0, copies = j < 27 ? 3 : 1;
            for (unsigned k = 0; k < copies; k++)
                votes += bit(p + 35 + 18 * row, position(i++)) ^ whiten(&state);
            voice[row][j] = votes > copies / 2;
        }
    }
    return true;
}
