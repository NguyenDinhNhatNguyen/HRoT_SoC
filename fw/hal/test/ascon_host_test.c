/* Ascon-AEAD128 unit test on the host (P-36), fw/hal/ascon_aead.c.
 *  - 12 records copied from the known-answer file of the Ascon team, LWC_AEAD_KAT_128_128.txt of
 *    github.com/ascon/ascon-c (crypto_aead/asconaead128), the SP 800-232 version. Every record uses
 *    Key = 00..0F, Nonce = 10..1F, PT = 20 21 22 ... and AD = 30 31 32 ... of the given lengths, and
 *    CT = ciphertext || tag. They cover text of 0, 1, 7, 8, 31, 32 bytes and AD of 0, 1, 5, 16, 17, 32 bytes
 *  - encrypt and decrypt in place, decrypt of every vector
 *  - one bit changed in the ciphertext, the tag, the AD, the nonce or the key: ASCON_ERR_TAG and the
 *    plaintext buffer cleared
 *  - round trip for every length 0..80, parameter errors
 * Prints "ASCON RESULT: PASS|FAIL".
 *   make -C fw/hal/test ascon_host_test && ./ascon_host_test  */
#include "ascon_aead.h"
#include <stdio.h>
#include <string.h>

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (cond) {                                         \
            g_pass++;                                       \
        } else {                                            \
            g_fail++;                                       \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);   \
            printf(__VA_ARGS__);                            \
            printf("\n");                                   \
        }                                                   \
    } while (0)

typedef struct {
    int         count;      /* record number in the KAT file */
    uint32_t    ptlen;
    uint32_t    adlen;
    const char *ct;         /* ciphertext || tag, hex */
} kat_t;

static const kat_t kats[] = {
    {    1,  0,  0, "4F9C278211BEC9316BF68F46EE8B2EC6" },
    {    2,  0,  1, "CCCB674FE18A09A285D6AB11B35675C0" },
    {   17,  0, 16, "E4230CDB8330EE9DC0CFD7C7B346E6DC" },
    {   18,  0, 17, "BD8851CD3AF9847844839A791DD70E8C" },
    {   34,  1,  0, "E8DD576ABA1CD3E6FC704DE02AEDB79588" },
    {   35,  1,  1, "962B8016836C75A7D86866588CA245D886" },
    {  232,  7,  0, "E8C3DEEE246CC5653B4F72D2456EE9DBDA057677A3F87A" },
    {  248,  7, 16, "6373EBB28BE97C81153837F5A24C224CF022089B62DFA6" },
    {  265,  8,  0, "E8C3DEEE246CC5EAE455EF6B33B782A3DD91ED6695373C27" },
    { 1029, 31,  5, "3076658CBA8BF3BB6DCCAA2F1255EE2E7DB6C1FA9B1D1E5F9E590FA4D5BBDC4BDD5E67A4257244E57AB47B406F03D3" },
    { 1057, 32,  0, "E8C3DEEE246CC5EAE3E872313897A2BB6089AA3E15E80307970F2D1F006654C2AAA5FA172CB9F07D07463CEFC7440BC1" },
    { 1089, 32, 32, "CB34D04660A66DBFBE9C856601F5B8AA51A499B55AC8F7FBEFBC331A613EE9CDFD191750A47F211C0A15ED28173D7CAA" },
};

static uint8_t g_key[16];
static uint8_t g_nonce[16];
static uint8_t g_pt[96];
static uint8_t g_ad[96];

static void fill(void)
{
    for (int i = 0; i < 16; i++) {
        g_key[i] = (uint8_t)i;
        g_nonce[i] = (uint8_t)(0x10 + i);
    }
    for (int i = 0; i < 96; i++) {
        g_pt[i] = (uint8_t)(0x20 + i);
        g_ad[i] = (uint8_t)(0x30 + i);
    }
}

