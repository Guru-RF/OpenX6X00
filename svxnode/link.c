/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - the connection to the SvxLink reflector. See link.h.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "link.h"

#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <openssl/err.h>
#include <openssl/hmac.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include <resolv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CONNECT_MS      8000        /* an address that does not answer: the next one */
#define LOGIN_MS        20000       /* from the connection to the end of the login */
#define TCP_BEAT_MS     10000       /* a heartbeat after this long without a message from us (SvxLink's own) */
#define UDP_BEAT_MS     15000
#define TCP_DEAD_MS     30000       /* nothing from the reflector for this long: the line is dead */
#define UDP_DEAD_MS     60000
#define HELD_MS         60000       /* a session this long held: the next loss is tried again at once */
#define SLOW_MS         60000       /* refused, or not signed yet: asked again this often */
#define SRV_NAME        "_svxreflector._tcp."
#define TOO_OLD         "this reflector has no encryption: it needs SvxLink 25.05 or newer"
#define NOT_CONFIRMED   "the reflector's CA is not confirmed: check it below"      /* below the Status in Settings */
#define OTHER_CA        "the reflector has another CA than you confirmed: ask its sysop why"

/* What the reflector's status page shows of us; no position, no name */
#define NODE_JSON       "{\"sw\":\"OpenX6X00\",\"swVer\":\"1\",\"projVer\":\"1\"}"

static void hang_up(link_t *l) {
    if (l->ssl) SSL_free(l->ssl);
    if (l->ctx) SSL_CTX_free(l->ctx);
    if (l->tcp >= 0) close(l->tcp);
    if (l->udp >= 0) close(l->udp);
    l->ssl       = NULL;
    l->ctx       = NULL;
    l->tcp       = -1;
    l->udp       = -1;
    l->in_n      = 0;
    l->out_n     = 0;
    l->ssl_write = false;
    ERR_clear_error();
}

/* The connection over: said why, tried again after wait_ms, or after a while that grows when 0 */
static void again(link_t *l, uint64_t now, uint32_t wait_ms, const char *why) {
    static const uint8_t back_s[] = {3, 3, 5, 10, 20, 30, 60};
    bool                 was_on   = l->phase == LINK_ON;

    if (was_on && now - l->on_ms >= HELD_MS) l->tries = 0;
    if (!wait_ms) {
        int last = (int)sizeof(back_s) - 1;

        wait_ms = 1000u * back_s[l->tries < last ? l->tries : last];
    }
    l->tries++;
    hang_up(l);
    l->phase = LINK_WAIT;
    l->until = now + wait_ms;
    if (was_on) l->cb->down();
    l->cb->say("conn reconnecting %s", why);
}

/* ---------- where it is ---------- */

static bool is_literal(const char *host) {
    uint8_t a[16];

    return inet_pton(AF_INET, host, a) == 1 || inet_pton(AF_INET6, host, a) == 1;
}

/* host's addresses added to the list */
static void add_host(link_t *l, const char *host, uint16_t port) {
    struct addrinfo  want = {.ai_socktype = SOCK_STREAM, .ai_flags = AI_ADDRCONFIG}, *found = NULL;
    char             service[8];

    if (is_literal(host)) want.ai_flags = AI_NUMERICHOST;
    snprintf(service, sizeof(service), "%u", (unsigned)port);
    if (getaddrinfo(host, service, &want, &found) != 0) return;
    for (struct addrinfo *a = found; a && l->addrs < LINK_ADDRS; a = a->ai_next) {
        link_addr_t *to = &l->addr[l->addrs];

        if (a->ai_addrlen > sizeof(to->sa)) continue;
        snprintf(to->host, sizeof(to->host), "%s", host);
        to->port = port;
        to->len  = a->ai_addrlen;
        memcpy(&to->sa, a->ai_addr, a->ai_addrlen);
        l->addrs++;
    }
    freeaddrinfo(found);
}

typedef struct {
    uint16_t prio, weight, port;
    char     target[256];
} srv_t;

