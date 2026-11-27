/* mx_tim.c — see mx_tim.h for the contract. */
#include <xc.h>

#include "mx_tim.h"
#include "../mx_sfr.h"
#include "../../bsp/bsp_board.h"

/* TxCON bits */
#define TCON_ON     (1U << 15)
#define TCON_T32    (1U << 3)    /* 32-bit pair mode (even Type B only) */
#define TCON_TCKPS_SHIFT  4U

typedef struct {
    volatile uint32_t *con;
    volatile uint32_t *tmr;
    volatile uint32_t *pr;
    bool               type_a;   /* TMR1 — different prescaler encoding */
} mx_tim_regs_t;

static const mx_tim_regs_t mx_tim_regs[MX_TIM_CHANNEL_COUNT] = {
    { &T1CON, &TMR1, &PR1, true  },
    { &T2CON, &TMR2, &PR2, false },
    { &T3CON, &TMR3, &PR3, false },
    { &T4CON, &TMR4, &PR4, false },
    { &T5CON, &TMR5, &PR5, false },
};

static const mx_tim_regs_t *regmap(mx_tim_channel_t channel)
{
    if ((unsigned int)channel >= (unsigned int)MX_TIM_CHANNEL_COUNT) {
        return 0;
    }
    return &mx_tim_regs[channel];
}

/* Type A: 000=1, 001=8, 010=64, 011=256.
 * Type B: n encodes 1<<n for n in 0..7 (1,2,4,...,256). */
uint8_t mx_tim_prescaler_bits(mx_tim_channel_t channel, uint16_t prescaler)
{
    const mx_tim_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return 0xFFU;
    }
    if (regs->type_a) {
        switch (prescaler) {
        case 1U:   return 0U;
        case 8U:   return 1U;
        case 64U:  return 2U;
        case 256U: return 3U;
        default:   return 0xFFU;
        }
    }
    switch (prescaler) {
    case 1U:   return 0U;
    case 2U:   return 1U;
    case 4U:   return 2U;
    case 8U:   return 3U;
    case 16U:  return 4U;
    case 32U:  return 5U;
    case 64U:  return 6U;
    case 256U: return 7U;
    default:   return 0xFFU;
    }
}

static mx_tim_status_t program(mx_tim_channel_t channel,
                               const mx_tim_config_t *config, bool pair32)
{
    const mx_tim_regs_t *regs = regmap(channel);
    uint8_t tckps;
    uint32_t con_bits;

    if (regs == 0) {
        return MX_TIM_STATUS_INVALID_CHANNEL;
    }
    if (config == 0 || config->period_counts == 0U
        || config->period_counts > (pair32 ? 0xFFFFFFFFUL : 65536UL)) {
        return MX_TIM_STATUS_INVALID_PARAM;
    }
    if (!bsp_tim_present((unsigned int)channel)) {
        return MX_TIM_STATUS_NOT_PRESENT;
    }
    tckps = mx_tim_prescaler_bits(channel, config->prescaler);
    if (tckps == 0xFFU) {
        return MX_TIM_STATUS_UNSUPPORTED_PRESCALER;
    }

    con_bits = ((uint32_t)tckps << TCON_TCKPS_SHIFT);
    if (pair32) {
        con_bits |= TCON_T32;
    }

    *regs->con = 0U;
    *regs->tmr = 0U;
    *regs->pr = config->period_counts - 1U;
    *regs->con = con_bits;
    return MX_TIM_STATUS_OK;
}

mx_tim_status_t mx_tim_init(mx_tim_channel_t channel, const mx_tim_config_t *config)
{
    return program(channel, config, false);
}

mx_tim_status_t mx_tim_init_32bit(mx_tim_channel_t pair_base,
                                  const mx_tim_config_t *config)
{
    /* Only TMR2 and TMR4 are legal pair bases — even Type B timers. */
    if (pair_base != MX_TIM2 && pair_base != MX_TIM4) {
        return MX_TIM_STATUS_INVALID_CHANNEL;
    }
    return program(pair_base, config, true);
}

mx_tim_status_t mx_tim_start(mx_tim_channel_t channel)
{
    const mx_tim_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return MX_TIM_STATUS_INVALID_CHANNEL;
    }
    mx_sfr_set(regs->con, TCON_ON);
    return MX_TIM_STATUS_OK;
}

mx_tim_status_t mx_tim_stop(mx_tim_channel_t channel)
{
    const mx_tim_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return MX_TIM_STATUS_INVALID_CHANNEL;
    }
    mx_sfr_clr(regs->con, TCON_ON);
    return MX_TIM_STATUS_OK;
}

uint32_t mx_tim_count(mx_tim_channel_t channel)
{
    const mx_tim_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return 0U;
    }
    return *regs->tmr;
}

void mx_tim_reset_count(mx_tim_channel_t channel)
{
    const mx_tim_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return;
    }
    *regs->tmr = 0U;
}
