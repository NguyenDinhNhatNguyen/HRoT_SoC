/*
 * secure_boot.c -- Secure Boot of the Master Core (see secure_boot.h)
 *
 * 1. UART0 log on, WDT on (1 s), SHA-256 self-test (NIST vectors, CPU through the HAL)
 * 2. Clear SYSCSR.BUS_ERR, read the 32-byte header from the flash (SPI, read 03h) into Secure RAM
 * 3. Header check (fw_image.h: magic, format, lengths), the tag must lie inside the 4 KB. Then read the rest
 *    of the image (code, data, tag) right after the header copy, and nothing past the tag: a short image boots
 *    faster. The flash is not read again, so what gets checked is what the App Core runs
 * 4. HMAC-SHA256 with the key of fw_key.h over header || code || data, compared with the tag of the
 *    image (constant time). The tag is logged as "App tag <64 hex digits>"
 * 5. Version of the header against FW_IMAGE_MIN_VERSION (anti-rollback floor built into the Secure ROM)
 * 6. Data section to the App RAM through the Firewall (0x2001_0000, open while the App Core is held, N-42),
 *    the rest of the 4 KB App RAM cleared, so the App starts from a known RAM with its .data in place
 * 7. Code to the IMEM from address 0, the rest of the 4 KB IMEM cleared, then APP_CTRL.APP_RUN = 1,
 *    and APP_RUN must read back 1. The release is this firmware's decision alone. Nothing of the image
 *    reaches the Normal world before the tag and the version are accepted
 * 8. Result in SYSCSR.BOOT_STATUS (the LEDs), UART drained
 * Every failure ends in Boot Guard LOCK: the App is held until POR and its RAM is cleared (fail-safe,
 * Nguyen's note on P-13, 04/11). If LOCK does not finish the result is SB_HW_ERROR. A hang anywhere is
 * caught by the WDT, and LOCK survives its reset.
 * A trap goes to secure_boot_trap() (P-24): logged, then the same LOCK as any failure.
 * After the boot, main() kicks the WDT for ever and, after a release, secure_boot_relay_app() logs
 * the App's Mailbox words on UART0 (P-16) and serves its Ascon requests (mbox_service.c, I-10, P-36).
 */
#include "secure_boot.h"
#include "sha256_hal.h"
#include "hmac_sha256.h"
#include "fw_image.h"
#include "fw_key.h"
#include "mailbox.h"
#include "spi.h"
#include "mbox_proto.h"
#include "mbox_service.h"
#include "uart.h"
#include "wdt.h"
#include "hal_io.h"
#include "soc_map.h"

#ifndef SB_GUARD_POLL_LIMIT
#define SB_GUARD_POLL_LIMIT  100000u    /* zeroization clears 1024 words, one per cycle */
#endif

/* The App image in Secure RAM: what gets verified is what the App Core runs */
static uint32_t sb_image[SB_APP_ROM_SIZE / 4u];

static void log_str(const char *s)
{
    (void)uart_puts(SOC_UART0_BASE, s);
}

static void log_hex(uint32_t v)
{
    (void)uart_put_hex32(SOC_UART0_BASE, v);
}

static uint32_t load_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static sb_result_t finish(sb_result_t r)
{
    HAL_WR32(SOC_SYSCSR_BASE, SYSCSR_BOOT_STATUS, (uint32_t)r);
    (void)uart_flush(SOC_UART0_BASE);
    wdt_kick();
    return r;
}

static sb_result_t lock_app(void)
{
    uint32_t n;

    HAL_WR32(SOC_SYSCSR_BASE, SYSCSR_GUARD, GUARD_LOCK);
    for (n = SB_GUARD_POLL_LIMIT; n != 0u; n--) {
        if (HAL_RD32(SOC_SYSCSR_BASE, SYSCSR_GUARD) & GUARD_ZERO_DONE)
            return SB_LOCKED;
    }
    return SB_HW_ERROR;
}

/* Every failure: lock the App out, log why, show r (or SB_HW_ERROR if LOCK did not finish) */
static sb_result_t fail(sb_result_t r, const char *why)
{
    wdt_kick();
    log_str(why);
    if (lock_app() != SB_LOCKED) {
        log_str(", LOCK did not finish, App kept in reset\n");
        return finish(SB_HW_ERROR);
    }
    log_str(", App locked out\n");
    return finish(r);
}

/* SYSCSR.BUS_ERR VALID: log the address and clear it. Returns 1 when there was an error */
static int bus_error_seen(void)
{
    if ((HAL_RD32(SOC_SYSCSR_BASE, SYSCSR_BUS_ERR) & BUS_ERR_VALID) == 0u)
        return 0;
    log_str("Bus error at ");
    log_hex(HAL_RD32(SOC_SYSCSR_BASE, SYSCSR_BUS_ERR_ADDR));
    log_str("\n");
    HAL_WR32(SOC_SYSCSR_BASE, SYSCSR_BUS_ERR, BUS_ERR_VALID);
    return 1;
}

/* Read words of the image from flash byte address addr into the same place of sb_image (SPI, N-53).
 * Returns SB_RELEASED when the read went through, else the result of fail() */
static sb_result_t read_flash(uint32_t addr, uint32_t words)
{
    spi_status_t st = spi_flash_read(SOC_SPI_BASE, addr, &sb_image[addr / 4u], words);

    if (bus_error_seen())
        return fail(SB_BUS_ERROR, "Bus error while reading the flash");
    if (st != SPI_OK)
        return fail(SB_HW_ERROR, "SPI flash did not answer");
    return SB_RELEASED;
}

