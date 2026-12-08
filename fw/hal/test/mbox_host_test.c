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
 *  - key exchange (M9): KX_START and KX_FINISH against the Python vectors (kx_vectors.h), SESS_ENC and SESS_DEC
 *    with the session key, NOKEY before and after an exchange, a wrong Th, a replayed or foreign Host nonce,
 *    a new KX_START that ends the old session
 * Prints "MBOX RESULT: PASS|FAIL". */
#include "mbox_proto.h"
#include "mbox_service.h"
#include "mbox_key.h"
#include "kx_key.h"
#include "kx_vectors.h"
#include "ascon_aead.h"
#include "hmac_sha256.h"
#include "sha256_mock.h"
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
    CHECK(mbp_call(APP_MAILBOX_BASE, 7, 1, blob, 8, back, sizeof back, &len, 0) == MBP_ST_CMD, "CMD 7");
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


/* Th, Ts or Ks of an exchange, computed here with the HMAC HAL (tested on its own against RFC 4231) */
static void kx_mac_ref(const uint8_t *label, const uint8_t *nh, const uint8_t *ns, uint8_t out[32])
{
    uint8_t m[KX_LABEL_SIZE + KX_NH_SIZE + KX_NS_SIZE];

    memcpy(m, label, KX_LABEL_SIZE);
    memcpy(m + KX_LABEL_SIZE, nh, KX_NH_SIZE);
    memcpy(m + KX_LABEL_SIZE + KX_NH_SIZE, ns, KX_NS_SIZE);
    hmac_sha256(kx_psk, KX_PSK_SIZE, m, sizeof m, out);
}

static uint32_t call(uint32_t cmd, const uint8_t *data, uint32_t n, uint8_t *out, uint32_t *olen)
{
    uint32_t l = 0;
    uint32_t st = mbp_call(APP_MAILBOX_BASE, cmd, 0x40u + cmd, data, n, out, 300u, &l, 0);

    if (olen)
        *olen = l;
    return st;
}

/* Host frame sealed with the session key vector, nonce counter ctr, prefix pre */
static uint32_t seal_host(uint8_t *blobout, const uint8_t *pre, const uint8_t *ad, uint32_t ctr, const uint8_t *msg,
                          uint32_t n)
{
    memcpy(blobout, pre, 8);
    memset(blobout + 8, 0, 8);
    for (uint32_t i = 0; i < 4u; i++)
        blobout[8 + i] = (uint8_t)(ctr >> (8u * i));
    ascon_aead128_encrypt(blobout + 16, blobout + 16 + n, msg, n, ad, 8, blobout, kx_vec_ks);
    return 16u + n + 16u;
}

