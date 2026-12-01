/*
 * ascon_aead.c -- Ascon-AEAD128 (NIST SP 800-232), see ascon_aead.h
 *
 * State: five 64-bit words x0..x4. Bytes are loaded little-endian (SP 800-232). Rate 16 bytes (x0, x1).
 *   init      x = IV || K || N, p12, then x3, x4 ^= K
 *   AD        only when adlen > 0: 16-byte blocks, last block padded with 0x01, p8 after each block.
 *             Then the domain separation bit x4 ^= 1 << 63, also when there is no AD
 *   text      16-byte blocks with p8 in between, last block (0..15 bytes) padded with 0x01, no p8 after it
 *   final     x2, x3 ^= K, p12, tag = (x3 ^ K0) || (x4 ^ K1)
 * Checked against the known-answer file of the Ascon team (fw/hal/test/ascon_host_test.c).
 * Size on rv32i: the state is kept as ten 32-bit words, word k of the spec is w[2k] (low) and w[2k+1]
 * (high), and only the permutation works on 64-bit values. The data goes through the rate one byte at a
 * time (get_byte, xor_byte, set_byte). Slower than whole words, but every path shares the same few
 * helpers and no 64-bit shift by a variable is needed, which keeps the code small in the 8 KB Secure ROM.
 */
#include "ascon_aead.h"

#define ASCON_IV  0x00001000808C0001ull     /* Ascon-AEAD128: 8-round p for the data, 128-bit rate */

typedef struct {
    uint32_t w[10];
} ascon_state_t;

static uint64_t ror64(uint64_t v, unsigned n)
{
    return (v >> n) | (v << (64u - n));
}

static uint64_t get64(const ascon_state_t *s, unsigned k)
{
    return ((uint64_t)s->w[2u * k + 1u] << 32) | s->w[2u * k];
}

static void put64(ascon_state_t *s, unsigned k, uint64_t v)
{
    s->w[2u * k] = (uint32_t)v;
    s->w[2u * k + 1u] = (uint32_t)(v >> 32);
}

static void ascon_permute(ascon_state_t *s, unsigned first)
{
    uint64_t x0 = get64(s, 0u);
    uint64_t x1 = get64(s, 1u);
    uint64_t x2 = get64(s, 2u);
    uint64_t x3 = get64(s, 3u);
    uint64_t x4 = get64(s, 4u);
    uint64_t t0, t1, t2, t3, t4;
    unsigned r;

    /* Round constant of round r: 0xF0, 0xE1, ... 0x4B = ((15 - r) << 4) | r. p12 runs rounds 0..11,
     * p8 rounds 4..11. Computed, not a table, so the code has no .rodata */
    for (r = first; r < 12u; r++) {
        x2 ^= (uint64_t)(((15u - r) << 4) | r);
        /* substitution layer, 5-bit S-box in bitsliced form */
        x0 ^= x4;
        x4 ^= x3;
        x2 ^= x1;
        t0 = ~x0 & x1;
        t1 = ~x1 & x2;
        t2 = ~x2 & x3;
        t3 = ~x3 & x4;
        t4 = ~x4 & x0;
        x0 ^= t1;
        x1 ^= t2;
        x2 ^= t3;
        x3 ^= t4;
        x4 ^= t0;
        x1 ^= x0;
        x0 ^= x4;
        x3 ^= x2;
        x2 = ~x2;
        /* linear layer */
        x0 ^= ror64(x0, 19) ^ ror64(x0, 28);
        x1 ^= ror64(x1, 61) ^ ror64(x1, 39);
        x2 ^= ror64(x2, 1) ^ ror64(x2, 6);
        x3 ^= ror64(x3, 10) ^ ror64(x3, 17);
        x4 ^= ror64(x4, 7) ^ ror64(x4, 41);
    }
    put64(s, 0u, x0);
    put64(s, 1u, x1);
    put64(s, 2u, x2);
    put64(s, 3u, x3);
    put64(s, 4u, x4);
}

#define P12(s)  ascon_permute((s), 0u)
#define P8(s)   ascon_permute((s), 4u)

/* 4 bytes, little-endian */
static uint32_t load32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void store32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* Byte i (0..15) of the rate x0 || x1, little-endian: w[0..3] */
static uint8_t get_byte(const ascon_state_t *s, uint32_t i)
{
    return (uint8_t)(s->w[i >> 2] >> (8u * (i & 3u)));
}

static void xor_byte(ascon_state_t *s, uint32_t i, uint8_t b)
{
    s->w[i >> 2] ^= (uint32_t)b << (8u * (i & 3u));
}

static void set_byte(ascon_state_t *s, uint32_t i, uint8_t b)
{
    uint32_t sh = 8u * (i & 3u);

    s->w[i >> 2] = (s->w[i >> 2] & ~(0xFFu << sh)) | ((uint32_t)b << sh);
}

static void ascon_wipe(ascon_state_t *s)
{
    volatile uint32_t *w = s->w;
    unsigned i;

    for (i = 0u; i < 10u; i++)
        w[i] = 0u;
}

