/*
 * hmac_sha256.h -- HMAC-SHA256 (RFC 2104, FIPS 198-1) on top of the SHA-256 HAL (P-35)
 *
 * The Secure firmware checks the Normal firmware image with a key kept in the Secure ROM:
 *     if (hmac_sha256(key, 32, image, len, tag) != SHA256_OK) fail();
 *     if (sha256_compare(tag, expected_tag, 32) != 0) fail();
 *
 * It drives the same SHA-256 accelerator as the SHA-256 HAL, so only one hash or HMAC session can be
 * open at a time. Every error closes the session (sha256_abort) and wipes the key material in ctx.
 * The key copy and the pads live in the caller's ctx: keep ctx in Secure RAM and call hmac_sha256_wipe()
 * if a session is dropped without hmac_sha256_final().
 */
#ifndef HMAC_SHA256_H
#define HMAC_SHA256_H

#include <stdint.h>
#include "sha256_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HMAC_SHA256_TAG_SIZE  SHA256_DIGEST_SIZE

typedef struct {
    sha256_ctx_t sha;                       /* Inner hash, then outer hash               */
    uint8_t      k0[SHA256_BLOCK_SIZE];     /* Key padded (or hashed) to one block      */
    uint32_t     state;                     /* Internal: session state                   */
} hmac_sha256_ctx_t;

/* Streaming API: init with the key, feed the message in any number of pieces, final gives the tag. */
sha256_status_t hmac_sha256_init(hmac_sha256_ctx_t *ctx, const uint8_t *key, uint32_t key_len);
sha256_status_t hmac_sha256_update(hmac_sha256_ctx_t *ctx, const void *data, uint32_t len);
sha256_status_t hmac_sha256_final(hmac_sha256_ctx_t *ctx, uint8_t tag[HMAC_SHA256_TAG_SIZE]);

/* Close an open session and clear the key material. Safe to call more than once. */
void hmac_sha256_wipe(hmac_sha256_ctx_t *ctx);

/* One-shot API. key_len may be 0 or longer than one block (the key is then hashed first). */
sha256_status_t hmac_sha256(const uint8_t *key, uint32_t key_len, const void *data, uint32_t len,
                            uint8_t tag[HMAC_SHA256_TAG_SIZE]);

#ifdef __cplusplus
}
#endif
#endif /* HMAC_SHA256_H */
