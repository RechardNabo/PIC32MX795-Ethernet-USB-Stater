/* mx_i2c.c — see mx_i2c.h for the contract. */
#include <xc.h>

#include "mx_i2c.h"
#include "../mx_sfr.h"
#include "../../bsp/bsp_board.h"

/* I2CxCON bits */
#define ICON_ON     (1U << 15)
#define ICON_ACKDT  (1U << 6)   /* 1 = NACK, 0 = ACK during receive */
#define ICON_ACKEN  (1U << 4)
#define ICON_RCEN   (1U << 3)
#define ICON_PEN    (1U << 2)
#define ICON_RSEN   (1U << 1)
#define ICON_SEN    (1U << 0)

/* I2CxSTAT bits */
#define ISTAT_BCL    (1U << 10)
#define ISTAT_IWCOL  (1U << 7)
#define ISTAT_I2COV  (1U << 6)
#define ISTAT_RBF    (1U << 1)
#define ISTAT_TBF    (1U << 0)

typedef struct {
    volatile uint32_t *con;
    volatile uint32_t *stat;
    volatile uint32_t *brg;
    volatile uint32_t *trn;
    volatile uint32_t *rcv;
} mx_i2c_regs_t;

static const mx_i2c_regs_t mx_i2c_regs[MX_I2C_CHANNEL_COUNT] = {
    { &I2C1CON, &I2C1STAT, &I2C1BRG, &I2C1TRN, &I2C1RCV },
    { &I2C2CON, &I2C2STAT, &I2C2BRG, &I2C2TRN, &I2C2RCV },
    { &I2C3CON, &I2C3STAT, &I2C3BRG, &I2C3TRN, &I2C3RCV },
    { &I2C4CON, &I2C4STAT, &I2C4BRG, &I2C4TRN, &I2C4RCV },
    { &I2C5CON, &I2C5STAT, &I2C5BRG, &I2C5TRN, &I2C5RCV },
};

static const mx_i2c_regs_t *regmap(mx_i2c_channel_t channel)
{
    if ((unsigned int)channel >= (unsigned int)MX_I2C_CHANNEL_COUNT) {
        return 0;
    }
    return &mx_i2c_regs[channel];
}

uint32_t mx_i2c_divisor(uint32_t pbclk_hz, uint32_t clock_hz)
{
    /* (PBCLK/(2·F)) − 2 − PBCLK·130ns; all integer, floor-rounded.
     * The product PBCLK·130 exceeds 32 bits at any practical clock —
     * 64-bit intermediate or the divisor comes out wrong (as the host
     * suite proved: 97 instead of 88 at 80 MHz/400 kHz). */
    const uint32_t pgd = (uint32_t)(((uint64_t)pbclk_hz * 130UL) / 1000000000UL);
    return (pbclk_hz / (2UL * clock_hz)) - 2UL - pgd;
}

mx_i2c_status_t mx_i2c_init(mx_i2c_channel_t channel, const mx_i2c_config_t *config)
{
    const mx_i2c_regs_t *regs = regmap(channel);
    uint32_t d;

    if (regs == 0) {
        return MX_I2C_STATUS_INVALID_CHANNEL;
    }
    if (config == 0 || config->clock_hz == 0U || config->pbclk_hz == 0U) {
        return MX_I2C_STATUS_INVALID_PARAM;
    }
    if (!bsp_i2c_present((unsigned int)channel)) {
        return MX_I2C_STATUS_NOT_PRESENT;
    }
    d = mx_i2c_divisor(config->pbclk_hz, config->clock_hz);
    if (d > 65535UL) {
        return MX_I2C_STATUS_INVALID_CLOCK;
    }

    *regs->con = 0U;
    *regs->brg = d;
    mx_sfr_set(regs->con, ICON_ON);
    return MX_I2C_STATUS_OK;
}

mx_i2c_status_t mx_i2c_start(mx_i2c_channel_t channel)
{
    const mx_i2c_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return MX_I2C_STATUS_INVALID_CHANNEL;
    }
    if ((*regs->stat & ISTAT_BCL) != 0U) {
        return MX_I2C_STATUS_BUS_COLLISION;
    }
    mx_sfr_set(regs->con, ICON_SEN);
    return MX_I2C_STATUS_OK;   /* sequence now in progress in hardware */
}

mx_i2c_status_t mx_i2c_repeated_start(mx_i2c_channel_t channel)
{
    const mx_i2c_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return MX_I2C_STATUS_INVALID_CHANNEL;
    }
    mx_sfr_set(regs->con, ICON_RSEN);
    return MX_I2C_STATUS_OK;
}

mx_i2c_status_t mx_i2c_stop(mx_i2c_channel_t channel)
{
    const mx_i2c_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return MX_I2C_STATUS_INVALID_CHANNEL;
    }
    mx_sfr_set(regs->con, ICON_PEN);
    return MX_I2C_STATUS_OK;
}

mx_i2c_status_t mx_i2c_write_byte(mx_i2c_channel_t channel, uint8_t byte)
{
    const mx_i2c_regs_t *regs = regmap(channel);

    if (regs == 0) {
        return MX_I2C_STATUS_INVALID_CHANNEL;
    }
    if ((*regs->stat & ISTAT_TBF) != 0U) {
        return MX_I2C_STATUS_BUSY;
    }
    /* Loading TRN starts the shift. ACKSTAT (I2CxSTAT bit 15) arrives at
     * sequence end on real hardware — device drivers composing
     * transactions check it there. */
    *regs->trn = byte;
    return MX_I2C_STATUS_OK;
}

mx_i2c_status_t mx_i2c_read_byte(mx_i2c_channel_t channel, uint8_t *byte_out,
                                 bool final)
{
    const mx_i2c_regs_t *regs = regmap(channel);
    uint32_t spin;

    if (regs == 0 || byte_out == 0) {
        return MX_I2C_STATUS_INVALID_CHANNEL;
    }
    mx_sfr_set(regs->con, ICON_RCEN);
    spin = MX_I2C_TIMEOUT;
    while ((*regs->stat & ISTAT_RBF) == 0U) {
        if (--spin == 0U) {
            return MX_I2C_STATUS_BUSY;
        }
    }
    *byte_out = (uint8_t)(*regs->rcv & 0xFFU);
    /* ACK to continue, NACK after the final byte, then trigger the
     * acknowledge sequence. */
    if (final) {
        mx_sfr_set(regs->con, ICON_ACKDT);
    } else {
        mx_sfr_clr(regs->con, ICON_ACKDT);
    }
    mx_sfr_set(regs->con, ICON_ACKEN);
    return MX_I2C_STATUS_OK;
}

bool mx_i2c_collided(mx_i2c_channel_t channel)
{
    const mx_i2c_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return false;
    }
    return (*regs->stat & (ISTAT_BCL | ISTAT_IWCOL)) != 0U;
}
