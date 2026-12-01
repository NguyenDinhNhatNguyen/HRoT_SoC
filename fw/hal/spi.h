/*
 * spi.h -- Driver for the SPI controller and the flash behind it (N-53)
 *
 * Register map: docs/spec/SoC_Memory_Map.md (offsets in soc_map.h). The controller moves 1 or 4 bytes per start
 * (SPI_TXDATA, SPI_TXWORD), the driver sends the flash read instruction 03h, the 24-bit address, then reads
 * words: the flash returns the bytes of the image in order, so every word comes back little-endian, as the core
 * stores it. Every function takes the base of the block: SOC_SPI_BASE on the Secure core (open while the App
 * Core is held, the Firewall answers SLVERR after that), APP_SPI_BASE on the App Core.
 * Polling only. No libc and no multiply/divide: runs on plain rv32i.
 */
#ifndef SPI_H
#define SPI_H

#include <stdint.h>
#include "soc_map.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Max STATUS reads while waiting for one transfer. A word takes 32 SCK periods at the slowest CLKDIV used here */
#ifndef SPI_POLL_LIMIT
#define SPI_POLL_LIMIT  100000u
#endif

typedef enum {
    SPI_OK          =  0,
    SPI_ERR_TIMEOUT = -1     /* BUSY did not clear within SPI_POLL_LIMIT reads: /CS is released again */
} spi_status_t;

/* Read `words` 32-bit words from the flash starting at byte address `addr` into dst. /CS is released before
 * the function returns, also after an error */
spi_status_t spi_flash_read(uintptr_t base, uint32_t addr, uint32_t *dst, uint32_t words);

#ifdef __cplusplus
}
#endif
#endif /* SPI_H */
