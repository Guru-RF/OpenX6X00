/*
 *  SPDX-License-Identifier: GPL-3.0-or-later
 *
 *  OpenX6X00 - the wfview server: the packets of the LAN protocol wfview speaks to a networked radio, as its server
 *  side writes them. Three UDP streams: control (login, the radio asked for), CI-V and audio. Every packet starts with
 *  its length, a type, a sequence number and the two ends' ids, little endian; the words marked BE are big endian.
 *  Nothing in here touches a socket.
 *
 *  The layouts and the login's coding table are from wfview (its packet types, client and server sources, GPL-3.0),
 *  Copyright (c) Elliott H. Liggett W6EL, Phil E. Taylor M0VSE and the wfview authors:
 *  https://github.com/wf-group/wfview
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The fixed sizes: a packet is told by its length */
#define WF_CONTROL_SIZE 0x10
#define WF_PING_SIZE 0x15
#define WF_OPENCLOSE_SIZE 0x16
#define WF_TOKEN_SIZE 0x40
#define WF_STATUS_SIZE 0x50
#define WF_LOGIN_RESP_SIZE 0x60
#define WF_LOGIN_SIZE 0x80
#define WF_CONNINFO_SIZE 0x90
#define WF_CAPS_SIZE 0x42
#define WF_RADIO_CAP_SIZE 0x66
#define WF_CIV_HEAD 0x15    /* then the CI-V bytes */
#define WF_AUDIO_HEAD 0x18  /* then the audio */
#define WF_AUDIO_CHUNK 1364 /* the most audio in one packet, as wfview cuts it */
#define WF_PACKET_MAX 1500
#define WF_NAME_MAX 16 /* a user name or password on the wire */

/* The type word */
enum {
    WF_T_DATA          = 0,
    WF_T_RETRANSMIT    = 1,
    WF_T_ARE_YOU_THERE = 3,
    WF_T_I_AM_HERE     = 4,
    WF_T_DISCONNECT    = 5,
    WF_T_READY         = 6,
    WF_T_PING          = 7
};

/* The login refused, and the radio's streams refused */
#define WF_ERR_LOGIN 0xFEFFFFFFu
#define WF_ERR_STREAM 0xFFFFFFFFu

static inline uint16_t wf_le16(const uint8_t *p) {
    return (uint16_t)(p[0] | p[1] << 8);
}
static inline uint32_t wf_le32(const uint8_t *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline uint16_t wf_be16(const uint8_t *p) {
    return (uint16_t)(p[0] << 8 | p[1]);
}
static inline uint32_t wf_be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}
static inline void wf_put_le16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static inline void wf_put_le32(uint8_t *p, uint32_t v) {
    wf_put_le16(p, (uint16_t)v);
    wf_put_le16(p + 2, (uint16_t)(v >> 16));
}
static inline void wf_put_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}
static inline void wf_put_be32(uint8_t *p, uint32_t v) {
    wf_put_be16(p, (uint16_t)(v >> 16));
    wf_put_be16(p + 2, (uint16_t)v);
}

/* A name or password as wfview's login carries it: each of its first 16 characters replaced through a table by its
 * place. It hides the text from a glance and from nothing else: whoever reads the network reads the password.
 * out: the coded text and its 0 */
void wf_passcode(const char *in, uint8_t out[WF_NAME_MAX + 1]);

/* The audio codecs taken (one or two channels of 16-bit, 8-bit or u-law; not Opus) and the sample rates */
bool wf_codec_ok(uint8_t codec);
bool wf_rate_ok(uint32_t rate);
/* Output capacity: 4 bytes per mono input sample, or one sample per input byte. */
size_t wf_encode(uint8_t codec, const int16_t *in, size_t n, uint8_t *out);
size_t wf_decode(uint8_t codec, const uint8_t *in, size_t len, int16_t *out);

/* What the client is told of the radio */
typedef struct {
    char    name[32]; /* as wfview shows it */
    uint8_t civ;      /* its CI-V address */
    uint8_t mac[6];   /* what the client knows the radio by */
} wf_cap_t;

/* The builders: the packet written to p (WF_PACKET_MAX), its length returned. The sequence number and the two ids
 * are the sender's to fill in (bytes 6 to 15), but for the control packet's and the ping's, given here */
size_t wf_build_control(uint8_t *p, uint16_t type, uint16_t seq, uint32_t my_id, uint32_t remote_id);
/* A ping (reply false: ours, with our clock) or the answer to the client's (its sequence number and clock back) */
size_t wf_build_ping(uint8_t *p, bool reply, uint16_t seq, uint32_t time, uint32_t my_id, uint32_t remote_id);
size_t wf_build_login_response(uint8_t *p, bool ok, uint32_t token);
size_t wf_build_capabilities(uint8_t *p, const wf_cap_t *cap);
/* The radio and who has it: busy with the computer's name and address (host order) when someone does */
size_t wf_build_conninfo(uint8_t *p, const wf_cap_t *cap, bool busy, const char *computer, uint32_t ip);
/* The answer to the radio asked for: the CI-V and audio ports, or refused */
size_t wf_build_status(uint8_t *p, uint16_t civ_port, uint16_t audio_port, bool refused);
size_t wf_build_token(uint8_t *p, uint8_t reqtype, const wf_cap_t *cap);
size_t wf_build_civ(uint8_t *p, const uint8_t *frame, size_t len, uint16_t sendseq);
size_t wf_build_audio(uint8_t *p, const uint8_t *data, size_t len, uint16_t sendseq);
/* The words every answer on the control stream carries back: the client's inner sequence number and token request,
 * and the token it was given */
void wf_auth_fields(uint8_t *p, uint16_t innerseq_raw, uint16_t tokrequest, uint32_t token);

#ifdef __cplusplus
}
#endif
