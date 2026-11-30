/* Models for the Secure Boot host test: App ROM (read by the CPU hash), Boot ROM golden slot, SYSCSR, UART0,
 * GPIO0, Secure side of the Mailbox (P-16) and WDT (04/11). SHA-256 itself is sha256_mock.c.
 * The Secure DMA model was removed with the DMA (30/11), the Boot_Verifier model when the firmware stopped
 * using it (P-25, 30/11): any access to either block now counts as a bad access */
#ifndef SB_MOCK_H
#define SB_MOCK_H
#include <stdint.h>

typedef struct {
    /* configuration */
    uint8_t  app_rom[4096];             /* App ROM image, bytes in memory order (= the .bin) */
    uint8_t  golden[32];                /* digest stored at SB_GOLDEN_ADDR (read back as big-endian words) */
    int      bus_err_word;              /* >= 0: reading this App ROM word gives a bus error (SLVERR) */
    int      golden_bus_err;            /* 1: reading the golden slot gives a bus error (SLVERR) */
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
    /* UART0 and GPIO0 */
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
    uint32_t bad_access;
} sb_mock_t;

extern sb_mock_t g_sb;
void sb_mock_reset(void);
#endif
