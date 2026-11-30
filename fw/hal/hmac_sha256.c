/*
 * hmac_sha256.c -- HMAC-SHA256 (RFC 2104, FIPS 198-1) on top of the SHA-256 HAL (P-35)
 *
 *   HMAC(K, m) = H((K0 ^ opad) || H((K0 ^ ipad) || m))
 *   K0 = K padded with zeros to 64 bytes, or H(K) padded when K is longer than 64 bytes
 *
 * Freestanding: no libc, so the copy and clear loops are written out. The clear uses a volatile
 * pointer so the compiler cannot drop it.
 */
#include "hmac_sha256.h"

#define HMAC_IPAD       0x36u
#define HMAC_OPAD       0x5Cu

#define HMAC_ST_IDLE    0u
#define HMAC_ST_INNER   0x484D4931u   /* "HMI1": inner hash open, update allowed */
#define HMAC_ST_ERROR   0x484D4545u   /* "HMEE": a call failed, only wipe or a new init is allowed */

static void hmac_clear(void *p, uint32_t len)
{
    volatile uint8_t *b = (volatile uint8_t *)p;
    for (uint32_t i = 0; i < len; i++)
        b[i] = 0u;
}

void hmac_sha256_wipe(hmac_sha256_ctx_t *ctx)
{
    if (ctx == 0)
        return;
    sha256_abort(&ctx->sha);
    hmac_clear(ctx->k0, SHA256_BLOCK_SIZE);
    hmac_clear(&ctx->sha, (uint32_t)sizeof(ctx->sha));
    ctx->state = HMAC_ST_IDLE;
}

static sha256_status_t hmac_fail(hmac_sha256_ctx_t *ctx, sha256_status_t st)
{
    hmac_sha256_wipe(ctx);
    ctx->state = HMAC_ST_ERROR;
    return st;
}

/* Feed K0 ^ pad as the first block of a new hash */
static sha256_status_t hmac_start(hmac_sha256_ctx_t *ctx, uint8_t pad)
{
    uint8_t blk[SHA256_BLOCK_SIZE];
    sha256_status_t st = sha256_init(&ctx->sha);
    if (st != SHA256_OK)
        return st;
    for (uint32_t i = 0; i < SHA256_BLOCK_SIZE; i++)
        blk[i] = (uint8_t)(ctx->k0[i] ^ pad);
    st = sha256_update(&ctx->sha, blk, SHA256_BLOCK_SIZE);
    hmac_clear(blk, SHA256_BLOCK_SIZE);
    return st;
}

sha256_status_t hmac_sha256_init(hmac_sha256_ctx_t *ctx, const uint8_t *key, uint32_t key_len)
{
    sha256_status_t st;
    if (ctx == 0)
        return SHA256_ERR_PARAM;
    if (key == 0 && key_len != 0u) {
        ctx->state = HMAC_ST_ERROR;
        return SHA256_ERR_PARAM;
    }
    hmac_clear(ctx->k0, SHA256_BLOCK_SIZE);
    if (key_len > SHA256_BLOCK_SIZE) {
        st = sha256_digest(key, key_len, ctx->k0);    /* K0 = H(K) || zeros */
        if (st != SHA256_OK)
            return hmac_fail(ctx, st);
    } else {
        for (uint32_t i = 0; i < key_len; i++)
            ctx->k0[i] = key[i];
    }
    st = hmac_start(ctx, HMAC_IPAD);
    if (st != SHA256_OK)
        return hmac_fail(ctx, st);
    ctx->state = HMAC_ST_INNER;
    return SHA256_OK;
}

sha256_status_t hmac_sha256_update(hmac_sha256_ctx_t *ctx, const void *data, uint32_t len)
{
    sha256_status_t st;
    if (ctx == 0)
        return SHA256_ERR_PARAM;
    if (ctx->state != HMAC_ST_INNER)
        return SHA256_ERR_STATE;
    st = sha256_update(&ctx->sha, data, len);
    if (st != SHA256_OK)
        return hmac_fail(ctx, st);
    return SHA256_OK;
}

sha256_status_t hmac_sha256_final(hmac_sha256_ctx_t *ctx, uint8_t tag[HMAC_SHA256_TAG_SIZE])
{
    uint8_t inner[SHA256_DIGEST_SIZE];
    sha256_status_t st;
    if (ctx == 0)
        return SHA256_ERR_PARAM;
    if (ctx->state != HMAC_ST_INNER)
        return SHA256_ERR_STATE;
    if (tag == 0)
        return hmac_fail(ctx, SHA256_ERR_PARAM);
    st = sha256_final(&ctx->sha, inner);
    if (st == SHA256_OK)
        st = hmac_start(ctx, HMAC_OPAD);
    if (st == SHA256_OK)
        st = sha256_update(&ctx->sha, inner, SHA256_DIGEST_SIZE);
    if (st == SHA256_OK)
        st = sha256_final(&ctx->sha, tag);
    hmac_clear(inner, SHA256_DIGEST_SIZE);
    if (st != SHA256_OK)
        return hmac_fail(ctx, st);
    hmac_sha256_wipe(ctx);
    return SHA256_OK;
}

sha256_status_t hmac_sha256(const uint8_t *key, uint32_t key_len, const void *data, uint32_t len,
                            uint8_t tag[HMAC_SHA256_TAG_SIZE])
{
    hmac_sha256_ctx_t ctx;
    sha256_status_t st;
    if (tag == 0 || (data == 0 && len != 0u))
        return SHA256_ERR_PARAM;
    st = hmac_sha256_init(&ctx, key, key_len);
    if (st == SHA256_OK)
        st = hmac_sha256_update(&ctx, data, len);
    if (st == SHA256_OK)
        st = hmac_sha256_final(&ctx, tag);
    hmac_sha256_wipe(&ctx);
    return st;
}