/* B1: the whole life of a session */
static void t_kx(void)
{
    uint8_t out[300], b2[64], th[32], ks[32], ns[16];
    uint32_t l = 0, bl;
    uint8_t one = 0x5A;

    printf("[B1] key exchange and session\n");
    q_reset();
    CHECK(call(MBP_CMD_SESS_ENC, pt, 4, out, &l) == MBP_ST_NOKEY && l == 0u, "SESS_ENC with no session");
    CHECK(call(MBP_CMD_SESS_DEC, kx_vec_cmd, sizeof kx_vec_cmd, out, &l) == MBP_ST_NOKEY, "SESS_DEC with no session");
    CHECK(call(MBP_CMD_KX_FINISH, kx_vec_th, 32, out, &l) == MBP_ST_NOKEY, "KX_FINISH before KX_START");
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 15, out, &l) == MBP_ST_LEN, "KX_START of 15 bytes");

    /* the first exchange after the reset: Ns counter 0, values from the Python model */
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_OK && l == 48u, "KX_START status or LEN %u", l);
    CHECK(memcmp(out, kx_vec_ns, 16) == 0, "Ns differs from the vector");
    CHECK(memcmp(out + 16, kx_vec_ts, 32) == 0, "Ts differs from the vector");
    CHECK(call(MBP_CMD_SESS_ENC, pt, 4, out, &l) == MBP_ST_NOKEY, "no session before KX_FINISH");
    CHECK(call(MBP_CMD_KX_FINISH, kx_vec_th, 32, out, &l) == MBP_ST_OK && l == 0u, "KX_FINISH with the vector Th");

    /* Host to SoC: the vector frame (counter 0) opens, a repeat and a changed bit do not */
    CHECK(call(MBP_CMD_SESS_DEC, kx_vec_cmd, sizeof kx_vec_cmd, out, &l) == MBP_ST_OK && l == 1u && out[0] == 0x5Au,
          "SESS_DEC of the vector frame: LEN %u byte %02x", l, out[0]);
    CHECK(call(MBP_CMD_SESS_DEC, kx_vec_cmd, sizeof kx_vec_cmd, out, &l) == MBP_ST_REPLAY && l == 0u,
          "the same frame again");
    memcpy(b2, kx_vec_cmd, sizeof kx_vec_cmd);
    b2[20] ^= 1u;
    CHECK(call(MBP_CMD_SESS_DEC, b2, sizeof kx_vec_cmd, out, &l) == MBP_ST_TAG, "a changed ciphertext bit");
    /* a frame that does not open leaves the counter alone: 5 is taken, 3 and 5 are not, 6 is */
    bl = seal_host(blob, kx_host_prefix, kx_host_ad, 5, &one, 1);
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_OK, "Host counter 5");
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_REPLAY, "Host counter 5 again");
    bl = seal_host(blob, kx_host_prefix, kx_host_ad, 3, &one, 1);
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_REPLAY, "Host counter 3 after 5");
    bl = seal_host(blob, kx_host_prefix, kx_host_ad, 6, &one, 1);
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_OK, "Host counter 6");
    /* counter 0xFFFFFFFF would wrap the next expected counter to 0 and let old frames in: refused, and the
     * counter stays where it was */
    bl = seal_host(blob, kx_host_prefix, kx_host_ad, 0xFFFFFFFFu, &one, 1);
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_REPLAY, "Host counter 0xFFFFFFFF");
    bl = seal_host(blob, kx_host_prefix, kx_host_ad, 0, &one, 1);
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_REPLAY, "Host counter 0 after 0xFFFFFFFF");
    bl = seal_host(blob, kx_host_prefix, kx_host_ad, 7, &one, 1);
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_OK, "Host counter 7 after the refused 0xFFFFFFFF");
    bl = seal_host(blob, kx_sess_prefix, kx_host_ad, 99, &one, 1);
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_REPLAY, "the SoC's own nonce prefix is not a Host frame");

    /* reflection: a frame the SoC sealed (valid tag, SoC AD) must not open as a Host frame, even with a Host
     * prefix and counter. The Host prefix with the SoC AD is the nearest a reflected frame can get */
    bl = seal_host(blob, kx_host_prefix, kx_sess_ad, 9, &one, 1);
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_TAG, "Host prefix sealed with the SoC AD");
    bl = seal_host(blob, kx_sess_prefix, kx_sess_ad, 9, &one, 1);
    CHECK(call(MBP_CMD_SESS_DEC, blob, bl, out, &l) == MBP_ST_TAG, "frame sealed by the SoC, sent back as a Host frame");

    /* SoC to Host: counters 0, 1 of the SoC prefix, tag and text against the C Ascon with the vector Ks */
    for (uint32_t k = 0; k < 2u; k++) {
        uint8_t m2[2] = { 0x5A, (uint8_t)(0x10u + k) };

        CHECK(call(MBP_CMD_SESS_ENC, m2, 2, out, &l) == MBP_ST_OK && l == 2u + MBP_OVERHEAD, "SESS_ENC %u", k);
        bl = seal_host(blob, kx_sess_prefix, kx_sess_ad, k, m2, 2);
        CHECK(memcmp(out, blob, bl) == 0, "SESS_ENC %u differs from the reference", k);
    }
    /* the fixed mailbox key and the session key do not open each other's frames */
    CHECK(call(MBP_CMD_DECRYPT, out, 2u + MBP_OVERHEAD, b2, &l) == MBP_ST_TAG, "DECRYPT of a session frame");
    CHECK(call(MBP_CMD_ENCRYPT, pt, 4, blob, &l) == MBP_ST_OK, "ENCRYPT still works in a session");
    CHECK(call(MBP_CMD_SESS_DEC, blob, l, b2, &l) == MBP_ST_TAG, "SESS_DEC of an ENCRYPT frame");

    /* a new KX_START ends the session. Ns is counter 1 now, Th is made here from Nh and Ns */
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_OK && l == 48u, "second KX_START");
    memcpy(ns, out, 16);
    CHECK(memcmp(ns, kx_vec_ns, 8) == 0 && ns[8] == 1u && memcmp(out + 16, kx_vec_ts, 32) != 0,
          "second Ns must be counter 1 and Ts new");
    kx_mac_ref(kx_label_soc, kx_vec_nh, ns, ks);
    CHECK(memcmp(out + 16, ks, 32) == 0, "second Ts");
    CHECK(call(MBP_CMD_SESS_ENC, pt, 4, out, &l) == MBP_ST_NOKEY, "the old session is gone");
    kx_mac_ref(kx_label_hst, kx_vec_nh, ns, th);
    th[31] ^= 1u;
    CHECK(call(MBP_CMD_KX_FINISH, th, 32, out, &l) == MBP_ST_TAG, "wrong Th");
    CHECK(call(MBP_CMD_KX_FINISH, th, 32, out, &l) == MBP_ST_NOKEY, "no exchange left after a wrong Th");

    /* wrong length of Th ends the exchange too, a right Th after KX_START gives a working session */
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_OK, "third KX_START");
    memcpy(ns, out, 16);
    kx_mac_ref(kx_label_hst, kx_vec_nh, ns, th);
    CHECK(call(MBP_CMD_KX_FINISH, th, 31, out, &l) == MBP_ST_LEN, "Th of 31 bytes");
    CHECK(call(MBP_CMD_KX_FINISH, th, 32, out, &l) == MBP_ST_NOKEY, "no exchange left after a wrong length");
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_OK, "fourth KX_START");
    memcpy(ns, out, 16);
    kx_mac_ref(kx_label_hst, kx_vec_nh, ns, th);
    CHECK(call(MBP_CMD_KX_FINISH, th, 32, out, &l) == MBP_ST_OK, "right Th");
    kx_mac_ref(kx_label_key, kx_vec_nh, ns, ks);
    {
        uint8_t m3 = 0xC3, ref[1 + 16], tag[16];

        CHECK(call(MBP_CMD_SESS_ENC, &m3, 1, out, &l) == MBP_ST_OK && l == 33u, "SESS_ENC in the fourth session");
        ascon_aead128_encrypt(ref, tag, &m3, 1, kx_sess_ad, 8, out, ks);
        CHECK(out[16] == ref[0] && memcmp(out + 17, tag, 16) == 0, "fourth session text or tag");
        CHECK(memcmp(out, kx_sess_prefix, 8) == 0 && out[8] == 0u, "the nonce counter restarts at 0 in a new session");
    }
    mbox_service_wipe_session();
    CHECK(call(MBP_CMD_SESS_ENC, pt, 4, out, &l) == MBP_ST_NOKEY, "no session after the wipe");
    CHECK(q_count(&q_as) == 0u && q_count(&q_sa) == 0u && b_count(&b_as) == 0u && b_count(&b_sa) == 0u,
          "frames fully taken");
}

