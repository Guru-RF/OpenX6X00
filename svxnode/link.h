/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - the connection to the SvxLink reflector: found, logged in to, kept up, tried again when it is lost.
 *  No thread: main.c polls what link_poll() asks for and hands it to link_run().
 *
 *  Protocol 3 (SvxLink 25.05), with or without a password: TLS held against the reflector's CA, and the audio under a
 *  key that goes through it. So what comes in, and can key the transmitter, is that reflector's and nobody else's. An
 *  older reflector has neither and is refused, never logged in to in the clear.
 *
 *  - The CA is the operator's to confirm. The first connection hears its SHA-256, says it ("ca ...") and ends there: a
 *    reflector gets no request, no answer to its password question and no callsign of ours before it is confirmed
 *    (node_conf_confirm_ca). One that later shows another CA, and cannot prove the confirmed one, is refused as well.
 *  - The login, in TLS: with the certificate the reflector's sysop signed for our key. Without one yet our request goes
 *    first; then the password answers the reflector's challenge, or, with none set, the reflector is asked again once a
 *    minute until the request is signed.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include "../src/node_conf.h"
#include "pki.h"
#include "udpcrypt.h"
#include "wire.h"

#include <openssl/ssl.h>
#include <poll.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/socket.h>

typedef struct {
    const char *dir;            /* the settings' folder, pki/ in it (node_conf.h) */
    const char *host;           /* as typed, without the port */
    uint16_t    port;           /* 0 none typed: the host's SRV record says, else 5300 */
    const char *call;
    uint32_t    tg;
    const char *password;       /* "" none: a certificate alone */
} link_conf_t;

typedef struct {
    void (*say)(const char *fmt, ...) __attribute__((format(printf, 1, 2)));    /* a line about the connection */
    void (*audio)(const uint8_t *opus, size_t n, uint32_t lost);    /* a packet, lost ones missing before it */
    void (*flush)(void);                                            /* the over's audio is all there */
    void (*talker)(const char *call, bool on);                      /* another station on our talkgroup */
    void (*down)(void);                                             /* a session that was on has ended */
} link_cb_t;

typedef enum {
    LINK_WAIT,                  /* nothing, until the next try */
    LINK_FOUND,                 /* its address looked up, not dialled yet */
    LINK_CONNECT,               /* the TCP connection under way */
    LINK_PLAIN,                 /* in the clear: the protocol and the CA, nothing else */
    LINK_TLS,                   /* the TLS handshake */
    LINK_LOGIN,                 /* the login, in TLS from here on */
    LINK_ON,
} link_phase_t;

#define LINK_ADDRS 8

typedef struct {
    char                    host[256];      /* the name its certificate is to be made out to */
    uint16_t                port;
    struct sockaddr_storage sa;
    socklen_t               len;
} link_addr_t;

typedef struct {
    const link_conf_t *conf;
    const link_cb_t   *cb;
    link_phase_t       phase;
    uint64_t           until;           /* WAIT: the next try. Else, before ON: given up then */
    uint64_t           on_ms;           /* ON since */
    int                tries;           /* in a row without a session that held */
    bool               asked_csr;       /* our request went: what comes next says whether it is signed */
    bool               no_cert;         /* ours was not taken: once without it, to be sent the one in force */

    link_addr_t addr[LINK_ADDRS];
    int         addrs, at;              /* found, the one tried */
    int         tcp, udp;

    pki_t       pki;
    char        ca[NODE_SHA_LEN + 1];   /* the CA the operator confirmed, its SHA-256; "" none */
    char        shown[NODE_SHA_LEN + 1];    /* the one the reflector says it has */
    EVP_PKEY   *key;
    SSL_CTX    *ctx;
    SSL        *ssl;
    bool        ssl_write;              /* TLS waits to write */
    bool        cert_shown;

    uint8_t    *in;                     /* what came and is not a whole message yet */
    size_t      in_n, in_cap;
    uint8_t     out[8192];              /* what is to go */
    size_t      out_n;
    uint64_t    tcp_rx_ms, tcp_tx_ms, udp_rx_ms, udp_tx_ms;

    uint16_t    client_id;
    udpcrypt_t  uc;
} link_t;

void link_init(link_t *l, const link_conf_t *conf, const link_cb_t *cb, uint64_t now);
/* What to wait for: the descriptors into p (2 at most), how long at most into *wait_ms; how many */
int  link_poll(link_t *l, struct pollfd *p, uint64_t now, int *wait_ms);
void link_run(link_t *l, const struct pollfd *p, int n, uint64_t now);
bool link_is_on(const link_t *l);
/* A packet of our over, and its end */
void link_audio(link_t *l, const uint8_t *opus, size_t n, uint64_t now);
void link_flush(link_t *l, uint64_t now);
void link_flushed(link_t *l, uint64_t now);     /* the other station's over is played: the answer to its end */
void link_close(link_t *l);
