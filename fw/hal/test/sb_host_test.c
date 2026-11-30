/* Secure Boot (P-13) unit test on the host: secure_boot_run() against models of the App ROM,
 * the Boot ROM golden slot, SYSCSR, UART0, GPIO0 (sb_mock.c) and SHA-256 (sha256_mock.c).
 * Covers the paths that are hard to reach on the RTL: bus error while hashing, broken SHA core,
 * Boot Guard that never finishes, SHA-256 that stops while hashing the App ROM,
 * the relay of the App's Mailbox words to UART0 after a release (P-16), since 04/11 the WDT and
 * Boot Guard LOCK on every failure path, and APP_RUN read back after the release.
 * Boot_Verifier is no longer used (P-25, 30/11): sb_mock.c counts any access to it as a bad access.
 * Prints "SB RESULT: PASS|FAIL". */
#include "secure_boot.h"
#include "sb_mock.h"
#include "sha256_mock.h"
#include "sha256_ref.h"
#include "soc_map.h"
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

/* A 4 KB App image with some code-like words, the rest zero (like a real App ROM) */
static void make_image(void)
{
    static const uint32_t words[] = { 0x02a00093u, 0x00102023u, 0x0000006fu, 0x12345678u };
    uint32_t i;

    memset(g_sb.app_rom, 0, sizeof g_sb.app_rom);
    for (i = 0; i < 4; i++)
        memcpy(&g_sb.app_rom[4 * i], &words[i], 4);
    g_sb.app_rom[SB_APP_VER_OFF] = 1u;                              /* APP_VER = 1 in the last word (I-04) */
    sha256_ref(g_sb.app_rom, sizeof g_sb.app_rom, g_sb.golden);     /* golden = sha256sum of the .bin */
}

static void reset_all(void)
{
    sha256_mock_reset();
    g_mock.busy_polls = 3;
    sb_mock_reset();
    make_image();
}

/* The CPU read every App ROM word once and hashed its copy: 64 data blocks plus the padding block after
 * the 4 self-test blocks */
static void check_cpu_hash(void)
{
    CHECK(g_sb.rom_reads == 1024u, "CPU read %u App ROM words, expected 1024", g_sb.rom_reads);
    CHECK(g_mock.n_start == 4u + 65u, "SHA-256 started %u times (4 self-test + 65 App ROM)", g_mock.n_start);
}

static void hex_of(const uint8_t *d, char *o)
{
    for (int i = 0; i < 32; i++)
        sprintf(o + 2 * i, "%02x", d[i]);
}

/* S1: good image -> App released, hash printed, nothing locked */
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
    hex_of(g_sb.golden, hex);
    snprintf(line, sizeof line, "App ROM hash %s\r\n", hex);
    CHECK(strstr(g_sb.log, line) != NULL, "hash line missing, log: %s", g_sb.log);
    check_cpu_hash();
    CHECK(g_sb.imem_writes == 1024u && memcmp(g_sb.imem, g_sb.app_rom, sizeof g_sb.imem) == 0,
          "IMEM writes=%u, or IMEM differs from the image", g_sb.imem_writes);
    CHECK(g_sb.baud_div == 26u, "BAUD_DIV=%u", g_sb.baud_div);
    CHECK(g_sb.bad_access == 0u, "%u accesses outside the models", g_sb.bad_access);
}

