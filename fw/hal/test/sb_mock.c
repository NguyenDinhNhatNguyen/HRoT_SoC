#include "sb_mock.h"
#include "secure_boot.h"
#include "soc_map.h"
#include <string.h>

sb_mock_t g_sb;

void sb_mock_reset(void)
{
    memset(&g_sb, 0, sizeof g_sb);
    g_sb.bus_err_word = -1;
    g_sb.imem_bus_err_word = -1;
    g_sb.app_ram_bus_err_word = -1;
    memset(g_sb.app_ram, 0xA5, sizeof g_sb.app_ram);
    g_sb.baud_div = 26;
    g_sb.spi_div = 5;
}

/* SPI window: the controller always finishes at once. The flash answers instruction 03h with the bytes of
 * app_rom from the given address, counting up. A read word counts as one App ROM read (rom_reads) */
static void spi_tx(int word, uint32_t val)
{
    uint32_t i, n = word ? 4u : 1u;
    uint32_t rx = 0;

    for (i = 0; i < n; i++) {
        uint32_t tx = (val >> (8u * i)) & 0xFFu;
        uint32_t b = 0u;

        if (g_sb.spi_phase == 0u) {
            g_sb.spi_cmd = tx;
            g_sb.spi_phase = 1u;
        } else if (g_sb.spi_phase < 4u) {
            g_sb.spi_addr = (g_sb.spi_addr << 8) | tx;
            g_sb.spi_phase++;
            if (g_sb.spi_phase == 4u)
                g_sb.spi_addr &= 0xFFFFFFu;
        } else if (g_sb.spi_cmd == 0x03u) {
            uint32_t a = g_sb.spi_addr % sizeof g_sb.app_rom;

            if ((a & 3u) == 0u && (i == 0u)) {
                g_sb.rom_reads += word ? 1u : 0u;
                if ((int)(a / 4u) == g_sb.bus_err_word && !(g_sb.bus_err & BUS_ERR_VALID)) {
                    g_sb.bus_err = BUS_ERR_VALID | (2u << 2);
                    g_sb.bus_err_addr = SOC_SPI_BASE + SPI_RXDATA;
                }
            }
            b = g_sb.app_rom[a];
            g_sb.spi_addr++;
            g_sb.spi_data = 1u;
        }
        rx |= b << (8u * i);
    }
    g_sb.spi_rx = word ? rx : (rx & 0xFFu);
}

/* App ROM port B read by the CPU: one aligned 32-bit word, little-endian like the RISC-V core sees it.
 * The Secure Boot copy loop reads the App ROM through here (via hal_host_mmio_read32) */
#define FLASH_MOCK_BASE 0x60000000u     /* mock-only address of the host copy of the flash image, there is no such window in the SoC */

uint32_t hal_host_memread32(uintptr_t addr)
{
    uint32_t off = (uint32_t)(addr - FLASH_MOCK_BASE);
    uint32_t w;

    g_sb.rom_reads++;
    if (addr < FLASH_MOCK_BASE || off >= sizeof g_sb.app_rom || (off & 3u) != 0u) {
        g_sb.bad_access++;
        return 0u;
    }
    if ((int)(off / 4u) == g_sb.bus_err_word && !(g_sb.bus_err & BUS_ERR_VALID)) {
        g_sb.bus_err = BUS_ERR_VALID | (2u << 2);           /* SLVERR on a read */
        g_sb.bus_err_addr = (uint32_t)addr;
    }
    memcpy(&w, &g_sb.app_rom[off], 4);
    if (g_sb.swap_rom_after_copy && off == sizeof g_sb.app_rom - 4u)
        memset(g_sb.app_rom, 0x5A, sizeof g_sb.app_rom);
    return w;
}

