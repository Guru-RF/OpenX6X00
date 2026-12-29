/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - the certificate login's files. See pki.h.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "pki.h"

#include "../src/node_conf.h"

#include <errno.h>
#include <fcntl.h>
#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILE_MAX_BYTES (128 * 1024)

static void path_of(char *path, const pki_t *k, const char *name, const char *ext) {
    snprintf(path, PKI_PATH, "%s/%s%s", k->dir, name, ext);
}

static bool make_dir(const char *dir) {
    return mkdir(dir, 0700) == 0 || errno == EEXIST;
}

bool pki_open(pki_t *k, const char *root, const char *host, uint16_t port, const char *call) {
    snprintf(k->call, sizeof(k->call), "%s", call);
    if (snprintf(k->dir, sizeof(k->dir), "%s/" NODE_PKI_DIR, root) >= (int)sizeof(k->dir)) return false;
    return make_dir(root) && make_dir(k->dir) && node_conf_pki(root, host, port, k->dir, sizeof(k->dir)) &&
           make_dir(k->dir);
}

/* Written beside, then in place: a power cut leaves the old one or the new one */
static bool write_file(const pki_t *k, const char *name, const char *ext, const void *p, size_t n) {
    char path[PKI_PATH], tmp[PKI_PATH + 8];
    int  fd;
    bool ok;

    path_of(path, k, name, ext);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    ok = write(fd, p, n) == (ssize_t)n && fsync(fd) == 0;
    ok = close(fd) == 0 && ok && rename(tmp, path) == 0;
    if (!ok) unlink(tmp);
    return ok;
}

static bool write_bio(const pki_t *k, const char *ext, BIO *b) {
    char *p;
    long  n = BIO_get_mem_data(b, &p);

    return n > 0 && write_file(k, k->call, ext, p, (size_t)n);
}

EVP_PKEY *pki_key(const pki_t *k, const char **why) {
    char          path[PKI_PATH];
    FILE         *f;
    EVP_PKEY     *key = NULL;
    EVP_PKEY_CTX *c;
    BIO          *b;

    path_of(path, k, k->call, ".key");
    f = fopen(path, "re");
    if (f) {
        key = PEM_read_PrivateKey(f, NULL, NULL, NULL);
        fclose(f);
        /* Never a new one over it: the certificate signed for it would be lost */
        if (!key) *why = "our key file cannot be read";
        return key;
    }
    if (errno != ENOENT) {
        *why = "our key file cannot be read";
        return NULL;
    }
    c = EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, NULL);
    if (c && EVP_PKEY_keygen_init(c) > 0 && EVP_PKEY_CTX_set_rsa_keygen_bits(c, 2048) > 0) EVP_PKEY_keygen(c, &key);
    EVP_PKEY_CTX_free(c);
    b = BIO_new(BIO_s_mem());
    if (!key || !b || PEM_write_bio_PrivateKey(b, key, NULL, NULL, 0, NULL, NULL) != 1 || !write_bio(k, ".key", b)) {
        *why = "our key cannot be made or kept";
        EVP_PKEY_free(key);
        key = NULL;
    }
    BIO_free(b);
    return key;
}

static bool add_ext(STACK_OF(X509_EXTENSION) *all, int nid, const char *value) {
    X509V3_CTX      c;
    X509_EXTENSION *e;

    X509V3_set_ctx_nodb(&c);
    X509V3_set_ctx(&c, NULL, NULL, NULL, NULL, 0);
    e = X509V3_EXT_conf_nid(NULL, &c, nid, value);
    if (!e) return false;
    if (sk_X509_EXTENSION_push(all, e) > 0) return true;
    X509_EXTENSION_free(e);
    return false;
}