/* B2: the boot epoch (L16, L18). The record starts at 0 here like on the FPGA: epoch 0 on the first boot, then
 * one more on each boot. It is the upper half of the ENCRYPT nonce and of Ns, so a recorded exchange sent again
 * after a reset meets another Ns and its old Th is refused */
static void t_epoch(void)
{
    uint8_t out[300], th[32], ns[16];
    uint32_t l = 0;

    printf("[B2] boot epoch\n");
    q_reset();
    mbox_service_boot();
    CHECK(call(MBP_CMD_ENCRYPT, pt, 4, out, &l) == MBP_ST_OK, "ENCRYPT after the first boot");
    CHECK(out[8] == 0u && out[12] == 0u && out[13] == 0u, "first boot: counter 0, epoch 0");
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_OK && memcmp(out, kx_vec_ns, 16) == 0,
          "first boot: Ns equals the vector");
    mbox_service_wipe_session();

    /* a reset with the power on: the same exchange recorded on the first boot */
    mbox_service_boot();
    CHECK(call(MBP_CMD_ENCRYPT, pt, 4, out, &l) == MBP_ST_OK, "ENCRYPT after the second boot");
    CHECK(memcmp(out, mbox_nonce_prefix, 8) == 0 && out[8] == 0u && out[12] == 1u && out[13] == 0u,
          "second boot: counter 0 again, epoch 1");
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_OK && l == 48u, "second boot: KX_START");
    memcpy(ns, out, 16);
    CHECK(memcmp(ns, kx_vec_ns, 8) == 0 && ns[8] == 0u && ns[12] == 1u, "second boot: Ns has counter 0, epoch 1");
    CHECK(memcmp(out + 16, kx_vec_ts, 32) != 0, "second boot: Ts differs from the first boot");
    CHECK(call(MBP_CMD_KX_FINISH, kx_vec_th, 32, out, &l) == MBP_ST_TAG, "second boot: the recorded Th is refused");
    CHECK(call(MBP_CMD_SESS_DEC, kx_vec_cmd, sizeof kx_vec_cmd, out, &l) == MBP_ST_NOKEY,
          "second boot: the recorded CMD frame finds no session");
    /* the real Host still gets a session with the new Ns */
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_OK, "second boot: a new KX_START");
    memcpy(ns, out, 16);
    kx_mac_ref(kx_label_hst, kx_vec_nh, ns, th);
    CHECK(call(MBP_CMD_KX_FINISH, th, 32, out, &l) == MBP_ST_OK, "second boot: Th of the new Ns");
    mbox_service_wipe_session();

    mbox_service_boot();
    CHECK(call(MBP_CMD_ENCRYPT, pt, 4, out, &l) == MBP_ST_OK && out[12] == 2u, "third boot: epoch 2");
    CHECK(q_count(&q_as) == 0u && q_count(&q_sa) == 0u, "frames fully taken");
}

