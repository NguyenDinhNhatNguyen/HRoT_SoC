/*
 * main.c -- Master Core firmware: run Secure Boot once (P-13), then relay the App's Mailbox words to UART0 (P-16).
 * The WDT started by Secure Boot is kicked for ever, released or locked, so it only fires on a real hang.
 * After a release the core sleeps on WFI between events (P-38): the Mailbox interrupt (a word or a burst from the App)
 * and the WDT warning (half of the timeout left) go through PLIC-lite to mie.MEIE and wake it. mstatus.MIE
 * stays 0, so no trap is taken, WFI just returns. With SoC_Top CORE_CLOCK_GATE = 1 its clock stops meanwhile.
 * While a UART0 line goes out the core sleeps too: the UART wait hook turns on the TX_IDLE interrupt (PLIC-lite
 * source 0) and runs WFI, instead of polling STATUS for the whole line.
 * Any trap (P-24: access fault, illegal instruction...) goes through crt0.S to trap_handler below
 */
#include "secure_boot.h"
#include "wdt.h"
#include "uart.h"
#include "mbox_service.h"
#include "hal_io.h"
#include "soc_map.h"

static void idle_wait(void);

/* UART0 wait hook: sleep until TX_IDLE (the FIFO is empty and the stop bit out), or any other wake-up.
 * TX_IDLE is a level, so if the line went idle before the WFI, the WFI returns at once */
static void uart_sleep(uintptr_t base)
{
    HAL_WR32(base, UART_IRQ_EN, UART_IRQ_TX_IDLE);
    idle_wait();
    HAL_WR32(base, UART_IRQ_EN, 0u);
}

/* Wake-up sources: a Mailbox word or burst for the Secure side (N-55), the WDT warning and UART0 (only while
 * uart_sleep waits), external interrupt enabled in mie. Then UART0 waits sleep through uart_sleep */
static void idle_setup(void)
{
    HAL_WR32(SOC_MAILBOX_BASE, MBOX_IRQ_EN, MBOX_IRQ_WORD | MBOX_IRQ_BURST);
    HAL_WR32(SOC_PLIC_BASE, PLIC_ENABLE, PLIC_SRC_MAILBOX | PLIC_SRC_WDT | PLIC_SRC_UART0);
#ifndef HAL_HOST_MODEL
    __asm__ volatile (".option push\n.option arch, +zicsr\ncsrs mie, %0\n.option pop" : : "r"(1u << 11));
#endif
    uart_set_wait_hook(uart_sleep);
    mbox_service_set_wait(idle_wait);   /* sleep between the words and bursts of an Ascon request too */
}

static void idle_wait(void)
{
#ifndef HAL_HOST_MODEL
    __asm__ volatile ("wfi");
#endif
}

/* Every trap: end any Host session (its key goes), lock the App out and report (secure_boot_trap), then wait for
 * ever with the WDT kicked */
void trap_handler(uint32_t mcause, uint32_t mepc, uint32_t mtval)
{
    mbox_service_wipe_session();
    secure_boot_trap(mcause, mepc, mtval);
    for (;;)
        wdt_kick();
}

int main(void)
{
    sb_result_t r;

    mbox_service_boot();                /* every boot, released or locked, moves the epoch on */
    r = secure_boot_run();

    if (r == SB_RELEASED)
        idle_setup();
    for (;;) {
        if (r == SB_RELEASED) {
            idle_wait();
            secure_boot_relay_app();
        }
        wdt_kick();
    }
}
