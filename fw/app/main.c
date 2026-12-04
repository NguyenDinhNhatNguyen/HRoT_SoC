/*
 * main.c -- App Core demo firmware (P-16)
 *
 * Runs from the IMEM, only after Secure Boot has checked the HMAC tag of the signed image in the flash,
 * copied its code to the IMEM, its data to the App RAM and released the App Core (P-25).
 * 1. UART1 says "App running" (UART1 has no pin on the DE2, it shows in simulation)
 * 2. Ascon check through the Mailbox (I-10, P-36): ENCRYPT 24 bytes, DECRYPT the answer back, then DECRYPT
 *    it again with one ciphertext bit flipped, which the Secure core must refuse. UART1 says "Ascon ok"
 *    or "Ascon err". These frames are served by the Secure core, not logged
 *    The check ends with the largest frame, 256 bytes there and back (3 bursts each way, N-55)
 * 3. Data flow of the Doc, steps 6-8 (P-36): read the switches on the GPIO1 inputs, put them in an 8-byte record,
 *    have the Secure core seal it (ENCRYPT), open it again (DECRYPT) to check it, then send the sealed record
 *    out on UART1 as "SW <hex>" and "Sealed <nonce || ciphertext || tag in hex>", or "Seal err"
 * 4. APP_MSG_HELLO to the Secure world through the Mailbox, the Master logs it on UART0
 * 4b. "Link ready" on UART1, then the Host frames of host_link.c (M9): key exchange with the Secure core,
 *    then CMD frames that set the LEDs, all served while the light waits for its next step
 * 5. Running light on the GPIO1 LEDs (LEDG[8:1] on the DE2), one step every APP_STEP_TICKS of
 *    TIMER1, and APP_MSG_STEP | step count to the Secure world after each step
 * The App Core cannot read the IMEM as data, so its constants and initialised data sit in the App RAM,
 * written there by Secure Boot from the data section of the signed image (app.ld, P-25).
 */
#include "uart.h"
#include "gpio.h"
#include "mailbox.h"
#include "mbox_proto.h"
#include "hal_io.h"
#include "soc_map.h"
#include "app_msg.h"
#include "host_link.h"

#ifndef APP_STEP_TICKS
#define APP_STEP_TICKS  12500000u       /* 0.25 s at 50 MHz */
#endif

/* Text and the Ascon test message are constants (.rodata) and the request numbers initialised data (.data):
 * both reach the App RAM in the data section of the signed image (app/app.ld, P-25) */
static const char msg_running[] = "App running\n";
static const char msg_ascon_ok[] = "Ascon ok\n";
static const char msg_ascon_err[] = "Ascon err\n";
static const char msg_sw[] = "SW ";
static const char msg_sealed[] = "Sealed ";
static const char msg_seal_err[] = "Seal err\n";
static const char msg_nl[] = "\n";
static const char msg_link[] = "Link ready\n";
static const uint8_t ascon_msg[] = "Data sealed by the HRoT";     /* 23 characters + NUL = 24 bytes */
static uint32_t ascon_seq = 1u;                                   /* SEQ of the next request */
static uint32_t seal_count = 1u;                                  /* number of the next switch reading */

#define SEAL_LEN  8u                    /* sealed record: 'S', 'W', switches, 0, reading number */

/* Buffers of the 256-byte frame: in .bss, not on the 1 KB stack */
static uint8_t big_pt[MBP_TEXT_MAX];
static uint8_t big_blob[MBP_DATA_MAX];
static uint8_t big_back[MBP_TEXT_MAX];

static uint32_t next_seq(void)
{
    return ascon_seq++;
}

/* Round trip through the Secure core's Ascon service, then one forged ciphertext. 1 = all as expected */
#define ASCON_TEST_LEN  ((uint32_t)sizeof ascon_msg)
static int ascon_check(void)
{
    const uint8_t *pt = ascon_msg;
    uint8_t blob[ASCON_TEST_LEN + MBP_OVERHEAD];
    uint8_t back[ASCON_TEST_LEN];
    uint32_t len;
    uint32_t i;
    int ok = 1;

    if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, next_seq(), pt, ASCON_TEST_LEN, blob, sizeof blob, &len, 0)
        != MBP_ST_OK || len != sizeof blob)
        return 0;
    for (i = 0u; i < ASCON_TEST_LEN; i++)
        if (blob[MBP_NONCE_SIZE + i] != pt[i])
            break;
    if (i == ASCON_TEST_LEN)
        ok = 0;                                 /* the ciphertext must not be the plaintext */
    if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, next_seq(), blob, sizeof blob, back, sizeof back, &len, 0)
        != MBP_ST_OK || len != ASCON_TEST_LEN)
        return 0;
    for (i = 0u; i < ASCON_TEST_LEN; i++)
        if (back[i] != pt[i])
            ok = 0;
    blob[MBP_NONCE_SIZE] ^= 0x01u;              /* forged ciphertext */
    if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, next_seq(), blob, sizeof blob, back, sizeof back, &len, 0)
        != MBP_ST_TAG || len != 0u)
        ok = 0;

    /* Largest frame: 256 bytes out (64 words, 2 bursts), 288 back (72 words, 3 bursts), and the way back */
    for (i = 0u; i < MBP_TEXT_MAX; i++)
        big_pt[i] = (uint8_t)(i * 13u + 5u);
    if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, next_seq(), big_pt, MBP_TEXT_MAX, big_blob, sizeof big_blob,
                 &len, 0) != MBP_ST_OK || len != sizeof big_blob)
        return 0;
    if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, next_seq(), big_blob, sizeof big_blob, big_back, sizeof big_back,
                 &len, 0) != MBP_ST_OK || len != MBP_TEXT_MAX)
        return 0;
    for (i = 0u; i < MBP_TEXT_MAX; i++)
        if (big_back[i] != big_pt[i])
            ok = 0;
    return ok;
}

