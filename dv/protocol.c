// SPDX-License-Identifier: LGPL-2.1-or-later
// One connected UDP peer. Packet construction and classification use no I/O.
#include "protocol.h"
#include <string.h>

static void field(uint8_t *p, const char *s, size_t width) {
    memset(p, ' ', width);
    memcpy(p, s, strlen(s));
}

static dv_packet_t reflector(const dv_peer_t *c, bool unlink) {
    dv_packet_t b = {0};
    if (c->mode == DV_FUSION) {
        b.n = 14;
        memcpy(b.data, unlink ? "YSFU" : "YSFP", 4);
        field(b.data + 4, c->call, 10);
    } else {
        b.n = unlink ? 19 : 519;
        field(b.data, c->call, 8);
        b.data[8] = c->local[0];
        b.data[9] = unlink ? ' ' : c->module;
        field(b.data + 11, c->remote, 8);
    }
    return b;
}

static dv_packet_t dcs_voice(dv_link_t *l, const uint8_t *data, bool end) {
    const dv_peer_t *c = &l->peer;
    dv_packet_t b = {.n = 100};
    uint8_t *p = b.data;
    memcpy(p, "0001", 4);
    field(p + 7, c->remote, 8);
    p[14] = c->module;
    field(p + 15, c->call, 8);
    p[22] = c->local[0];
    field(p + 23, "CQCQCQ", 8);
    field(p + 31, c->call, 12);
    p[43] = l->id;
    p[44] = l->id >> 8;
    p[45] = l->frame % 21;
    if (end) p[45] |= 0x40;
    memcpy(p + 46, data, 9);
    memcpy(p + 55, end ? "\x55\x55\x55" : p[45] ? "\x16\x29\xf5" : "\x55\x2d\x16", 3);
    for (int i = 0; i < 3; i++) p[58 + i] = l->frame >> (8 * i);
    p[61] = 1;
    p[63] = 0x21;
    l->frame++;
    return b;
}

static dv_packet_t fusion(dv_link_t *l, int kind) {
    dv_packet_t b = {.n = 155};
    memcpy(b.data, "YSFD", 4);
    field(b.data + 4, l->peer.call, 10);
    field(b.data + 14, l->peer.call, 10);
    field(b.data + 24, "ALL", 10);
    b.data[34] = (l->frame << 1) | (kind == YSF_END);
    ysf_pack(b.data + 35, kind, l->frame ? (l->frame - 1) % 7 : 0, b.data + 14, l->voice);
    l->frame++;
    return b;
}

// IAX2 direct node-to-node calls (RFC 5456). Only offer G.711 mu-law.
enum { IAX = 6, NEW = 1, PING, PONG, ACK, HANGUP, REJECT, ACCEPT, AUTHREQ, INVAL = 10,
       LAGRQ, LAGRP, VNAK = 18, POKE = 30, CALLTOKEN = 40, TOKEN_IE = 54 };

static unsigned be16(const uint8_t *p) {
    return p[0] * 256u + p[1];
}

static dv_packet_t full(dv_link_t *l, unsigned type, unsigned sub, uint32_t ms) {
    dv_packet_t b = {.n = 12, .data = {
        0x80 | (l->id >> 8), l->id, l->other >> 8, l->other,
        ms >> 24, ms >> 16, ms >> 8, ms, l->out_seq, l->in_seq, type, sub
    }};
    if (type != IAX || sub != ACK) l->out_seq++;
    return b;
}

// NEW has at most three 10-character identities and one 255-byte token.
static void ie(dv_packet_t *b, int type, const void *value, size_t n) {
    b->data[b->n++] = type;
    b->data[b->n++] = n;
    if (n) memcpy(b->data + b->n, value, n);
    b->n += n;
}

static dv_packet_t dial(dv_link_t *l, const uint8_t *token, size_t len) {
    const dv_peer_t *c = &l->peer;
    l->other = l->in_seq = l->out_seq = 0;
    dv_packet_t b = full(l, IAX, NEW, 0);
    ie(&b, 11, "\0\2", 2);
    ie(&b, 1, c->remote, strlen(c->remote));
    ie(&b, 2, c->local, strlen(c->local));
    ie(&b, 4, c->call, strlen(c->call));
    ie(&b, 6, "radio", 5);
    ie(&b, 8, "\0\0\0\4", 4);
    ie(&b, 9, "\0\0\0\4", 4);
    ie(&b, TOKEN_IE, token, len);
    return b;
}

