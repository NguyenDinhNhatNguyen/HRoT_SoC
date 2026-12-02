/* Secure Boot (P-13, P-25) unit test on the host: secure_boot_run() against models of the App ROM,
 * the IMEM, SYSCSR, UART0 (sb_mock.c) and SHA-256 (sha256_mock.c).
 * Since 01/12 the App ROM holds the signed image of fw_image.h. The test signs it with a reference
 * HMAC built on sha256_ref, independent of hmac_sha256.c, and checks the header, tag, version and
 * data section paths (the data goes to the App RAM through the Firewall, P-25), plus the paths that are hard to reach on the RTL: bus errors, broken SHA core,
 * Boot Guard that never finishes, SHA-256 that stops during the HMAC, the relay of the App's Mailbox
 * words to UART0 after a release (P-16), the WDT and APP_RUN read back after the release.
 * Any access outside the models (Boot_Verifier, Secure DMA, golden slot...) counts as a bad access.
 * Prints "SB RESULT: PASS|FAIL". */
#include "secure_boot.h"
#include "sb_mock.h"
#include "sha256_mock.h"
#include "sha256_ref.h"
#include "soc_map.h"
#include "fw_image.h"
#include "fw_key.h"
#include <stdio.h>
#include <string.h>

static int g_fail = 0;
static int g_pass = 0;

#define CHECK(cond, ...)                                    \
    do {                                                    \
        if (cond) {                                         \
            g_pass++;                                       \
        } else {                                            \
            g_fail++;                                       \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);   \
            printf(__VA_ARGS__);                            \
            printf("\n");                                   \
        }                                                   \
    } while (0)

#define CODE_LEN  16u                 /* the default image: 4 code words, no data */

static uint32_t g_tag_off;            /* where the tag of the image under test starts */

/* Reference HMAC-SHA256 with a 32-byte key, built on sha256_ref (RFC 2104) */
static void ref_hmac(const uint8_t key[32], const uint8_t *msg, uint32_t len, uint8_t out[32])
{
    static uint8_t buf[64 + 4096];
    uint8_t inner[32];
    uint32_t i;

    for (i = 0; i < 64u; i++)
        buf[i] = (uint8_t)((i < 32u ? key[i] : 0u) ^ 0x36u);
    memcpy(&buf[64], msg, len);
    sha256_ref(buf, 64u + len, inner);
    for (i = 0; i < 64u; i++)
        buf[i] = (uint8_t)((i < 32u ? key[i] : 0u) ^ 0x5Cu);
    memcpy(&buf[64], inner, 32);
    sha256_ref(buf, 96u, out);
}

/* Signed image in the App ROM: header || code || data || tag, the rest of the 4 KB zero */
static void build_image(uint32_t version, uint32_t data_len, const uint8_t *key)
{
    static const uint32_t code[] = { 0x02a00093u, 0x00102023u, 0x0000006fu, 0x12345678u };
    uint32_t hdr[8] = { FW_IMAGE_MAGIC, FW_IMAGE_FORMAT, version, CODE_LEN, data_len, 0u, 0u, 0u };
    uint32_t i;

    memset(g_sb.app_rom, 0, sizeof g_sb.app_rom);
    memcpy(g_sb.app_rom, hdr, sizeof hdr);
    memcpy(&g_sb.app_rom[FW_IMAGE_HDR_SIZE], code, CODE_LEN);
    for (i = 0; i < data_len; i++)
        g_sb.app_rom[FW_IMAGE_HDR_SIZE + CODE_LEN + i] = (uint8_t)(0xD0u + i);
    g_tag_off = FW_IMAGE_HDR_SIZE + CODE_LEN + data_len;
    ref_hmac(key, g_sb.app_rom, g_tag_off, &g_sb.app_rom[g_tag_off]);
}

static void make_image(void)
{
    build_image(1u, 0u, fw_key);
}

static void reset_all(void)
{
    sha256_mock_reset();
    g_mock.busy_polls = 3;
    sb_mock_reset();
    make_image();
}

