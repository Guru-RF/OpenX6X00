/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  x6100-svxnode - the encrypted UDP. See udpcrypt.h.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */
#include "udpcrypt.h"

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <string.h>

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

bool uc_init(udpcrypt_t *u) {
    memset(u, 0, sizeof(*u));
    return RAND_bytes(u->iv_rand, sizeof(u->iv_rand)) == 1 && RAND_bytes(u->key, sizeof(u->key)) == 1;
}

bool uc_start(udpcrypt_t *u, uint16_t client_id, const uint8_t *body, size_t n) {
    u->client_id = client_id;
    memset(u->rx_iv, 0, sizeof(u->rx_iv));
    if (n == 0) {
        memcpy(u->rx_iv, u->iv_rand, sizeof(u->iv_rand));
        memcpy(u->rx_key, u->key, sizeof(u->rx_key));
        return client_id != 0;
    }
    if (n < 4 + WIRE_KEY) return false;
    memcpy(u->rx_iv, body, 4);
    memcpy(u->rx_key, body + 4, WIRE_KEY);
    return true;
}

size_t uc_seal(udpcrypt_t *u, const uint8_t *msg, size_t n, uint8_t *out) {
    uint8_t         iv[UC_IV];
    size_t          aad = u->tx_next == 0 ? 6 : 4;
    int             k = 0, end = 0;
    bool            ok;
    EVP_CIPHER_CTX *c;

    if (u->tx_over || n == 0 || aad + UC_TAG + n > UC_MAX) return 0;
    memcpy(iv, u->iv_rand, WIRE_IV_RAND);
    iv[6] = (uint8_t)(u->client_id >> 8);
    iv[7] = (uint8_t)u->client_id;
    put32(iv + 8, u->tx_next);
    memcpy(out, iv + 8, 4);
    if (aad == 6) memcpy(out + 4, iv + 6, 2);       /* the first datagram tells the reflector whose they are */

    if (!(c = EVP_CIPHER_CTX_new())) return 0;
    ok = EVP_EncryptInit_ex(c, EVP_aes_128_gcm(), NULL, NULL, NULL) == 1 &&
         EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_IVLEN, UC_IV, NULL) == 1 &&
         EVP_EncryptInit_ex(c, NULL, NULL, u->key, iv) == 1 && EVP_EncryptUpdate(c, NULL, &k, out, (int)aad) == 1 &&
         EVP_EncryptUpdate(c, out + aad + UC_TAG, &k, msg, (int)n) == 1 && (size_t)k == n &&
         EVP_EncryptFinal_ex(c, out + aad + UC_TAG + k, &end) == 1 &&
         EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, UC_TAG, out + aad) == 1;
    EVP_CIPHER_CTX_free(c);

    /* A counter is used once, whatever became of it */
    if (++u->tx_next == 0) u->tx_over = true;
    return ok ? aad + UC_TAG + n : 0;
}

size_t uc_open(udpcrypt_t *u, const uint8_t *p, size_t n, uint8_t *out, uint32_t *lost) {
    uint8_t         iv[UC_IV], tag[UC_TAG];
    int             k = 0, end = 0;
    bool            ok;
    uint32_t        counter;
    EVP_CIPHER_CTX *c;

    if (n <= 4 + UC_TAG || n > UC_MAX) return 0;
    memcpy(iv, u->rx_iv, sizeof(u->rx_iv));
    memcpy(iv + 8, p, 4);
    memcpy(tag, p + 4, UC_TAG);

    if (!(c = EVP_CIPHER_CTX_new())) return 0;
    ok = EVP_DecryptInit_ex(c, EVP_aes_128_gcm(), NULL, NULL, NULL) == 1 &&
         EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_IVLEN, UC_IV, NULL) == 1 &&
         EVP_DecryptInit_ex(c, NULL, NULL, u->rx_key, iv) == 1 && EVP_DecryptUpdate(c, NULL, &k, p, 4) == 1 &&
         EVP_DecryptUpdate(c, out, &k, p + 4 + UC_TAG, (int)(n - 4 - UC_TAG)) == 1 &&
         EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, UC_TAG, tag) == 1 && EVP_DecryptFinal_ex(c, out + k, &end) == 1;
    EVP_CIPHER_CTX_free(c);
    if (!ok) return 0;

    /* Looked at once it is known to be the reflector's: a forged counter must not shut out the real ones */
    counter = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    if (counter < u->rx_next || counter == UINT32_MAX) return 0;
    *lost      = counter - u->rx_next;
    u->rx_next = counter + 1;
    return (size_t)k;
}