static int iax_receive(dv_link_t *l, const uint8_t *p, size_t n, dv_packet_t *reply, dv_audio_t *a) {
    if (n < 4) return DV_IGNORE;
    unsigned src = be16(p) & 0x7fff;
    if (p[0] & 0x80) {
        if (n < 12 || (be16(p + 2) & 0x7fff) != l->id) return DV_IGNORE;
        int type = p[10], sub = p[11];
        if (type == IAX && sub == CALLTOKEN && !l->other && !l->ready) {
            for (size_t i = 12; i + 2 <= n; i += 2 + p[i + 1]) {
                if (i + 2 + p[i + 1] > n) return DV_IGNORE;
                if (p[i] == TOKEN_IE && p[i + 1]) {
                    *reply = dial(l, p + i + 2, p[i + 1]);
                    return DV_CONTROL;
                }
            }
            return DV_IGNORE;
        }
        if (!src || (l->other && src != l->other)) return DV_IGNORE;
        l->other = src;
        uint32_t ts = (be16(p + 4) << 16) | be16(p + 6);
        if (type == IAX && (sub == ACK || sub == VNAK)) return DV_CONTROL;
        if (type == IAX && sub == INVAL) return DV_END;
        bool duplicate = (p[2] & 0x80) && l->in_seq == (uint8_t)(p[8] + 1);
        l->in_seq = p[8] + 1;
        *reply = full(l, IAX, ACK, ts);
        reply->data[8] = p[9];
        if (duplicate) return DV_CONTROL;
        if (type == IAX) {
            if (sub == HANGUP || sub == REJECT || sub == AUTHREQ) return DV_END;
            if (sub == ACCEPT) {
                for (size_t i = 12; i < n; i += 2 + p[i + 1]) {
                    if (i + 2 > n || i + 2 + p[i + 1] > n) return DV_END;
                    if (p[i] == 9 && (p[i + 1] != 4 || memcmp(p + i + 2, "\0\0\0\4", 4))) return DV_END;
                }
                l->ready = true;
            }
            if (sub == PING || sub == POKE || sub == LAGRQ)
                *reply = full(l, IAX, sub == LAGRQ ? LAGRP : PONG, ts);
            return DV_CONTROL;
        }
        if (type == 4 && (sub == 1 || sub == 5 || sub == 8)) return DV_END;
        if (type != 2) return DV_CONTROL;
        if (sub != 4) return DV_END;
        p += 12;
        n -= 12;
    } else {
        if (!src || src != l->other) return DV_IGNORE;
        p += 4;
        n -= 4;
    }
    if (!l->ready || n != 160) return DV_IGNORE;
    memcpy(a->ulaw, p, n);
    return DV_AUDIO;
}

// EchoLink uses RTP version 3 and a compound receiver report plus SDES or BYE.
// The name item begins with the station callsign in a 15-character field.
static dv_packet_t echo_report(const dv_peer_t *peer, bool bye) {
    dv_packet_t b = {.n = 16, .data = {0xc0, 201, 0, 1, 0, 0, 0, 0, 0xc1, bye ? 203 : 202}};
    if (!bye) {
        uint8_t name[15 + 9];
        field(name, peer->call, 15);
        memcpy(name + 15, "OpenX6X00", 9);
        ie(&b, 1, "CALLSIGN", 8);
        ie(&b, 2, name, sizeof(name));
        ie(&b, 3, "CALLSIGN", 8);
        ie(&b, 4, "08:30", 5);
        b.n = (b.n + 4) & ~(size_t)3; // zero end marker and word alignment
    }
    b.data[11] = (b.n - 8) / 4 - 1;
    return b;
}

static bool echo_name(const uint8_t *p, size_t n, const char *call) {
    size_t len = strlen(call);
    while (n >= 2 && p[0]) {
        size_t size = p[1];
        if (size + 2 > n) return false;
        if (p[0] == 2 && len && size >= len && !memcmp(p + 2, call, len) &&
            (size == len || p[2 + len] == ' ')) return true;
        p += size + 2;
        n -= size + 2;
    }
    return false;
}

int echo_control(dv_link_t *l, const uint8_t *p, size_t n) {
    if (n < 8 || (p[1] != 200 && p[1] != 201)) return DV_IGNORE;
    bool matched = false;
    while (n) {
        if (n < 4 || (p[0] >> 6 != 3 && p[0] >> 6 != 1)) return DV_IGNORE;
        size_t size = 4 * (be16(p + 2) + 1);
        if (size < 8 || size > n) return DV_IGNORE;
        if (p[1] == 203) return DV_END;
        if (p[1] == 202 && (p[0] & 31) && echo_name(p + 8, size - 8, l->peer.echo_call))
            matched = true;
        n -= size;
        p += size;
    }
    if (!matched) return DV_IGNORE;
    l->ready = true;
    return DV_CONTROL;
}

dv_packet_t dv_connect(dv_link_t *l) {
    if (l->peer.mode == DV_ECHOLINK) return echo_report(&l->peer, false);
    return l->peer.mode == DV_ALLSTAR ? dial(l, NULL, 0) : reflector(&l->peer, false);
}

