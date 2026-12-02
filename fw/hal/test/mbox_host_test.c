/* Ascon mailbox protocol (I-10, P-36) on the host: the App client (mbp_call, fw/hal/mbox_proto.c) talks to the
 * Secure service (mbox_service_frame, fw/secure_boot/mbox_service.c) through a model of the Mailbox.
 *  - The model keeps a word queue and a burst queue per direction. Headers go through the words, the data in
 *    bursts of up to 32 words (N-55). Once a whole request frame is queued the model runs the service, like the
 *    Secure core woken by its Mailbox interrupt. The service's reply goes back the same way
 *  - ENCRYPT and DECRYPT round trip, the response checked against ascon_aead128_encrypt with the mailbox key,
 *    nonce prefix and AD of the specification (docs/spec/Mailbox_Ascon_Protocol.md)
 *  - the nonce counter goes up and two encryptions of the same text differ, SEQ is echoed
 *  - changed ciphertext, nonce or tag: STATUS 1 and no plaintext
 *  - LEN 0, 257, DECRYPT of 32 bytes, LEN past the buffer, unknown CMD, a frame cut short (STATUS 4),
 *    a burst of the wrong length (STATUS 2, released), how the words are cut into bursts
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

/* Mailbox model. One-word path: queues q_as (App to Secure) and q_sa (Secure to App). Burst path (N-47): one
 * queue of bursts per direction, filled from the sender's TX buffer by a write to BLEN and popped by BACK.
 * The queues stand in for the other core working at the same time, so a sender never waits for BOUT_FULL */
#define QMAX 512u
#define BMAX 16u
typedef struct {
    uint32_t w[QMAX];
    uint32_t head;
    uint32_t tail;
} queue_t;

typedef struct {
    uint32_t n[BMAX];
    uint32_t w[BMAX][MBOX_BURST_WORDS];
    uint32_t head;
    uint32_t tail;
    uint32_t txbuf[MBOX_BURST_WORDS];    /* the sender's TX buffer */
    uint32_t sent;                       /* bursts sent */
    uint32_t lens[BMAX];                 /* length of each burst sent, in order */
} bqueue_t;

static queue_t  q_as;
static queue_t  q_sa;
static bqueue_t b_as;
static bqueue_t b_sa;
static uint32_t words_as;           /* words the App wrote to OUT (only headers expected) */
static uint32_t words_sa;
static int      auto_serve = 1;     /* run the service as soon as a whole request is queued */
static int      bad_access = 0;

static uint32_t q_count(const queue_t *q) { return q->tail - q->head; }
static uint32_t b_count(const bqueue_t *b) { return b->tail - b->head; }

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

/* BLEN write: n words of the TX buffer become a burst (ignored outside 1..32, like the RTL) */
static void b_push(bqueue_t *b, uint32_t n)
{
    if (n == 0u || n > MBOX_BURST_WORDS || b_count(b) >= BMAX)
        return;
    b->n[b->tail % BMAX] = n;
    memcpy(b->w[b->tail % BMAX], b->txbuf, sizeof b->txbuf);
    if (b->sent < BMAX)
        b->lens[b->sent] = n;
    b->sent++;
    b->tail++;
}

static uint32_t b_words(const bqueue_t *b)
{
    uint32_t i, t = 0u;

    for (i = b->head; i != b->tail; i++)
        t += b->n[i % BMAX];
    return t;
}

static void q_reset(void)
{
    memset(&q_as, 0, sizeof q_as);
    memset(&q_sa, 0, sizeof q_sa);
    memset(&b_as, 0, sizeof b_as);
    memset(&b_sa, 0, sizeof b_sa);
    words_as = 0u;
    words_sa = 0u;
}

/* Whole request frame waiting (header word and enough burst words)? Then serve it like the woken Secure core */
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
    if (b_words(&b_as) < words)
        return;
    (void)q_pop(&q_as);
    mbox_service_frame(hdr);
}