/* SHA-256 blocks of a message of n bytes, padding included */
static uint32_t blocks(uint32_t n)
{
    return (n + 9u + 63u) / 64u;
}

/* The CPU read every word of the image once (header, then code, data and tag, nothing past the tag) in two
 * SPI reads, then the HMAC ran on the copy: the inner hash over key block || header || code || data, the outer
 * hash over key block || inner digest, after the 4 self-test blocks */
static void check_cpu_hash(void)
{
    uint32_t want = 4u + blocks(64u + g_tag_off) + blocks(64u + 32u);
    uint32_t words = (g_tag_off + FW_IMAGE_TAG_SIZE) / 4u;

    CHECK(g_sb.rom_reads == words && g_sb.spi_reads == 2u, "CPU read %u flash words in %u reads, expected %u in 2",
          g_sb.rom_reads, g_sb.spi_reads, words);
    CHECK(g_mock.n_start == want, "SHA-256 started %u times, expected %u", g_mock.n_start, want);
}

/* IMEM after a release: the code of the image from address 0, every other word zero */
static int imem_holds_code(const uint8_t *image)
{
    uint32_t i;

    if (memcmp(g_sb.imem, &image[FW_IMAGE_HDR_SIZE], CODE_LEN) != 0)
        return 0;
    for (i = CODE_LEN; i < sizeof g_sb.imem; i++)
        if (g_sb.imem[i] != 0u)
            return 0;
    return 1;
}

/* App RAM after a release: the data section of the image from address 0, every other word zero */
static int ram_holds_data(const uint8_t *image, uint32_t data_len)
{
    uint32_t i;

    if (memcmp(g_sb.app_ram, &image[FW_IMAGE_HDR_SIZE + CODE_LEN], data_len) != 0)
        return 0;
    for (i = data_len; i < sizeof g_sb.app_ram; i++)
        if (g_sb.app_ram[i] != 0u)
            return 0;
    return 1;
}

static void hex_of(const uint8_t *d, char *o)
{
    for (int i = 0; i < 32; i++)
        sprintf(o + 2 * i, "%02x", d[i]);
}