/* Two hex digits, computed (no table) */
static void put_hex8(uint8_t b)
{
    uint32_t n;
    uint32_t k;

    for (k = 0u; k < 2u; k++) {
        n = (k == 0u) ? (uint32_t)(b >> 4) : (uint32_t)(b & 0xFu);
        (void)uart_putc(APP_UART1_BASE, (uint8_t)(n < 10u ? '0' + n : 'a' + n - 10u));
    }
}

/* Doc steps 6-8: a reading of the switches, sealed by the Secure core, sent out on UART1 */
static void seal_switches(void)
{
    uint8_t rec[SEAL_LEN];
    uint8_t blob[SEAL_LEN + MBP_OVERHEAD];
    uint8_t back[SEAL_LEN];
    uint32_t len;
    uint32_t i;
    int ok = 1;

    rec[0] = 'S';                               /* record: "SW" tag, switches, reading number (LE) */
    rec[1] = 'W';
    rec[2] = gpio_read_in(APP_GPIO1_BASE);
    rec[3] = 0u;
    for (i = 0u; i < 4u; i++)
        rec[4u + i] = (uint8_t)(seal_count >> (8u * i));
    seal_count++;
    if (mbp_call(APP_MAILBOX_BASE, MBP_CMD_ENCRYPT, next_seq(), rec, SEAL_LEN, blob, sizeof blob, &len, 0)
        != MBP_ST_OK || len != sizeof blob)
        ok = 0;
    if (ok && (mbp_call(APP_MAILBOX_BASE, MBP_CMD_DECRYPT, next_seq(), blob, sizeof blob, back, sizeof back, &len, 0)
               != MBP_ST_OK || len != SEAL_LEN))
        ok = 0;
    for (i = 0u; ok && i < SEAL_LEN; i++)
        if (back[i] != rec[i])
            ok = 0;
    if (!ok) {
        (void)uart_puts(APP_UART1_BASE, msg_seal_err);
        return;
    }
    (void)uart_puts(APP_UART1_BASE, msg_sw);
    put_hex8(rec[2]);
    (void)uart_puts(APP_UART1_BASE, msg_nl);
    (void)uart_puts(APP_UART1_BASE, msg_sealed);
    for (i = 0u; i < sizeof blob; i++)
        put_hex8(blob[i]);
    (void)uart_puts(APP_UART1_BASE, msg_nl);
}

/* Wait until TIMER1 is ticks past start (unsigned difference, so the 32-bit wrap does no harm). The Host
 * frames on UART1 are served meanwhile (M9): a CMD frame sets *led, and the running light goes on from it */
static void wait_until(uint32_t start, uint32_t ticks, uint8_t *led)
{
    while ((uint32_t)(HAL_RD32(APP_TIMER1_BASE, TIMER_MTIME_LO) - start) < ticks) {
        host_link_poll();
        (void)host_link_take_led(led);
    }
}

int main(void)
{
    uint32_t t;
    uint32_t step = 0u;
    uint8_t led = 0x01u;

    uart_init(APP_UART1_BASE, UART_BAUD_DIV_DEFAULT);
    (void)uart_puts(APP_UART1_BASE, msg_running);
    (void)uart_puts(APP_UART1_BASE, ascon_check() ? msg_ascon_ok : msg_ascon_err);
    seal_switches();
    gpio_write(APP_GPIO1_BASE, led);
    (void)mbox_send(APP_MAILBOX_BASE, APP_MSG_HELLO);
    (void)uart_puts(APP_UART1_BASE, msg_link);      /* the Host waits for this line, then speaks frames */

    t = HAL_RD32(APP_TIMER1_BASE, TIMER_MTIME_LO);
    for (;;) {
        wait_until(t, APP_STEP_TICKS, &led);
        t += APP_STEP_TICKS;
        led = (uint8_t)((led << 1) | (led >> 7));
        gpio_write(APP_GPIO1_BASE, led);
        step++;
        (void)mbox_send(APP_MAILBOX_BASE, APP_MSG_STEP | (step & 0xFFFFu));
    }
}
