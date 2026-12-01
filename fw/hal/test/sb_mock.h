/* Models for the Secure Boot host test: App ROM (holding the signed image), IMEM, SYSCSR, UART0,
 * Secure side of the Mailbox (P-16) and WDT (04/11). SHA-256 itself is sha256_mock.c.
 * The Boot ROM golden slot was removed when the image got its own HMAC tag (P-25, 01/12).
 * The Secure DMA model was removed with the DMA (30/11), the Boot_Verifier model when the firmware stopped
 * using it (P-25, 30/11): any access to either block now counts as a bad access */
#ifndef SB_MOCK_H
#define SB_MOCK_H
#include <stdint.h>

typedef struct {
    /* configuration */
    uint8_t  app_rom[4096];             /* App ROM image, bytes in memory order (= the .bin) */
    int      bus_err_word;              /* >= 0: reading this App ROM word gives a bus error (SLVERR) */
    int      zero_never_done;           /* 1: Boot Guard zeroization never finishes */
    int      app_run_stuck;             /* 1: SYSCSR never takes APP_RUN */
    /* SYSCSR state */
    uint32_t app_ctrl;
    uint32_t bus_err;
    uint32_t bus_err_addr;
    uint32_t lock;
    uint32_t guard_polls;
    /* Mailbox, Secure side: a word from the App waiting in IN */
    uint32_t mbox_in;
    int      mbox_in_full;
    uint32_t mbox_in_reads;
    /* WDT */
    uint32_t wdt_en;
    uint32_t wdt_load;
    uint32_t wdt_kicks;
    uint32_t wdt_bad_key;
    /* UART0 and BOOT_STATUS */
    char     log[1024];
    uint32_t log_n;
    uint32_t baud_div;
    uint32_t led;
    /* counters */
    uint32_t rom_reads;                 /* App ROM words read by the CPU */
    uint8_t  imem[4096];                /* IMEM image written by the firmware */
    uint32_t imem_writes;
    int      imem_bus_err_word;         /* IMEM word whose write answers SLVERR, -1 = none */
    int      swap_rom_after_copy;       /* 1 = the App ROM changes after the last word was read */
    /* SPI controller with the flash behind it (app_rom is the flash) */
    uint32_t spi_cs;
    uint32_t spi_phase;                 /* instruction and address bytes seen: 0..4 */
    uint32_t spi_cmd;
    uint32_t spi_addr;
    uint32_t spi_rx;
    uint32_t spi_div;
    uint32_t bad_access;
} sb_mock_t;

extern sb_mock_t g_sb;
void sb_mock_reset(void);
#endif