/* Write a 4 KB window of the Normal world (IMEM or App RAM): n words of src from offset 0, zeros after */
static void fill_window(uintptr_t base, const uint32_t *src, uint32_t n)
{
    uint32_t i;

    for (i = 0u; i < SB_NORMAL_MEM_SIZE / 4u; i++)
        HAL_WR32(base, 4u * i, i < n ? src[i] : 0u);
    wdt_kick();
}

sb_result_t secure_boot_run(void)
{
    const fw_image_hdr_t *hdr = (const fw_image_hdr_t *)sb_image;
    const uint8_t *bytes = (const uint8_t *)sb_image;
    uint8_t tag[HMAC_SHA256_TAG_SIZE];
    sha256_status_t st;
    sb_result_t r;
    uint32_t tag_off;
    uint32_t i;

    uart_init(SOC_UART0_BASE, UART_BAUD_DIV_DEFAULT);
    log_str("HRoT secure boot\n");
    wdt_start(SB_WDT_LOAD);

    if (sha256_selftest() != SHA256_OK)
        return fail(SB_SELFTEST_FAIL, "SHA-256 self-test failed");

    HAL_WR32(SOC_SYSCSR_BASE, SYSCSR_BUS_ERR, BUS_ERR_VALID);       /* start from a clean BUS_ERR */
    r = read_flash(0u, FW_IMAGE_HDR_SIZE / 4u);
    if (r != SB_RELEASED)
        return r;
    if (!fw_image_hdr_ok(hdr) || fw_image_tag_off(hdr) > SB_APP_ROM_SIZE - FW_IMAGE_TAG_SIZE)
        return fail(SB_LOCKED, "Bad image header");
    tag_off = fw_image_tag_off(hdr);
    r = read_flash(FW_IMAGE_HDR_SIZE, (tag_off + FW_IMAGE_TAG_SIZE - FW_IMAGE_HDR_SIZE) / 4u);
    if (r != SB_RELEASED)
        return r;

    /* Little-endian core: the bytes of sb_image are the bytes of the image as built */
    st = hmac_sha256(fw_key, FW_KEY_SIZE, sb_image, tag_off, tag);
    wdt_kick();
    if (st != SHA256_OK)
        return fail(SB_HW_ERROR, "SHA-256 error while checking the tag");
    log_str("App tag ");
    for (i = 0u; i < HMAC_SHA256_TAG_SIZE; i += 4u)
        log_hex(load_be32(&tag[i]));
    log_str("\n");
    if (sha256_compare(tag, &bytes[tag_off], HMAC_SHA256_TAG_SIZE) != 0)
        return fail(SB_LOCKED, "Tag mismatch");

    log_str("App version ");
    log_hex(hdr->version);
    log_str("\n");
    if (hdr->version < FW_IMAGE_MIN_VERSION)
        return fail(SB_LOCKED, "Version below the floor");

    fill_window(SOC_APP_RAM_BASE, &sb_image[(FW_IMAGE_HDR_SIZE + hdr->code_len) / 4u], hdr->data_len / 4u);
    if (bus_error_seen())
        return fail(SB_BUS_ERROR, "Bus error while writing the App RAM");
    fill_window(SOC_IMEM_BASE, &sb_image[FW_IMAGE_HDR_SIZE / 4u], hdr->code_len / 4u);
    if (bus_error_seen())
        return fail(SB_BUS_ERROR, "Bus error while writing the IMEM");

    HAL_WR32(SOC_SYSCSR_BASE, SYSCSR_APP_CTRL, 1u);
    if ((HAL_RD32(SOC_SYSCSR_BASE, SYSCSR_APP_CTRL) & 1u) == 0u)
        return fail(SB_VERIFY_FAIL, "APP_RUN did not stick");
    log_str("App released\n");
    return finish(SB_RELEASED);
}

void secure_boot_relay_app(void)
{
    uint32_t w;
    uint32_t st = HAL_RD32(SOC_MAILBOX_BASE, MBOX_STATUS);

    /* A burst with no header waiting belongs to no frame (its header was refused, or it came late): drop it,
     * so it neither keeps the Mailbox interrupt up nor gets taken as the data of the next frame. The App writes
     * a header before its bursts, so a burst of a new frame always comes with IN_FULL set */
    if ((st & (MBOX_ST_BIN_FULL | MBOX_ST_IN_FULL)) == MBOX_ST_BIN_FULL)
        mbox_burst_release(SOC_MAILBOX_BASE);
    if ((st & MBOX_ST_IN_FULL) == 0u || mbox_recv(SOC_MAILBOX_BASE, &w) != MBOX_OK)
        return;
    if (mbp_is_request(w)) {
        mbox_service_frame(w);          /* Ascon request (I-10, P-36), answered on the Mailbox, not logged */
        return;
    }
    log_str("App says ");
    log_hex(w);
    log_str("\n");
}

void secure_boot_trap(uint32_t mcause, uint32_t mepc, uint32_t mtval)
{
    log_str("Trap mcause ");
    log_hex(mcause);
    log_str(" mepc ");
    log_hex(mepc);
    log_str(" mtval ");
    log_hex(mtval);
    log_str("\n");
    (void)fail(SB_TRAP, "Trap");
}