static uint32_t unhex(const char *s, uint8_t *out)
{
    uint32_t n = (uint32_t)strlen(s) / 2u;
    for (uint32_t i = 0; i < n; i++) {
        unsigned v;
        sscanf(s + 2 * i, "%2x", &v);
        out[i] = (uint8_t)v;
    }
    return n;
}

static int all_zero(const uint8_t *p, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++)
        if (p[i] != 0u)
            return 0;
    return 1;
}

/* Known answers: encrypt gives CT || tag, decrypt gives the text back, also in place */
static void t_kat(void)
{
    uint8_t want[64], c[48], tag[16], m[48];
    uint32_t n;

    printf("[A1] %u known-answer records\n", (unsigned)(sizeof kats / sizeof kats[0]));
    for (size_t k = 0; k < sizeof kats / sizeof kats[0]; k++) {
        const kat_t *v = &kats[k];
        n = unhex(v->ct, want);
        CHECK(n == v->ptlen + 16u, "Count %d: CT length %u", v->count, n);
        CHECK(ascon_aead128_encrypt(c, tag, g_pt, v->ptlen, g_ad, v->adlen, g_nonce, g_key) == ASCON_OK,
              "Count %d: encrypt status", v->count);
        CHECK(memcmp(c, want, v->ptlen) == 0, "Count %d: ciphertext", v->count);
        CHECK(memcmp(tag, want + v->ptlen, 16) == 0, "Count %d: tag", v->count);
        memset(m, 0xAA, sizeof m);
        CHECK(ascon_aead128_decrypt(m, want, v->ptlen, want + v->ptlen, g_ad, v->adlen, g_nonce, g_key) == ASCON_OK,
              "Count %d: decrypt status", v->count);
        CHECK(memcmp(m, g_pt, v->ptlen) == 0, "Count %d: decrypted text", v->count);
        /* in place both ways */
        memcpy(m, g_pt, v->ptlen);
        ascon_aead128_encrypt(m, tag, m, v->ptlen, g_ad, v->adlen, g_nonce, g_key);
        CHECK(memcmp(m, want, v->ptlen) == 0 && memcmp(tag, want + v->ptlen, 16) == 0,
              "Count %d: in-place encrypt", v->count);
        CHECK(ascon_aead128_decrypt(m, m, v->ptlen, tag, g_ad, v->adlen, g_nonce, g_key) == ASCON_OK &&
              memcmp(m, g_pt, v->ptlen) == 0, "Count %d: in-place decrypt", v->count);
    }
}

/* Any changed bit makes decrypt fail and leaves no plaintext behind */
static void t_forgery(void)
{
    const uint32_t len = 31u, adlen = 5u;
    uint8_t c[32], tag[16], m[32], bad[32], key2[16], nonce2[16];

    printf("[A2] changed ciphertext, tag, AD, nonce or key\n");
    ascon_aead128_encrypt(c, tag, g_pt, len, g_ad, adlen, g_nonce, g_key);
    for (uint32_t bit = 0; bit < 8u * len; bit += 13u) {
        memcpy(bad, c, len);
        bad[bit / 8u] ^= (uint8_t)(1u << (bit % 8u));
        memset(m, 0xAA, sizeof m);
        CHECK(ascon_aead128_decrypt(m, bad, len, tag, g_ad, adlen, g_nonce, g_key) == ASCON_ERR_TAG,
              "ciphertext bit %u accepted", bit);
        CHECK(all_zero(m, len), "plaintext left after a rejected ciphertext, bit %u", bit);
    }
    for (uint32_t bit = 0; bit < 128u; bit += 9u) {
        memcpy(bad, tag, 16);
        bad[bit / 8u] ^= (uint8_t)(1u << (bit % 8u));
        CHECK(ascon_aead128_decrypt(m, c, len, bad, g_ad, adlen, g_nonce, g_key) == ASCON_ERR_TAG,
              "tag bit %u accepted", bit);
    }
    memcpy(bad, g_ad, adlen);
    bad[4] ^= 0x01u;
    CHECK(ascon_aead128_decrypt(m, c, len, tag, bad, adlen, g_nonce, g_key) == ASCON_ERR_TAG, "AD change accepted");
    CHECK(ascon_aead128_decrypt(m, c, len, tag, g_ad, adlen - 1u, g_nonce, g_key) == ASCON_ERR_TAG,
          "shorter AD accepted");
    memcpy(nonce2, g_nonce, 16);
    nonce2[15] ^= 0x80u;
    CHECK(ascon_aead128_decrypt(m, c, len, tag, g_ad, adlen, nonce2, g_key) == ASCON_ERR_TAG, "nonce change accepted");
    memcpy(key2, g_key, 16);
    key2[0] ^= 0x01u;
    CHECK(ascon_aead128_decrypt(m, c, len, tag, g_ad, adlen, g_nonce, key2) == ASCON_ERR_TAG, "key change accepted");
    CHECK(ascon_aead128_decrypt(m, c, len - 1u, tag, g_ad, adlen, g_nonce, g_key) == ASCON_ERR_TAG,
          "truncated ciphertext accepted");
}

