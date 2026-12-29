/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - the SvxReflector protocol's messages as bytes, apart from the network so a PC can test them against
 *  recorded ones (tools/svxnode). A reflector listens on one port (5300), TCP for the control messages and UDP for the
 *  audio. Numbers are big endian; a string is its length (16 bits) and its bytes.
 *
 *  TCP: a frame is its length (32 bits, itself not counted), then the message: its type (16 bits) and its body.
 *  UDP, protocol 2: type, client id, sequence number (16 bits each), then the body, in the clear.
 *  UDP, protocol 3: type and body, encrypted (udpcrypt.h).
 *
 *  Written for this repository from what real SvxLink 24.02 and 26.05.2 nodes and reflectors send each other, and from
 *  SVXConnect-CLI (MIT). TailChaser, the program whose node this is modelled on, is GPL-3: its documentation was read,
 *  none of its source.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WIRE_PORT       5300
#define WIRE_FRAME_MAX  (128 * 1024)    /* a frame over this is not a reflector's: a CA bundle is 64 KiB at most */
#define WIRE_DIGEST     20              /* HMAC-SHA1 of the challenge with the password */
#define WIRE_IV_RAND    6               /* the random part of our UDP nonces, and the key: NodeInfo carries both */
#define WIRE_KEY        16

/* TCP message types */
enum {
    MSG_HEARTBEAT       = 1,
    MSG_PROTO_VER       = 5,            /* the first one from us: the protocol we speak */
    MSG_PROTO_DOWNGRADE = 6,            /* the reflector speaks only an older one */
    MSG_AUTH_CHALLENGE  = 10,
    MSG_AUTH_RESPONSE   = 11,
    MSG_AUTH_OK         = 12,
    MSG_ERROR           = 13,           /* why the reflector refuses us; it hangs up */
    MSG_START_ENC_REQ   = 14,           /* TLS, please */
    MSG_START_ENC       = 15,           /* the TLS handshake comes next, on the same connection */
    MSG_CSR_REQ         = 16,           /* no (good) certificate shown: a signing request, please */
    MSG_CSR             = 17,
    MSG_CERT            = 18,           /* our certificate as the sysop signed it; empty: not yet */
    MSG_CA_INFO         = 19,           /* the size and the SHA-256 of the reflector's CA bundle */
    MSG_CA_REQ          = 20,
    MSG_CA_BUNDLE       = 21,
    MSG_SERVER_INFO     = 100,          /* our client id, who is on, the codecs */
    MSG_NODE_JOINED     = 102,
    MSG_NODE_LEFT       = 103,
    MSG_TALKER_START    = 104,
    MSG_TALKER_STOP     = 105,
    MSG_SELECT_TG       = 106,
    MSG_NODE_INFO       = 111,
    MSG_START_UDP_ENC   = 114,          /* the encrypted UDP may start */
};

/* UDP message types */
enum {
    UDP_HEARTBEAT = 1,
    UDP_AUDIO     = 101,                /* one Opus packet */
    UDP_FLUSH     = 102,                /* the over's audio is all sent */
    UDP_FLUSHED   = 103,                /* ... and played, the answer to it */
};

/* Writing: into p, up to cap; bad once something did not fit */
typedef struct {
    uint8_t *p;
    size_t   cap, n;
    bool     bad;
} wbuf_t;

void w_init(wbuf_t *w, uint8_t *p, size_t cap);
void w_u16(wbuf_t *w, uint16_t v);
void w_u32(wbuf_t *w, uint32_t v);
void w_raw(wbuf_t *w, const void *p, size_t n);
void w_blob(wbuf_t *w, const void *p, size_t n);        /* length (16 bits) and bytes */
void w_str(wbuf_t *w, const char *s);

/* Reading: bad once something was not there; what is read then is 0 */
typedef struct {
    const uint8_t *p;
    size_t         n;
    bool           bad;
} rbuf_t;

void           r_init(rbuf_t *r, const uint8_t *p, size_t n);
uint16_t       r_u16(rbuf_t *r);
uint32_t       r_u32(rbuf_t *r);
const uint8_t *r_blob(rbuf_t *r, size_t *n);            /* NULL and bad when it is cut short */
/* A string into out (cap with its 0), control characters as '?', cut to fit */
void           r_str(rbuf_t *r, char *out, size_t cap);

/* The messages we send: the frame's body (type and all) into p; its length, 0 it does not fit */
size_t wire_proto_ver(uint8_t *p, size_t cap, uint16_t major, uint16_t minor);
size_t wire_simple(uint8_t *p, size_t cap, uint16_t type);
size_t wire_auth_response(uint8_t *p, size_t cap, const char *call, const uint8_t digest[WIRE_DIGEST]);
size_t wire_csr(uint8_t *p, size_t cap, const char *pem);
size_t wire_select_tg(uint8_t *p, size_t cap, uint32_t tg);
/* key NULL: protocol 2, the text alone */
size_t wire_node_info(uint8_t *p, size_t cap, const uint8_t *iv_rand, const uint8_t *key, const char *json);

/* ServerInfo's body (after its type) */
typedef struct {
    uint16_t client_id;
    int      nodes;
    bool     opus;              /* the reflector takes Opus */
} wire_server_info_t;

bool wire_read_server_info(rbuf_t *r, wire_server_info_t *out);
/* TalkerStart's and TalkerStop's body */
bool wire_read_talker(rbuf_t *r, uint32_t *tg, char *call, size_t cap);
