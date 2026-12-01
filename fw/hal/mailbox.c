/*
 * mailbox.c -- Mailbox driver (see mailbox.h)
 */
#include "mailbox.h"
#include "hal_io.h"

mbox_status_t mbox_send(uintptr_t base, uint32_t word)
{
    uint32_t n;

    for (n = MBOX_POLL_LIMIT; n != 0u; n--) {
        if ((HAL_RD32(base, MBOX_STATUS) & MBOX_ST_OUT_FULL) == 0u) {
            HAL_WR32(base, MBOX_OUT, word);
            return MBOX_OK;
        }
    }
    return MBOX_ERR_TIMEOUT;
}

mbox_status_t mbox_recv(uintptr_t base, uint32_t *word)
{
    if ((HAL_RD32(base, MBOX_STATUS) & MBOX_ST_IN_FULL) == 0u)
        return MBOX_EMPTY;
    *word = HAL_RD32(base, MBOX_IN);
    return MBOX_OK;
}

mbox_status_t mbox_burst_send(uintptr_t base, const uint32_t *words, uint32_t n)
{
    uint32_t i, t;

    if (n == 0u || n > MBOX_BURST_WORDS)
        return MBOX_ERR_ARG;
    for (t = MBOX_POLL_LIMIT; t != 0u; t--) {
        if ((HAL_RD32(base, MBOX_STATUS) & MBOX_ST_BOUT_FULL) == 0u) {
            for (i = 0u; i < n; i++)
                HAL_WR32(base, MBOX_TXBUF + 4u * i, words[i]);
            HAL_WR32(base, MBOX_BLEN, n);
            return MBOX_OK;
        }
    }
    return MBOX_ERR_TIMEOUT;
}

mbox_status_t mbox_burst_recv(uintptr_t base, uint32_t *dst, uint32_t max_words, uint32_t *n)
{
    uint32_t i, len;

    if ((HAL_RD32(base, MBOX_STATUS) & MBOX_ST_BIN_FULL) == 0u)
        return MBOX_EMPTY;
    len = HAL_RD32(base, MBOX_BLEN);
    *n = len;
    if (len > max_words)
        return MBOX_ERR_ARG;
    for (i = 0u; i < len; i++)
        dst[i] = HAL_RD32(base, MBOX_RXBUF + 4u * i);
    HAL_WR32(base, MBOX_BACK, 0u);
    return MBOX_OK;
}

void mbox_burst_release(uintptr_t base)
{
    HAL_WR32(base, MBOX_BACK, 0u);
}
