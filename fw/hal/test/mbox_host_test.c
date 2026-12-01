/* Ascon mailbox protocol (I-10, P-36) on the host: the App client (mbp_call, fw/hal/mbox_proto.c) talks to the
 * Secure service (mbox_service_frame, fw/secure_boot/mbox_service.c) through a model of the Mailbox.
 *  - The model keeps one queue per direction. A word the App writes to OUT goes to the Secure IN queue, and
 *    once a whole request frame is queued the model runs the service, like the Secure core woken by its
 *    Mailbox interrupt. The service's reply goes to the App IN queue
 *  - ENCRYPT and DECRYPT round trip, the response checked against ascon_aead128_encrypt with the mailbox key,
 *    nonce prefix and AD of the specification (docs/spec/Mailbox_Ascon_Protocol.md)
 *  - the nonce counter goes up and two encryptions of the same text differ, SEQ is echoed
 *  - changed ciphertext, nonce or tag: STATUS 1 and no plaintext
 *  - LEN 0, 257, DECRYPT of 32 bytes, LEN past the buffer, unknown CMD, a frame cut short (STATUS 4)
 *  - every length 1..256 round trips, words that are not requests are left for the log path
 * Prints "MBOX RESULT: PASS|FAIL". */
#include "mbox_proto.h"
#include "mbox_service.h"
#include "mbox_key.h"
#include "ascon_aead.h"
#include "soc_map.h"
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

/* Mailbox model: q_as = App to Secure, q_sa = Secure to App */
#define QMAX 512u
typedef struct {
    uint32_t w[QMAX];
    uint32_t head;
    uint32_t tail;
} queue_t;

static queue_t q_as;
static queue_t q_sa;
static int     auto_serve = 1;      /* run the service as soon as a whole request is queued */
static int     bad_access = 0;

static uint32_t q_count(const queue_t *q) { return q->tail - q->head; }

static void q_push(queue_t *q, uint32_t w)
{
    if (q_count(q) < QMAX) {
        q->w[q->tail % QMAX] = w;
        q->tail++;
    }
}

static uint32_t q_pop(queue_t *q)
{
    uint32_t w = q->w[q->head % QMAX];
    q->head++;
    return w;
}

static void q_reset(void)
{
    memset(&q_as, 0, sizeof q_as);
    memset(&q_sa, 0, sizeof q_sa);
}

/* Whole request frame waiting at the head of q_as? Then serve it like the woken Secure core would */
static void maybe_serve(void)
{
    uint32_t hdr;
    uint32_t words;

    if (!auto_serve || q_count(&q_as) == 0u)
        return;
    hdr = q_as.w[q_as.head % QMAX];
    if (!mbp_is_request(hdr))
        return;
    words = mbp_len(hdr) > MBP_DATA_MAX ? 0u : (mbp_len(hdr) + 3u) / 4u;
    if (q_count(&q_as) < 1u + words)
        return;
    (void)q_pop(&q_as);
    mbox_service_frame(hdr);
}

uint32_t hal_host_mmio_read32(uintptr_t addr)
{
    switch (addr) {
    case SOC_MAILBOX_BASE + MBOX_STATUS:
        return q_count(&q_as) ? MBOX_ST_IN_FULL : 0u;
    case SOC_MAILBOX_BASE + MBOX_IN:
        return q_count(&q_as) ? q_pop(&q_as) : 0u;
    case APP_MAILBOX_BASE + MBOX_STATUS:
        return q_count(&q_sa) ? MBOX_ST_IN_FULL : 0u;
    case APP_MAILBOX_BASE + MBOX_IN:
        return q_count(&q_sa) ? q_pop(&q_sa) : 0u;
    default:
        bad_access++;
        return 0u;
    }
}

void hal_host_mmio_write32(uintptr_t addr, uint32_t val)
{
    switch (addr) {
    case APP_MAILBOX_BASE + MBOX_OUT:
        q_push(&q_as, val);
        maybe_serve();
        return;
    case SOC_MAILBOX_BASE + MBOX_OUT:
        q_push(&q_sa, val);
        return;
    default:
        bad_access++;
        return;
    }
}

static const uint8_t g_ad[8] = { 'H', 'R', 'o', 'T', '-', 'M', 'B', '1' };

