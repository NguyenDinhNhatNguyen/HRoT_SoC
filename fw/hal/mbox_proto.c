/*
 * mbox_proto.c -- Word transfer of the Ascon mailbox protocol (see mbox_proto.h)
 */
#include "mbox_proto.h"

mbox_status_t mbp_send_bytes(uintptr_t base, const uint8_t *data, uint32_t len)
{
    uint32_t i;
    uint32_t w;
    mbox_status_t st;

    for (i = 0u; i < len; i += 4u) {
        w = (uint32_t)data[i];
        if (i + 1u < len)
            w |= (uint32_t)data[i + 1u] << 8;
        if (i + 2u < len)
            w |= (uint32_t)data[i + 2u] << 16;
        if (i + 3u < len)
            w |= (uint32_t)data[i + 3u] << 24;
        st = mbox_send(base, w);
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

mbox_status_t mbp_recv_bytes(uintptr_t base, uint8_t *data, uint32_t len, mbp_wait_fn wait)
{
    uint32_t i;
    uint32_t k;
    uint32_t w;
    mbox_status_t st;

    for (i = 0u; i < len; i += 4u) {
        st = mbp_recv_word(base, &w, wait);
        if (st != MBOX_OK)
            return st;
        for (k = 0u; k < 4u && i + k < len; k++)
            data[i + k] = (uint8_t)(w >> (8u * k));
    }
    return MBOX_OK;
}

uint32_t mbp_call(uintptr_t base, uint32_t cmd, uint32_t seq, const uint8_t *data, uint32_t len,
                  uint8_t *out, uint32_t out_max, uint32_t *out_len, mbp_wait_fn wait)
{
    uint32_t hdr;
    uint32_t rlen;
    uint32_t i;
    uint32_t k;
    uint32_t w;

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
    for (i = 0u; i < rlen; i += 4u) {
        if (mbp_recv_word(base, &w, wait) != MBOX_OK)
            return MBP_ST_IO;
        for (k = 0u; k < 4u && i + k < rlen; k++)
            if (i + k < out_max)
                out[i + k] = (uint8_t)(w >> (8u * k));
    }
    *out_len = rlen;
    return rlen > out_max ? MBP_ST_IO : mbp_status(hdr);
}