/* Register read of one side: q_in, b_in = what comes to this side */
static uint32_t side_read(uint32_t off, queue_t *q_in, bqueue_t *b_in)
{
    if (off >= MBOX_RXBUF && off < MBOX_RXBUF + 4u * MBOX_BURST_WORDS)
        return b_count(b_in) ? b_in->w[b_in->head % BMAX][(off - MBOX_RXBUF) / 4u] : 0u;
    switch (off) {
    case MBOX_STATUS:
        return (q_count(q_in) ? MBOX_ST_IN_FULL : 0u) | (b_count(b_in) ? MBOX_ST_BIN_FULL : 0u);
    case MBOX_IN:
        return q_count(q_in) ? q_pop(q_in) : 0u;
    case MBOX_BLEN:
        return b_count(b_in) ? b_in->n[b_in->head % BMAX] : 0u;
    default:
        bad_access++;
        return 0u;
    }
}

/* Register write of one side: q_out, b_out = what this side sends, b_in = what it receives */
static void side_write(uint32_t off, uint32_t val, queue_t *q_out, bqueue_t *b_out, bqueue_t *b_in, uint32_t *words)
{
    if (off >= MBOX_TXBUF && off < MBOX_TXBUF + 4u * MBOX_BURST_WORDS) {
        b_out->txbuf[(off - MBOX_TXBUF) / 4u] = val;
        return;
    }
    switch (off) {
    case MBOX_OUT:
        q_push(q_out, val);
        (*words)++;
        return;
    case MBOX_BLEN:
        b_push(b_out, val);
        return;
    case MBOX_BACK:
        if (b_count(b_in))
            b_in->head++;
        return;
    default:
        bad_access++;
        return;
    }
}

uint32_t hal_host_mmio_read32(uintptr_t addr)
{
    if (addr >= SOC_MAILBOX_BASE && addr < SOC_MAILBOX_BASE + 0x1000u)
        return side_read((uint32_t)(addr - SOC_MAILBOX_BASE), &q_as, &b_as);
    if (addr >= APP_MAILBOX_BASE && addr < APP_MAILBOX_BASE + 0x1000u)
        return side_read((uint32_t)(addr - APP_MAILBOX_BASE), &q_sa, &b_sa);
    bad_access++;
    return 0u;
}

