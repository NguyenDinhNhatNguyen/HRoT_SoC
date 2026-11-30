#include "sb_mock.h"
#include "secure_boot.h"
#include "soc_map.h"
#include "sha256_mock.h"
#include <string.h>

sb_mock_t g_sb;

void sb_mock_reset(void)
{
    memset(&g_sb, 0, sizeof g_sb);
    g_sb.bus_err_word = -1;
    g_sb.baud_div = 26;
    g_sb.verify_gate = 1;
}

/* Boot_Verifier CHECK, like the RTL: needs a finished digest in SHA-256 (the CPU hash left it in sha256_mock)
 * and APP_VER >= MIN_VER, then compares the 8 HASH words with the golden slot read as big-endian words */
static void bv_run(void)
{
    uint32_t i;
    uint32_t w;
    int ok = g_mock.done && !g_mock.busy && g_sb.bv_app_ver >= g_sb.bv_min_ver;

    g_sb.bv_checked = 1;
    g_sb.bv_checks++;
    for (i = 0u; ok && i < 8u; i++) {
        const uint8_t *gd = &g_sb.golden[4u * i];
        w = ((uint32_t)gd[0] << 24) | ((uint32_t)gd[1] << 16) | ((uint32_t)gd[2] << 8) | (uint32_t)gd[3];
        if (w != g_mock.digest[i])
            ok = 0;
    }
    if (g_sb.bv_force_fail)
        ok = 0;
    g_sb.bv_ok = ok;
    g_sb.bv_fail = !ok;
    if (ok && g_sb.bv_app_ver > g_sb.bv_min_ver)
        g_sb.bv_min_ver = g_sb.bv_app_ver;
    g_sb.bv_busy_polls = 2u;
}

/* App ROM port B read by the CPU: one aligned 32-bit word, little-endian like the RISC-V core sees it.
 * sha256_digest_mem() of the Secure Boot hash reads the App ROM through here */
uint32_t hal_host_memread32(uintptr_t addr)
{
    uint32_t off = (uint32_t)(addr - SOC_APP_ROM_BASE);
    uint32_t w;

    g_sb.rom_reads++;
    if (addr < SOC_APP_ROM_BASE || off >= sizeof g_sb.app_rom || (off & 3u) != 0u) {
        g_sb.bad_access++;
        return 0u;
    }
    if ((int)(off / 4u) == g_sb.bus_err_word && !(g_sb.bus_err & BUS_ERR_VALID)) {
        g_sb.bus_err = BUS_ERR_VALID | (2u << 2);           /* SLVERR on a read */
        g_sb.bus_err_addr = (uint32_t)addr;
    }
    memcpy(&w, &g_sb.app_rom[off], 4);
    return w;
}