/* B3: the low half of a nonce counter stops at 0xFFFFFFFF (STATUS 8) instead of carrying into the upper half,
 * where it would make the nonces of the next boot epoch */
static int low_half_is(const uint8_t *nonce, uint32_t lo, uint32_t hi)
{
    for (uint32_t i = 0; i < 4u; i++)
        if (nonce[8u + i] != (uint8_t)(lo >> (8u * i)) || nonce[12u + i] != (uint8_t)(hi >> (8u * i)))
            return 0;
    return 1;
}

static void t_limit(void)
{
    uint8_t out[300], th[32], ns[16];
    uint32_t l = 0;

    printf("[B3] nonce counter limit\n");
    q_reset();
    mbox_service_boot();                /* epoch 3 after t_epoch */
    mbox_service_test_counters(0xFFFFFFFEu, 0xFFFFFFFEu, 0u);
    CHECK(call(MBP_CMD_ENCRYPT, pt, 4, out, &l) == MBP_ST_OK && low_half_is(out, 0xFFFFFFFEu, 3u),
          "last ENCRYPT nonce of the epoch");
    CHECK(call(MBP_CMD_ENCRYPT, pt, 4, out, &l) == MBP_ST_LIMIT && l == 0u, "ENCRYPT after the last nonce");
    CHECK(call(MBP_CMD_ENCRYPT, pt, 4, out, &l) == MBP_ST_LIMIT && mbox_service_count() == 0xFFFFFFFFu,
          "ENCRYPT stays refused, the counter does not wrap");

    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_OK && low_half_is(out, 0xFFFFFFFEu, 3u),
          "last Ns of the epoch");
    memcpy(ns, out, 16);
    kx_mac_ref(kx_label_hst, kx_vec_nh, ns, th);
    CHECK(call(MBP_CMD_KX_FINISH, th, 32, out, &l) == MBP_ST_OK, "the last Ns still gives a session");

    mbox_service_test_counters(0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFEu);
    CHECK(call(MBP_CMD_SESS_ENC, pt, 4, out, &l) == MBP_ST_OK && low_half_is(out, 0xFFFFFFFEu, 0u),
          "last SESS_ENC nonce of the session");
    CHECK(call(MBP_CMD_SESS_ENC, pt, 4, out, &l) == MBP_ST_LIMIT, "SESS_ENC after the last nonce");
    CHECK(call(MBP_CMD_SESS_ENC, pt, 4, out, &l) == MBP_ST_NOKEY, "a used-up session ends");
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_LIMIT && l == 0u, "no Ns left in this epoch");
    CHECK(call(MBP_CMD_KX_FINISH, th, 32, out, &l) == MBP_ST_NOKEY, "a refused KX_START leaves no exchange");

    /* the next boot gives fresh counters in a new epoch */
    mbox_service_boot();
    CHECK(call(MBP_CMD_ENCRYPT, pt, 4, out, &l) == MBP_ST_OK && low_half_is(out, 0u, 4u), "next boot: ENCRYPT");
    CHECK(call(MBP_CMD_KX_START, kx_vec_nh, 16, out, &l) == MBP_ST_OK && low_half_is(out, 0u, 4u), "next boot: Ns");
    mbox_service_wipe_session();
    CHECK(q_count(&q_as) == 0u && q_count(&q_sa) == 0u, "frames fully taken");
}

int main(void)
{
    sha256_mock_reset();
    t_header();
    t_round_trip();
    t_fresh_nonce();
    t_tamper();
    t_bad_frames();
    t_timeout();
    t_bad_burst();
    t_burst_split();
    t_all_lengths();
    t_kx();
    t_epoch();
    t_limit();
    CHECK(bad_access == 0, "%d accesses outside the Mailbox", bad_access);
    printf("\nSUMMARY MBOX: PASS = %d | FAIL = %d\n", g_pass, g_fail);
    printf("MBOX RESULT: %s\n", g_fail ? "FAIL" : "PASS");
    return g_fail != 0;
}