void hal_host_mmio_write32(uintptr_t addr, uint32_t val)
{
    if (addr >= SOC_MAILBOX_BASE && addr < SOC_MAILBOX_BASE + 0x1000u) {
        side_write((uint32_t)(addr - SOC_MAILBOX_BASE), val, &q_sa, &b_sa, &b_as, &words_sa);
        return;
    }
    if (addr >= APP_MAILBOX_BASE && addr < APP_MAILBOX_BASE + 0x1000u) {
        side_write((uint32_t)(addr - APP_MAILBOX_BASE), val, &q_as, &b_as, &b_sa, &words_as);
        maybe_serve();
        return;
    }
    bad_access++;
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
    CHECK(q_count(&q_as) == 0u && q_count(&q_sa) == 0u && b_count(&b_as) == 0u && b_count(&b_sa) == 0u,
          "left: %u words, %u bursts to Secure, %u words, %u bursts to App", q_count(&q_as), b_count(&b_as),
          q_count(&q_sa), b_count(&b_sa));
    CHECK(words_as == 2u && words_sa == 2u, "one-word path used for %u App and %u Secure words, expected the 2 headers",
          words_as, words_sa);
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

/* A5: a frame whose bursts stop coming: STATUS 4 after the poll limit. 160 bytes = 40 words = bursts of 32 and 8,
 * only the first one arrives. Also no burst at all */
static void t_timeout(void)
{
    printf("[A5] frame cut short\n");
    q_reset();
    auto_serve = 0;
    b_push(&b_as, 32u);
    mbox_service_frame(mbp_header(MBP_KIND_REQ, MBP_CMD_ENCRYPT, 4, 0, 160));
    CHECK(q_count(&q_sa) == 1u && mbp_status(q_sa.w[0]) == MBP_ST_TIMEOUT && mbp_len(q_sa.w[0]) == 0u,
          "answer %08x", q_sa.w[0]);
    CHECK(b_count(&b_as) == 0u, "the first burst was not taken");
    q_reset();
    mbox_service_frame(mbp_header(MBP_KIND_REQ, MBP_CMD_ENCRYPT, 5, 0, 12));
    CHECK(q_count(&q_sa) == 1u && mbp_status(q_sa.w[0]) == MBP_ST_TIMEOUT, "no burst: answer %08x", q_sa.w[0]);
    auto_serve = 1;
}

/* A8: a burst whose length is not the one LEN calls for: released, STATUS 2, nothing encrypted */
static void t_bad_burst(void)
{
    uint32_t c0;

    printf("[A8] burst of the wrong length\n");
    q_reset();
    auto_serve = 0;
    c0 = mbox_service_count();
    b_push(&b_as, 2u);                          /* 12 bytes need one burst of 3 words */
    mbox_service_frame(mbp_header(MBP_KIND_REQ, MBP_CMD_ENCRYPT, 6, 0, 12));
    CHECK(q_count(&q_sa) == 1u && mbp_status(q_sa.w[0]) == MBP_ST_LEN && mbp_len(q_sa.w[0]) == 0u,
          "short burst: answer %08x", q_sa.w[0]);
    CHECK(b_count(&b_as) == 0u && b_count(&b_sa) == 0u, "short burst not released, or data sent back");
    q_reset();
    b_push(&b_as, 32u);                         /* 160 bytes: 32 then 8, here 32 then 9 */
    b_push(&b_as, 9u);
    mbox_service_frame(mbp_header(MBP_KIND_REQ, MBP_CMD_ENCRYPT, 7, 0, 160));
    CHECK(q_count(&q_sa) == 1u && mbp_status(q_sa.w[0]) == MBP_ST_LEN, "long second burst: answer %08x", q_sa.w[0]);
    CHECK(b_count(&b_as) == 0u && mbox_service_count() == c0, "bursts left %u, nonce used %u", b_count(&b_as),
          mbox_service_count() - c0);
    auto_serve = 1;
}

/* A9: how a frame is cut: 256-byte ENCRYPT = 64 words = 32 + 32, its 288-byte answer = 72 words = 32 + 32 + 8 */
static void t_burst_split(void)
{
    uint32_t len = 0;

    printf("[A9] frames cut into bursts\n");
    q_reset();
    fill(pt, MBP_TEXT_MAX, 0x5A);
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 1, pt, MBP_TEXT_MAX, blob, sizeof blob, &len, 0) == MBP_ST_OK
          && len == MBP_DATA_MAX, "ENCRYPT 256");
    CHECK(b_as.sent == 2u && b_as.lens[0] == 32u && b_as.lens[1] == 32u, "request bursts: %u (%u, %u)", b_as.sent,
          b_as.lens[0], b_as.lens[1]);
    CHECK(b_sa.sent == 3u && b_sa.lens[0] == 32u && b_sa.lens[1] == 32u && b_sa.lens[2] == 8u,
          "answer bursts: %u (%u, %u, %u)", b_sa.sent, b_sa.lens[0], b_sa.lens[1], b_sa.lens[2]);
    q_reset();
    fill(pt, 5, 1);
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 2, pt, 5, blob, sizeof blob, &len, 0) == MBP_ST_OK,
          "ENCRYPT 5");
    CHECK(b_as.sent == 1u && b_as.lens[0] == 2u && b_sa.sent == 1u && b_sa.lens[0] == 10u,
          "5 bytes: %u bursts of %u, answer %u of %u", b_as.sent, b_as.lens[0], b_sa.sent, b_sa.lens[0]);
    q_reset();
    memset(back, 0xEE, sizeof back);
    CHECK(mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 3, pt, MBP_TEXT_MAX, back, 40u, &len, 0) == MBP_ST_IO
          && len == MBP_DATA_MAX && b_count(&b_sa) == 0u, "short out buffer: the answer must still be drained");
    CHECK(back[39] != 0xEEu && back[40] == 0xEEu, "short out buffer: bytes 0..39 must be written, byte 40 not");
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
    t_bad_burst();
    t_burst_split();
    t_all_lengths();
    CHECK(bad_access == 0, "%d accesses outside the Mailbox", bad_access);
    printf("\nSUMMARY MBOX: PASS = %d | FAIL = %d\n", g_pass, g_fail);
    printf("MBOX RESULT: %s\n", g_fail ? "FAIL" : "PASS");
    return g_fail != 0;
}