/* S2: one bit flipped in the App ROM -> Boot Guard LOCK, App never released */
static void t_tamper(void)
{
    printf("[S2] tampered image\n");
    reset_all();
    g_sb.app_rom[4000] ^= 0x10u;
    CHECK(secure_boot_run() == SB_LOCKED, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(g_sb.led == SB_LOCKED, "LED=%02x", g_sb.led);
    CHECK(strstr(g_sb.log, "Hash mismatch, App locked out\r\n") != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.guard_polls >= 4u, "did not wait for ZERO_DONE");
    CHECK(g_sb.imem_writes == 0u, "a rejected image reached the IMEM (%u writes)", g_sb.imem_writes);
    check_cpu_hash();
}

/* S3: SLVERR while the CPU reads the App ROM -> logged, App locked out, BUS_ERR cleared (N-36) */
static void t_bus_error(void)
{
    printf("[S3] bus error while hashing\n");
    reset_all();
    g_sb.bus_err_word = 300;
    CHECK(secure_boot_run() == SB_BUS_ERROR, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(g_sb.bus_err == 0u, "BUS_ERR not cleared: %x", g_sb.bus_err);
    CHECK(strstr(g_sb.log, "Bus error at 600004b0\r\nBus error while reading the App ROM, App locked out\r\n") != NULL,
          "log: %s", g_sb.log);
    CHECK(g_sb.led == SB_BUS_ERROR, "LED=%02x", g_sb.led);
    CHECK(g_sb.bad_access == 0u, "%u accesses outside the models", g_sb.bad_access);
}

/* S4: an old BUS_ERR from before the boot is cleared first and does not block a good image */
static void t_stale_bus_error(void)
{
    printf("[S4] stale BUS_ERR before hashing\n");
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
    CHECK(g_sb.rom_reads == 0u, "App ROM hashed after a failed self-test");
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

/* S8: golden stored in the old order (little-endian words, before 04/11) must not pass */
static void t_golden_order(void)
{
    uint8_t t;
    printf("[S8] golden stored in the wrong byte order\n");
    reset_all();
    for (int i = 0; i < 32; i += 4) {
        t = g_sb.golden[i];
        g_sb.golden[i] = g_sb.golden[i + 3];
        g_sb.golden[i + 3] = t;
        t = g_sb.golden[i + 1];
        g_sb.golden[i + 1] = g_sb.golden[i + 2];
        g_sb.golden[i + 2] = t;
    }
    CHECK(secure_boot_run() == SB_LOCKED, "result");
}

/* S9: SHA-256 stops answering after the self-test, while it hashes the App ROM -> bounded wait,
 * App locked out */
static void t_hash_timeout(void)
{
    printf("[S9] SHA-256 never DONE while hashing the App ROM\n");
    reset_all();
    g_mock.never_done_from = 5u;                                    /* the 4 self-test blocks finish */
    CHECK(secure_boot_run() == SB_HW_ERROR, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(strstr(g_sb.log, "SHA-256 error while hashing, App locked out\r\n") != NULL, "log: %s", g_sb.log);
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
    CHECK(g_sb.bad_access == 0u, "%u accesses outside the models", g_sb.bad_access);
}

/* S14: bus error while reading the golden hash -> not trusted, App locked out (Nguyen's note, 04/11) */
static void t_golden_bus_error(void)
{
    printf("[S14] bus error while reading the golden hash\n");
    reset_all();
    g_sb.golden_bus_err = 1;
    CHECK(secure_boot_run() == SB_BUS_ERROR, "result");
    CHECK(g_sb.app_ctrl == 0u && g_sb.lock == 1u, "app_ctrl=%u lock=%u", g_sb.app_ctrl, g_sb.lock);
    CHECK(strstr(g_sb.log, "Bus error at 00000fe0\r\nBus error while reading the golden hash, App locked out\r\n")
          != NULL, "log: %s", g_sb.log);
    CHECK(g_sb.bus_err == 0u && g_sb.led == SB_BUS_ERROR, "BUS_ERR=%x LED=%02x", g_sb.bus_err, g_sb.led);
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

/* S16: hash matches but APP_RUN does not stick -> reported, App locked out */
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
    CHECK(memcmp(g_sb.imem, verified, sizeof verified) == 0, "IMEM does not hold the verified image");
    CHECK(g_sb.rom_reads == 1024u, "App ROM read %u times", g_sb.rom_reads);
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

int main(void)
{
    t_good();
    t_tamper();
    t_bus_error();
    t_stale_bus_error();
    t_selftest();
    t_sha_timeout();
    t_guard_stuck();
    t_golden_order();
    t_hash_timeout();
    t_relay();
    t_golden_bus_error();
    t_fail_lock_stuck();
    t_app_run_stuck();
    t_trap();
    t_rom_swap();
    t_imem_bus_error();
    printf("\nSUMMARY SB: PASS = %d | FAIL = %d\n", g_pass, g_fail);
    printf("SB RESULT: %s\n", g_fail ? "FAIL" : "PASS");
    return g_fail != 0;
}
