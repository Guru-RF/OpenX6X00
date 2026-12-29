/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - host test of x6100-svxnode's messages and cipher (svxnode/wire.c, udpcrypt.c) on what real SvxLink
 *  programs sent each other (recorded/): the reflector's datagrams open, the node's are sealed again to the same bytes,
 *  its messages read, and none of them does harm cut short or damaged. unit <recorded/reflector-26.05.txt>
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "../../svxnode/udpcrypt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    bool     udp, to;           /* to the reflector */
    size_t   n;
    uint8_t *p;                 /* of its own size, for the sanitizer to see a byte read past it */
} msg_t;

static msg_t    msgs[2000];
static int      count;
static uint32_t rnd = 193;

#define CHECK(x, ...) \
    do { \
        if (!(x)) { \
            printf("FAIL unit.c:%d: ", __LINE__); \
            printf(__VA_ARGS__); \
            printf("\n"); \
            exit(1); \
        } \
    } while (0)

static uint32_t dice(uint32_t n) {
    rnd = rnd * 1664525u + 1013904223u;
    return (rnd >> 8) % n;
}

static void load(const char *path) {
    static char line[70000], hex[69000];
    FILE       *f = fopen(path, "r");
    char        kind[4], way[5];

    CHECK(f, "%s is not there", path);
    while (fgets(line, sizeof(line), f)) {
        msg_t *m = &msgs[count];

        if (line[0] == '#' || sscanf(line, "%*d %3s %4s %68999s", kind, way, hex) != 3) continue;
        CHECK(count < (int)(sizeof(msgs) / sizeof(msgs[0])), "more messages than expected");
        m->udp = !strcmp(kind, "udp");
        m->to  = !strcmp(way, "to");
        m->n   = strlen(hex) / 2;
        m->p   = malloc(m->n);
        for (size_t i = 0; i < m->n; i++) {
            unsigned b;

            sscanf(hex + 2 * i, "%2x", &b);
            m->p[i] = (uint8_t)b;
        }
        count++;
    }
    fclose(f);
}

static const msg_t *find(uint16_t type, bool to) {
    for (int i = 0; i < count; i++) {
        if (!msgs[i].udp && msgs[i].to == to && (msgs[i].p[0] << 8 | msgs[i].p[1]) == type) return &msgs[i];
    }
    CHECK(false, "no message %u in the recording", type);
    return NULL;
}

/* A message's reader on n bytes of it, in a buffer of that size. True: it reads */
static bool reads(uint16_t type, const uint8_t *p, size_t n) {
    uint8_t           *b = malloc(n ? n : 1);
    wire_server_info_t si;
    char               call[24];
    uint32_t           tg;
    rbuf_t             r;
    bool               ok;

    if (n) memcpy(b, p, n);
    r_init(&r, b, n);
    r_u16(&r);
    ok = type == MSG_SERVER_INFO ? wire_read_server_info(&r, &si) : wire_read_talker(&r, &tg, call, sizeof(call));
    free(b);
    return ok;
}

static void messages(void) {
    static const uint16_t types[] = {MSG_SERVER_INFO, MSG_TALKER_START, MSG_TALKER_STOP};
    wire_server_info_t    si;
    rbuf_t                r;
    uint32_t              tg;
    char                  call[24];
    const msg_t          *m = find(MSG_SERVER_INFO, false);

    r_init(&r, m->p + 2, m->n - 2);
    CHECK(wire_read_server_info(&r, &si) && si.client_id == 0x169f && si.opus && r.n == 0,
          "ServerInfo: id %04x, opus %d, %zu bytes left", si.client_id, si.opus, r.n);
    m = find(MSG_TALKER_START, false);
    r_init(&r, m->p + 2, m->n - 2);
    CHECK(wire_read_talker(&r, &tg, call, sizeof(call)) && tg == 8 && !strncmp(call, "N0", 2) && r.n == 0,
          "TalkerStart: %s on %u", call, (unsigned)tg);

    for (size_t t = 0; t < sizeof(types) / sizeof(types[0]); t++) {
        m = find(types[t], false);
        CHECK(reads(types[t], m->p, m->n), "message %u does not read", types[t]);
        for (size_t n = 0; n < m->n; n++) {
            CHECK(!reads(types[t], m->p, n), "message %u of %zu bytes reads with %zu", types[t], m->n, n);
        }
        for (int i = 0; i < 100000; i++) {
            uint8_t b[512];
            size_t  n = m->n < sizeof(b) ? m->n : sizeof(b);

            memcpy(b, m->p, n);
            for (uint32_t k = dice(4) + 1; k; k--) b[dice((uint32_t)n)] = (uint8_t)dice(256);
            reads(types[t], b, n - dice(4));
        }
    }
    CHECK(wire_auth_response(NULL, 0, "N0AAA", (const uint8_t[WIRE_DIGEST]){0}) == 0, "a message without room");
}

