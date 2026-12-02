/* soc_map.h - Secure-world address map for firmware (I-02).
 * Source of truth: docs/spec/SoC_Memory_Map.md. Change both together and tell the other side first. */
#ifndef SOC_MAP_H
#define SOC_MAP_H

#include <stdint.h>

#define SOC_BOOT_ROM_BASE    0x00000000u
#define SOC_RAM_BASE         0x10000000u
#define SOC_APB_BASE         0x40000000u
#define SOC_SYSCSR_BASE      (SOC_APB_BASE + 0x0000u)
#define SOC_UART0_BASE       (SOC_APB_BASE + 0x1000u)
#define SOC_WDT_BASE         (SOC_APB_BASE + 0x4000u)
#define SOC_PLIC_BASE        (SOC_APB_BASE + 0x5000u)
#define SOC_MAILBOX_BASE     (SOC_APB_BASE + 0x6000u)
#define SOC_SHA256_BASE      0x50000000u
#define SOC_APP_ROM_BASE     0x60000000u
#define SOC_IMEM_BASE        0x20000000u        /* App Core instruction memory, 4 KB, writable while it is held */
#define SOC_SPI_BASE         0x20020000u        /* SPI controller through the Firewall, only while the App Core is held */
#define SOC_APP_RAM_BASE     0x20010000u        /* Firewall: the App RAM, 4 KB, only while the App Core is held */
#define SOC_MEM_SIZE         0x1000u          /* App ROM and IMEM are 4 KB each, Boot ROM and RAM 8 KB since 01/12 (N-51) */
/* Loads from 0x0000_xxxx read the Boot ROM (read-only), so .rodata (the HMAC key among it) can live in ROM (I-03) */

#define SOC_REG(base, off)   (*(volatile uint32_t *)((uintptr_t)(base) + (uintptr_t)(off)))

/* SYSCSR */
#define SYSCSR_APP_CTRL      0x00u            /* bit0 APP_RUN */
#define SYSCSR_CHIP_ID       0x04u
#define SYSCSR_VERSION       0x08u
#define SYSCSR_BOOT_STRAP    0x0Cu
#define SYSCSR_RST_CAUSE     0x10u            /* W1C */
#define SYSCSR_SW_RESET      0x14u
#define SYSCSR_BUS_ERR       0x18u            /* W1C, first Master bus error since the last clear */
#define SYSCSR_BUS_ERR_ADDR  0x1Cu
#define SYSCSR_CHIP_ID_HROT  0x48524F54u
#define SYSCSR_SW_RESET_KEY  0x5A5A0001u
#define RST_CAUSE_POR        (1u << 0)
#define RST_CAUSE_WDT        (1u << 1)
#define RST_CAUSE_SW         (1u << 2)
#define BUS_ERR_VALID        (1u << 0)
#define BUS_ERR_WRITE        (1u << 1)
#define BUS_ERR_RESP(v)      (((v) >> 2) & 3u)  /* 2 = SLVERR, 3 = DECERR */
#define BUS_ERR_OVERFLOW     (1u << 4)
#define SYSCSR_GUARD         0x20u            /* write 1 to LOCK: App held in reset until POR, App RAM cleared */
#define GUARD_LOCK           (1u << 0)
#define GUARD_ZERO_BUSY      (1u << 1)
#define GUARD_ZERO_DONE      (1u << 2)

#define SYSCSR_BOOT_STATUS   0x28u            /* [7:0] to the board LEDs, 0 after a system reset */

/* SPI controller (the Secure window SOC_SPI_BASE, and APP_SPI_BASE once the App Core runs) */
#define SPI_CTRL             0x00u            /* bit0 CS: 1 = /CS low */
#define SPI_TXDATA           0x04u            /* write: send one byte, receive one */
#define SPI_TXWORD           0x08u            /* write: send four bytes (byte 0 in [7:0] first), receive four */
#define SPI_RXDATA           0x0Cu            /* the bytes received by the last transfer, byte 0 in [7:0] */
#define SPI_STATUS           0x10u            /* bit0 BUSY */
#define SPI_CLKDIV           0x14u            /* half period of SCK in clk cycles minus 1, reset 5 */
#define SPI_CTRL_CS          (1u << 0)
#define SPI_ST_BUSY          (1u << 0)

