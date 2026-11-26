/*
 * mx_spi.h — register-level SPI driver for PIC32MX795F512L.
 *
 * Master-mode byte/word exchange across the four SPI modules. Chip-select
 * policy belongs to the device driver above (devices/<ic>/); this driver
 * owns exactly the silicon: clock generation, framing, and the shift path.
 *
 * Baud: SPIxBRG = PBCLK/(2·Fsck) − 1. init() rounds to nearest and rejects
 * configurations beyond MX_SPI_BAUD_ERR_LIMIT_PCT.
 */
#ifndef MX_SPI_H
#define MX_SPI_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_SPI1 = 0, MX_SPI2, MX_SPI3, MX_SPI4, MX_SPI_CHANNEL_COUNT
} mx_spi_channel_t;

typedef enum {
    MX_SPI_STATUS_OK = 0,
    MX_SPI_STATUS_INVALID_CHANNEL,
    MX_SPI_STATUS_NOT_PRESENT,
    MX_SPI_STATUS_INVALID_CLOCK,
    MX_SPI_STATUS_INVALID_PARAM,
    MX_SPI_STATUS_BUSY,
    MX_SPI_STATUS_OVERFLOW
} mx_spi_status_t;

/* Clock modes in standard CPOL/CPHA numbering. */
typedef enum {
    MX_SPI_MODE_0 = 0,   /* CPOL=0 CPHA=0 — idle low, sample on rising */
    MX_SPI_MODE_1,       /* CPOL=0 CPHA=1 */
    MX_SPI_MODE_2,       /* CPOL=1 CPHA=0 */
    MX_SPI_MODE_3        /* CPOL=1 CPHA=1 */
} mx_spi_mode_t;

typedef enum {
    MX_SPI_WIDTH_8 = 8,
    MX_SPI_WIDTH_16 = 16,
    MX_SPI_WIDTH_32 = 32
} mx_spi_width_t;

typedef struct {
    uint32_t       pbclk_hz;
    uint32_t       clock_hz;
    mx_spi_mode_t  mode;
    mx_spi_width_t width;
} mx_spi_config_t;

#define MX_SPI_BAUD_ERR_LIMIT_PCT  2
/* Bounded spin ceiling for one exchange — at the slowest legal clock a
 * 32-bit frame is still microseconds; exceeding this means hardware fault. */
#define MX_SPI_EXCHANGE_TIMEOUT  100000U

mx_spi_status_t mx_spi_init(mx_spi_channel_t channel, const mx_spi_config_t *config);

/* Full-duplex exchange of one frame. Returns MX_SPI_STATUS_BUSY if the
 * shift never completes within the timeout — the caller treats that as a
 * hardware fault, not a retryable condition. */
mx_spi_status_t mx_spi_exchange(mx_spi_channel_t channel, uint32_t tx,
                                uint32_t *rx_out);

/* True when a prior receive overflow is latched — data was lost. Cleared
 * by reading it (the silicon clears SPIROV on buffer read after overflow). */
bool mx_spi_overflowed(mx_spi_channel_t channel);

uint32_t mx_spi_actual_clock(const mx_spi_config_t *config);

#endif /* MX_SPI_H */
