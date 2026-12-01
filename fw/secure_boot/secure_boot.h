/*
 * secure_boot.h -- Secure Boot of the Master Core (P-13)
 *
 * secure_boot_run() checks the App ROM and either releases the App Core or locks it out.
 * It only touches the hardware through the HAL, the UART driver and HAL_RD32/HAL_WR32, so the
 * same code runs on the RTL (fw/secure_boot/main.c), on the virtual platform (vp_sim --fw)
 * and in the host unit test (fw/hal/test/sb_host_test.c).
 */
#ifndef SECURE_BOOT_H
#define SECURE_BOOT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The App ROM holds the Normal firmware image of fw/hal/fw_image.h (header, code, HMAC tag) until the
 * SPI flash exists (N-44). Since 01/12 the image carries its own tag, so the Boot ROM has no golden hash */
#define SB_APP_ROM_SIZE   4096u          /* the whole App ROM is copied into Secure RAM, one read per word */
#define SB_WDT_LOAD       50000000u      /* WDT timeout: 1 s at 50 MHz, Secure Boot takes a few ms */

/* Result, also shown on the LEDs (SYSCSR.BOOT_STATUS). Every result but SB_RELEASED comes with Boot Guard LOCK
 * (App held until POR, App RAM cleared), except SB_HW_ERROR from a LOCK that did not finish */
typedef enum {
    SB_RELEASED      = 0x01,   /* image accepted: App Core released */
    SB_LOCKED        = 0xEE,   /* image refused: bad header, tag mismatch, version below the floor,
                                  or a data section (refused until the Firewall, N-42) */
    SB_BUS_ERROR     = 0xBE,   /* SYSCSR.BUS_ERR on the App ROM or the IMEM */
    SB_SELFTEST_FAIL = 0x5F,   /* SHA-256 failed its NIST self-test */
    SB_TRAP          = 0xAF,   /* a trap (access fault, illegal instruction...) reached the trap handler (P-24) */
    SB_VERIFY_FAIL   = 0xBF,   /* image accepted but APP_CTRL.APP_RUN did not read back 1 */
    SB_HW_ERROR      = 0xE0    /* SHA-256 error (timeout, busy), or LOCK did not finish */
} sb_result_t;

sb_result_t secure_boot_run(void);

/* After SB_RELEASED: if the App Core has sent a Mailbox word, log it on UART0 as
 * "App says <8 hex digits>" (P-16), or, for the header of an Ascon request (mbox_proto.h), serve the whole
 * frame with mbox_service_frame() (I-10, P-36). Does not wait, call it in the idle loop (main.c), which
 * also kicks the WDT */
void secure_boot_relay_app(void);

/* Trap handler body (P-24), called from main.c's trap_handler: logs "Trap mcause .. mepc .. mtval ..",
 * then Boot Guard LOCK like every failure, LED SB_TRAP. Returns so it can be host tested */
void secure_boot_trap(uint32_t mcause, uint32_t mepc, uint32_t mtval);

#ifdef __cplusplus
}
#endif
#endif /* SECURE_BOOT_H */