/* Every length around the block and word edges goes through and back */
static void t_roundtrip(void)
{
    uint8_t c[96], tag[16], m[96];
    int ok = 1;

    printf("[A3] round trip, text and AD lengths 0..80\n");
    for (uint32_t len = 0; len <= 80u; len++) {
        uint32_t adlen = (len * 7u) % 81u;
        if (ascon_aead128_encrypt(c, tag, g_pt, len, g_ad, adlen, g_nonce, g_key) != ASCON_OK)
            ok = 0;
        memset(m, 0, sizeof m);
        if (ascon_aead128_decrypt(m, c, len, tag, g_ad, adlen, g_nonce, g_key) != ASCON_OK ||
            memcmp(m, g_pt, len) != 0)
            ok = 0;
        if (len > 0u && memcmp(c, g_pt, len) == 0)
            ok = 0;                                  /* the ciphertext must differ from the text */
    }
    CHECK(ok, "round trip failed for some length");
}

static void t_params(void)
{
    uint8_t c[4], tag[16], m[4];

    printf("[A4] parameter errors\n");
    CHECK(ascon_aead128_encrypt(c, NULL, g_pt, 4, NULL, 0, g_nonce, g_key) == ASCON_ERR_PARAM, "NULL tag");
    CHECK(ascon_aead128_encrypt(c, tag, g_pt, 4, NULL, 0, NULL, g_key) == ASCON_ERR_PARAM, "NULL nonce");
    CHECK(ascon_aead128_encrypt(c, tag, g_pt, 4, NULL, 0, g_nonce, NULL) == ASCON_ERR_PARAM, "NULL key");
    CHECK(ascon_aead128_encrypt(NULL, tag, g_pt, 4, NULL, 0, g_nonce, g_key) == ASCON_ERR_PARAM, "NULL output");
    CHECK(ascon_aead128_encrypt(c, tag, g_pt, 4, NULL, 3, g_nonce, g_key) == ASCON_ERR_PARAM, "NULL AD, length 3");
    CHECK(ascon_aead128_decrypt(m, NULL, 4, tag, NULL, 0, g_nonce, g_key) == ASCON_ERR_PARAM, "NULL input");
    CHECK(ascon_aead128_encrypt(NULL, tag, NULL, 0, NULL, 0, g_nonce, g_key) == ASCON_OK, "empty text, no buffers");
}

int main(void)
{
    fill();
    t_kat();
    t_forgery();
    t_roundtrip();
    t_params();
    printf("\nSUMMARY ASCON: PASS = %d | FAIL = %d\n", g_pass, g_fail);
    printf("ASCON RESULT: %s\n", g_fail ? "FAIL" : "PASS");
    return g_fail != 0;
}
