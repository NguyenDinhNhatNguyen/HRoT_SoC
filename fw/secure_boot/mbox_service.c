/*
 * mbox_service.c -- Ascon mailbox service of the Secure core (see mbox_service.h)
 *
 * The buffer holds nonce (16 bytes) || text || tag (16 bytes), so ENCRYPT and DECRYPT both run in place:
 *   ENCRYPT: the plaintext is received at buf + 16, the nonce is written in front, the ciphertext replaces
 *            the plaintext and the tag follows it, then the whole buffer goes back as the response
 *   DECRYPT: nonce || ciphertext || tag is received at buf, the plaintext replaces the ciphertext and only
 *            that part goes back, or nothing when the tag does not match
 */
#include "mbox_service.h"
#include "ascon_aead.h"
#include "hmac_sha256.h"
#include "kx_key.h"
#include "mbox_key.h"
#include "soc_map.h"

static const uint8_t mbox_ad[MBOX_AD_SIZE] = {
    0x48u, 0x52u, 0x6Fu, 0x54u, 0x2Du, 0x4Du, 0x42u, 0x31u      /* "HRoT-MB1" */
};

enum { KX_NONE = 0, KX_PENDING = 1, KX_ACTIVE = 2 };

static uint8_t     sv_buf[MBP_NONCE_SIZE + MBP_DATA_MAX];
static uint32_t    sv_count_lo;
static uint32_t    sv_epoch;            /* upper half of the ENCRYPT nonce and Ns counters, set by mbox_service_boot */
static mbp_wait_fn sv_wait;

/* Key exchange state. sv_nh and sv_ns only live between KX_START and KX_FINISH, sv_ks while ACTIVE */
static uint32_t    sv_state;
static struct {
    uint8_t nh[KX_NH_SIZE];
    uint8_t ns[KX_NS_SIZE];
    uint8_t ks[KX_KEY_SIZE];
} kx;
#define sv_nh  kx.nh
#define sv_ns  kx.ns
#define sv_ks  kx.ks
static uint32_t    kx_count_lo;
static uint32_t    sess_count_lo;
static uint32_t    rx_next;             /* next Host nonce counter expected */

/* Boot epoch: magic, epoch, ~epoch in the .noinit section of the Secure RAM (linker.ld). crt0 does not clear
 * it and no reset clears the RAM, so the record lives through every reset that keeps the power on (push
 * button, WDT, SW reset). A good record gives the next epoch. Anything else is what the RAM held at power-up
 * (random on silicon, 0 in simulation and on the FPGA), and that value is taken as the epoch */
#define EPOCH_MAGIC  0x48455043u        /* "HEPC" */
static volatile uint32_t epoch_rec[3] __attribute__((section(".noinit")));

void mbox_service_boot(void)
{
    uint32_t e = epoch_rec[0] ^ epoch_rec[1] ^ epoch_rec[2];

    if (epoch_rec[0] == EPOCH_MAGIC && epoch_rec[2] == ~epoch_rec[1])
        e = epoch_rec[1] + 1u;
    epoch_rec[1] = e;
    epoch_rec[2] = ~e;
    epoch_rec[0] = EPOCH_MAGIC;
    /* The epoch is the upper half of the counter in the ENCRYPT nonces and in Ns, so neither repeats after a
     * reset. Ns differs, so Ts, Th and Ks of a recorded exchange do not come back (L16, L18) */
    sv_epoch = e;
    sv_count_lo = 0u;
    kx_count_lo = 0u;
}

void mbox_service_set_wait(mbp_wait_fn wait)
{
    sv_wait = wait;
}

uint32_t mbox_service_count(void)
{
    return sv_count_lo;
}

#ifdef HAL_HOST_MODEL
void mbox_service_test_counters(uint32_t sv_lo, uint32_t kx_lo, uint32_t sess_lo)
{
    sv_count_lo = sv_lo;
    kx_count_lo = kx_lo;
    sess_count_lo = sess_lo;
}
#endif

#define NOINLINE  __attribute__((noinline))   /* keep the Secure firmware small: one copy of each small loop */

static NOINLINE void wipe(uint8_t *p, uint32_t len)
{
    volatile uint8_t *b = p;
    uint32_t i;

    for (i = 0u; i < len; i++)
        b[i] = 0u;
}

static void reply(uint32_t cmd, uint32_t seq, uint32_t status, const uint8_t *data, uint32_t len)
{
    if (mbox_send(SOC_MAILBOX_BASE, mbp_header(MBP_KIND_RSP, cmd, seq, status, len)) != MBOX_OK)
        return;
    (void)mbp_send_bytes(SOC_MAILBOX_BASE, data, len);
}

/* A response with no data. The many refusals share one call with three arguments to keep the firmware small */
static NOINLINE void refuse(uint32_t cmd, uint32_t seq, uint32_t status)
{
    reply(cmd, seq, status, sv_buf, 0u);
}

