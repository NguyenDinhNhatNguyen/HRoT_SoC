/*
 * mbox_proto.h -- Frames of the Ascon mailbox protocol (I-10, P-36), shared by both cores
 *
 * Specification: docs/spec/Mailbox_Ascon_Protocol.md. A frame is one header word, then the data bytes
 * packed little-endian into words (byte 0 in bits 7:0), the last word padded with zeros:
 *   request  (App -> Secure): [31:24] 0xC0 | CMD, [23:16] SEQ, [15:12] 0,      [11:0] LEN
 *   response (Secure -> App): [31:24] 0xD0 | CMD, [23:16] SEQ, [15:12] STATUS, [11:0] LEN
 * The header crosses on the one-word path, the data words in bursts of up to 32 words (N-55).
 * No tables and no constant data, the same code serves both cores.
 */
#ifndef MBOX_PROTO_H
#define MBOX_PROTO_H

#include <stdint.h>
#include "mailbox.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MBP_KIND_REQ      0xC0u
#define MBP_KIND_RSP      0xD0u

#define MBP_CMD_ENCRYPT   1u        /* data = plaintext, reply = nonce || ciphertext || tag */
#define MBP_CMD_DECRYPT   2u        /* data = nonce || ciphertext || tag, reply = plaintext */
#define MBP_CMD_KX_START  3u        /* data = Nh (16), reply = Ns (16) || Ts (32): start a key exchange (M9) */
#define MBP_CMD_KX_FINISH 4u        /* data = Th (32), no reply data: the Host proved it holds the root key */
#define MBP_CMD_SESS_ENC  5u        /* like ENCRYPT, with the session key */
#define MBP_CMD_SESS_DEC  6u        /* like DECRYPT, with the session key */

#define MBP_ST_OK         0u
#define MBP_ST_TAG        1u        /* tag mismatch, no plaintext returned */
#define MBP_ST_LEN        2u        /* LEN 0, too long, or a DECRYPT shorter than 33 bytes */
#define MBP_ST_CMD        3u        /* unknown CMD */
#define MBP_ST_TIMEOUT    4u        /* the rest of the frame did not arrive in time */
#define MBP_ST_NOKEY      5u        /* SESS_ENC or SESS_DEC with no session, or KX_FINISH with no KX_START before it */
#define MBP_ST_HW         6u        /* the SHA-256 accelerator failed during a key exchange */
#define MBP_ST_REPLAY     7u        /* SESS_DEC with a nonce that is not in the Host's sequence: repeated, old or foreign */
#define MBP_ST_LIMIT      8u        /* nonce counter used up: ENCRYPT and KX_START until the next boot, SESS_ENC ends the session */
#define MBP_ST_IO         0xFu     /* mbp_call only: no response, or one that does not match the request */

#define MBP_TEXT_MAX      256u      /* plaintext or ciphertext bytes in one frame */
#define MBP_NONCE_SIZE    16u
#define MBP_TAG_SIZE      16u
#define MBP_OVERHEAD      (MBP_NONCE_SIZE + MBP_TAG_SIZE)
#define MBP_DATA_MAX      (MBP_TEXT_MAX + MBP_OVERHEAD)    /* largest data part of any frame */

static inline uint32_t mbp_header(uint32_t kind, uint32_t cmd, uint32_t seq, uint32_t status, uint32_t len)
{
    return ((kind | (cmd & 0xFu)) << 24) | ((seq & 0xFFu) << 16) | ((status & 0xFu) << 12) | (len & 0xFFFu);
}

static inline int mbp_is_request(uint32_t w)
{
    return (w >> 28) == (MBP_KIND_REQ >> 4);
}

static inline int mbp_is_response(uint32_t w)
{
    return (w >> 28) == (MBP_KIND_RSP >> 4);
}

static inline uint32_t mbp_cmd(uint32_t w)    { return (w >> 24) & 0xFu; }
static inline uint32_t mbp_seq(uint32_t w)    { return (w >> 16) & 0xFFu; }
static inline uint32_t mbp_status(uint32_t w) { return (w >> 12) & 0xFu; }
static inline uint32_t mbp_len(uint32_t w)    { return w & 0xFFFu; }

/* Called while a receive waits for the next word: NULL polls, the Secure core passes a WFI sleep */
typedef void (*mbp_wait_fn)(void);

/* Send len bytes as ceil(len / 4) words, in bursts of up to MBOX_BURST_WORDS words (N-55).
 * MBOX_ERR_TIMEOUT if the other side stops releasing them */
mbox_status_t mbp_send_bytes(uintptr_t base, const uint8_t *data, uint32_t len);

/* Receive one word on the one-word path (the header), waiting at most MBOX_POLL_LIMIT checks (each followed
 * by wait() when not NULL) */
mbox_status_t mbp_recv_word(uintptr_t base, uint32_t *word, mbp_wait_fn wait);

/* Receive the bursts of ceil(len / 4) words into len bytes (the padding bytes of the last word are dropped).
 * Each burst may take MBOX_POLL_LIMIT checks: MBOX_ERR_TIMEOUT after that. MBOX_ERR_ARG when a burst does
 * not have the length LEN calls for (it is released, the frame is refused) */
mbox_status_t mbp_recv_bytes(uintptr_t base, uint8_t *data, uint32_t len, mbp_wait_fn wait);

/* Client side (App core): send one request (header + len data bytes), then read the response. Up to
 * out_max response bytes go to out, *out_len gets the response LEN. Returns the STATUS of the response,
 * MBP_ST_LEN without sending anything when len is above MBP_DATA_MAX,
 * or MBP_ST_IO when the Mailbox times out, the response is not for this CMD and SEQ, a burst has the
 * wrong length, or the response is longer than out_max (the extra words are read and dropped) */
uint32_t mbp_call(uintptr_t base, uint32_t cmd, uint32_t seq, const uint8_t *data, uint32_t len,
                  uint8_t *out, uint32_t out_max, uint32_t *out_len, mbp_wait_fn wait);

#ifdef __cplusplus
}
#endif
#endif /* MBOX_PROTO_H */
