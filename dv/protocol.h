// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once
#include "../src/dv.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    dv_peer_t peer;
    bool ready, keyed;
    uint16_t id, other;
    uint8_t out_seq, in_seq;
    unsigned frame, pending;
    uint32_t timestamp;
    uint16_t echo_seq;
    uint8_t gsm[4][33];
    char voice[5][49];                  // Fusion DN, five 20 ms frames
} dv_link_t;

typedef struct {
    uint8_t data[519];
    size_t n;
} dv_packet_t;

typedef struct {
    uint8_t dstar[9];
    char fusion[5][49];
    uint8_t ulaw[160];
    uint8_t gsm[4][33];
} dv_audio_t;

static inline int dv_audio_rows(dv_mode_t mode) {
    return mode == DV_FUSION ? 5 : mode == DV_ECHOLINK ? 4 : 1;
}

// EchoLink control comes on a separate socket from the voice packets.
int echo_control(dv_link_t *l, const uint8_t *p, size_t n);

dv_packet_t dv_connect(dv_link_t *l);
dv_packet_t dv_keepalive(dv_link_t *l, uint32_t ms);
dv_packet_t dv_disconnect(dv_link_t *l, uint32_t ms);
// -1 peer ended or refused, 0 control, 1 voice, 2 ignore.
enum { DV_END = -1, DV_CONTROL, DV_AUDIO, DV_IGNORE };
int dv_receive(dv_link_t *l, const uint8_t *p, size_t n, dv_packet_t *reply, dv_audio_t *audio);

dv_packet_t dv_press(dv_link_t *l, uint32_t ms);
dv_packet_t dv_voice(dv_link_t *l, const dv_audio_t *a);
dv_packet_t dv_release(dv_link_t *l);

// 120-byte C4FM payload inside YSFD.
enum { YSF_HEADER, YSF_VOICE, YSF_END };
void ysf_pack(uint8_t *out, int kind, unsigned fn, const uint8_t *calls, const char voice[5][49]);
bool ysf_unpack(const uint8_t *p, char voice[5][49]);