uint32_t hal_host_mmio_read32(uintptr_t addr)
{
    if (addr >= FLASH_MOCK_BASE && addr < FLASH_MOCK_BASE + sizeof g_sb.app_rom)
        return hal_host_memread32(addr);
    if (addr >= SOC_SPI_BASE && addr < SOC_SPI_BASE + 0x1000u) {
        switch (addr - SOC_SPI_BASE) {
        case SPI_CTRL:   return g_sb.spi_cs;
        case SPI_RXDATA: return g_sb.spi_rx;
        case SPI_STATUS: return g_sb.spi_stuck_busy ? SPI_ST_BUSY : 0u;
        case SPI_CLKDIV: return g_sb.spi_div;
        default:         g_sb.bad_access++; return 0u;
        }
    }
    switch (addr) {
    case SOC_MAILBOX_BASE + MBOX_STATUS:
        return (g_sb.mbox_in_full ? MBOX_ST_IN_FULL : 0u) | (g_sb.mbox_bin_full ? MBOX_ST_BIN_FULL : 0u);
    case SOC_MAILBOX_BASE + MBOX_IN:
        g_sb.mbox_in_reads++;
        g_sb.mbox_in_full = 0;
        return g_sb.mbox_in;
    case SOC_SYSCSR_BASE + SYSCSR_APP_CTRL:
        return g_sb.app_ctrl;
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
    default:
        g_sb.bad_access++;
        return 0u;
    }
}

void hal_host_mmio_write32(uintptr_t addr, uint32_t val)
{
    if (addr >= SOC_IMEM_BASE && addr < SOC_IMEM_BASE + sizeof g_sb.imem) {
        uint32_t off = (uint32_t)(addr - SOC_IMEM_BASE);

        g_sb.imem_writes++;
        if (g_sb.app_ctrl)
            g_sb.late_writes++;
        if ((int)(off / 4u) == g_sb.imem_bus_err_word && !(g_sb.bus_err & BUS_ERR_VALID)) {
            g_sb.bus_err = BUS_ERR_VALID | (1u << 4) | (2u << 2);
            g_sb.bus_err_addr = (uint32_t)addr;
            return;
        }
        memcpy(&g_sb.imem[off], &val, 4);
        return;
    }
    if (addr >= SOC_APP_RAM_BASE && addr < SOC_APP_RAM_BASE + sizeof g_sb.app_ram) {
        uint32_t off = (uint32_t)(addr - SOC_APP_RAM_BASE);

        g_sb.app_ram_writes++;
        if (g_sb.app_ctrl)
            g_sb.late_writes++;
        if ((int)(off / 4u) == g_sb.app_ram_bus_err_word && !(g_sb.bus_err & BUS_ERR_VALID)) {
            g_sb.bus_err = BUS_ERR_VALID | (1u << 4) | (2u << 2);
            g_sb.bus_err_addr = (uint32_t)addr;
            return;
        }
        memcpy(&g_sb.app_ram[off], &val, 4);
        return;
    }
    if (addr >= SOC_SPI_BASE && addr < SOC_SPI_BASE + 0x1000u) {
        switch (addr - SOC_SPI_BASE) {
        case SPI_CTRL:
            g_sb.spi_cs = val & 1u;
            if (!g_sb.spi_cs) {
                if (g_sb.spi_data)
                    g_sb.spi_reads++;
                /* the firmware reads the header, then the rest: change the flash once both reads are done */
                if (g_sb.swap_rom_after_copy && g_sb.spi_reads == 2u && g_sb.spi_data)
                    memset(g_sb.app_rom, 0x5A, sizeof g_sb.app_rom);
                g_sb.spi_phase = 0u;
                g_sb.spi_data = 0u;
            }
            break;
        case SPI_TXDATA: spi_tx(0, val); break;
        case SPI_TXWORD: spi_tx(1, val); break;
        case SPI_CLKDIV: g_sb.spi_div = val & 0xFFu; break;
        default:         g_sb.bad_access++; break;
        }
        return;
    }
    switch (addr) {
    case SOC_MAILBOX_BASE + MBOX_BACK:
        g_sb.mbox_back_writes++;
        g_sb.mbox_bin_full = 0;
        return;
    case SOC_SYSCSR_BASE + SYSCSR_APP_CTRL:
        g_sb.app_ctrl = (val & 1u) && !g_sb.app_run_stuck;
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
    case SOC_SYSCSR_BASE + SYSCSR_BOOT_STATUS:
        g_sb.led = val & 0xFFu;
        return;
    default:
        g_sb.bad_access++;
        return;
    }
}