/* nonce = prefix (8 bytes) || lo (4 bytes) || hi (4 bytes), little-endian, then lo goes up. hi never moves:
 * it is the boot epoch (ENCRYPT, Ns) or 0 (session). So lo stops at 0xFFFFFFFF instead of carrying into hi,
 * where it would meet the nonces of the next epoch. Returns 1, with no nonce made, once lo is used up */
static NOINLINE int make_nonce(uint8_t *nonce, const uint8_t *prefix, uint32_t *lo, uint32_t hi)
{
    uint32_t i;

    if (*lo == 0xFFFFFFFFu)
        return 1;
    for (i = 0u; i < 8u; i++)
        nonce[i] = prefix[i];
    for (i = 0u; i < 4u; i++) {
        nonce[8u + i]  = (uint8_t)(*lo >> (8u * i));
        nonce[12u + i] = (uint8_t)(hi >> (8u * i));
    }
    (*lo)++;
    return 0;
}

static NOINLINE void copy(uint8_t *dst, const uint8_t *src, uint32_t len)
{
    uint32_t i;

    for (i = 0u; i < len; i++)
        dst[i] = src[i];
}

/* A Host frame is taken only with the Host prefix and a counter not below rx_next, then rx_next moves past
 * it. Called after the tag was checked, so a forged frame cannot move the counter. The Host AD already keeps
 * a frame sealed by the SoC from opening here, the prefix check is a second wall. The counter is 32 bits
 * here: the upper half must be 0. Counter 0xFFFFFFFF is refused, so rx_next never wraps back to 0 (a full
 * counter ends what the session can take, the Host starts a new exchange) */
static NOINLINE int host_nonce_ok(const uint8_t *nonce)
{
    uint32_t diff = 0u;
    uint32_t n = 0u;
    uint32_t i;

    for (i = 0u; i < 8u; i++)
        diff |= (uint32_t)(nonce[i] ^ kx_host_prefix[i]);
    for (i = 12u; i < 16u; i++)
        diff |= nonce[i];
    for (i = 0u; i < 4u; i++)
        n |= (uint32_t)nonce[8u + i] << (8u * i);
    if (diff != 0u || n < rx_next || n == 0xFFFFFFFFu)
        return 0;
    rx_next = n + 1u;
    return 1;
}

/* Forget the exchange in progress and the session key */
static void kx_drop(void)
{
    wipe((uint8_t *)&kx, sizeof kx);
    sv_state = KX_NONE;
}

void mbox_service_wipe_session(void)
{
    kx_drop();
}

/* out = HMAC(kx_psk, label || Nh || Ns). 1 when the accelerator failed. Nh and Ns are next to each other in
 * kx, so one update takes both */
static NOINLINE int kx_mac(const uint8_t *label, uint8_t *out)
{
    hmac_sha256_ctx_t c;

    if (hmac_sha256_init(&c, kx_psk, KX_PSK_SIZE) == SHA256_OK
        && hmac_sha256_update(&c, label, KX_LABEL_SIZE) == SHA256_OK
        && hmac_sha256_update(&c, sv_nh, KX_NH_SIZE + KX_NS_SIZE) == SHA256_OK
        && hmac_sha256_final(&c, out) == SHA256_OK)
        return 0;
    hmac_sha256_wipe(&c);
    return 1;
}

/* KX_START: data = Nh. Ns is made here, Ts proves the SoC holds the root key. A new KX_START always ends
 * the old session first. The answer Ns || Ts is built in sv_buf, which is wiped after every frame */
static void kx_start(uint32_t cmd, uint32_t seq, uint32_t len)
{
    uint32_t st = MBP_ST_LEN;

    kx_drop();
    if (len == KX_NH_SIZE) {
        st = MBP_ST_LIMIT;              /* every Ns of this boot is used: no exchange until the next boot */
        copy(sv_nh, sv_buf, KX_NH_SIZE);
        if (make_nonce(sv_ns, kx_ns_prefix, &kx_count_lo, sv_epoch) == 0) {
            if (kx_mac(kx_label_soc, &sv_buf[KX_NS_SIZE]) == 0) {
                copy(sv_buf, sv_ns, KX_NS_SIZE);
                sv_state = KX_PENDING;
                reply(cmd, seq, MBP_ST_OK, sv_buf, KX_NS_SIZE + KX_TAG_SIZE);
                return;
            }
            st = MBP_ST_HW;
        }
        kx_drop();
    }
    refuse(cmd, seq, st);
}

/* KX_FINISH: data = Th. A right Th makes the session key, anything else ends the exchange. t is scratch
 * space in sv_buf behind the received Th */