char *pki_csr(const pki_t *k, EVP_PKEY *key, const char **why) {
    X509_REQ                 *r = X509_REQ_new();
    X509_NAME                *name = X509_NAME_new();
    STACK_OF(X509_EXTENSION) *ext = sk_X509_EXTENSION_new_null();
    BIO                      *b = BIO_new(BIO_s_mem());
    char                     *pem = NULL, *p;

    if (r && name && ext && b && X509_REQ_set_version(r, 0) == 1 &&
        X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const unsigned char *)k->call, -1, -1, 0) == 1 &&
        X509_REQ_set_subject_name(r, name) == 1 && X509_REQ_set_pubkey(r, key) == 1 &&
        add_ext(ext, NID_basic_constraints, "critical,CA:FALSE") &&
        add_ext(ext, NID_key_usage, "critical,digitalSignature,keyEncipherment,keyAgreement") &&
        add_ext(ext, NID_ext_key_usage, "clientAuth") && X509_REQ_add_extensions(r, ext) == 1 &&
        X509_REQ_sign(r, key, EVP_sha256()) > 0 && PEM_write_bio_X509_REQ(b, r) == 1) {
        long n = BIO_get_mem_data(b, &p);

        if (n > 0 && (pem = malloc((size_t)n + 1))) {
            memcpy(pem, p, (size_t)n);
            pem[n] = 0;
            write_bio(k, ".csr", b);        /* for the operator to look at, or to hand over by hand */
        }
    }
    if (!pem) *why = "our certificate request cannot be made";
    sk_X509_EXTENSION_pop_free(ext, X509_EXTENSION_free);
    X509_NAME_free(name);
    X509_REQ_free(r);
    BIO_free(b);
    return pem;
}

/* The first certificate in the PEM is for our key and has not run out */
static bool good_cert(BIO *b, EVP_PKEY *key) {
    X509 *x = b ? PEM_read_bio_X509(b, NULL, NULL, NULL) : NULL;
    int   days = 0, secs = 0;
    bool  ok = x && X509_check_private_key(x, key) == 1 &&
              ASN1_TIME_diff(&days, &secs, NULL, X509_get0_notAfter(x)) == 1 && (days > 0 || secs > 0);

    X509_free(x);
    BIO_free(b);
    ERR_clear_error();
    return ok;
}

bool pki_cert(const pki_t *k, EVP_PKEY *key, char *path) {
    path_of(path, k, k->call, ".crt");
    return good_cert(BIO_new_file(path, "r"), key);
}

bool pki_save_cert(const pki_t *k, EVP_PKEY *key, const uint8_t *pem, size_t n, const char **why) {
    if (n > FILE_MAX_BYTES || !good_cert(BIO_new_mem_buf(pem, (int)n), key)) {
        *why = "the reflector sent a certificate that is not ours";
        return false;
    }
    if (write_file(k, k->call, ".crt", pem, n)) return true;
    *why = "our certificate cannot be kept";
    return false;
}

bool pki_ca(const pki_t *k, char *path) {
    path_of(path, k, NODE_CA_FILE, "");
    return access(path, R_OK) == 0;
}

void pki_ca_stays(const pki_t *k) {
    char path[PKI_PATH];

    path_of(path, k, NODE_CA_OFFERED, "");
    unlink(path);
}

/* The kept bundle's bytes, to free() */
static uint8_t *read_ca(const pki_t *k, size_t *n) {
    char     path[PKI_PATH];
    FILE    *f = pki_ca(k, path) ? fopen(path, "re") : NULL;
    uint8_t *p = f ? malloc(FILE_MAX_BYTES) : NULL;

    *n = p ? fread(p, 1, FILE_MAX_BYTES, f) : 0;
    if (f) fclose(f);
    return p;
}

bool pki_ca_is(const pki_t *k, const uint8_t *sha256, size_t n) {
    uint8_t  md[EVP_MAX_MD_SIZE];
    unsigned len = 0;
    size_t   size;
    uint8_t *p  = read_ca(k, &size);
    bool     ok = p && EVP_Digest(p, size, md, &len, EVP_sha256(), NULL) == 1 && len == n && !memcmp(md, sha256, n);

    free(p);
    return ok;
}

bool pki_save_ca(const pki_t *k, const uint8_t *pem, size_t n) {
    BIO     *b = BIO_new_mem_buf(pem, (int)n);
    X509    *x = b ? PEM_read_bio_X509(b, NULL, NULL, NULL) : NULL;
    bool     cert = x != NULL;
    char     path[PKI_PATH];
    size_t   size;
    uint8_t *p;
    bool     same;

    X509_free(x);
    BIO_free(b);
    ERR_clear_error();
    if (!cert || n > FILE_MAX_BYTES) return false;
    if (!pki_ca(k, path)) return write_file(k, NODE_CA_FILE, "", pem, n);
    p    = read_ca(k, &size);
    same = p && size == n && !memcmp(p, pem, n);
    free(p);
    return same || write_file(k, NODE_CA_OFFERED, "", pem, n);
}