uint32_t hal_host_mmio_read32(uintptr_t addr)
{
    uint32_t w;

    if (addr >= SB_GOLDEN_ADDR && addr < SB_GOLDEN_ADDR + 32u) {
        if (g_sb.golden_bus_err && !(g_sb.bus_err & BUS_ERR_VALID)) {
            g_sb.bus_err = BUS_ERR_VALID | (2u << 2);       /* SLVERR on a read */
            g_sb.bus_err_addr = (uint32_t)addr;
        }
        /* big-endian words H0..H7 (I-03): the top byte of word i is digest byte 4i */
        {
            const uint8_t *g = &g_sb.golden[(addr - SB_GOLDEN_ADDR) & ~3u];
            w = ((uint32_t)g[0] << 24) | ((uint32_t)g[1] << 16) | ((uint32_t)g[2] << 8) | (uint32_t)g[3];
        }
        return w;
    }
    switch (addr) {
    case SOC_MAILBOX_BASE + MBOX_STATUS:
        return g_sb.mbox_in_full ? MBOX_ST_IN_FULL : 0u;
    case SOC_MAILBOX_BASE + MBOX_IN:
        g_sb.mbox_in_reads++;
        g_sb.mbox_in_full = 0;
        return g_sb.mbox_in;
    case SOC_SYSCSR_BASE + SYSCSR_APP_CTRL:
        return g_sb.app_ctrl;
    case SOC_APP_ROM_BASE + SB_APP_VER_OFF:
        memcpy(&w, &g_sb.app_rom[SB_APP_VER_OFF], 4);
        return w;
    case SOC_BV_BASE + BV_STATUS:
        if (g_sb.bv_checked && (g_sb.bv_never_done || g_sb.bv_busy_polls != 0u)) {
            if (!g_sb.bv_never_done)
                g_sb.bv_busy_polls--;
            return BV_ST_CHECKED | BV_ST_BUSY | (g_sb.bv_key_lock ? BV_ST_KEY_LOCKED : 0u);
        }
        return (g_sb.bv_checked ? BV_ST_CHECKED : 0u) | (g_sb.bv_key_lock ? BV_ST_KEY_LOCKED : 0u)
               | (g_sb.bv_ok ? BV_ST_VERIFIED : 0u) | (g_sb.bv_fail ? BV_ST_FAIL : 0u);
    case SOC_BV_BASE + BV_APP_VER:
        return g_sb.bv_app_ver;
    case SOC_BV_BASE + BV_MIN_VER:
        return g_sb.bv_min_ver;
    case SOC_SYSCSR_BASE + SYSCSR_BUS_ERR:
        return g_sb.bus_err;
    case SOC_SYSCSR_BASE + SYSCSR_BUS_ERR_ADDR:
        return g_sb.bus_err_addr;
    case SOC_WDT_BASE + WDT_CTRL:
        return g_sb.wdt_en;
    case SOC_WDT_BASE + WDT_LOAD:
        return g_sb.wdt_load;
    case SOC_SYSCSR_BASE + SYSCSR_GUARD:
        if (!g_sb.lock)
            return 0u;
        g_sb.guard_polls++;
        if (g_sb.zero_never_done || g_sb.guard_polls < 4u)
            return GUARD_LOCK | GUARD_ZERO_BUSY;
        return GUARD_LOCK | GUARD_ZERO_DONE;
    case SOC_UART0_BASE + UART_STATUS:
        return UART_ST_TX_IDLE;                             /* the line drains at once */
    case SOC_UART0_BASE + UART_BAUD_DIV:
        return g_sb.baud_div;
    case SOC_GPIO0_BASE + GPIO_DATA_OUT:
        return g_sb.led;
    default:
        g_sb.bad_access++;
        return 0u;
    }
}

void hal_host_mmio_write32(uintptr_t addr, uint32_t val)
{
    switch (addr) {
    case SOC_SYSCSR_BASE + SYSCSR_APP_CTRL:
        g_sb.app_ctrl = (val & 1u) && (g_sb.bv_ok || !g_sb.verify_gate) && !g_sb.app_run_stuck;
        return;
    case SOC_BV_BASE + BV_APP_VER:
        if (!g_sb.bv_checked)
            g_sb.bv_app_ver = val;
        return;
    case SOC_BV_BASE + BV_CTRL:
        if (val & BV_CTRL_KEY_LOCK)
            g_sb.bv_key_lock = 1;
        if ((val & BV_CTRL_CHECK) && !g_sb.bv_checked)
            bv_run();
        else if (val & BV_CTRL_CHECK)
            g_sb.bad_access++;                              /* a second CHECK: the driver must not try */
        return;
    case SOC_SYSCSR_BASE + SYSCSR_BUS_ERR:
        if (val & BUS_ERR_VALID) {
            g_sb.bus_err = 0u;
            g_sb.bus_err_addr = 0u;
        }
        return;
    case SOC_WDT_BASE + WDT_CTRL:
        if (val & WDT_CTRL_EN)
            g_sb.wdt_en = 1u;
        return;
    case SOC_WDT_BASE + WDT_LOAD:
        if (!g_sb.wdt_en)
            g_sb.wdt_load = val;                            /* locked while EN */
        return;
    case SOC_WDT_BASE + WDT_KICK:
        if (val == WDT_KICK_KEY)
            g_sb.wdt_kicks++;
        else
            g_sb.wdt_bad_key++;
        return;
    case SOC_SYSCSR_BASE + SYSCSR_GUARD:
        if (val & GUARD_LOCK)
            g_sb.lock = 1u;
        return;
    case SOC_UART0_BASE + UART_TXDATA:
        if (g_sb.log_n < sizeof g_sb.log - 1u) {
            g_sb.log[g_sb.log_n] = (char)val;
            g_sb.log_n++;
        }
        return;
    case SOC_UART0_BASE + UART_STATUS:
    case SOC_UART0_BASE + UART_IRQ_EN:
        return;
    case SOC_UART0_BASE + UART_BAUD_DIV:
        g_sb.baud_div = val;
        return;
    case SOC_GPIO0_BASE + GPIO_DATA_OUT:
        g_sb.led = val & 0xFFu;
        return;
    default:
        g_sb.bad_access++;
        return;
    }
}