dv_packet_t dv_keepalive(dv_link_t *l, uint32_t ms) {
    if (l->peer.mode == DV_ALLSTAR) return full(l, IAX, PING, ms);
    if (l->peer.mode == DV_ECHOLINK) return echo_report(&l->peer, false);
    if (l->peer.mode == DV_FUSION) return reflector(&l->peer, false);
    dv_packet_t b = {.n = 17};
    field(b.data, l->peer.call, 7);
    b.data[7] = l->peer.local[0];
    field(b.data + 9, l->peer.remote, 7);
    b.data[16] = l->peer.module;
    return b;
}

dv_packet_t dv_disconnect(dv_link_t *l, uint32_t ms) {
    l->ready = l->keyed = false;
    if (l->peer.mode == DV_ECHOLINK) return echo_report(&l->peer, true);
    return l->peer.mode == DV_ALLSTAR ? full(l, IAX, HANGUP, ms) : reflector(&l->peer, true);
}

int dv_receive(dv_link_t *l, const uint8_t *p, size_t n, dv_packet_t *reply, dv_audio_t *a) {
    reply->n = 0;
    if (l->peer.mode == DV_ECHOLINK) {
        if (!l->ready || n != 12 + sizeof(a->gsm) || p[0] != 0xc0 || p[1] != 3) return DV_IGNORE;
        memcpy(a->gsm, p + 12, sizeof(a->gsm));
        return DV_AUDIO;
    }
    if (l->peer.mode == DV_ALLSTAR) return iax_receive(l, p, n, reply, a);
    if (l->peer.mode == DV_FUSION) {
        if (n == 14 && !memcmp(p, "YSFP", 4)) {
            l->ready = true;
            return DV_CONTROL;
        }
        if (l->ready && n == 155 && !memcmp(p, "YSFD", 4) && ysf_unpack(p + 35, a->fusion))
            return DV_AUDIO;
    } else {
        if (n == 14 && !memcmp(p + 10, "NAK", 3)) return DV_END;
        if (n == 14 && !memcmp(p + 10, "ACK", 3)) {
            l->ready = true;
            return DV_CONTROL;
        }
        if (n == 22 || n == 17 || n == 15) return DV_CONTROL;
        if (l->ready && n == 100 && !memcmp(p, "0001", 4) && p[45] < 21) {
            memcpy(a->dstar, p + 46, 9);
            return DV_AUDIO;
        }
    }
    return DV_IGNORE;
}

dv_packet_t dv_press(dv_link_t *l, uint32_t ms) {
    if (l->ready && !l->keyed) {
        l->keyed = true;
        l->timestamp = ms;
        l->frame = l->pending = 0;
        if (l->peer.mode == DV_DSTAR) l->id = l->id == UINT16_MAX ? 1 : l->id + 1;
        if (l->peer.mode == DV_FUSION) return fusion(l, YSF_HEADER);
    }
    return (dv_packet_t){0};
}

dv_packet_t dv_voice(dv_link_t *l, const dv_audio_t *a) {
    if (!l->ready || !l->keyed) return (dv_packet_t){0};
    if (l->peer.mode == DV_DSTAR) return dcs_voice(l, a->dstar, false);
    if (l->peer.mode == DV_FUSION) {
        memcpy(l->voice[l->pending++], a->fusion[0], 49);
        if (l->pending < 5) return (dv_packet_t){0};
        l->pending = 0;
        return fusion(l, YSF_VOICE);
    }
    if (l->peer.mode == DV_ECHOLINK) {
        memcpy(l->gsm[l->pending++], a->gsm[0], sizeof(l->gsm[0]));
        if (l->pending < 4) return (dv_packet_t){0};
        l->pending = 0;
        uint16_t seq = l->echo_seq++;
        dv_packet_t b = {.n = 12 + sizeof(l->gsm), .data = {0xc0, 3, seq >> 8, seq}};
        memcpy(b.data + 12, l->gsm, sizeof(l->gsm));
        return b;
    }
    uint32_t ts = l->timestamp;
    l->timestamp += 20;
    dv_packet_t b = {.n = 4, .data = {l->id >> 8, l->id, ts >> 8, ts}};
    if (!l->frame++ || (uint16_t)ts < 20) b = full(l, 2, 4, ts);
    memcpy(b.data + b.n, a->ulaw, 160);
    b.n += 160;
    return b;
}

dv_packet_t dv_release(dv_link_t *l) {
    if (!l->keyed) return (dv_packet_t){0};
    l->keyed = false;
    if (l->peer.mode == DV_FUSION) return fusion(l, YSF_END);
    if (l->peer.mode == DV_DSTAR) {
        static const uint8_t silence[] = {0x9e, 0x8d, 0x32, 0x88, 0x26, 0x1a, 0x3f, 0x61, 0xe8};
        return dcs_voice(l, silence, true);
    }
    return (dv_packet_t){0};
}