static void ascon_init(ascon_state_t *s, const uint8_t *nonce, const uint8_t *key, const uint8_t *ad,
                       uint32_t adlen)
{
    uint32_t i;

    put64(s, 0u, ASCON_IV);
    for (i = 0u; i < 4u; i++) {
        s->w[2u + i] = load32(key + 4u * i);      /* x1 = K0, x2 = K1 */
        s->w[6u + i] = load32(nonce + 4u * i);    /* x3 = N0, x4 = N1 */
    }
    P12(s);
    for (i = 0u; i < 4u; i++)
        s->w[6u + i] ^= load32(key + 4u * i);     /* x3 ^= K0, x4 ^= K1 */

    if (adlen != 0u) {
        while (adlen >= 16u) {
            for (i = 0u; i < 16u; i++)
                xor_byte(s, i, ad[i]);
            P8(s);
            ad += 16;
            adlen -= 16u;
        }
        for (i = 0u; i < adlen; i++)
            xor_byte(s, i, ad[i]);
        xor_byte(s, adlen, 0x01u);
        P8(s);
    }
    s->w[9] ^= 0x80000000u;                       /* x4 ^= 1 << 63 */
}

static void ascon_final(ascon_state_t *s, const uint8_t *key, uint8_t *tag)
{
    uint32_t i;

    for (i = 0u; i < 4u; i++)
        s->w[4u + i] ^= load32(key + 4u * i);     /* x2 ^= K0, x3 ^= K1 */
    P12(s);
    for (i = 0u; i < 4u; i++)
        store32(tag + 4u * i, s->w[6u + i] ^ load32(key + 4u * i));   /* (x3 ^ K0) || (x4 ^ K1) */
}

static int params_ok(const void *out, const void *in, uint32_t len, const uint8_t *ad, uint32_t adlen,
                     const uint8_t *tag, const uint8_t *nonce, const uint8_t *key)
{
    if (tag == 0 || nonce == 0 || key == 0)
        return 0;
    if (len != 0u && (out == 0 || in == 0))
        return 0;
    if (adlen != 0u && ad == 0)
        return 0;
    return 1;
}

ascon_status_t ascon_aead128_encrypt(uint8_t *c, uint8_t tag[ASCON_TAG_SIZE],
                                     const uint8_t *m, uint32_t len,
                                     const uint8_t *ad, uint32_t adlen,
                                     const uint8_t nonce[ASCON_NONCE_SIZE], const uint8_t key[ASCON_KEY_SIZE])
{
    ascon_state_t s;
    uint32_t i;

    if (!params_ok(c, m, len, ad, adlen, tag, nonce, key))
        return ASCON_ERR_PARAM;
    ascon_init(&s, nonce, key, ad, adlen);

    while (len >= 16u) {
        for (i = 0u; i < 16u; i++) {
            xor_byte(&s, i, m[i]);
            c[i] = get_byte(&s, i);
        }
        P8(&s);
        m += 16;
        c += 16;
        len -= 16u;
    }
    for (i = 0u; i < len; i++) {
        xor_byte(&s, i, m[i]);
        c[i] = get_byte(&s, i);
    }
    xor_byte(&s, len, 0x01u);

    ascon_final(&s, key, tag);
    ascon_wipe(&s);
    return ASCON_OK;
}

ascon_status_t ascon_aead128_decrypt(uint8_t *m, const uint8_t *c, uint32_t len,
                                     const uint8_t tag[ASCON_TAG_SIZE],
                                     const uint8_t *ad, uint32_t adlen,
                                     const uint8_t nonce[ASCON_NONCE_SIZE], const uint8_t key[ASCON_KEY_SIZE])
{
    ascon_state_t s;
    uint8_t t[ASCON_TAG_SIZE];
    uint8_t diff = 0u;
    uint8_t *m0 = m;
    uint32_t len0 = len;
    uint8_t cb;
    uint32_t i;

    if (!params_ok(m, c, len, ad, adlen, tag, nonce, key))
        return ASCON_ERR_PARAM;
    ascon_init(&s, nonce, key, ad, adlen);

    /* Each ciphertext byte is read before the plaintext byte is written, so m may equal c */
    while (len >= 16u) {
        for (i = 0u; i < 16u; i++) {
            cb = c[i];
            m[i] = (uint8_t)(get_byte(&s, i) ^ cb);
            set_byte(&s, i, cb);
        }
        P8(&s);
        m += 16;
        c += 16;
        len -= 16u;
    }
    for (i = 0u; i < len; i++) {
        cb = c[i];
        m[i] = (uint8_t)(get_byte(&s, i) ^ cb);
        set_byte(&s, i, cb);
    }
    xor_byte(&s, len, 0x01u);

    ascon_final(&s, key, t);
    ascon_wipe(&s);
    for (i = 0u; i < ASCON_TAG_SIZE; i++)
        diff |= (uint8_t)(t[i] ^ tag[i]);           /* constant time */
    for (i = 0u; i < ASCON_TAG_SIZE; i++)
        ((volatile uint8_t *)t)[i] = 0u;
    if (diff != 0u) {
        for (i = 0u; i < len0; i++)
            ((volatile uint8_t *)m0)[i] = 0u;
        return ASCON_ERR_TAG;
    }
    return ASCON_OK;
}
