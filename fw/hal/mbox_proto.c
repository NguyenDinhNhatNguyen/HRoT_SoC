/*
 * mbox_proto.c -- Transfer of the Ascon mailbox protocol (see mbox_proto.h)
 *
 * The header goes through the one-word path, so the Secure core still tells a request from a plain log word.
 * The data words follow in bursts (N-47, N-55): ceil(len / 4) words cut into bursts of MBOX_BURST_WORDS, the
 * last one shorter, sent in order. The receiver knows the length of every burst from LEN, so a burst of any
 * other length is released and the frame refused.
 */
#include "mbox_proto.h"

mbox_status_t mbp_send_bytes(uintptr_t base, const uint8_t *data, uint32_t len)
{
    uint32_t buf[MBOX_BURST_WORDS];
    uint32_t i = 0u;
    uint32_t n;
    uint32_t k;
    mbox_status_t st;

    while (i < len) {
        for (n = 0u; n < MBOX_BURST_WORDS && i < len; n++) {
            buf[n] = 0u;
            for (k = 0u; k < 4u && i < len; k++, i++)
                buf[n] |= (uint32_t)data[i] << (8u * k);
        }
        st = mbox_burst_send(base, buf, n);
        if (st != MBOX_OK)
            return st;
    }
    return MBOX_OK;
}

mbox_status_t mbp_recv_word(uintptr_t base, uint32_t *word, mbp_wait_fn wait)
{
    uint32_t n;

    for (n = MBOX_POLL_LIMIT; n != 0u; n--) {
        if (mbox_recv(base, word) == MBOX_OK)
            return MBOX_OK;
        if (wait != 0)
            wait();
    }
    return MBOX_ERR_TIMEOUT;
}

/* Take the bursts of len bytes. Only the first max bytes are stored, the rest is read and dropped */
static mbox_status_t recv_bursts(uintptr_t base, uint8_t *data, uint32_t len, uint32_t max, mbp_wait_fn wait)
{
    uint32_t buf[MBOX_BURST_WORDS];
    uint32_t left = (len + 3u) / 4u;
    uint32_t i = 0u;
    uint32_t want;
    uint32_t got;
    uint32_t t;
    uint32_t w;
    uint32_t k;
    mbox_status_t st;

    while (left != 0u) {
        want = left < MBOX_BURST_WORDS ? left : MBOX_BURST_WORDS;
        st = MBOX_EMPTY;
        for (t = MBOX_POLL_LIMIT; t != 0u && st == MBOX_EMPTY; t--) {
            st = mbox_burst_recv(base, buf, MBOX_BURST_WORDS, &got);
            if (st == MBOX_EMPTY && wait != 0)
                wait();
        }
        if (st == MBOX_EMPTY)
            return MBOX_ERR_TIMEOUT;
        if (st != MBOX_OK || got != want)
            return MBOX_ERR_ARG;            /* the burst is already released by mbox_burst_recv */
        for (w = 0u; w < want; w++)
            for (k = 0u; k < 4u && i < len; k++, i++)
                if (i < max)
                    data[i] = (uint8_t)(buf[w] >> (8u * k));
        left -= want;
    }
    return MBOX_OK;
}

mbox_status_t mbp_recv_bytes(uintptr_t base, uint8_t *data, uint32_t len, mbp_wait_fn wait)
{
    return recv_bursts(base, data, len, len, wait);
}

uint32_t mbp_call(uintptr_t base, uint32_t cmd, uint32_t seq, const uint8_t *data, uint32_t len,
                  uint8_t *out, uint32_t out_max, uint32_t *out_len, mbp_wait_fn wait)
{
    uint32_t hdr;
    uint32_t rlen;

    *out_len = 0u;
    if (len > MBP_DATA_MAX)
        return MBP_ST_LEN;                      /* never sent: the service could not buffer it */
    if (mbox_send(base, mbp_header(MBP_KIND_REQ, cmd, seq, 0u, len)) != MBOX_OK)
        return MBP_ST_IO;
    if (mbp_send_bytes(base, data, len) != MBOX_OK)
        return MBP_ST_IO;
    if (mbp_recv_word(base, &hdr, wait) != MBOX_OK)
        return MBP_ST_IO;
    if (!mbp_is_response(hdr) || mbp_cmd(hdr) != (cmd & 0xFu) || mbp_seq(hdr) != (seq & 0xFFu))
        return MBP_ST_IO;
    rlen = mbp_len(hdr);
    if (recv_bursts(base, out, rlen, out_max, wait) != MBOX_OK)
        return MBP_ST_IO;
    *out_len = rlen;
    return rlen > out_max ? MBP_ST_IO : mbp_status(hdr);
}
