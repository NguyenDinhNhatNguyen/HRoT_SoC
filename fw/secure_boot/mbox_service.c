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
#include "mbox_key.h"
#include "soc_map.h"

static const uint8_t mbox_ad[MBOX_AD_SIZE] = {
    0x48u, 0x52u, 0x6Fu, 0x54u, 0x2Du, 0x4Du, 0x42u, 0x31u      /* "HRoT-MB1" */
};

static uint8_t     sv_buf[MBP_NONCE_SIZE + MBP_DATA_MAX];
static uint32_t    sv_count_lo;
static uint32_t    sv_count_hi;
static mbp_wait_fn sv_wait;

void mbox_service_set_wait(mbp_wait_fn wait)
{
    sv_wait = wait;
}

uint32_t mbox_service_count(void)
{
    return sv_count_lo;
}

static void wipe(uint8_t *p, uint32_t len)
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

/* nonce = prefix (8 bytes) || counter (8 bytes, little-endian), then the counter goes up */
static void next_nonce(uint8_t *nonce)
{
    uint32_t i;

    for (i = 0u; i < 8u; i++)
        nonce[i] = mbox_nonce_prefix[i];
    for (i = 0u; i < 4u; i++) {
        nonce[8u + i]  = (uint8_t)(sv_count_lo >> (8u * i));
        nonce[12u + i] = (uint8_t)(sv_count_hi >> (8u * i));
    }
    sv_count_lo++;
    if (sv_count_lo == 0u)
        sv_count_hi++;
}

void mbox_service_frame(uint32_t header)
{
    uint32_t cmd = mbp_cmd(header);
    uint32_t seq = mbp_seq(header);
    uint32_t len = mbp_len(header);
    uint8_t *dst;
    uint32_t n;
    mbox_status_t st;

    /* Too long to buffer: answer at once, the extra words (if the App sends them) are not taken as data */
    if (len > MBP_DATA_MAX) {
        reply(cmd, seq, MBP_ST_LEN, sv_buf, 0u);
        return;
    }
    dst = (cmd == MBP_CMD_ENCRYPT) ? &sv_buf[MBP_NONCE_SIZE] : sv_buf;
    st = mbp_recv_bytes(SOC_MAILBOX_BASE, dst, len, sv_wait);
    if (st != MBOX_OK) {
        /* No burst in time: STATUS 4. A burst of the wrong length (already released): STATUS 2 */
        reply(cmd, seq, st == MBOX_ERR_TIMEOUT ? MBP_ST_TIMEOUT : MBP_ST_LEN, sv_buf, 0u);
        wipe(sv_buf, sizeof sv_buf);
        return;
    }

    if (cmd == MBP_CMD_ENCRYPT) {
        if (len == 0u || len > MBP_TEXT_MAX) {
            reply(cmd, seq, MBP_ST_LEN, sv_buf, 0u);
        } else {
            next_nonce(sv_buf);
            (void)ascon_aead128_encrypt(&sv_buf[MBP_NONCE_SIZE], &sv_buf[MBP_NONCE_SIZE + len],
                                        &sv_buf[MBP_NONCE_SIZE], len, mbox_ad, MBOX_AD_SIZE, sv_buf, mbox_key);
            reply(cmd, seq, MBP_ST_OK, sv_buf, len + MBP_OVERHEAD);
        }
    } else if (cmd == MBP_CMD_DECRYPT) {
        n = len - MBP_OVERHEAD;
        if (len <= MBP_OVERHEAD || n > MBP_TEXT_MAX) {
            reply(cmd, seq, MBP_ST_LEN, sv_buf, 0u);
        } else if (ascon_aead128_decrypt(&sv_buf[MBP_NONCE_SIZE], &sv_buf[MBP_NONCE_SIZE], n,
                                         &sv_buf[MBP_NONCE_SIZE + n], mbox_ad, MBOX_AD_SIZE, sv_buf,
                                         mbox_key) != ASCON_OK) {
            reply(cmd, seq, MBP_ST_TAG, sv_buf, 0u);
        } else {
            reply(cmd, seq, MBP_ST_OK, &sv_buf[MBP_NONCE_SIZE], n);
        }
    } else {
        reply(cmd, seq, MBP_ST_CMD, sv_buf, 0u);
    }
    wipe(sv_buf, sizeof sv_buf);
}
