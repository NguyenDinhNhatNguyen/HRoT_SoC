/*
 * spi.c -- Driver for the SPI controller and the flash behind it (see spi.h)
 */
#include "spi.h"
#include "hal_io.h"

#define FLASH_CMD_READ  0x03u    /* standard read, 24-bit address (W25Q32FV datasheet 8.2.6) */

static spi_status_t wait_idle(uintptr_t base)
{
    uint32_t n;

    for (n = SPI_POLL_LIMIT; n != 0u; n--) {
        if ((HAL_RD32(base, SPI_STATUS) & SPI_ST_BUSY) == 0u)
            return SPI_OK;
    }
    return SPI_ERR_TIMEOUT;
}

static spi_status_t send_byte(uintptr_t base, uint32_t b)
{
    HAL_WR32(base, SPI_TXDATA, b);
    return wait_idle(base);
}

spi_status_t spi_flash_read(uintptr_t base, uint32_t addr, uint32_t *dst, uint32_t words)
{
    spi_status_t st = SPI_OK;
    uint32_t i;

    HAL_WR32(base, SPI_CTRL, SPI_CTRL_CS);
    if (send_byte(base, FLASH_CMD_READ) != SPI_OK || send_byte(base, addr >> 16) != SPI_OK ||
        send_byte(base, addr >> 8) != SPI_OK || send_byte(base, addr) != SPI_OK)
        st = SPI_ERR_TIMEOUT;
    for (i = 0u; st == SPI_OK && i < words; i++) {
        HAL_WR32(base, SPI_TXWORD, 0u);
        st = wait_idle(base);
        dst[i] = HAL_RD32(base, SPI_RXDATA);
    }
    HAL_WR32(base, SPI_CTRL, 0u);
    return st;
}