static int srv_order(const void *a, const void *b) {
    const srv_t *x = a, *y = b;

    return x->prio != y->prio ? x->prio - y->prio : y->weight - x->weight;
}

/* A network's domain names its reflectors in an SRV record (be.svx.link), as SvxLink's nodes look them up */
static void add_srv(link_t *l, const char *domain) {
    unsigned char ans[4096];
    char          name[300];
    srv_t         srv[LINK_ADDRS];
    ns_msg        msg;
    int           got = 0, n;

    snprintf(name, sizeof(name), SRV_NAME "%s", domain);
    n = res_query(name, ns_c_in, ns_t_srv, ans, sizeof(ans));
    if (n <= 0 || ns_initparse(ans, n < (int)sizeof(ans) ? n : (int)sizeof(ans), &msg) != 0) return;
    for (int i = 0; i < ns_msg_count(msg, ns_s_an) && got < LINK_ADDRS; i++) {
        ns_rr                rr;
        const unsigned char *d;
        srv_t               *s = &srv[got];

        if (ns_parserr(&msg, ns_s_an, i, &rr) != 0 || ns_rr_type(rr) != ns_t_srv || ns_rr_rdlen(rr) < 7) continue;
        d         = ns_rr_rdata(rr);
        s->prio   = (uint16_t)ns_get16(d);
        s->weight = (uint16_t)ns_get16(d + 2);
        s->port   = (uint16_t)ns_get16(d + 4);
        if (dn_expand(ns_msg_base(msg), ns_msg_end(msg), d + 6, s->target, sizeof(s->target)) < 0) continue;
        if (s->port && s->target[0]) got++;
    }
    qsort(srv, (size_t)got, sizeof(srv[0]), srv_order);
    for (int i = 0; i < got; i++) add_host(l, srv[i].target, srv[i].port);
}

/* ---------- TCP ---------- */

static void flush_out(link_t *l, uint64_t now) {
    while (l->out_n) {
        int n;

        if (l->ssl) {
            n = SSL_write(l->ssl, l->out, (int)l->out_n);
            if (n <= 0) {
                int e = SSL_get_error(l->ssl, n);

                ERR_clear_error();
                l->ssl_write = e == SSL_ERROR_WANT_WRITE;
                if (e == SSL_ERROR_WANT_WRITE || e == SSL_ERROR_WANT_READ) return;
            }
        } else {
            n = (int)send(l->tcp, l->out, l->out_n, MSG_NOSIGNAL);
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
                l->ssl_write = true;
                return;
            }
        }
        if (n <= 0) {
            again(l, now, 0, "the connection to the reflector is lost");
            return;
        }
        memmove(l->out, l->out + n, l->out_n - (size_t)n);
        l->out_n -= (size_t)n;
    }
    l->ssl_write = false;
}

/* A message queued: its length before it */
static void send_msg(link_t *l, const uint8_t *msg, size_t n, uint64_t now) {
    if (l->tcp < 0) return;
    if (n == 0 || 4 + n > sizeof(l->out) - l->out_n) {
        again(l, now, 0, "the reflector does not take our messages");
        return;
    }
    l->out[l->out_n]     = (uint8_t)(n >> 24);
    l->out[l->out_n + 1] = (uint8_t)(n >> 16);
    l->out[l->out_n + 2] = (uint8_t)(n >> 8);
    l->out[l->out_n + 3] = (uint8_t)n;
    memcpy(l->out + l->out_n + 4, msg, n);
    l->out_n += 4 + n;
    l->tcp_tx_ms = now;
    flush_out(l, now);
}

static void send_simple(link_t *l, uint16_t type, uint64_t now) {
    uint8_t b[8];

    send_msg(l, b, wire_simple(b, sizeof(b), type), now);
}

/* ---------- UDP ---------- */

