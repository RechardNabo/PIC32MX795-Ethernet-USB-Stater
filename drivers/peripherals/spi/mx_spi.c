/* mx_spi.c — see mx_spi.h for the contract. */
#include <xc.h>

#include "mx_spi.h"
#include "../mx_sfr.h"
#include "../../bsp/bsp_board.h"

/* SPIxCON bits */
#define SCON_ON      (1U << 15)
#define SCON_MODE32  (1U << 11)
#define SCON_MODE16  (1U << 10)
#define SCON_SMP     (1U << 9)
#define SCON_CKE     (1U << 8)
#define SCON_CKP     (1U << 6)
#define SCON_MSTEN   (1U << 5)

/* SPIxSTAT bits */
#define SSTAT_SPIROV  (1U << 6)
#define SSTAT_SPITBE  (1U << 3)
#define SSTAT_SPITBF  (1U << 1)
#define SSTAT_SPIRBF  (1U << 0)

typedef struct {
    volatile uint32_t *con;
    volatile uint32_t *stat;
    volatile uint32_t *buf;
    volatile uint32_t *brg;
} mx_spi_regs_t;

static const mx_spi_regs_t mx_spi_regs[MX_SPI_CHANNEL_COUNT] = {
    { &SPI1CON, &SPI1STAT, &SPI1BUF, &SPI1BRG },
    { &SPI2CON, &SPI2STAT, &SPI2BUF, &SPI2BRG },
    { &SPI3CON, &SPI3STAT, &SPI3BUF, &SPI3BRG },
    { &SPI4CON, &SPI4STAT, &SPI4BUF, &SPI4BRG },
};

static const mx_spi_regs_t *regmap(mx_spi_channel_t channel)
{
    if ((unsigned int)channel >= (unsigned int)MX_SPI_CHANNEL_COUNT) {
        return 0;
    }
    return &mx_spi_regs[channel];
}

static uint32_t divisor(uint32_t pbclk_hz, uint32_t clock_hz)
{
    const uint32_t quantum = 2UL * clock_hz;
    return (pbclk_hz + quantum / 2U) / quantum - 1UL;
}

uint32_t mx_spi_actual_clock(const mx_spi_config_t *config)
{
    const uint32_t d = divisor(config->pbclk_hz, config->clock_hz);
    return config->pbclk_hz / (2UL * (d + 1UL));
}

mx_spi_status_t mx_spi_init(mx_spi_channel_t channel, const mx_spi_config_t *config)
{
    const mx_spi_regs_t *regs = regmap(channel);
    uint32_t con_bits;
    uint32_t d;

    if (regs == 0) {
        return MX_SPI_STATUS_INVALID_CHANNEL;
    }
    if (config == 0 || config->clock_hz == 0U || config->pbclk_hz == 0U) {
        return MX_SPI_STATUS_INVALID_PARAM;
    }
    if (!bsp_spi_present((unsigned int)channel)) {
        return MX_SPI_STATUS_NOT_PRESENT;
    }

    d = divisor(config->pbclk_hz, config->clock_hz);
    if (d > 65535UL) {
        return MX_SPI_STATUS_INVALID_CLOCK;
    }
    {
        const uint32_t actual = config->pbclk_hz / (2UL * (d + 1UL));
        const uint32_t delta = (actual > config->clock_hz)
            ? actual - config->clock_hz : config->clock_hz - actual;
        if ((delta * 100U) / config->clock_hz > MX_SPI_BAUD_ERR_LIMIT_PCT) {
            return MX_SPI_STATUS_INVALID_CLOCK;
        }
    }

    /* Clock-mode mapping: CKE selects the clock edge data changes on,
     * CKP the idle polarity. SMP set in master mode — input sampled at
     * end of data-out time, the correct master behavior per family manual. */
    switch (config->mode) {
    case MX_SPI_MODE_0: con_bits = SCON_CKE; break;
    case MX_SPI_MODE_1: con_bits = 0U; break;
    case MX_SPI_MODE_2: con_bits = SCON_CKP | SCON_CKE; break;
    default:            con_bits = SCON_CKP; break;
    }
    con_bits |= SCON_MSTEN | SCON_SMP;
    if (config->width == MX_SPI_WIDTH_16) {
        con_bits |= SCON_MODE16;
    } else if (config->width == MX_SPI_WIDTH_32) {
        con_bits |= SCON_MODE32;
    }

    *regs->con = 0U;
    (void)*regs->buf;   /* drain any stale receive byte, clears SPIRBF */
    *regs->brg = d;
    *regs->con = con_bits;
    mx_sfr_set(regs->con, SCON_ON);
    return MX_SPI_STATUS_OK;
}

mx_spi_status_t mx_spi_exchange(mx_spi_channel_t channel, uint32_t tx,
                                uint32_t *rx_out)
{
    const mx_spi_regs_t *regs = regmap(channel);
    uint32_t spin = MX_SPI_EXCHANGE_TIMEOUT;

    if (regs == 0) {
        return MX_SPI_STATUS_INVALID_CHANNEL;
    }
    if ((*regs->stat & SSTAT_SPIRBF) != 0U) {
        (void)*regs->buf;   /* drain stale byte before clocking a new frame */
    }
    *regs->buf = tx;
    while ((*regs->stat & SSTAT_SPIRBF) == 0U) {
        if (--spin == 0U) {
            return MX_SPI_STATUS_BUSY;
        }
    }
    if (rx_out != 0) {
        *rx_out = *regs->buf;
    } else {
        (void)*regs->buf;
    }
    return MX_SPI_STATUS_OK;
}

bool mx_spi_overflowed(mx_spi_channel_t channel)
{
    const mx_spi_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return false;
    }
    return (*regs->stat & SSTAT_SPIROV) != 0U;
}