static void fill(uint8_t *p, uint32_t n, uint32_t seed)
{
    for (uint32_t i = 0; i < n; i++)
        p[i] = (uint8_t)(seed + 7u * i);
}

/* Expected ENCRYPT response for nonce counter ctr: nonce || ciphertext || tag */
static void expected(const uint8_t *pt, uint32_t n, uint32_t ctr, uint8_t *exp)
{
    memcpy(exp, mbox_nonce_prefix, 8);
    memset(exp + 8, 0, 8);
    for (uint32_t i = 0; i < 4u; i++)
        exp[8 + i] = (uint8_t)(ctr >> (8u * i));
    ascon_aead128_encrypt(exp + 16, exp + 16 + n, pt, n, g_ad, 8, exp, mbox_key);
}

static uint8_t pt[MBP_TEXT_MAX];
static uint8_t blob[MBP_DATA_MAX + 64];
static uint8_t back[MBP_DATA_MAX + 64];
static uint8_t exp_blob[MBP_DATA_MAX];

/* A1: ENCRYPT then DECRYPT, response against the reference */
static void t_round_trip(void)
{
    uint32_t len = 0;
    uint32_t c0 = mbox_service_count();

    printf("[A1] ENCRYPT and DECRYPT of 20 bytes\n");
    q_reset();
    fill(pt, 20, 0x41);
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 7, pt, 20, blob, sizeof blob, &len, 0) == MBP_ST_OK,
          "ENCRYPT status");
    CHECK(len == 20u + MBP_OVERHEAD, "ENCRYPT LEN %u", len);
    expected(pt, 20, c0, exp_blob);
    CHECK(memcmp(blob, exp_blob, len) == 0, "nonce || ciphertext || tag differs from the reference");
    CHECK(mbox_service_count() == c0 + 1u, "nonce counter %u", mbox_service_count());
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, 8, blob, len, back, sizeof back, &len, 0) == MBP_ST_OK,
          "DECRYPT status");
    CHECK(len == 20u && memcmp(back, pt, 20) == 0, "DECRYPT gives LEN %u, text %s", len,
          memcmp(back, pt, 20) ? "wrong" : "right");
    CHECK(q_count(&q_as) == 0u && q_count(&q_sa) == 0u, "words left: %u to Secure, %u to App",
          q_count(&q_as), q_count(&q_sa));
}

/* A2: the same text twice: new nonce, different ciphertext. SEQ is echoed (checked inside mbp_call) */
static void t_fresh_nonce(void)
{
    uint32_t l1 = 0, l2 = 0;

    printf("[A2] two encryptions of the same text\n");
    q_reset();
    fill(pt, 16, 0x10);
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 0xFE, pt, 16, blob, sizeof blob, &l1, 0) == MBP_ST_OK, "first");
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 0xFF, pt, 16, back, sizeof back, &l2, 0) == MBP_ST_OK, "second");
    CHECK(l1 == l2 && memcmp(blob, back, 16) != 0 && memcmp(blob + 16, back + 16, 16) != 0,
          "nonce and ciphertext must change");
}

/* A3: any changed byte of nonce, ciphertext or tag: STATUS 1, no plaintext, buffer wiped */
static void t_tamper(void)
{
    uint32_t len = 0, rlen = 0;
    static const uint32_t at[] = { 0, 15, 16, 30, 47, 63 };

    printf("[A3] changed nonce, ciphertext, tag\n");
    q_reset();
    fill(pt, 32, 0x77);
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 1, pt, 32, blob, sizeof blob, &len, 0) == MBP_ST_OK, "ENCRYPT");
    for (uint32_t k = 0; k < sizeof at / sizeof at[0]; k++) {
        memcpy(back, blob, len);
        back[at[k]] ^= 0x01u;
        memset(exp_blob, 0xAA, sizeof exp_blob);
        CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, 2, back, len, exp_blob, sizeof exp_blob, &rlen, 0)
              == MBP_ST_TAG, "byte %u changed: not refused", at[k]);
        CHECK(rlen == 0u, "byte %u changed: %u bytes returned", at[k], rlen);
    }
}