static void send_udp(link_t *l, uint16_t type, const uint8_t *body, size_t n, uint64_t now) {
    uint8_t msg[UC_MAX], wire[UC_MAX];
    wbuf_t  w;

    if (l->udp < 0) return;
    w_init(&w, msg, sizeof(msg));
    w_u16(&w, type);
    if (body) w_blob(&w, body, n);
    if (w.bad) return;
    l->udp_tx_ms = now;
    /* One that cannot go is lost as any datagram may be: the TCP side tells whether the reflector is there */
    size_t k = uc_seal(&l->uc, msg, w.n, wire);

    if (k) send(l->udp, wire, k, MSG_NOSIGNAL);
}

static bool open_udp(link_t *l) {
    const link_addr_t *a = &l->addr[l->at];

    l->udp = socket(a->sa.ss_family, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    return l->udp >= 0 && connect(l->udp, (const struct sockaddr *)&a->sa, a->len) == 0;
}

/* Only what opens under this session's key counts: anybody can send us a datagram */
static void read_udp(link_t *l, uint64_t now) {
    uint8_t p[UC_MAX + 1], msg[UC_MAX];
    ssize_t n;

    while (l->phase == LINK_ON && (n = recv(l->udp, p, sizeof(p), 0)) > 0) {
        rbuf_t   r;
        uint16_t type;
        uint32_t lost = 0;
        size_t   k    = n > UC_MAX ? 0 : uc_open(&l->uc, p, (size_t)n, msg, &lost);

        if (!k) continue;
        r_init(&r, msg, k);
        type = r_u16(&r);
        if (r.bad) continue;
        l->udp_rx_ms = now;
        if (type == UDP_AUDIO) {
            size_t         size;
            const uint8_t *opus = r_blob(&r, &size);

            if (opus && size) l->cb->audio(opus, size, lost);
        } else if (type == UDP_FLUSH) {
            l->cb->flush();
        }
    }
}

/* ---------- the reflector's CA ---------- */

/* It is not one the operator has confirmed: shown to be compared, and nothing more is said to that reflector */
static void show_ca(link_t *l, uint64_t now, const char *why) {
    l->cb->say("ca %s", l->shown);
    again(l, now, SLOW_MS, why);
}

/* The SHA-256 of the CA the reflector says it has. Once one is confirmed TLS is held against that one, whatever is said
 * here: a bundle with a certificate more, or a stranger's word */
static void ca_info(link_t *l, rbuf_t *r, uint64_t now) {
    size_t         n;
    const uint8_t *sha256;
    uint8_t       *kept;

    r_u16(r);                               /* the bundle's size */
    sha256 = r_blob(r, &n);
    if (!sha256 || n != PKI_SHA256) {
        again(l, now, SLOW_MS, "the reflector's CA does not read");
        return;
    }
    pki_hex(sha256, l->shown);
    if (!l->ca[0]) {
        show_ca(l, now, NOT_CONFIRMED);
    } else if ((kept = pki_ca(&l->pki, l->ca, &n))) {
        free(kept);
        send_simple(l, MSG_START_ENC_REQ, now);
    } else if (!strcmp(l->shown, l->ca)) {
        send_simple(l, MSG_CA_REQ, now);
    } else {
        show_ca(l, now, OTHER_CA);
    }
}

static void ca_bundle(link_t *l, rbuf_t *r, uint64_t now) {
    size_t         n;
    const uint8_t *pem = r_blob(r, &n);
    const char    *why = "the reflector's CA does not read";

    if (!pem || !pki_save_ca(&l->pki, l->ca, pem, n, &why)) {
        again(l, now, SLOW_MS, why);
        return;
    }
    send_simple(l, MSG_START_ENC_REQ, now);
}

/* The confirmed CA's certificates, and no others, for TLS to hold the reflector against */
static bool trust_ca(link_t *l) {
    size_t   n;
    uint8_t *pem = pki_ca(&l->pki, l->ca, &n);
    BIO     *b   = pem ? BIO_new_mem_buf(pem, (int)n) : NULL;
    X509    *x;
    int      got = 0;

    while (b && (x = PEM_read_bio_X509(b, NULL, NULL, NULL))) {
        got += X509_STORE_add_cert(SSL_CTX_get_cert_store(l->ctx), x) == 1;
        X509_free(x);
    }
    BIO_free(b);
    free(pem);
    ERR_clear_error();                      /* the end of the bundle is one */
    return got > 0;
}

/* TLS 1.2 and no other, as SVXConnect found all reflectors take */
static bool start_tls(link_t *l, uint64_t now) {
    const link_addr_t *a = &l->addr[l->at];
    char               cert[PKI_PATH];

    l->ctx = SSL_CTX_new(TLS_client_method());
    if (!l->ctx || !trust_ca(l)) return false;
    SSL_CTX_set_min_proto_version(l->ctx, TLS1_2_VERSION);
    SSL_CTX_set_max_proto_version(l->ctx, TLS1_2_VERSION);
    SSL_CTX_set_options(l->ctx, SSL_OP_NO_RENEGOTIATION);
    SSL_CTX_set_verify(l->ctx, SSL_VERIFY_PEER, NULL);
    SSL_CTX_set_mode(l->ctx, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
    l->cert_shown = !l->no_cert && pki_cert(&l->pki, l->key, cert) &&
                    SSL_CTX_use_certificate_chain_file(l->ctx, cert) == 1 && SSL_CTX_use_PrivateKey(l->ctx, l->key) == 1;

    l->ssl = SSL_new(l->ctx);
    if (!l->ssl || SSL_set_fd(l->ssl, l->tcp) != 1) return false;
    if (is_literal(a->host)) {
        if (X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(l->ssl), a->host) != 1) return false;
    } else {
        /* The reflector's name: the SRV record's, or the domain typed */
        X509_VERIFY_PARAM *p = SSL_get0_param(l->ssl);

        SSL_set_tlsext_host_name(l->ssl, a->host);
        if (X509_VERIFY_PARAM_set1_host(p, a->host, 0) != 1) return false;
        if (strcmp(a->host, l->conf->host) && X509_VERIFY_PARAM_add1_host(p, l->conf->host, 0) != 1) return false;
    }
    SSL_set_connect_state(l->ssl);
    l->phase     = LINK_TLS;
    l->asked_csr = false;
    l->until     = now + LOGIN_MS;
    return true;
}

static void tls_failed(link_t *l, uint64_t now) {
    long        v = SSL_get_verify_result(l->ssl);
    char        why[200];

    switch (v) {
        case X509_V_OK:
            /* The reflector ended it. Ours may have been withdrawn: once without it, and it sends the one in force */
            if (l->cert_shown) l->no_cert = true;
            again(l, now, 0, "the reflector ended the encrypted connection");
            return;
        case X509_V_ERR_HOSTNAME_MISMATCH:
        case X509_V_ERR_IP_ADDRESS_MISMATCH:
            snprintf(why, sizeof(why), "the reflector's certificate is not made out to %s", l->addr[l->at].host);
            break;
        case X509_V_ERR_CERT_NOT_YET_VALID:
        case X509_V_ERR_CERT_HAS_EXPIRED:
            snprintf(why, sizeof(why), "the reflector's certificate is not valid today: is the radio's date right?");
            break;
        default:
            if (strcmp(l->shown, l->ca)) {
                show_ca(l, now, OTHER_CA);
                return;
            }
            snprintf(why, sizeof(why), "the reflector's certificate is not from the CA it says it has");
            break;
    }
    again(l, now, SLOW_MS, why);
}

/* ---------- the login ---------- */

/* Logged in: onto the talkgroup, and a first datagram so the reflector learns where our UDP comes from */
static void session_on(link_t *l, uint64_t now) {
    uint8_t b[16];

    if (!open_udp(l)) {
        again(l, now, 0, "no UDP to the reflector");
        return;
    }
    l->phase     = LINK_ON;
    l->on_ms     = now;
    l->udp_rx_ms = now;
    l->no_cert   = false;
    send_udp(l, UDP_HEARTBEAT, NULL, 0, now);
    send_msg(l, b, wire_select_tg(b, sizeof(b), l->conf->tg), now);
    if (l->phase != LINK_ON) return;
    l->cb->say("tg %u 1", (unsigned)l->conf->tg);
    l->cb->say("conn connected");
}

static void not_signed(link_t *l, uint64_t now) {
    char why[160];

    snprintf(why, sizeof(why), "waiting for the reflector's sysop to sign the certificate of %s", l->conf->call);
    again(l, now, SLOW_MS, why);
}

/* The login waits for the sysop's signature: there is no password to get in with meanwhile */
static bool needs_cert(const link_t *l) {
    return l->phase == LINK_LOGIN && l->asked_csr && !l->conf->password[0];
}

/* In TLS alone: whoever hears the answer in the clear can try passwords on it at leisure */
static void answer_challenge(link_t *l, rbuf_t *r, uint64_t now) {
    uint8_t        b[128], md[EVP_MAX_MD_SIZE];
    unsigned       len = 0;
    size_t         n;
    const uint8_t *c = r_blob(r, &n);

    if (!l->conf->password[0]) {
        /* It has no certificate for our request, and asks for the password we have not got */
        if (needs_cert(l)) not_signed(l, now);
        else again(l, now, SLOW_MS, "this reflector asks for a password");
        return;
    }
    if (!c || !HMAC(EVP_sha1(), l->conf->password, (int)strlen(l->conf->password), c, n, md, &len) ||
        len != WIRE_DIGEST) {
        again(l, now, SLOW_MS, "the reflector's password question does not read");
        return;
    }
    send_msg(l, b, wire_auth_response(b, sizeof(b), l->conf->call, md), now);
}

static void send_csr(link_t *l, uint64_t now) {
    const char *why = "";
    char       *pem = pki_csr(&l->pki, l->key, &why);
    uint8_t     b[4096];

    if (!pem) {
        again(l, now, SLOW_MS, why);
        return;
    }
    l->asked_csr = true;
    send_msg(l, b, wire_csr(b, sizeof(b), pem), now);
    free(pem);
}

static void got_cert(link_t *l, rbuf_t *r, uint64_t now) {
    size_t         n;
    const uint8_t *pem = r_blob(r, &n);
    const char    *why = "";
    bool           on  = l->phase == LINK_ON;

    if (!pem || n == 0) {
        if (needs_cert(l)) not_signed(l, now);
        return;
    }
    if (!pki_save_cert(&l->pki, l->key, pem, n, &why)) {
        if (!on) again(l, now, SLOW_MS, why);
        return;
    }
    l->no_cert = false;
    /* A renewed one, while we are on: for the next login. Else in with it now */
    if (!on) again(l, now, 500, "the certificate is signed, logging in with it");
}

static void server_info(link_t *l, rbuf_t *r, uint64_t now) {
    wire_server_info_t si;
    uint8_t            b[512];

    if (!wire_read_server_info(r, &si)) {
        again(l, now, SLOW_MS, "the reflector's welcome does not read");
        return;
    }
    if (!si.opus) {
        again(l, now, SLOW_MS, "the reflector does not take Opus audio");
        return;
    }
    l->client_id = si.client_id;
    l->cb->say("server %s %u %u %d", l->addr[l->at].host, (unsigned)l->addr[l->at].port, (unsigned)si.client_id,
               si.nodes);
    if (!uc_init(&l->uc)) {
        again(l, now, SLOW_MS, "no random numbers for the audio's key");
        return;
    }
    /* On once the reflector says the encrypted UDP may start */
    send_msg(l, b, wire_node_info(b, sizeof(b), l->uc.iv_rand, l->uc.key, NODE_JSON), now);
}

/* One message from the reflector */
static void got_msg(link_t *l, const uint8_t *p, size_t n, uint64_t now) {
    rbuf_t   r;
    uint16_t type;
    char     text[128], why[200];
    uint32_t tg;

    r_init(&r, p, n);
    type = r_u16(&r);
    if (r.bad) return;
    if (type == MSG_ERROR) {
        r_str(&r, text, sizeof(text));
        if (needs_cert(l)) {
            not_signed(l, now);
            return;
        }
        snprintf(why, sizeof(why), "the reflector says: %s", text);
        again(l, now, SLOW_MS, why);
        return;
    }

    switch (l->phase) {
        case LINK_PLAIN:
            if (type == MSG_PROTO_DOWNGRADE || type == MSG_AUTH_CHALLENGE) {
                /* It would have the login, and the audio, in the clear: not on, with or without a password */
                again(l, now, SLOW_MS, TOO_OLD);
            } else if (type == MSG_CA_INFO) {
                ca_info(l, &r, now);
            } else if (type == MSG_CA_BUNDLE) {
                ca_bundle(l, &r, now);
            } else if (type == MSG_START_ENC && !start_tls(l, now)) {
                again(l, now, SLOW_MS, "the encrypted connection cannot be set up");
            }
            break;

        case LINK_LOGIN:
            if (type == MSG_CSR_REQ) {
                send_csr(l, now);
            } else if (type == MSG_CERT) {
                got_cert(l, &r, now);
            } else if (type == MSG_AUTH_CHALLENGE) {
                answer_challenge(l, &r, now);
            } else if (type == MSG_SERVER_INFO) {
                server_info(l, &r, now);
            } else if (type == MSG_START_UDP_ENC) {
                if (uc_start(&l->uc, l->client_id, r.p, r.n)) session_on(l, now);
                else again(l, now, SLOW_MS, "the reflector's key for the audio does not read");
            }
            break;

        case LINK_ON:
            if (type == MSG_CERT) {
                got_cert(l, &r, now);
            } else if (type == MSG_TALKER_START || type == MSG_TALKER_STOP) {
                /* Our own over comes back as a talker too: it is not one to transmit */
                if (wire_read_talker(&r, &tg, text, sizeof(text)) && tg == l->conf->tg && strcmp(text, l->conf->call)) {
                    l->cb->talker(text, type == MSG_TALKER_START);
                }
            }
            break;

        default:
            break;
    }
}

static void handshake(link_t *l, uint64_t now);

/* The whole messages in what came */
static void take_msgs(link_t *l, uint64_t now) {
    while (l->in_n >= 4 && (l->phase == LINK_PLAIN || l->phase == LINK_LOGIN || l->phase == LINK_ON)) {
        uint32_t     n    = (uint32_t)l->in[0] << 24 | (uint32_t)l->in[1] << 16 | (uint32_t)l->in[2] << 8 | l->in[3];
        link_phase_t was  = l->phase;
        uint8_t     *msg;

        if (n > WIRE_FRAME_MAX) {
            again(l, now, SLOW_MS, "what answers there is not a SvxLink reflector");
            return;
        }
        if (l->in_n < 4 + n) return;
        msg = malloc(n ? n : 1);
        if (!msg) return;
        memcpy(msg, l->in + 4, n);
        memmove(l->in, l->in + 4 + n, l->in_n - 4 - n);
        l->in_n -= 4 + n;
        got_msg(l, msg, n, now);
        free(msg);
        if (was == LINK_PLAIN && l->phase == LINK_TLS) {
            /* The handshake's first words are ours: what is here already was put behind the reflector's in the clear */
            if (l->in_n) again(l, now, SLOW_MS, "the encrypted connection cannot be set up");
            else handshake(l, now);
        }
    }
}

static void read_tcp(link_t *l, uint64_t now) {
    link_phase_t was = l->phase;

    while (l->phase == was || (was == LINK_LOGIN && l->phase == LINK_ON)) {
        int n;

        if (l->in_cap - l->in_n < 4096) {
            uint8_t *p = l->in_cap > WIRE_FRAME_MAX + 8192 ? NULL : realloc(l->in, l->in_cap + 16384);

            if (!p) {
                again(l, now, SLOW_MS, "the reflector sends too much");
                return;
            }
            l->in = p;
            l->in_cap += 16384;
        }
        if (l->ssl) {
            n = SSL_read(l->ssl, l->in + l->in_n, 4096);
            if (n <= 0) {
                int e = SSL_get_error(l->ssl, n);

                ERR_clear_error();
                if (e == SSL_ERROR_WANT_READ || e == SSL_ERROR_WANT_WRITE) return;
            }
        } else {
            n = (int)recv(l->tcp, l->in + l->in_n, 4096, 0);
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) return;
        }
        if (n <= 0) {
            /* An unsigned request: some reflectors only hang up */
            if (needs_cert(l)) not_signed(l, now);
            else again(l, now, 0, l->phase == LINK_ON ? "the connection to the reflector is lost"
                                                      : "the reflector hung up");
            return;
        }
        l->tcp_rx_ms = now;
        l->in_n += (size_t)n;
        take_msgs(l, now);
    }
}

