/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *
 *  OpenX6X00 - the wfview server's packets (wf_proto.h)
 *
 *  The layouts and the login's coding table are from wfview (GPL-3.0), Copyright (c) Elliott H. Liggett W6EL,
 *  Phil E. Taylor M0VSE and the wfview authors: https://github.com/wf-group/wfview
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "wf_proto.h"

#include <string.h>

/* wfview's table (its passcode()): the character's code plus its place is the index */
static const uint8_t sequence[160] = {
    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,
    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0x47, 0x5d, 0x4c, 0x42, 0x66, 0x20,
    0x23, 0x46, 0x4e, 0x57, 0x45, 0x3d, 0x67, 0x76, 0x60, 0x41, 0x62, 0x39, 0x59, 0x2d, 0x68, 0x7e, 0x7c, 0x65, 0x7d,
    0x49, 0x29, 0x72, 0x73, 0x78, 0x21, 0x6e, 0x5a, 0x5e, 0x4a, 0x3e, 0x71, 0x2c, 0x2a, 0x54, 0x3c, 0x3a, 0x63, 0x4f,
    0x43, 0x75, 0x27, 0x79, 0x5b, 0x35, 0x70, 0x48, 0x6b, 0x56, 0x6f, 0x34, 0x32, 0x6c, 0x30, 0x61, 0x6d, 0x7b, 0x2f,
    0x4b, 0x64, 0x38, 0x2b, 0x2e, 0x50, 0x40, 0x3f, 0x55, 0x33, 0x37, 0x25, 0x77, 0x24, 0x26, 0x74, 0x6a, 0x28, 0x53,
    0x4d, 0x69, 0x22, 0x5c, 0x44, 0x31, 0x36, 0x58, 0x3b, 0x7a, 0x51, 0x5f, 0x52,
};

void wf_passcode(const char *in, uint8_t out[WF_NAME_MAX + 1]) {
    size_t i;

    for (i = 0; i < WF_NAME_MAX && in[i]; i++) {
        int p = (uint8_t)in[i] + (int)i;
        if (p > 126)
            p = 32 + p % 127;
        out[i] = sequence[p];
    }
    out[i] = 0;
}

bool wf_codec_ok(uint8_t codec) {
    return codec == 0x01 || codec == 0x02 || codec == 0x04 || codec == 0x08 || codec == 0x10 || codec == 0x20;
}

bool wf_rate_ok(uint32_t rate) {
    return rate == 8000 || rate == 12000 || rate == 16000 || rate == 24000 || rate == 48000;
}

size_t wf_build_control(uint8_t *p, uint16_t type, uint16_t seq, uint32_t my_id, uint32_t remote_id) {
    wf_put_le32(p, WF_CONTROL_SIZE);
    wf_put_le16(p + 4, type);
    wf_put_le16(p + 6, seq);
    wf_put_le32(p + 8, my_id);
    wf_put_le32(p + 12, remote_id);
    return WF_CONTROL_SIZE;
}

size_t wf_build_ping(uint8_t *p, bool reply, uint16_t seq, uint32_t time, uint32_t my_id, uint32_t remote_id) {
    wf_build_control(p, WF_T_PING, seq, my_id, remote_id);
    wf_put_le32(p, WF_PING_SIZE);
    p[0x10] = reply;
    wf_put_le32(p + 0x11, time);
    return WF_PING_SIZE;
}

/* The start of every packet of the control stream's login and radio exchange */
static void auth_head(uint8_t *p, size_t size, uint8_t reqreply, uint8_t reqtype) {
    memset(p, 0, size);
    wf_put_le32(p, (uint32_t)size);
    wf_put_be32(p + 0x10, (uint32_t)size - 0x10);
    p[0x14] = reqreply;
    p[0x15] = reqtype;
}

void wf_auth_fields(uint8_t *p, uint16_t innerseq_raw, uint16_t tokrequest, uint32_t token) {
    wf_put_le16(p + 0x16, innerseq_raw);
    wf_put_le16(p + 0x1A, tokrequest);
    wf_put_le32(p + 0x1C, token);
}

size_t wf_build_login_response(uint8_t *p, bool ok, uint32_t token) {
    auth_head(p, WF_LOGIN_RESP_SIZE, 0x01, 0x00);
    if (ok) {
        wf_put_le32(p + 0x1C, token);
        /* The connection's kind. Not "WFVIEW": to its own server wfview offers Opus, which this one does not take;
         * told anything else it keeps to 16-bit audio */
        memcpy(p + 0x40, "OPENX6X00", 9);
    } else {
        wf_put_le32(p + 0x30, WF_ERR_LOGIN);
    }
    return WF_LOGIN_RESP_SIZE;
}

/* The radio as the client knows it: by a MAC address, which the 0x8010 says it is */
static void cap_guid(uint8_t *g, const wf_cap_t *cap) {
    memset(g, 0, 16);
    wf_put_le16(g + 7, 0x8010);
    memcpy(g + 10, cap->mac, 6);
}

size_t wf_build_capabilities(uint8_t *p, const wf_cap_t *cap) {
    uint8_t *r = p + WF_CAPS_SIZE;

    auth_head(p, WF_CAPS_SIZE + WF_RADIO_CAP_SIZE, 0x02, 0x02);
    wf_put_be16(p + 0x40, 1);
    cap_guid(r, cap);
    memcpy(r + 0x10, cap->name, strnlen(cap->name, 31));
    memcpy(r + 0x30, "X6X00_AUDIO", 11); /* the audio's name: wfview keeps it and does nothing with it */
    wf_put_le16(r + 0x50, 0x0707);       /* a radio on WiFi */
    r[0x52] = cap->civ;
    wf_put_le16(r + 0x53, 0x8b01); /* RX audio at every rate */
    wf_put_le16(r + 0x55, 0x8b01); /* and TX audio: below 2 here wfview shows "(no tx)" and sends none */
    r[0x57] = r[0x58] = r[0x59] = 0x01;
    wf_put_be32(r + 0x5A, 115200);
    wf_put_le16(r + 0x5E, 0x5001);
    wf_put_le16(r + 0x61, 0x0190);
    return WF_CAPS_SIZE + WF_RADIO_CAP_SIZE;
}