/* A4: lengths and commands the service must refuse */
static void t_bad_frames(void)
{
    uint32_t len = 0;

    printf("[A4] bad LEN and CMD\n");
    q_reset();
    fill(blob, MBP_DATA_MAX, 3);
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 1, blob, 0, back, sizeof back, &len, 0) == MBP_ST_LEN, "ENCRYPT 0");
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 1, blob, 257, back, sizeof back, &len, 0) == MBP_ST_LEN,
          "ENCRYPT 257");
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, 1, blob, 32, back, sizeof back, &len, 0) == MBP_ST_LEN,
          "DECRYPT 32");
    CHECK(mbp_call(APP_MAILBOX_BASE, 5, 1, blob, 8, back, sizeof back, &len, 0) == MBP_ST_CMD, "CMD 5");
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 1, blob, MBP_DATA_MAX + 1u, back, sizeof back, &len, 0)
          == MBP_ST_LEN && q_count(&q_as) == 0u, "client must not send LEN 289");
    CHECK(q_count(&q_as) == 0u && q_count(&q_sa) == 0u, "frames fully taken");
    /* LEN past the buffer: refused at once, from the header alone */
    q_reset();
    auto_serve = 0;
    mbox_service_frame(mbp_header(MBP_KIND_REQ, MBP_CMD_ENCRYPT, 9, 0, 0xFFF));
    CHECK(q_count(&q_sa) == 1u && mbp_status(q_sa.w[0]) == MBP_ST_LEN && mbp_seq(q_sa.w[0]) == 9u
          && mbp_len(q_sa.w[0]) == 0u, "LEN 4095 answer %08x", q_sa.w[0]);
    auto_serve = 1;
}

/* A5: a frame whose words stop coming: STATUS 4 after the poll limit */
static void t_timeout(void)
{
    printf("[A5] frame cut short\n");
    q_reset();
    auto_serve = 0;
    q_push(&q_as, 0x11111111u);                 /* 1 of the 3 data words of a 12-byte ENCRYPT */
    mbox_service_frame(mbp_header(MBP_KIND_REQ, MBP_CMD_ENCRYPT, 4, 0, 12));
    CHECK(q_count(&q_sa) == 1u && mbp_status(q_sa.w[0]) == MBP_ST_TIMEOUT && mbp_len(q_sa.w[0]) == 0u,
          "answer %08x", q_sa.w[0]);
    auto_serve = 1;
}

/* A6: every length 1..256 goes there and back */
static void t_all_lengths(void)
{
    uint32_t len = 0, rlen = 0;
    int ok = 1;

    printf("[A6] round trip for lengths 1..256\n");
    for (uint32_t n = 1; n <= MBP_TEXT_MAX; n++) {
        q_reset();
        fill(pt, n, n);
        if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, n, pt, n, blob, sizeof blob, &len, 0) != MBP_ST_OK ||
            len != n + MBP_OVERHEAD)
            ok = 0;
        if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, n, blob, len, back, sizeof back, &rlen, 0) != MBP_ST_OK ||
            rlen != n || memcmp(back, pt, n) != 0)
            ok = 0;
    }
    CHECK(ok, "a length failed");
}

/* A7: header helpers and the split between request words and plain log words */
static void t_header(void)
{
    uint32_t h = mbp_header(MBP_KIND_RSP, MBP_CMD_DECRYPT, 0x1AB, MBP_ST_TAG, 0x1234);

    printf("[A7] header fields\n");
    CHECK(h == 0xD2AB1234u, "header %08x", h);
    CHECK(mbp_is_response(h) && !mbp_is_request(h), "kind");
    CHECK(mbp_cmd(h) == 2u && mbp_seq(h) == 0xABu && mbp_status(h) == 1u && mbp_len(h) == 0x234u, "fields");
    CHECK(mbp_header(MBP_KIND_REQ, MBP_CMD_ENCRYPT, 7, 0, 5) == 0xC1070005u, "spec example");
    CHECK(!mbp_is_request(0x41505031u) && !mbp_is_request(0x53540003u), "demo words are not requests");
}

int main(void)
{
    t_header();
    t_round_trip();
    t_fresh_nonce();
    t_tamper();
    t_bad_frames();
    t_timeout();
    t_all_lengths();
    CHECK(bad_access == 0, "%d accesses outside the Mailbox", bad_access);
    printf("\nSUMMARY MBOX: PASS = %d | FAIL = %d\n", g_pass, g_fail);
    printf("MBOX RESULT: %s\n", g_fail ? "FAIL" : "PASS");
    return g_fail != 0;
}