static void handshake(link_t *l, uint64_t now) {
    int n = SSL_do_handshake(l->ssl);

    if (n == 1) {
        l->phase     = LINK_LOGIN;
        l->ssl_write = false;
        read_tcp(l, now);               /* what came with the handshake's end is in TLS already: no poll for it */
        return;
    }
    n = SSL_get_error(l->ssl, n);
    if (n == SSL_ERROR_WANT_READ || n == SSL_ERROR_WANT_WRITE) {
        l->ssl_write = n == SSL_ERROR_WANT_WRITE;
        return;
    }
    tls_failed(l, now);
}

/* ---------- the connection ---------- */

/* The next address tried; none left: all over again later */
static void dial(link_t *l, uint64_t now) {
    for (; l->at < l->addrs; l->at++) {
        const link_addr_t *a   = &l->addr[l->at];
        int                yes = 1;

        l->tcp = socket(a->sa.ss_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if (l->tcp < 0) continue;
        setsockopt(l->tcp, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
        if (connect(l->tcp, (const struct sockaddr *)&a->sa, a->len) == 0 || errno == EINPROGRESS) {
            l->phase = LINK_CONNECT;
            l->until = now + CONNECT_MS;
            return;
        }
        close(l->tcp);
        l->tcp = -1;
    }
    again(l, now, 0, l->addrs ? "the reflector does not answer" : "the reflector's address is not found");
}

static void next_addr(link_t *l, uint64_t now) {
    close(l->tcp);
    l->tcp = -1;
    l->at++;
    dial(l, now);
}

static void connected(link_t *l, uint64_t now) {
    uint8_t   b[8];
    int       err = 0;
    socklen_t n   = sizeof(err);

    if (getsockopt(l->tcp, SOL_SOCKET, SO_ERROR, &err, &n) != 0 || err) {
        next_addr(l, now);
        return;
    }
    l->phase     = LINK_PLAIN;
    l->until     = now + LOGIN_MS;
    l->tcp_rx_ms = now;
    l->asked_csr = false;
    send_msg(l, b, wire_proto_ver(b, sizeof(b), 3, 0), now);
}

static void start(link_t *l, uint64_t now) {
    const link_conf_t *c   = l->conf;
    const char        *why = "the certificate's folder cannot be made";

    l->cb->say("conn connecting");
    if (!l->key) {
        if (pki_open(&l->pki, c->dir, c->host, c->port, c->call)) l->key = pki_key(&l->pki, &why);
        if (!l->key) {
            again(l, now, SLOW_MS, why);
            return;
        }
    }
    if (!node_conf_ca(l->pki.dir, l->ca)) l->ca[0] = 0;
    l->addrs = l->at = 0;
    if (!c->port && !is_literal(c->host)) add_srv(l, c->host);
    if (!l->addrs) add_host(l, c->host, c->port ? c->port : WIRE_PORT);
    /* Looking a name up can take long: main.c looks first whether we are still wanted, then it is dialled */
    l->phase = LINK_FOUND;
    l->until = now;
}

/* ---------- what main.c calls ---------- */

void link_init(link_t *l, const link_conf_t *conf, const link_cb_t *cb, uint64_t now) {
    memset(l, 0, sizeof(*l));
    l->conf  = conf;
    l->cb    = cb;
    l->tcp   = -1;
    l->udp   = -1;
    l->phase = LINK_WAIT;
    l->until = now;
}

static uint64_t earlier(uint64_t a, uint64_t b) {
    return a < b ? a : b;
}

int link_poll(link_t *l, struct pollfd *p, uint64_t now, int *wait_ms) {
    uint64_t at = l->until;
    int      n  = 0;

    if (l->phase == LINK_ON) {
        at = earlier(earlier(l->tcp_tx_ms + TCP_BEAT_MS, l->udp_tx_ms + UDP_BEAT_MS),
                     earlier(l->tcp_rx_ms + TCP_DEAD_MS, l->udp_rx_ms + UDP_DEAD_MS));
    }
    *wait_ms = at <= now ? 0 : at - now > 1000 ? 1000 : (int)(at - now);
    if (l->tcp >= 0) {
        bool wr = l->phase == LINK_CONNECT || l->ssl_write;

        p[n++] = (struct pollfd){.fd = l->tcp, .events = (short)(wr ? POLLIN | POLLOUT : POLLIN)};
    }
    if (l->udp >= 0) p[n++] = (struct pollfd){.fd = l->udp, .events = POLLIN};
    return n;
}

void link_run(link_t *l, const struct pollfd *p, int n, uint64_t now) {
    short tcp = 0, udp = 0;

    for (int i = 0; i < n; i++) {
        if (p[i].fd == l->tcp) tcp = p[i].revents;
        else if (p[i].fd == l->udp) udp = p[i].revents;
    }
    if (tcp) {
        if (l->phase == LINK_CONNECT) {
            connected(l, now);
        } else if (l->phase == LINK_TLS) {
            handshake(l, now);
        } else {
            if (tcp & POLLOUT) flush_out(l, now);
            if (l->tcp >= 0 && (tcp & (POLLIN | POLLHUP | POLLERR))) read_tcp(l, now);
        }
    }
    if (udp && l->phase == LINK_ON) read_udp(l, now);

    switch (l->phase) {
        case LINK_WAIT:
            if (now >= l->until) start(l, now);
            break;
        case LINK_FOUND:
            dial(l, now);
            break;
        case LINK_CONNECT:
            if (now >= l->until) next_addr(l, now);
            break;
        case LINK_PLAIN:
        case LINK_TLS:
        case LINK_LOGIN:
            if (now >= l->until) again(l, now, 0, "the reflector does not answer the login");
            break;
        case LINK_ON:
            if (now - l->tcp_rx_ms >= TCP_DEAD_MS) {
                again(l, now, 0, "the connection to the reflector is lost");
            } else if (now - l->udp_rx_ms >= UDP_DEAD_MS) {
                again(l, now, 0, "nothing comes back over UDP: is it blocked?");
            } else {
                if (now - l->tcp_tx_ms >= TCP_BEAT_MS) send_simple(l, MSG_HEARTBEAT, now);
                if (l->phase == LINK_ON && now - l->udp_tx_ms >= UDP_BEAT_MS) send_udp(l, UDP_HEARTBEAT, NULL, 0, now);
            }
            break;
    }
}

bool link_is_on(const link_t *l) {
    return l->phase == LINK_ON;
}

void link_audio(link_t *l, const uint8_t *opus, size_t n, uint64_t now) {
    if (l->phase == LINK_ON) send_udp(l, UDP_AUDIO, opus, n, now);
}

void link_flush(link_t *l, uint64_t now) {
    if (l->phase == LINK_ON) send_udp(l, UDP_FLUSH, NULL, 0, now);
}

void link_flushed(link_t *l, uint64_t now) {
    if (l->phase == LINK_ON) send_udp(l, UDP_FLUSHED, NULL, 0, now);
}

void link_close(link_t *l) {
    hang_up(l);
    EVP_PKEY_free(l->key);
    free(l->in);
    l->key = NULL;
    l->in  = NULL;
}
