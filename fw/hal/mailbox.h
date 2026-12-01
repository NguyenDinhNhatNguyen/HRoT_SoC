/*
 * mailbox.h -- Driver for the two-way Mailbox between the Secure and the App world (P-16)
 *
 * Register map: docs/spec/SoC_Memory_Map.md (offsets and bits in soc_map.h). Each side has a
 * one-word OUT slot towards the other side and reads the other side's word from IN.
 * Every function takes the base of this side's window: SOC_MAILBOX_BASE on the Master Core,
 * APP_MAILBOX_BASE on the App Core. Polling only.
 * No libc and no multiply/divide: runs on plain rv32i, and has no constant data, so it also
 * works on the App Core (no .rodata there, see fw/app/app.ld).
 *
 * Besides the single word, each direction has a burst buffer of MBOX_BURST_WORDS words (N-47): the sender
 * fills its TX buffer and writes the length, the receiver reads the words and releases the burst. The two
 * paths are independent. mbox_burst_* does not change the frame format of the protocol, only how fast the
 * words of a frame cross.
 */
#ifndef MAILBOX_H
#define MAILBOX_H

#include <stdint.h>
#include "soc_map.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Max STATUS reads while waiting for the other side to take the previous word */
#ifndef MBOX_POLL_LIMIT
#define MBOX_POLL_LIMIT  100000u
#endif

typedef enum {
    MBOX_OK          =  0,
    MBOX_ERR_TIMEOUT = -1,   /* the other side did not read the previous word within MBOX_POLL_LIMIT reads */
    MBOX_EMPTY       = -2,   /* mbox_recv: no word waiting. mbox_burst_recv: no burst waiting */
    MBOX_ERR_ARG     = -3    /* mbox_burst_*: 0 or more than MBOX_BURST_WORDS words, or the burst does not fit */
} mbox_status_t;

/* Send one word, waiting while the previous one is still unread (OUT_FULL) */
mbox_status_t mbox_send(uintptr_t base, uint32_t word);

/* Take the waiting word if there is one (does not wait) */
mbox_status_t mbox_recv(uintptr_t base, uint32_t *word);

/* Send n words (1 to MBOX_BURST_WORDS) as one burst, waiting while the previous burst is not released */
mbox_status_t mbox_burst_send(uintptr_t base, const uint32_t *words, uint32_t n);

/* Take the waiting burst if there is one (does not wait): copies its words to dst, sets *n and releases it.
 * A burst longer than max_words stays untouched and gives MBOX_ERR_ARG with *n set; free it with mbox_burst_release */
mbox_status_t mbox_burst_recv(uintptr_t base, uint32_t *dst, uint32_t max_words, uint32_t *n);

/* Release the waiting burst without reading it */
void mbox_burst_release(uintptr_t base);

#ifdef __cplusplus
}
#endif
#endif /* MAILBOX_H */
