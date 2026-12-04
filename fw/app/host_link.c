/*
 * host_link.c -- Host frames on UART1, answered through the Secure core (see host_link.h)
 */
#include "host_link.h"
#include "uart.h"
#include "gpio.h"
#include "mbox_proto.h"
#include "hal_io.h"
#include "soc_map.h"

/* A frame that stops halfway is dropped after this many TIMER1 ticks (0.2 s at 50 MHz) */
#ifndef HL_IDLE_TICKS
#define HL_IDLE_TICKS  10000000u
#endif

enum { S_SYNC = 0, S_TYPE, S_LEN, S_DATA };

static uint32_t hl_state = S_SYNC;
static uint32_t hl_type;
static uint32_t hl_len;
static uint32_t hl_n;
static uint32_t hl_last;                    /* TIMER1 at the last byte */
static uint8_t  hl_buf[HL_PAYLOAD_MAX];
static uint32_t hl_seq = 0x80u;             /* SEQ of the next request to the Secure core */
static uint8_t  hl_led;
static uint32_t hl_led_new;

static void send_frame(uint32_t type, const uint8_t *p, uint32_t n)
{
    uint32_t i;

    (void)uart_putc(APP_UART1_BASE, HL_SYNC);
    (void)uart_putc(APP_UART1_BASE, (uint8_t)type);
    (void)uart_putc(APP_UART1_BASE, (uint8_t)n);
    for (i = 0u; i < n; i++)
        (void)uart_putc(APP_UART1_BASE, p[i]);
}

static void send_err(uint32_t status)
{
    uint8_t b = (uint8_t)status;

    send_frame(HL_ERR, &b, 1u);
}

/* One request to the Secure core. Returns its STATUS, *olen the answer length */
static uint32_t call(uint32_t cmd, const uint8_t *data, uint32_t n, uint8_t *out, uint32_t max, uint32_t *olen)
{
    return mbp_call(APP_MAILBOX_BASE, cmd, hl_seq++, data, n, out, max, olen, 0);
}

/* A good answer is STATUS 0 and the length asked for, anything else goes to the Host as ERR */
static int expect(uint32_t st, uint32_t olen, uint32_t want)
{
    if (st != MBP_ST_OK) {
        send_err(st);
        return 0;
    }
    if (olen != want) {
        send_err(MBP_ST_LEN);
        return 0;
    }
    return 1;
}

static void do_cmd(void)
{
    uint8_t pt[16];
    uint8_t rec[2];
    uint8_t blob[MBP_NONCE_SIZE + 2u + MBP_TAG_SIZE];
    uint32_t olen = 0u;

    if (hl_len <= MBP_OVERHEAD || hl_len > HL_PAYLOAD_MAX) {
        send_err(MBP_ST_LEN);
        return;
    }
    if (!expect(call(MBP_CMD_SESS_DEC, hl_buf, hl_len, pt, sizeof pt, &olen), olen, 1u))
        return;
    hl_led = pt[0];
    hl_led_new = 1u;
    gpio_write(APP_GPIO1_BASE, hl_led);
    rec[0] = hl_led;
    rec[1] = gpio_read_in(APP_GPIO1_BASE);
    if (expect(call(MBP_CMD_SESS_ENC, rec, sizeof rec, blob, sizeof blob, &olen), olen, sizeof blob))
        send_frame(HL_SEALED, blob, sizeof blob);
}

static void do_frame(void)
{
    uint8_t out[48];            /* SERVER: Ns || Ts */
    uint32_t olen = 0u;

    if (hl_type == HL_HELLO && hl_len == 16u) {
        if (expect(call(MBP_CMD_KX_START, hl_buf, hl_len, out, sizeof out, &olen), olen, 48u))
            send_frame(HL_SERVER, out, 48u);
    } else if (hl_type == HL_FINISH && hl_len == 32u) {
        if (expect(call(MBP_CMD_KX_FINISH, hl_buf, hl_len, out, sizeof out, &olen), olen, 0u))
            send_frame(HL_READY, out, 0u);
    } else if (hl_type == HL_CMD) {
        do_cmd();
    } else {
        send_err(hl_type == HL_HELLO || hl_type == HL_FINISH ? MBP_ST_LEN : MBP_ST_CMD);
    }
}

void host_link_poll(void)
{
    uint32_t now = HAL_RD32(APP_TIMER1_BASE, TIMER_MTIME_LO);
    int c;

    if (hl_state != S_SYNC && (uint32_t)(now - hl_last) > HL_IDLE_TICKS)
        hl_state = S_SYNC;
    /* STATUS first: an empty RXDATA read has X in the data byte in simulation, which a signed compare takes as "not empty" */
    while ((uart_status(APP_UART1_BASE) & UART_ST_RX_VALID) && (c = uart_getc(APP_UART1_BASE)) >= 0) {
        hl_last = now;
        switch (hl_state) {
        case S_SYNC:
            if ((uint32_t)c == HL_SYNC)
                hl_state = S_TYPE;
            break;
        case S_TYPE:
            hl_type = (uint32_t)c;
            hl_state = S_LEN;
            break;
        case S_LEN:
            hl_len = (uint32_t)c;
            hl_n = 0u;
            if (hl_len > HL_PAYLOAD_MAX)
                hl_state = S_SYNC;
            else if (hl_len == 0u) {
                hl_state = S_SYNC;
                do_frame();
            } else
                hl_state = S_DATA;
            break;
        default:
            hl_buf[hl_n++] = (uint8_t)c;
            if (hl_n == hl_len) {
                hl_state = S_SYNC;
                do_frame();
                now = HAL_RD32(APP_TIMER1_BASE, TIMER_MTIME_LO);
            }
            break;
        }
    }
}

int host_link_take_led(uint8_t *led)
{
    if (!hl_led_new)
        return 0;
    hl_led_new = 0u;
    *led = hl_led;
    return 1;
}
