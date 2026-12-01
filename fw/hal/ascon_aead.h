/*
 * ascon_aead.h -- Ascon-AEAD128 (NIST SP 800-232) in software for the Secure core (P-36)
 *
 * Authenticated encryption for the data the Normal world sends through the Mailbox. The key stays in the
 * Secure world. 128-bit key, 128-bit nonce, 128-bit tag. The nonce must never repeat for the same key.
 *
 *     ascon_aead128_encrypt(c, tag, m, len, ad, adlen, nonce, key);
 *     if (ascon_aead128_decrypt(m, c, len, tag, ad, adlen, nonce, key) != ASCON_OK) reject();
 *
 * Plain C (state in 32-bit words, permutation on 64-bit values), no hardware block and no libc,
 * so it builds for rv32i and on the host.
 * c and m may be the same buffer (in place). On a tag mismatch decrypt clears m, so no unverified
 * plaintext is left behind. The internal state is cleared before every return.
 * The Mailbox protocol that uses it (I-10) is in mbox_proto.h and fw/secure_boot/mbox_service.c.
 */
#ifndef ASCON_AEAD_H
#define ASCON_AEAD_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ASCON_KEY_SIZE    16u
#define ASCON_NONCE_SIZE  16u
#define ASCON_TAG_SIZE    16u

typedef enum {
    ASCON_OK        =  0,
    ASCON_ERR_PARAM = -1,   /* NULL pointer with a non-zero length, or a NULL key, nonce or tag */
    ASCON_ERR_TAG   = -2    /* decrypt: the tag does not match, m has been cleared */
} ascon_status_t;

ascon_status_t ascon_aead128_encrypt(uint8_t *c, uint8_t tag[ASCON_TAG_SIZE],
                                     const uint8_t *m, uint32_t len,
                                     const uint8_t *ad, uint32_t adlen,
                                     const uint8_t nonce[ASCON_NONCE_SIZE], const uint8_t key[ASCON_KEY_SIZE]);

ascon_status_t ascon_aead128_decrypt(uint8_t *m, const uint8_t *c, uint32_t len,
                                     const uint8_t tag[ASCON_TAG_SIZE],
                                     const uint8_t *ad, uint32_t adlen,
                                     const uint8_t nonce[ASCON_NONCE_SIZE], const uint8_t key[ASCON_KEY_SIZE]);

#ifdef __cplusplus
}
#endif
#endif /* ASCON_AEAD_H */
