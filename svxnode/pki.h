/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - the certificate login's files, a folder a reflector, for root alone:
 *
 *    <CALL>.key, .csr    our key, made once, and the request the reflector's sysop signs
 *    <CALL>.crt          what the sysop signed, as the reflector sent it
 *    ca-bundle.crt       the reflector's CA as it was at the first connection. From then on only a reflector with a
 *                        certificate from it, made out to the name typed, is talked to
 *    ca-bundle.crt.offered   another one a reflector of that name showed later, put aside: believed only once the
 *                        operator sets the reflector's address again (node_conf_set)
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#pragma once

#include <openssl/evp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PKI_PATH 448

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

/* A CA of the reflector's is kept: its path into path (PKI_PATH) */
bool pki_ca(const pki_t *k, char *path);
/* The one kept has this SHA-256 */
bool pki_ca_is(const pki_t *k, const uint8_t *sha256, size_t n);
/* A bundle a reflector sent: the first is kept, a different one later put aside. False: no certificate in it, or it
 * cannot be written */
bool pki_save_ca(const pki_t *k, const uint8_t *pem, size_t n);
/* The reflector has the one kept: another one put aside was not its own, and goes */
void pki_ca_stays(const pki_t *k);
