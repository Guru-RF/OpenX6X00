/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - the SvxReflector protocol's messages as bytes. See wire.h.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "wire.h"

#include <string.h>

void w_init(wbuf_t *w, uint8_t *p, size_t cap) {
    w->p   = p;
    w->cap = cap;
    w->n   = 0;
    w->bad = false;
}

void w_raw(wbuf_t *w, const void *p, size_t n) {
    if (w->bad || n > w->cap - w->n) {
        w->bad = true;
        return;
    }
    if (n) memcpy(w->p + w->n, p, n);
    w->n += n;
}

void w_u16(wbuf_t *w, uint16_t v) {
    uint8_t b[2] = {(uint8_t)(v >> 8), (uint8_t)v};

    w_raw(w, b, sizeof(b));
}

void w_u32(wbuf_t *w, uint32_t v) {
    uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};

    w_raw(w, b, sizeof(b));
}

void w_blob(wbuf_t *w, const void *p, size_t n) {
    if (n > UINT16_MAX) {
        w->bad = true;
        return;
    }
    w_u16(w, (uint16_t)n);
    w_raw(w, p, n);
}

void w_str(wbuf_t *w, const char *s) {
    w_blob(w, s, strlen(s));
}

void r_init(rbuf_t *r, const uint8_t *p, size_t n) {
    r->p   = p;
    r->n   = n;
    r->bad = false;
}

static const uint8_t *take(rbuf_t *r, size_t n) {
    const uint8_t *p = r->p;

    if (r->bad || n > r->n) {
        r->bad = true;
        return NULL;
    }
    r->p += n;
    r->n -= n;
    return p;
}

uint16_t r_u16(rbuf_t *r) {
    const uint8_t *p = take(r, 2);

    return p ? (uint16_t)(p[0] << 8 | p[1]) : 0;
}

uint32_t r_u32(rbuf_t *r) {
    const uint8_t *p = take(r, 4);

    return p ? (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3] : 0;
}

const uint8_t *r_blob(rbuf_t *r, size_t *n) {
    *n = r_u16(r);

    const uint8_t *p = take(r, *n);

    if (!p) *n = 0;
    return p;
}

void r_str(rbuf_t *r, char *out, size_t cap) {
    size_t         n, k = 0;
    const uint8_t *p = r_blob(r, &n);

    for (size_t i = 0; i < n && k + 1 < cap; i++) out[k++] = p[i] < 0x20 || p[i] == 0x7f ? '?' : (char)p[i];
    out[k] = 0;
}

static size_t done(const wbuf_t *w) {
    return w->bad ? 0 : w->n;
}

size_t wire_simple(uint8_t *p, size_t cap, uint16_t type) {
    wbuf_t w;

    w_init(&w, p, cap);
    w_u16(&w, type);
    return done(&w);
}

size_t wire_proto_ver(uint8_t *p, size_t cap, uint16_t major, uint16_t minor) {
    wbuf_t w;

    w_init(&w, p, cap);
    w_u16(&w, MSG_PROTO_VER);
    w_u16(&w, major);
    w_u16(&w, minor);
    return done(&w);
}

size_t wire_auth_response(uint8_t *p, size_t cap, const char *call, const uint8_t digest[WIRE_DIGEST]) {
    wbuf_t w;

    w_init(&w, p, cap);
    w_u16(&w, MSG_AUTH_RESPONSE);
    w_str(&w, call);
    w_blob(&w, digest, WIRE_DIGEST);
    return done(&w);
}

size_t wire_csr(uint8_t *p, size_t cap, const char *pem) {
    wbuf_t w;

    w_init(&w, p, cap);
    w_u16(&w, MSG_CSR);
    w_str(&w, pem);
    return done(&w);
}

size_t wire_select_tg(uint8_t *p, size_t cap, uint32_t tg) {
    wbuf_t w;

    w_init(&w, p, cap);
    w_u16(&w, MSG_SELECT_TG);
    w_u32(&w, tg);
    return done(&w);
}

size_t wire_node_info(uint8_t *p, size_t cap, const uint8_t *iv_rand, const uint8_t *key, const char *json) {
    wbuf_t w;

    w_init(&w, p, cap);
    w_u16(&w, MSG_NODE_INFO);
    if (key) {
        w_blob(&w, iv_rand, WIRE_IV_RAND);
        w_blob(&w, key, WIRE_KEY);
    }
    w_str(&w, json);
    return done(&w);
}

bool wire_read_server_info(rbuf_t *r, wire_server_info_t *out) {
    char codec[16];

    memset(out, 0, sizeof(*out));
    r_u16(r);                       /* reserved */
    out->client_id = r_u16(r);
    out->nodes     = r_u16(r);
    for (int i = 0; i < out->nodes && !r->bad; i++) {
        size_t n;

        r_blob(r, &n);
    }
    for (int i = r_u16(r); i > 0 && !r->bad; i--) {
        r_str(r, codec, sizeof(codec));
        if (!strcmp(codec, "OPUS")) out->opus = true;
    }
    return !r->bad;
}

bool wire_read_talker(rbuf_t *r, uint32_t *tg, char *call, size_t cap) {
    *tg = r_u32(r);
    r_str(r, call, cap);
    return !r->bad;
}
