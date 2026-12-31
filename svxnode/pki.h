/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - the certificate login's files, a folder a reflector, for root alone:
 *
 *    <CALL>.key, .csr    our key, made once, and the request the reflector's sysop signs
 *    <CALL>.crt          what the sysop signed, as the reflector sent it
 *    ca-bundle.sha256    the reflector's CA as the operator confirmed it: the SHA-256 of its bundle. Settings writes it
 *                        (node_conf_confirm_ca), nothing here does
 *    ca-bundle.crt       that bundle, as the reflector sent it. One with another SHA-256 is not believed, wherever it
 *                        comes from: only a reflector with a certificate from the confirmed CA, made out to the name
 *                        typed, is talked to
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include <openssl/evp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PKI_PATH    448
#define PKI_SHA256  32

typedef struct {
    char dir[384];
    char call[24];
} pki_t;

/* The folder root/pki/<reflector>, made if need be. False: it cannot be */
bool pki_open(pki_t *k, const char *root, const char *host, uint16_t port, const char *call);
/* Our key, read or made; NULL with *why */
EVP_PKEY *pki_key(const pki_t *k, const char **why);
/* The request for it, PEM, to free(); NULL with *why */
char *pki_csr(const pki_t *k, EVP_PKEY *key, const char **why);
/* There is a certificate for this key that has not run out: its path into path (PKI_PATH) */
bool pki_cert(const pki_t *k, EVP_PKEY *key, char *path);
/* What the reflector sent as ours: kept when it is for this key. False with *why */
bool pki_save_cert(const pki_t *k, EVP_PKEY *key, const uint8_t *pem, size_t n, const char **why);

/* A SHA-256 as text, small hex (NODE_SHA_LEN + 1) */
void pki_hex(const uint8_t *sha256, char *hex);
/* The CA bundle with this SHA-256 (pki_hex's), to free(). NULL: it is not kept yet */
uint8_t *pki_ca(const pki_t *k, const char *sha256, size_t *n);
/* A bundle the reflector sent: kept when it has this SHA-256. False with *why */
bool pki_save_ca(const pki_t *k, const char *sha256, const uint8_t *pem, size_t n, const char **why);
