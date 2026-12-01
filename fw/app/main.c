/*
 * main.c -- App Core demo firmware (P-16)
 *
 * Runs from the IMEM, only after Secure Boot has checked the HMAC tag of the signed image in the App ROM,
 * copied its code to the IMEM and released the App Core (P-25).
 * 1. UART1 says "App running" (UART1 has no pin on the DE2, it shows in simulation)
 * 2. Ascon check through the Mailbox (I-10, P-36): ENCRYPT 24 bytes, DECRYPT the answer back, then DECRYPT
 *    it again with one ciphertext bit flipped, which the Secure core must refuse. UART1 says "Ascon ok"
 *    or "Ascon err". These frames are served by the Secure core, not logged
 * 3. APP_MSG_HELLO to the Secure world through the Mailbox, the Master logs it on UART0
 * 4. Running light on the GPIO1 LEDs (LEDG[8:1] on the DE2), one step every APP_STEP_TICKS of
 *    TIMER1, and APP_MSG_STEP | step count to the Secure world after each step
 * The App Core cannot read its ROM as data (app.ld): no strings or tables, so the text goes out
 * one character at a time and uart_puts() is not used.
 */
#include "uart.h"
#include "gpio.h"
#include "mailbox.h"
#include "mbox_proto.h"
#include "hal_io.h"
#include "soc_map.h"
#include "app_msg.h"

#ifndef APP_STEP_TICKS
#define APP_STEP_TICKS  12500000u       /* 0.25 s at 50 MHz */
#endif

static void say_running(void)
{
    (void)uart_putc(APP_UART1_BASE, 'A');
    (void)uart_putc(APP_UART1_BASE, 'p');
    (void)uart_putc(APP_UART1_BASE, 'p');
    (void)uart_putc(APP_UART1_BASE, ' ');
    (void)uart_putc(APP_UART1_BASE, 'r');
    (void)uart_putc(APP_UART1_BASE, 'u');
    (void)uart_putc(APP_UART1_BASE, 'n');
    (void)uart_putc(APP_UART1_BASE, 'n');
    (void)uart_putc(APP_UART1_BASE, 'i');
    (void)uart_putc(APP_UART1_BASE, 'n');
    (void)uart_putc(APP_UART1_BASE, 'g');
    (void)uart_putc(APP_UART1_BASE, '\r');
    (void)uart_putc(APP_UART1_BASE, '\n');
}

static void say_ascon(int ok)
{
    (void)uart_putc(APP_UART1_BASE, 'A');
    (void)uart_putc(APP_UART1_BASE, 's');
    (void)uart_putc(APP_UART1_BASE, 'c');
    (void)uart_putc(APP_UART1_BASE, 'o');
    (void)uart_putc(APP_UART1_BASE, 'n');
    (void)uart_putc(APP_UART1_BASE, ' ');
    if (ok) {
        (void)uart_putc(APP_UART1_BASE, 'o');
        (void)uart_putc(APP_UART1_BASE, 'k');
    } else {
        (void)uart_putc(APP_UART1_BASE, 'e');
        (void)uart_putc(APP_UART1_BASE, 'r');
        (void)uart_putc(APP_UART1_BASE, 'r');
    }
    (void)uart_putc(APP_UART1_BASE, '\r');
    (void)uart_putc(APP_UART1_BASE, '\n');
}

/* Round trip through the Secure core's Ascon service, then one forged ciphertext. 1 = all as expected */
#define ASCON_TEST_LEN  24u
static int ascon_check(void)
{
    uint8_t pt[ASCON_TEST_LEN];
    uint8_t blob[ASCON_TEST_LEN + MBP_OVERHEAD];
    uint8_t back[ASCON_TEST_LEN];
    uint32_t len;
    uint32_t i;
    int ok = 1;

    for (i = 0u; i < ASCON_TEST_LEN; i++)
        pt[i] = (uint8_t)(0x30u + 3u * i);
    if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, 1u, pt, ASCON_TEST_LEN, blob, sizeof blob, &len, 0)
        != MBP_ST_OK || len != sizeof blob)
        return 0;
    for (i = 0u; i < ASCON_TEST_LEN; i++)
        if (blob[MBP_NONCE_SIZE + i] != pt[i])
            break;
    if (i == ASCON_TEST_LEN)
        ok = 0;                                 /* the ciphertext must not be the plaintext */
    if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, 2u, blob, sizeof blob, back, sizeof back, &len, 0)
        != MBP_ST_OK || len != ASCON_TEST_LEN)
        return 0;
    for (i = 0u; i < ASCON_TEST_LEN; i++)
        if (back[i] != pt[i])
            ok = 0;
    blob[MBP_NONCE_SIZE] ^= 0x01u;              /* forged ciphertext */
    if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, 3u, blob, sizeof blob, back, sizeof back, &len, 0)
        != MBP_ST_TAG || len != 0u)
        ok = 0;
    return ok;
}

/* Wait until TIMER1 is ticks past start (unsigned difference, so the 32-bit wrap does no harm) */
static void wait_until(uint32_t start, uint32_t ticks)
{
    while ((uint32_t)(HAL_RD32(APP_TIMER1_BASE, TIMER_MTIME_LO) - start) < ticks) {
    }
}

int main(void)
{
    uint32_t t;
    uint32_t step = 0u;
    uint8_t led = 0x01u;

    uart_init(APP_UART1_BASE, UART_BAUD_DIV_DEFAULT);
    say_running();
    say_ascon(ascon_check());
    gpio_write(APP_GPIO1_BASE, led);
    (void)mbox_send(APP_MAILBOX_BASE, APP_MSG_HELLO);

    t = HAL_RD32(APP_TIMER1_BASE, TIMER_MTIME_LO);
    for (;;) {
        wait_until(t, APP_STEP_TICKS);
        t += APP_STEP_TICKS;
        led = (uint8_t)((led << 1) | (led >> 7));
        gpio_write(APP_GPIO1_BASE, led);
        step++;
        (void)mbox_send(APP_MAILBOX_BASE, APP_MSG_STEP | (step & 0xFFFFu));
    }
}
