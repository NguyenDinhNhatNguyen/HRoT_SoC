/* HMAC-SHA256 unit test on the host (P-35): RFC 4231 vectors, streaming in odd pieces, error paths.
 * Runs on the behavioural model of the SHA-256 peripheral (sha256_mock), like hal_host_test.
 *   make -C fw/hal/test hmac_host_test && ./hmac_host_test  */
#include "hmac_sha256.h"
#include "sha256_mock.h"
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

static void unhex(const char *s, uint8_t *out)
{
    for (int i = 0; i < 32; i++) {
        unsigned v;
        sscanf(s + 2 * i, "%2x", &v);
        out[i] = (uint8_t)v;
    }
}

typedef struct {
    const char *name;
    uint8_t     key_byte;   /* key = key_len bytes of key_byte, unless key_seq is set */
    int         key_seq;    /* 1: key = 0x01, 0x02, ..., key_len */
    uint32_t    key_len;
    const char *msg;        /* message text, or NULL for msg_len bytes of msg_byte */
    uint8_t     msg_byte;
    uint32_t    msg_len;
    const char *tag;
} vec_t;

static const vec_t VEC[] = {
    { "RFC 4231 case 1", 0x0b, 0, 20, "Hi There", 0, 0,
      "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7" },
    { "RFC 4231 case 2", 0, 0, 0, "what do ya want for nothing?", 0, 0,
      "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843" },
    { "RFC 4231 case 3", 0xaa, 0, 20, NULL, 0xdd, 50,
      "773ea91e36800e46854db8ebd09181a72959098b3ef8c122d9635514ced565fe" },
    { "RFC 4231 case 4", 0, 1, 25, NULL, 0xcd, 50,
      "82558a389a443c0ea4cc819899f2083a85f0faa3e578f8077a2e3ff46729665b" },
    { "RFC 4231 case 6", 0xaa, 0, 131, "Test Using Larger Than Block-Size Key - Hash Key First", 0, 0,
      "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54" },
    { "RFC 4231 case 7", 0xaa, 0, 131,
      "This is a test using a larger than block-size key and a larger than block-size data. "
      "The key needs to be hashed before being used by the HMAC algorithm.", 0, 0,
      "9b09ffa71b942fcb27635fbcd5b0e944bfdc63644f0713938a7f51535c3a35e2" },
    { "64-byte key, empty message", 0x55, 0, 64, "", 0, 0,
      "f99498df28ffa785b346be1094a70e34061233873ea902db833004b513fdf3f5" },
    { "empty key", 0, 0, 0, "abc", 0, 0,
      "fd7adb152c05ef80dccf50a1fa4c05d5a3ec6da95575fc312ae7c5d091836351" },
};

static void build(const vec_t *v, uint8_t *key, uint8_t *msg, uint32_t *msg_len)
{
    for (uint32_t i = 0; i < v->key_len; i++)
        key[i] = v->key_seq ? (uint8_t)(i + 1u) : v->key_byte;
    if (v->msg != NULL) {
        *msg_len = (uint32_t)strlen(v->msg);
        memcpy(msg, v->msg, *msg_len);
    } else {
        *msg_len = v->msg_len;
        memset(msg, v->msg_byte, v->msg_len);
    }
}

/* T1: one-shot and streaming against the vectors */
static void t_vectors(void)
{
    printf("[T1] vectors, one-shot and streaming\n");
    for (unsigned n = 0; n < sizeof(VEC) / sizeof(VEC[0]); n++) {
        const vec_t *v = &VEC[n];
        uint8_t key[200];
        uint8_t msg[200];
        uint8_t want[32];
        uint8_t tag[32];
        uint32_t key_len = v->key_len;
        uint32_t msg_len = 0;
        build(v, key, msg, &msg_len);
        if (strcmp(v->name, "RFC 4231 case 2") == 0) {
            memcpy(key, "Jefe", 4);
            key_len = 4;
        }
        unhex(v->tag, want);

        sha256_mock_reset();
        CHECK(hmac_sha256(key, key_len, msg, msg_len, tag) == SHA256_OK, "%s: one-shot status", v->name);
        CHECK(memcmp(tag, want, 32) == 0, "%s: one-shot tag", v->name);

        /* Streaming in pieces of 1, 7 and 13 bytes, rotating */
        hmac_sha256_ctx_t c;
        static const uint32_t step[3] = {1u, 7u, 13u};
        uint32_t off = 0;
        int ok = 1;
        sha256_mock_reset();
        CHECK(hmac_sha256_init(&c, key, key_len) == SHA256_OK, "%s: init", v->name);
        for (unsigned k = 0; off < msg_len; k++) {
            uint32_t len = step[k % 3u];
            if (len > msg_len - off)
                len = msg_len - off;
            if (hmac_sha256_update(&c, msg + off, len) != SHA256_OK)
                ok = 0;
            off += len;
        }
        CHECK(ok, "%s: update", v->name);
        memset(tag, 0, 32);
        CHECK(hmac_sha256_final(&c, tag) == SHA256_OK, "%s: final", v->name);
        CHECK(memcmp(tag, want, 32) == 0, "%s: streaming tag", v->name);
        CHECK(c.state == 0u, "%s: session closed after final", v->name);
    }
}