static void kx_finish(uint32_t cmd, uint32_t seq, uint32_t len)
{
    uint8_t *t = &sv_buf[KX_TAG_SIZE * 2u];
    uint32_t st = MBP_ST_NOKEY;

    if (sv_state == KX_PENDING) {
        st = MBP_ST_LEN;
        if (len == KX_TAG_SIZE) {
            st = MBP_ST_HW;
            if (kx_mac(kx_label_hst, t) == 0) {
                st = MBP_ST_TAG;
                if (sha256_compare(t, sv_buf, KX_TAG_SIZE) == 0) {
                    st = MBP_ST_HW;
                    if (kx_mac(kx_label_key, t) == 0) {
                        copy(sv_ks, t, KX_KEY_SIZE);
                        wipe(sv_nh, KX_NH_SIZE + KX_NS_SIZE);
                        sess_count_lo = 0u;
                        rx_next = 0u;
                        sv_state = KX_ACTIVE;
                        st = MBP_ST_OK;
                    }
                }
            }
        }
        if (st != MBP_ST_OK)
            kx_drop();
    }
    refuse(cmd, seq, st);
}

/* ENCRYPT, DECRYPT with the fixed mailbox key, SESS_ENC, SESS_DEC with the session key */
static void crypt_frame(uint32_t cmd, uint32_t seq, uint32_t len)
{
    int sess = (cmd == MBP_CMD_SESS_ENC || cmd == MBP_CMD_SESS_DEC);
    const uint8_t *key = sess ? sv_ks : mbox_key;
    const uint8_t *ad = !sess ? mbox_ad : (cmd == MBP_CMD_SESS_ENC ? kx_sess_ad : kx_host_ad);
    uint32_t n;

    if (sess && sv_state != KX_ACTIVE) {
        refuse(cmd, seq, MBP_ST_NOKEY);
    } else if (cmd == MBP_CMD_ENCRYPT || cmd == MBP_CMD_SESS_ENC) {
        if (len == 0u || len > MBP_TEXT_MAX) {
            refuse(cmd, seq, MBP_ST_LEN);
        } else if (sess ? make_nonce(sv_buf, kx_sess_prefix, &sess_count_lo, 0u)
                        : make_nonce(sv_buf, mbox_nonce_prefix, &sv_count_lo, sv_epoch)) {
            /* Counter used up: a session ends (the Host starts a new exchange), ENCRYPT waits for the next boot */
            if (sess)
                kx_drop();
            refuse(cmd, seq, MBP_ST_LIMIT);
        } else {
            (void)ascon_aead128_encrypt(&sv_buf[MBP_NONCE_SIZE], &sv_buf[MBP_NONCE_SIZE + len],
                                        &sv_buf[MBP_NONCE_SIZE], len, ad, MBOX_AD_SIZE, sv_buf, key);
            reply(cmd, seq, MBP_ST_OK, sv_buf, len + MBP_OVERHEAD);
        }
    } else {
        n = len - MBP_OVERHEAD;
        if (len <= MBP_OVERHEAD || n > MBP_TEXT_MAX) {
            refuse(cmd, seq, MBP_ST_LEN);
        } else if (ascon_aead128_decrypt(&sv_buf[MBP_NONCE_SIZE], &sv_buf[MBP_NONCE_SIZE], n,
                                         &sv_buf[MBP_NONCE_SIZE + n], ad, MBOX_AD_SIZE, sv_buf,
                                         key) != ASCON_OK) {
            refuse(cmd, seq, MBP_ST_TAG);
        } else if (sess && !host_nonce_ok(sv_buf)) {
            refuse(cmd, seq, MBP_ST_REPLAY);
        } else {
            reply(cmd, seq, MBP_ST_OK, &sv_buf[MBP_NONCE_SIZE], n);
        }
    }
}

void mbox_service_frame(uint32_t header)
{
    uint32_t cmd = mbp_cmd(header);
    uint32_t seq = mbp_seq(header);
    uint32_t len = mbp_len(header);
    uint8_t *dst;
    mbox_status_t st;

    /* Too long to buffer: answer at once, the extra words (if the App sends them) are not taken as data */
    if (len > MBP_DATA_MAX) {
        refuse(cmd, seq, MBP_ST_LEN);
        return;
    }
    dst = (cmd == MBP_CMD_ENCRYPT || cmd == MBP_CMD_SESS_ENC) ? &sv_buf[MBP_NONCE_SIZE] : sv_buf;
    st = mbp_recv_bytes(SOC_MAILBOX_BASE, dst, len, sv_wait);
    if (st != MBOX_OK) {
        /* No burst in time: STATUS 4. A burst of the wrong length (already released): STATUS 2 */
        refuse(cmd, seq, st == MBOX_ERR_TIMEOUT ? MBP_ST_TIMEOUT : MBP_ST_LEN);
        wipe(sv_buf, sizeof sv_buf);
        return;
    }

    switch (cmd) {
    case MBP_CMD_ENCRYPT:
    case MBP_CMD_DECRYPT:
    case MBP_CMD_SESS_ENC:
    case MBP_CMD_SESS_DEC:
        crypt_frame(cmd, seq, len);
        break;
    case MBP_CMD_KX_START:
        kx_start(cmd, seq, len);
        break;
    case MBP_CMD_KX_FINISH:
        kx_finish(cmd, seq, len);
        break;
    default:
        refuse(cmd, seq, MBP_ST_CMD);
        break;
    }
    wipe(sv_buf, sizeof sv_buf);
}