/* UART0 */
#define UART_TXDATA          0x00u
#define UART_RXDATA          0x04u            /* bit31 = RX FIFO empty */
#define UART_STATUS          0x08u
#define UART_BAUD_DIV        0x0Cu            /* f_clk / (16 * baud) - 1, 26 = 115200 at 50 MHz */
#define UART_IRQ_EN          0x10u
#define UART_RX_EMPTY        (1u << 31)
#define UART_ST_TX_FULL      (1u << 0)
#define UART_ST_TX_IDLE      (1u << 1)
#define UART_ST_RX_VALID     (1u << 2)
#define UART_ST_RX_OVERRUN   (1u << 3)
#define UART_ST_FRAME_ERR    (1u << 4)
#define UART_IRQ_RX_VALID    (1u << 0)        /* IRQ_EN bits */
#define UART_IRQ_TX_IDLE     (1u << 1)

/* GPIO (the App world's GPIO1) */
#define GPIO_DATA_OUT        0x00u
#define GPIO_DATA_IN         0x04u
#define GPIO_IRQ_EN          0x08u
#define GPIO_IRQ_STAT        0x0Cu            /* W1C */

/* TIMER (the App world's TIMER1, CLINT-style, full 32-bit writes only) */
#define TIMER_MTIME_LO       0x00u
#define TIMER_MTIME_HI       0x04u
#define TIMER_MTIMECMP_LO    0x08u
#define TIMER_MTIMECMP_HI    0x0Cu

/* WDT */
#define WDT_CTRL             0x00u            /* bit0 EN, only a reset clears it */
#define WDT_LOAD             0x04u            /* locked while EN = 1 */
#define WDT_COUNT            0x08u
#define WDT_KICK             0x0Cu
#define WDT_CTRL_EN          (1u << 0)
#define WDT_CTRL_WARN        (1u << 1)        /* RO: COUNT <= LOAD / 2, cleared by a KICK (P-38) */
#define WDT_KICK_KEY         0x5A5A0002u

/* PLIC-lite: 8 level sources, lowest index wins */
#define PLIC_PENDING         0x00u
#define PLIC_ENABLE          0x04u
#define PLIC_CLAIM           0x08u            /* 1 + index of the lowest pending and enabled source, 0 if none */
#define PLIC_SRC_UART0       (1u << 0)
#define PLIC_SRC_WDT         (1u << 1)        /* WDT warning, wakes the core in time to kick (P-38) */
#define PLIC_SRC_MAILBOX     (1u << 3)

/* Mailbox, same layout on both sides (Secure base SOC_MAILBOX_BASE, App base APP_MAILBOX_BASE) */
#define MBOX_OUT             0x00u            /* write sends a word, ignored while OUT_FULL */
#define MBOX_IN              0x04u            /* read gets the other side's word and clears IN_FULL */
#define MBOX_STATUS          0x08u
#define MBOX_IRQ_EN          0x0Cu            /* bit0: interrupt while IN_FULL, bit1: while BIN_FULL */
#define MBOX_IRQ_WORD        (1u << 0)
#define MBOX_IRQ_BURST       (1u << 1)
#define MBOX_ST_IN_FULL      (1u << 0)
#define MBOX_ST_OUT_FULL     (1u << 1)
#define MBOX_ST_BIN_FULL     (1u << 2)        /* a burst is waiting for me */
#define MBOX_ST_BOUT_FULL    (1u << 3)        /* my burst is not released yet */
#define MBOX_BLEN            0x10u            /* write n (1..32): send n words of my TX buffer. Read: n of the burst for me */
#define MBOX_BACK            0x14u            /* write: release the burst I received */
#define MBOX_TXBUF           0x80u            /* my TX buffer, 32 words, write only */
#define MBOX_RXBUF           0x100u           /* the other side's TX buffer, 32 words, read only */
#define MBOX_BURST_WORDS     32u

/* App world: addresses seen by the App Core only. UART, GPIO and TIMER use the same register layouts as above */
#define APP_APB_BASE         0x40000000u
#define APP_UART1_BASE       (APP_APB_BASE + 0x0000u)
#define APP_GPIO1_BASE       (APP_APB_BASE + 0x1000u)
#define APP_TIMER1_BASE      (APP_APB_BASE + 0x2000u)
#define APP_SPI_BASE         (APP_APB_BASE + 0x4000u)
#define APP_MAILBOX_BASE     (APP_APB_BASE + 0x3000u)

#endif /* SOC_MAP_H */