/* T2: the key material is gone after final and after an error */
static void t_wipe(void)
{
    hmac_sha256_ctx_t c;
    uint8_t key[32];
    uint8_t tag[32];
    int k0_zero = 1;
    printf("[T2] key wipe\n");
    memset(key, 0xA5, sizeof(key));
    sha256_mock_reset();
    CHECK(hmac_sha256_init(&c, key, 32) == SHA256_OK, "init");
    CHECK(hmac_sha256_update(&c, "data", 4) == SHA256_OK, "update");
    CHECK(hmac_sha256_final(&c, tag) == SHA256_OK, "final");
    for (int i = 0; i < 64; i++)
        if (c.k0[i] != 0u)
            k0_zero = 0;
    CHECK(k0_zero, "k0 cleared after final");

    sha256_mock_reset();
    g_mock.never_done = 1;                 /* the accelerator never finishes */
    CHECK(hmac_sha256_init(&c, key, 32) != SHA256_OK || hmac_sha256_final(&c, tag) != SHA256_OK,
          "timeout reported");
    k0_zero = 1;
    for (int i = 0; i < 64; i++)
        if (c.k0[i] != 0u)
            k0_zero = 0;
    CHECK(k0_zero, "k0 cleared after an error");
}

/* T3: call order and parameters */
static void t_misuse(void)
{
    hmac_sha256_ctx_t c;
    uint8_t tag[32];
    printf("[T3] misuse\n");
    sha256_mock_reset();
    memset(&c, 0, sizeof(c));
    CHECK(hmac_sha256_update(&c, "x", 1) == SHA256_ERR_STATE, "update before init");
    CHECK(hmac_sha256_final(&c, tag) == SHA256_ERR_STATE, "final before init");
    CHECK(hmac_sha256_init(NULL, (const uint8_t *)"k", 1) == SHA256_ERR_PARAM, "NULL ctx");
    CHECK(hmac_sha256_init(&c, NULL, 4) == SHA256_ERR_PARAM, "NULL key with a length");
    CHECK(hmac_sha256((const uint8_t *)"k", 1, NULL, 4, tag) == SHA256_ERR_PARAM, "NULL data with a length");
    CHECK(hmac_sha256((const uint8_t *)"k", 1, "x", 1, NULL) == SHA256_ERR_PARAM, "NULL tag");

    sha256_mock_reset();
    CHECK(hmac_sha256_init(&c, (const uint8_t *)"k", 1) == SHA256_OK, "init");
    CHECK(hmac_sha256_final(&c, tag) == SHA256_OK, "final");
    CHECK(hmac_sha256_update(&c, "x", 1) == SHA256_ERR_STATE, "update after final");

    /* A second session cannot open while one is running on the same accelerator */
    hmac_sha256_ctx_t d;
    sha256_mock_reset();
    CHECK(hmac_sha256_init(&c, (const uint8_t *)"k", 1) == SHA256_OK, "first session");
    CHECK(hmac_sha256_init(&d, (const uint8_t *)"k", 1) != SHA256_OK, "second session refused");
    hmac_sha256_wipe(&c);
    CHECK(hmac_sha256_init(&d, (const uint8_t *)"k", 1) == SHA256_OK, "new session after wipe");
    hmac_sha256_wipe(&d);

    /* A corrupted accelerator gives a wrong tag, the compare catches it */
    uint8_t want[32];
    unhex(VEC[0].tag, want);
    uint8_t key[20];
    memset(key, 0x0b, sizeof(key));
    sha256_mock_reset();
    g_mock.corrupt_hash = 1;
    CHECK(hmac_sha256(key, 20, "Hi There", 8, tag) == SHA256_OK, "run on a corrupted accelerator");
    CHECK(sha256_compare(tag, want, 32) != 0, "corrupted tag rejected by sha256_compare");
}

int main(void)
{
    t_vectors();
    t_wipe();
    t_misuse();
    printf("SUMMARY HMAC: PASS = %d | FAIL = %d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
