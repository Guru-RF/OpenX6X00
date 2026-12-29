/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - the encrypted UDP of the SvxReflector's protocol 3: AES-128-GCM with an 8-byte tag. A datagram is
 *  what is authenticated only (the packet counter, in our first one our client id too), the tag, the encrypted
 *  message. The nonce, 12 bytes, is never sent whole:
 *
 *    ours           our 6 random bytes, our client id, the counter
 *    the server's   our 6 random bytes, 0 for the client id, the counter, with our key; or, when it named a key of its
 *                   own in StartUDPEncryption, its 4 random bytes, 4 bytes 0, the counter, with that key
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include "wire.h"

#define UC_TAG 8
#define UC_IV  12
#define UC_MAX 1500             /* a datagram's longest, both ways */

typedef struct {
    uint8_t  iv_rand[WIRE_IV_RAND];
    uint8_t  key[WIRE_KEY];         /* ours: NodeInfo tells the reflector */
    uint8_t  rx_iv[UC_IV - 4];      /* the server's nonce without the counter */
    uint8_t  rx_key[WIRE_KEY];
    uint16_t client_id;
    uint32_t tx_next;               /* the counter of our next datagram */
    uint32_t rx_next;               /* the lowest counter still taken: what comes twice or late is dropped */
    bool     tx_over;               /* the counter is used up: a new session needs a new key */
} udpcrypt_t;

/* A new key and nonce for a session. False: no randomness to be had */
bool uc_init(udpcrypt_t *u);
/* The server may send: with our key (body empty) or its own, StartUDPEncryption's body. False: a body that does not
 * read, or a client id of 0, with which both ways would use one nonce */
bool uc_start(udpcrypt_t *u, uint16_t client_id, const uint8_t *body, size_t n);
/* The message sealed into out (UC_MAX); its length, 0 it cannot be */
size_t uc_seal(udpcrypt_t *u, const uint8_t *msg, size_t n, uint8_t *out);
/* A datagram opened into out (UC_MAX): the message's length, 0 forged, damaged, late or seen before. *lost: how many
 * datagrams are missing before it */
size_t uc_open(udpcrypt_t *u, const uint8_t *p, size_t n, uint8_t *out, uint32_t *lost);
