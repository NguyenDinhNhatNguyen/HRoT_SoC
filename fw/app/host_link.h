/*
 * host_link.h -- App Core side of the link to an outside Host on UART1 (M9)
 *
 * The Host sends frames 0xA5, TYPE, LEN, payload. The App Core never holds a key: it hands the payload to
 * the Secure core (KX_START, KX_FINISH, SESS_DEC, SESS_ENC on the Mailbox, fw/hal/mbox_proto.h) and sends
 * the answer back. Frame types and the handshake: docs/spec/Mailbox_Ascon_Protocol.md, Host side:
 * fw/tools/kx_host.py.
 *   HELLO  01  Nh (16)                 -> SERVER 81  Ns || Ts (48)
 *   FINISH 02  Th (32)                 -> READY  82  (empty)
 *   CMD    03  nonce || ct || tag (33) -> SEALED 83  nonce || ct || tag (34): the LEDs are set to the one
 *                                          plaintext byte, the answer seals { LEDs, switches }
 *   anything the Secure core or the frame check refuses -> ERR 8F, one byte: the STATUS (MBP_ST_*)
 * Call host_link_poll() often: it never waits for a byte, but a frame it has taken is answered at once, which
 * takes as long as the Secure core needs.
 */
#ifndef HOST_LINK_H
#define HOST_LINK_H

#include <stdint.h>

#define HL_SYNC      0xA5u
#define HL_HELLO     0x01u
#define HL_FINISH    0x02u
#define HL_CMD       0x03u
#define HL_SERVER    0x81u
#define HL_READY     0x82u
#define HL_SEALED    0x83u
#define HL_ERR       0x8Fu

#define HL_PAYLOAD_MAX  48u         /* largest payload a Host frame may carry */

/* Take the bytes waiting in the UART1 RX FIFO, handle a frame that is complete */
void host_link_poll(void);

/* 1 and the new value when a CMD frame set the LEDs since the last call */
int host_link_take_led(uint8_t *led);

#endif /* HOST_LINK_H */