/* S1: good image -> App released, tag printed, code in the IMEM, nothing locked */
static void t_good(void)
{
    char hex[65];
    char line[96];
    printf("[S1] good image\n");
    reset_all();
    CHECK(secure_boot_run() == SB_RELEASED, "result");
    CHECK(g_sb.app_ctrl == 1u && g_sb.lock == 0u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(g_sb.led == SB_RELEASED, "LED=%02x", g_sb.led);
    CHECK(g_sb.wdt_en == 1u && g_sb.wdt_load == SB_WDT_LOAD, "WDT en=%u load=%u", g_sb.wdt_en, g_sb.wdt_load);
    CHECK(g_sb.wdt_kicks >= 1u && g_sb.wdt_bad_key == 0u, "WDT kicks=%u bad keys=%u", g_sb.wdt_kicks, g_sb.wdt_bad_key);
    CHECK(strstr(g_sb.log, "App version 00000001\r\nApp released\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(strstr(g_sb.log, "App released\r\n") != NULL, "log: %s", g_sb.log);
    hex_of(&g_sb.app_rom[g_tag_off], hex);
    snprintf(line, sizeof line, "App tag %s\r\n", hex);
    CHECK(strstr(g_sb.log, line) != NULL, "tag line missing, log: %s", g_sb.log);
    check_cpu_hash();
    CHECK(g_sb.imem_writes == 1024u && imem_holds_code(g_sb.app_rom),
          "IMEM writes=%u, or IMEM is not the code followed by zeros", g_sb.imem_writes);
    CHECK(g_sb.app_ram_writes == 1024u && ram_holds_data(g_sb.app_rom, 0u),
          "App RAM writes=%u, or the App RAM is not all zero (no data section)", g_sb.app_ram_writes);
    CHECK(g_sb.late_writes == 0u, "%u IMEM or App RAM writes after APP_RUN", g_sb.late_writes);
    CHECK(g_sb.baud_div == 26u, "BAUD_DIV=%u", g_sb.baud_div);
    CHECK(g_sb.bad_access == 0u, "%u accesses outside the models", g_sb.bad_access);
}

/* S2: one bit flipped in the code -> tag mismatch, Boot Guard LOCK, App never released */
static void t_tamper(void)
{
    printf("[S2] tampered image\n");
    reset_all();
    g_sb.app_rom[FW_IMAGE_HDR_SIZE + 5u] ^= 0x10u;
    CHECK(secure_boot_run() == SB_LOCKED, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(g_sb.led == SB_LOCKED, "LED=%02x", g_sb.led);
    CHECK(strstr(g_sb.log, "Tag mismatch, App locked out\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.guard_polls >= 4u, "did not wait for ZERO_DONE");
    CHECK(g_sb.imem_writes == 0u, "a rejected image reached the IMEM (%u writes)", g_sb.imem_writes);
    CHECK(g_sb.app_ram_writes == 0u, "a rejected image reached the App RAM (%u writes)", g_sb.app_ram_writes);
    check_cpu_hash();
}

/* S3: SLVERR while the CPU reads the flash over SPI -> logged, App locked out, BUS_ERR cleared (N-36) */
static void t_bus_error(void)
{
    static const int at[] = { 2, 9 };           /* during the header read, during the second read */
    uint32_t k;

    printf("[S3] bus error while reading the flash\n");
    for (k = 0u; k < 2u; k++) {
        reset_all();
        g_sb.bus_err_word = at[k];
        CHECK(secure_boot_run() == SB_BUS_ERROR, "word %d: result", at[k]);
        CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
        CHECK(g_sb.bus_err == 0u, "BUS_ERR not cleared: %x", g_sb.bus_err);
        CHECK(strstr(g_sb.log, "Bus error at 2002000c\r\nBus error while reading the flash, App locked out\r\n")
              != NULL, "log: %s", g_sb.log);
        CHECK(g_sb.led == SB_BUS_ERROR, "LED=%02x", g_sb.led);
        CHECK(g_sb.spi_reads == (at[k] < 8 ? 1u : 2u), "word %d: %u SPI reads", at[k], g_sb.spi_reads);
        CHECK(g_sb.bad_access == 0u, "%u accesses outside the models", g_sb.bad_access);
    }
}

/* S4: an old BUS_ERR from before the boot is cleared first and does not block a good image */
static void t_stale_bus_error(void)
{
    printf("[S4] stale BUS_ERR before the copy\n");
    reset_all();
    g_sb.bus_err = BUS_ERR_VALID | (3u << 2);
    g_sb.bus_err_addr = 0x70000000u;
    CHECK(secure_boot_run() == SB_RELEASED, "result");
    CHECK(g_sb.app_ctrl == 1u, "app_ctrl=%u", g_sb.app_ctrl);
}

/* S5: SHA-256 core gives wrong digests -> self-test catches it, App locked out */
static void t_selftest(void)
{
    printf("[S5] broken SHA-256 core\n");
    reset_all();
    g_mock.corrupt_hash = 1;
    CHECK(secure_boot_run() == SB_SELFTEST_FAIL, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(g_sb.rom_reads == 0u, "App ROM read after a failed self-test");
    CHECK(strstr(g_sb.log, "SHA-256 self-test failed, App locked out\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.led == SB_SELFTEST_FAIL, "LED=%02x", g_sb.led);
    CHECK(g_sb.bad_access == 0u, "%u accesses outside the models", g_sb.bad_access);
}

/* S6: SHA-256 never finishes -> timeout in the self-test, App locked out */
static void t_sha_timeout(void)
{
    printf("[S6] SHA-256 never DONE\n");
    reset_all();
    g_mock.never_done = 1;
    CHECK(secure_boot_run() == SB_SELFTEST_FAIL, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
}

/* S7: Boot Guard zeroization never finishes -> reported, App still held (LOCK is set) */
static void t_guard_stuck(void)
{
    printf("[S7] zeroization never finishes\n");
    reset_all();
    g_sb.app_rom[0] ^= 1u;
    g_sb.zero_never_done = 1;
    CHECK(secure_boot_run() == SB_HW_ERROR, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(strstr(g_sb.log, "LOCK did not finish") != NULL, "log: %s", g_sb.log);
}

/* S8: one bit flipped in the stored tag -> tag mismatch */
static void t_tag_tamper(void)
{
    printf("[S8] stored tag changed\n");
    reset_all();
    g_sb.app_rom[g_tag_off + 31u] ^= 0x80u;
    CHECK(secure_boot_run() == SB_LOCKED, "result");
    CHECK(strstr(g_sb.log, "Tag mismatch, App locked out\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.imem_writes == 0u, "IMEM written %u times", g_sb.imem_writes);
}

/* S9: SHA-256 stops answering after the self-test, during the HMAC -> bounded wait, App locked out */
static void t_hash_timeout(void)
{
    printf("[S9] SHA-256 never DONE during the HMAC\n");
    reset_all();
    g_mock.never_done_from = 5u;                                    /* the 4 self-test blocks finish */
    CHECK(secure_boot_run() == SB_HW_ERROR, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(strstr(g_sb.log, "SHA-256 error while checking the tag, App locked out\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.led == SB_HW_ERROR, "LED=%02x", g_sb.led);
}

/* S13: after a release the Master logs each Mailbox word of the App, and does nothing while IN is empty */
static void t_relay(void)
{
    uint32_t n;
    printf("[S13] App Mailbox words relayed to UART0\n");
    reset_all();
    CHECK(secure_boot_run() == SB_RELEASED, "result");
    n = g_sb.log_n;
    secure_boot_relay_app();
    CHECK(g_sb.log_n == n && g_sb.mbox_in_reads == 0u, "empty Mailbox must not log or read IN");
    g_sb.mbox_in = 0x41505031u;
    g_sb.mbox_in_full = 1;
    secure_boot_relay_app();
    CHECK(strstr(g_sb.log, "App says 41505031\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.mbox_in_full == 0 && g_sb.mbox_in_reads == 1u, "IN read %u times", g_sb.mbox_in_reads);
    g_sb.mbox_in = 0x53540002u;
    g_sb.mbox_in_full = 1;
    secure_boot_relay_app();
    CHECK(strstr(g_sb.log, "App says 53540002\r\n") != NULL, "second word, log: %s", g_sb.log);
    /* N-55: a burst with no header waiting belongs to no frame and is released unread. With a word waiting
     * it may be the data of that header's frame, so it stays */
    n = g_sb.log_n;
    g_sb.mbox_bin_full = 1;
    secure_boot_relay_app();
    CHECK(g_sb.mbox_bin_full == 0 && g_sb.mbox_back_writes == 1u && g_sb.log_n == n,
          "stray burst: released %u times, log grew %u", g_sb.mbox_back_writes, g_sb.log_n - n);
    g_sb.mbox_bin_full = 1;
    g_sb.mbox_in = 0x53540003u;
    g_sb.mbox_in_full = 1;
    secure_boot_relay_app();
    CHECK(g_sb.mbox_bin_full == 1 && g_sb.mbox_back_writes == 1u, "a burst with a word waiting was released");
    CHECK(strstr(g_sb.log, "App says 53540003\r\n") != NULL, "third word, log: %s", g_sb.log);
    CHECK(g_sb.bad_access == 0u, "%u accesses outside the models", g_sb.bad_access);
}

/* S14: header that is not an image -> refused before any HMAC */
static void t_bad_header(void)
{
    printf("[S14] bad image header\n");
    reset_all();
    g_sb.app_rom[0] ^= 0x01u;                                       /* magic */
    CHECK(secure_boot_run() == SB_LOCKED, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(strstr(g_sb.log, "Bad image header, App locked out\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_mock.n_start == 4u && g_sb.imem_writes == 0u, "SHA-256 starts=%u IMEM writes=%u", g_mock.n_start,
          g_sb.imem_writes);
}

/* S15: a failure whose LOCK does not finish either -> SB_HW_ERROR, App still held, WDT kept alive */
static void t_fail_lock_stuck(void)
{
    uint32_t kicks;
    printf("[S15] self-test failure and zeroization never finishes\n");
    reset_all();
    g_mock.corrupt_hash = 1;
    g_sb.zero_never_done = 1;
    CHECK(secure_boot_run() == SB_HW_ERROR, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(strstr(g_sb.log, "SHA-256 self-test failed, LOCK did not finish, App kept in reset\r\n") != NULL,
          "log: %s", g_sb.log);
    kicks = g_sb.wdt_kicks;
    CHECK(g_sb.wdt_en == 1u && kicks >= 2u, "WDT en=%u kicks=%u (fail and finish both kick)", g_sb.wdt_en, kicks);
}

/* S16: image accepted but APP_RUN does not stick -> reported, App locked out */
static void t_app_run_stuck(void)
{
    printf("[S16] APP_RUN does not stick\n");
    reset_all();
    g_sb.app_run_stuck = 1;
    CHECK(secure_boot_run() == SB_VERIFY_FAIL, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(strstr(g_sb.log, "APP_RUN did not stick, App locked out\r\n") != NULL, "log: %s", g_sb.log);
}

/* S18: the App ROM changes after the copy -> the IMEM still gets the verified bytes */
static void t_rom_swap(void)
{
    uint8_t verified[4096];

    printf("[S18] App ROM changes after the copy\n");
    reset_all();
    memcpy(verified, g_sb.app_rom, sizeof verified);
    g_sb.swap_rom_after_copy = 1;
    CHECK(secure_boot_run() == SB_RELEASED, "result");
    CHECK(imem_holds_code(verified), "IMEM does not hold the verified code");
    CHECK(g_sb.rom_reads == (g_tag_off + FW_IMAGE_TAG_SIZE) / 4u, "flash words read %u", g_sb.rom_reads);
}

/* S19: SLVERR while the IMEM is written -> App locked out */
static void t_imem_bus_error(void)
{
    printf("[S19] bus error while writing the IMEM\n");
    reset_all();
    g_sb.imem_bus_err_word = 7;
    CHECK(secure_boot_run() == SB_BUS_ERROR, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(strstr(g_sb.log, "Bus error while writing the IMEM, App locked out\r\n") != NULL, "log: %s", g_sb.log);
}

/* S17: trap handler body (P-24): logs the trap, locks the App, LED SB_TRAP */
static void t_trap(void)
{
    printf("[S17] trap handler\n");
    reset_all();
    secure_boot_trap(5u, 0x00000abcu, 0x70000000u);
    CHECK(g_sb.lock == 1u && g_sb.app_ctrl == 0u, "lock=%u app_ctrl=%u", g_sb.lock, g_sb.app_ctrl);
    CHECK(strstr(g_sb.log, "Trap mcause 00000005 mepc 00000abc mtval 70000000\r\nTrap, App locked out\r\n") != NULL,
          "log: %s", g_sb.log);
    CHECK(g_sb.led == SB_TRAP && g_sb.wdt_kicks >= 1u, "LED=%02x kicks=%u", g_sb.led, g_sb.wdt_kicks);
}

/* S20: valid tag but a version below FW_IMAGE_MIN_VERSION -> refused (anti-rollback) */
static void t_old_version(void)
{
    printf("[S20] version below the floor\n");
    reset_all();
    build_image(FW_IMAGE_MIN_VERSION - 1u, 0u, fw_key);
    CHECK(secure_boot_run() == SB_LOCKED, "result");
    CHECK(strstr(g_sb.log, "App version 00000000\r\nVersion below the floor, App locked out\r\n") != NULL,
          "log: %s", g_sb.log);
    CHECK(g_sb.imem_writes == 0u && g_sb.app_ctrl == 0u, "IMEM writes=%u app_ctrl=%u", g_sb.imem_writes,
          g_sb.app_ctrl);
}

/* S21: valid tag with a data section (one word, 8 bytes, the 1 KB maximum) -> data at the start of the App RAM
 * through the Firewall, the rest of the App RAM zero, code in the IMEM, App released (P-25) */
static void t_data_section(void)
{
    static const uint32_t lens[] = { 4u, 8u, FW_IMAGE_DATA_MAX };
    uint32_t k;

    printf("[S21] image with a data section\n");
    for (k = 0u; k < sizeof lens / sizeof lens[0]; k++) {
        reset_all();
        build_image(1u, lens[k], fw_key);
        CHECK(secure_boot_run() == SB_RELEASED, "result (data_len %u)", lens[k]);
        CHECK(g_sb.app_ctrl == 1u && g_sb.lock == 0u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
        CHECK(g_sb.app_ram_writes == 1024u && ram_holds_data(g_sb.app_rom, lens[k]),
              "data_len %u: App RAM writes=%u, or the App RAM is not data followed by zeros", lens[k],
              g_sb.app_ram_writes);
        CHECK(g_sb.imem_writes == 1024u && imem_holds_code(g_sb.app_rom), "data_len %u: IMEM is not the code",
              lens[k]);
        CHECK(g_sb.late_writes == 0u && g_sb.bad_access == 0u, "late writes=%u bad accesses=%u",
              g_sb.late_writes, g_sb.bad_access);
        check_cpu_hash();
    }
}

/* S25: one bit of the data section flipped -> tag mismatch, nothing reaches the App RAM or the IMEM */
static void t_data_tamper(void)
{
    printf("[S25] tampered data section\n");
    reset_all();
    build_image(1u, 64u, fw_key);
    g_sb.app_rom[FW_IMAGE_HDR_SIZE + CODE_LEN + 37u] ^= 0x04u;
    CHECK(secure_boot_run() == SB_LOCKED, "result");
    CHECK(strstr(g_sb.log, "Tag mismatch, App locked out\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.app_ram_writes == 0u && g_sb.imem_writes == 0u, "App RAM writes=%u IMEM writes=%u",
          g_sb.app_ram_writes, g_sb.imem_writes);
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
}

/* S26: SLVERR while writing the App RAM (Firewall closed) -> logged, App locked out, the IMEM never written */
static void t_ram_bus_error(void)
{
    printf("[S26] bus error while writing the App RAM\n");
    reset_all();
    build_image(1u, 8u, fw_key);
    g_sb.app_ram_bus_err_word = 1;
    CHECK(secure_boot_run() == SB_BUS_ERROR, "result");
    CHECK(strstr(g_sb.log, "Bus error at 20010004\r\nBus error while writing the App RAM, App locked out\r\n")
          != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.imem_writes == 0u, "IMEM writes=%u", g_sb.imem_writes);
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u && g_sb.bus_err == 0u, "app_ctrl=%u lock=%u bus_err=%x",
          g_sb.app_ctrl, g_sb.lock, g_sb.bus_err);
}

/* S27: data_len over 1 KB or not a multiple of 4, signed correctly -> bad header, no HMAC, nothing written */
static void t_bad_data_len(void)
{
    static const uint32_t lens[] = { FW_IMAGE_DATA_MAX + 4u, 6u };
    uint32_t k;

    printf("[S27] data length out of range\n");
    for (k = 0u; k < sizeof lens / sizeof lens[0]; k++) {
        reset_all();
        build_image(1u, lens[k], fw_key);
        CHECK(secure_boot_run() == SB_LOCKED, "result (data_len %u)", lens[k]);
        CHECK(strstr(g_sb.log, "Bad image header, App locked out\r\n") != NULL, "log: %s", g_sb.log);
        CHECK(g_mock.n_start == 4u, "SHA-256 started %u times", g_mock.n_start);
        CHECK(g_sb.app_ram_writes == 0u && g_sb.imem_writes == 0u, "App RAM writes=%u IMEM writes=%u",
              g_sb.app_ram_writes, g_sb.imem_writes);
    }
}

/* S22: image signed with another key -> tag mismatch */
static void t_wrong_key(void)
{
    uint8_t other[32];

    printf("[S22] image signed with another key\n");
    reset_all();
    memcpy(other, fw_key, sizeof other);
    other[0] ^= 0x01u;
    build_image(1u, 0u, other);
    CHECK(secure_boot_run() == SB_LOCKED, "result");
    CHECK(strstr(g_sb.log, "Tag mismatch, App locked out\r\n") != NULL, "log: %s", g_sb.log);
}

/* S23: lengths that put the tag past the 4 KB, or no code at all -> bad header, no HMAC */
static void t_bad_lengths(void)
{
    uint32_t len;

    printf("[S23] code length out of range\n");
    reset_all();
    len = SB_APP_ROM_SIZE - FW_IMAGE_HDR_SIZE - FW_IMAGE_TAG_SIZE + 4u;     /* tag would end past 4 KB */
    memcpy(&g_sb.app_rom[12], &len, 4);
    CHECK(secure_boot_run() == SB_LOCKED, "result (code_len %u)", len);
    CHECK(strstr(g_sb.log, "Bad image header, App locked out\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_mock.n_start == 4u, "SHA-256 started %u times", g_mock.n_start);
    CHECK(g_sb.rom_reads == FW_IMAGE_HDR_SIZE / 4u && g_sb.spi_reads == 1u,
          "a bad header must stop after the header read: %u words in %u reads", g_sb.rom_reads, g_sb.spi_reads);
    reset_all();
    len = 0u;
    memcpy(&g_sb.app_rom[12], &len, 4);
    CHECK(secure_boot_run() == SB_LOCKED, "result (code_len 0)");
    CHECK(strstr(g_sb.log, "Bad image header, App locked out\r\n") != NULL, "log: %s", g_sb.log);
}

/* S24: the SPI controller stays BUSY -> SB_HW_ERROR, /CS released, App locked out, nothing reaches the IMEM */
static void t_spi_stuck(void)
{
    printf("[S24] SPI flash does not answer\n");
    reset_all();
    g_sb.spi_stuck_busy = 1;
    CHECK(secure_boot_run() == SB_HW_ERROR, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(g_sb.spi_cs == 0u, "/CS still low after the timeout");
    CHECK(strstr(g_sb.log, "SPI flash did not answer, App locked out\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.led == SB_HW_ERROR, "LED=%02x", g_sb.led);
    CHECK(g_sb.imem_writes == 0u, "the IMEM was written (%u writes)", g_sb.imem_writes);
    CHECK(g_sb.bad_access == 0u, "%u accesses outside the models", g_sb.bad_access);
}

int main(void)
{
    t_good();
    t_tamper();
    t_bus_error();
    t_stale_bus_error();
    t_selftest();
    t_sha_timeout();
    t_guard_stuck();
    t_tag_tamper();
    t_hash_timeout();
    t_relay();
    t_bad_header();
    t_fail_lock_stuck();
    t_app_run_stuck();
    t_trap();
    t_rom_swap();
    t_imem_bus_error();
    t_old_version();
    t_data_section();
    t_wrong_key();
    t_bad_lengths();
    t_spi_stuck();
    t_data_tamper();
    t_ram_bus_error();
    t_bad_data_len();
    printf("\nSUMMARY SB: PASS = %d | FAIL = %d\n", g_pass, g_fail);
    printf("SB RESULT: %s\n", g_fail ? "FAIL" : "PASS");
    return g_fail != 0;
}