size_t wf_build_conninfo(uint8_t *p, const wf_cap_t *cap, bool busy, const char *computer, uint32_t ip) {
    auth_head(p, WF_CONNINFO_SIZE, 0x03, 0x00);
    cap_guid(p + 0x20, cap);
    memcpy(p + 0x40, cap->name, strnlen(cap->name, 31));
    if (busy) {
        wf_put_le32(p + 0x60, 1);
        if (computer)
            memcpy(p + 0x64, computer, strnlen(computer, 15));
        wf_put_be32(p + 0x84, ip);
    }
    return WF_CONNINFO_SIZE;
}

size_t wf_build_status(uint8_t *p, uint16_t civ_port, uint16_t audio_port, bool refused) {
    auth_head(p, WF_STATUS_SIZE, 0x02, 0x03);
    if (refused)
        wf_put_le32(p + 0x30, WF_ERR_STREAM);
    wf_put_be16(p + 0x42, civ_port);
    wf_put_be16(p + 0x46, audio_port);
    return WF_STATUS_SIZE;
}

size_t wf_build_token(uint8_t *p, uint8_t reqtype, const wf_cap_t *cap) {
    auth_head(p, WF_TOKEN_SIZE, 0x02, reqtype);
    cap_guid(p + 0x20, cap);
    return WF_TOKEN_SIZE;
}

size_t wf_build_civ(uint8_t *p, const uint8_t *frame, size_t len, uint16_t sendseq) {
    memset(p, 0, WF_CIV_HEAD);
    wf_put_le32(p, (uint32_t)(WF_CIV_HEAD + len));
    p[0x10] = 0xC1;
    wf_put_le16(p + 0x11, (uint16_t)len);
    wf_put_be16(p + 0x13, sendseq);
    memcpy(p + WF_CIV_HEAD, frame, len);
    return WF_CIV_HEAD + len;
}

size_t wf_build_audio(uint8_t *p, const uint8_t *data, size_t len, uint16_t sendseq) {
    memset(p, 0, WF_AUDIO_HEAD);
    wf_put_le32(p, (uint32_t)(WF_AUDIO_HEAD + len));
    wf_put_le16(p + 0x10, len == 160 ? 0x9781 : 0x0080);
    wf_put_be16(p + 0x12, sendseq);
    wf_put_be16(p + 0x16, (uint16_t)len);
    memcpy(p + WF_AUDIO_HEAD, data, len);
    return WF_AUDIO_HEAD + len;
}

/* G.711 u-law */
static uint8_t wf_ulaw_encode(int16_t v) {
    int sign = v < 0 ? 0x80 : 0, x = v < 0 ? -(int)v : v, seg = 0;

    if (x > 32635)
        x = 32635;
    x += 132;
    for (int m = 0x4000; seg < 8 && !(x & m); m >>= 1)
        seg++;
    seg = 7 - seg;
    return (uint8_t)~(sign | seg << 4 | ((x >> (seg + 3)) & 0x0F));
}

static int16_t wf_ulaw_decode(uint8_t u) {
    int x = ~u, seg = (x >> 4) & 7, v = (((x & 0x0F) << 3) + 132) << seg;

    return (int16_t)(x & 0x80 ? 132 - v : v - 132);
}

/* The codec's shape: its channels, 0 for a codec that is none; ulaw, bits: its sample */
static int shape(uint8_t codec, int *bits, int *ulaw) {
    *ulaw = codec == 0x01 || codec == 0x20;
    *bits = codec == 0x04 || codec == 0x10 ? 16 : 8;
    switch (codec) {
        case 0x01:
        case 0x02:
        case 0x04:
            return 1;
        case 0x20:
        case 0x08:
        case 0x10:
            return 2;
    }
    return 0;
}

size_t wf_encode(uint8_t codec, const int16_t *in, size_t n, uint8_t *out) {
    int      bits, ulaw, ch = shape(codec, &bits, &ulaw);
    uint8_t *o = out;

    if (!ch)
        return 0;
    for (size_t i = 0; i < n; i++) {
        for (int c = 0; c < ch; c++) {
            if (bits == 16) {
                *o++ = (uint8_t)in[i];
                *o++ = (uint8_t)((uint16_t)in[i] >> 8);
            } else {
                *o++ = ulaw ? wf_ulaw_encode(in[i]) : (uint8_t)((in[i] >> 8) + 128);
            }
        }
    }
    return (size_t)(o - out);
}

size_t wf_decode(uint8_t codec, const uint8_t *in, size_t len, int16_t *out) {
    int    bits, ulaw, ch = shape(codec, &bits, &ulaw);
    size_t step, n;

    if (!ch)
        return 0;
    step = (size_t)ch * (bits / 8);
    n    = len / step;
    if (len % step)
        return 0;
    for (size_t i = 0; i < n; i++) {
        const uint8_t *p = in + i * step;
        out[i] = bits == 16 ? (int16_t)(p[0] | p[1] << 8) : ulaw ? wf_ulaw_decode(p[0]) : (int16_t)((p[0] - 128) * 256);
    }
    return n;
}