static void datagrams(void) {
    const msg_t *info = find(MSG_NODE_INFO, true);
    udpcrypt_t   node, peer;                        /* the node's side as we are it; the reflector's, opening ours */
    uint8_t      out[UC_MAX], again[UC_MAX];
    uint32_t     lost;
    size_t       n, k;
    int          from = 0, to = 0;

    CHECK(info->n > 28 && info->p[3] == WIRE_IV_RAND && info->p[11] == WIRE_KEY, "NodeInfo has no key");
    CHECK(uc_init(&node), "no randomness");
    memcpy(node.iv_rand, info->p + 4, WIRE_IV_RAND);
    memcpy(node.key, info->p + 12, WIRE_KEY);
    CHECK(uc_start(&node, 0x169f, NULL, 0) && !uc_start(&(udpcrypt_t){0}, 0, NULL, 0), "the client id 0 is taken");
    peer = node;
    peer.rx_iv[6] = 0x16;
    peer.rx_iv[7] = 0x9f;

    for (int i = 0; i < count; i++) {
        const msg_t *m = &msgs[i];

        if (!m->udp) continue;
        if (m->to) {
            /* The first carries our client id in the clear as well: a heartbeat */
            if (to++ == 0) n = 2, memcpy(out, (const uint8_t[]){0, UDP_HEARTBEAT}, 2), peer.rx_next = 1;
            else CHECK((n = uc_open(&peer, m->p, m->n, out, &lost)) && !lost, "the node's datagram %d does not open", to);
            k = uc_seal(&node, out, n, again);
            CHECK(k == m->n && !memcmp(again, m->p, k), "the node's datagram %d is sealed otherwise", to);
            continue;
        }
        from++;
        for (int j = 0; j < 20; j++) {              /* damaged or cut: not taken, and the whole one still is */
            uint8_t *b   = malloc(m->n);
            size_t   cut = j < 16 ? 0 : 1 + dice((uint32_t)m->n - 1);

            memcpy(b, m->p, m->n);
            if (!cut) b[j < 4 ? (uint32_t)j : dice((uint32_t)m->n)] ^= (uint8_t)(1u << dice(8));
            CHECK(!uc_open(&node, b, m->n - cut, out, &lost), "the reflector's datagram %d opens damaged", from);
            free(b);
        }
        n = uc_open(&node, m->p, m->n, out, &lost);
        CHECK(n >= 2 && !lost, "the reflector's datagram %d does not open (%u lost)", from, (unsigned)lost);
        if (out[1] == UDP_AUDIO) {
            CHECK(n > 4 && (size_t)(out[2] << 8 | out[3]) == n - 4, "the audio of datagram %d is not a packet", from);
        } else {
            CHECK(n == 2 && (out[1] == UDP_HEARTBEAT || out[1] == UDP_FLUSH || out[1] == UDP_FLUSHED),
                  "the reflector's datagram %d is a message %u", from, out[1]);
        }
        CHECK(!uc_open(&node, m->p, m->n, out, &lost), "the reflector's datagram %d opens twice", from);
    }
    CHECK(from > 40 && to > 40, "%d and %d datagrams in the recording", from, to);

    /* No counter is used twice under one key */
    node.tx_next = UINT32_MAX;
    CHECK(uc_seal(&node, out, 2, again) && !uc_seal(&node, out, 2, again), "the counter starts over");
    CHECK(!uc_start(&node, 1, out, 4 + WIRE_KEY - 1), "a key cut short is taken");
    printf("ok   unit         %d of the reflector's datagrams opened, %d of the node's sealed to the same bytes\n", from,
           to);
}

int main(int argc, char **argv) {
    CHECK(argc == 2, "unit <recording>");
    load(argv[1]);
    messages();
    datagrams();
    for (int i = 0; i < count; i++) free(msgs[i].p);
    return 0;
}
