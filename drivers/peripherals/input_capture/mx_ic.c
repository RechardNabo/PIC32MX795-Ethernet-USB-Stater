/* mx_ic.c — see mx_ic.h for the contract. */
#include <xc.h>

#include "mx_ic.h"
#include "../mx_sfr.h"
#include "../../bsp/bsp_board.h"

/* ICxCON bits */
#define ICCON_ON     (1U << 15)
#define ICCON_ICTMR  (1U << 7)   /* 1 = Timer2, 0 = Timer3 */
#define ICCON_ICI_SHIFT  5U      /* interrupt-per-captures count */
#define ICCON_ICOV   (1U << 4)   /* overflow — captures lost */
#define ICCON_ICBNE  (1U << 3)   /* buffer not empty */
#define ICCON_ICM_SHIFT  0U      /* capture mode, bits 2:0 */

/* ICM encoding per family manual:
 *   011 simple capture every rising edge
 *   010 simple capture every falling edge
 *   001 simple capture every edge
 *   100 prescaled every 4th rising
 *   101 prescaled every 16th rising */
static uint32_t icm_bits(mx_ic_edge_t edge)
{
    switch (edge) {
    case MX_IC_EDGE_RISING:       return 3U;
    case MX_IC_EDGE_FALLING:      return 2U;
    case MX_IC_EDGE_EVERY:        return 1U;
    case MX_IC_EDGE_RISING_DIV4:  return 4U;
    default:                      return 5U;   /* MX_IC_EDGE_RISING_DIV16 */
    }
}

typedef struct {
    volatile uint32_t *con;
    volatile uint32_t *buf;
} mx_ic_regs_t;

static const mx_ic_regs_t mx_ic_regs[MX_IC_CHANNEL_COUNT] = {
    { &IC1CON, &IC1BUF },
    { &IC2CON, &IC2BUF },
    { &IC3CON, &IC3BUF },
    { &IC4CON, &IC4BUF },
    { &IC5CON, &IC5BUF },
};

static const mx_ic_regs_t *regmap(mx_ic_channel_t channel)
{
    if ((unsigned int)channel >= (unsigned int)MX_IC_CHANNEL_COUNT) {
        return 0;
    }
    return &mx_ic_regs[channel];
}

mx_ic_status_t mx_ic_init(mx_ic_channel_t channel, const mx_ic_config_t *config)
{
    const mx_ic_regs_t *regs = regmap(channel);
    uint32_t con_bits;

    if (regs == 0) {
        return MX_IC_STATUS_INVALID_CHANNEL;
    }
    if (config == 0) {
        return MX_IC_STATUS_INVALID_PARAM;
    }
    if (!bsp_ic_present((unsigned int)channel)) {
        return MX_IC_STATUS_NOT_PRESENT;
    }

    /* Module off first: writes to ICM while ON can spuriously capture. */
    *regs->con = 0U;
    con_bits = icm_bits(config->edge) << ICCON_ICM_SHIFT;
    if (config->timer == MX_IC_TIMER2) {
        con_bits |= ICCON_ICTMR;
    }
    *regs->con = con_bits;
    mx_sfr_set(regs->con, ICCON_ON);
    return MX_IC_STATUS_OK;
}

bool mx_ic_has_data(mx_ic_channel_t channel)
{
    const mx_ic_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return false;
    }
    return (*regs->con & ICCON_ICBNE) != 0U;
}

bool mx_ic_read(mx_ic_channel_t channel, uint32_t *capture_out)
{
    const mx_ic_regs_t *regs = regmap(channel);
    if (regs == 0 || capture_out == 0) {
        return false;
    }
    if ((*regs->con & ICCON_ICBNE) == 0U) {
        return false;
    }
    *capture_out = *regs->buf;
    return true;
}

bool mx_ic_overflowed(mx_ic_channel_t channel)
{
    const mx_ic_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return false;
    }
    return (*regs->con & ICCON_ICOV) != 0U;
}
