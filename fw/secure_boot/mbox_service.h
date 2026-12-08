/*
 * mbox_service.h -- Ascon mailbox service of the Secure core (I-10, P-36)
 *
 * secure_boot_relay_app() hands every request header from the App (mbp_is_request) to mbox_service_frame(),
 * which reads the rest of the frame, runs ENCRYPT or DECRYPT with the mailbox key (mbox_key.h) and sends the
 * response frame back. Specification: docs/spec/Mailbox_Ascon_Protocol.md.
 * One frame at a time, the buffer is cleared after each one. A frame whose bursts stop coming is dropped
 * after MBOX_POLL_LIMIT checks with STATUS 4, so the caller always gets back to kick the WDT. A burst of the
 * wrong length is released and the frame answered with STATUS 2.
 */
#ifndef MBOX_SERVICE_H
#define MBOX_SERVICE_H

#include <stdint.h>
#include "mbox_proto.h"

#ifdef __cplusplus
extern "C" {
#endif

/* AD of every mailbox ciphertext: domain separation, not the header, so a blob decrypts again later */
#define MBOX_AD_SIZE  8u

/* Once per boot, first thing in main(): move the boot epoch on (kept in Secure RAM through a reset with the
 * power on) and put it in the upper half of the ENCRYPT nonce and Ns counters. Without it the epoch is 0 */
void mbox_service_boot(void);

/* Wait between two bursts of a frame: NULL polls (host test), main.c passes its WFI sleep (P-38) */
void mbox_service_set_wait(mbp_wait_fn wait);

/* Serve one frame whose header word was already read from the Secure side of the Mailbox */
void mbox_service_frame(uint32_t header);

/* Forget the key exchange in progress and the session key (call when the App is locked out) */
void mbox_service_wipe_session(void);

/* Encryptions done since the boot (lower half of the nonce counter), for tests */
uint32_t mbox_service_count(void);

#ifdef HAL_HOST_MODEL
/* Host test only: set the low half of the ENCRYPT, Ns and session nonce counters, to reach their limit */
void mbox_service_test_counters(uint32_t sv_lo, uint32_t kx_lo, uint32_t sess_lo);
#endif

#ifdef __cplusplus
}
#endif
#endif /* MBOX_SERVICE_H */
