/* mx_oc.c — see mx_oc.h for the contract. */
#include <xc.h>

#include "mx_oc.h"
#include "../mx_sfr.h"
#include "../../bsp/bsp_board.h"

/* OCxCON bits */
#ifndef OCCON_ON
#define OCCON_ON      (1U << 15)
#endif
#ifndef OCCON_OCTSEL
#define OCCON_OCTSEL  (1U << 3)   /* 1 = Timer3, 0 = Timer2 */
#endif
#define OCCON_OCM_SHIFT  0U       /* compare mode bits 2:0 */

/* OCM encodings per family manual. */
#define OCM_PWM_NOFAULT   6U   /* 110 */
#define OCM_PWM_FAULT     7U   /* 111 */
#define OCM_SINGLE_PULSE  4U   /* 100 */
#define OCM_CONT_PULSES   3U   /* 011 */

typedef struct {
    volatile uint32_t *con;
    volatile uint32_t *r;
    volatile uint32_t *rs;
} mx_oc_regs_t;

static const mx_oc_regs_t mx_oc_regs[MX_OC_CHANNEL_COUNT] = {
    { &OC1CON, &OC1R, &OC1RS },
    { &OC2CON, &OC2R, &OC2RS },
    { &OC3CON, &OC3R, &OC3RS },
    { &OC4CON, &OC4R, &OC4RS },
    { &OC5CON, &OC5R, &OC5RS },
};

static const mx_oc_regs_t *regmap(mx_oc_channel_t channel)
{
    if ((unsigned int)channel >= (unsigned int)MX_OC_CHANNEL_COUNT) {
        return 0;
    }
    return &mx_oc_regs[channel];
}

static uint32_t ocm_bits(mx_oc_mode_t mode)
{
    switch (mode) {
    case MX_OC_MODE_PWM:               return OCM_PWM_NOFAULT;
    case MX_OC_MODE_PWM_FAULT:         return OCM_PWM_FAULT;
    case MX_OC_MODE_SINGLE_PULSE:      return OCM_SINGLE_PULSE;
    default:                           return OCM_CONT_PULSES;
    }
}

mx_oc_status_t mx_oc_init(mx_oc_channel_t channel, const mx_oc_config_t *config)
{
    const mx_oc_regs_t *regs = regmap(channel);
    uint32_t con_bits;

    if (regs == 0) {
        return MX_OC_STATUS_INVALID_CHANNEL;
    }
    if (config == 0) {
        return MX_OC_STATUS_INVALID_PARAM;
    }
    if (!bsp_oc_present((unsigned int)channel)) {
        return MX_OC_STATUS_NOT_PRESENT;
    }

    /* The PWM start-up sequence per family manual: module OFF, write the
     * primary compare with the initial duty AND the secondary with the
     * same — the first period uses OCxR, hardware switches to OCxRS
     * after. Skipping the OCxR write yields a dead first period. */
    *regs->con = 0U;
    *regs->r = config->initial_compare;
    *regs->rs = config->initial_compare;
    con_bits = ocm_bits(config->mode) << OCCON_OCM_SHIFT;
    if (config->timer == MX_OC_TIMER3) {
        con_bits |= OCCON_OCTSEL;
    }
    *regs->con = con_bits;
    mx_sfr_set(regs->con, OCCON_ON);
    return MX_OC_STATUS_OK;
}

mx_oc_status_t mx_oc_set_compare(mx_oc_channel_t channel, uint32_t value)
{
    const mx_oc_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return MX_OC_STATUS_INVALID_CHANNEL;
    }
    *regs->rs = value;
    return MX_OC_STATUS_OK;
}

mx_oc_status_t mx_oc_set_pwm_permille(mx_oc_channel_t channel,
                                      uint32_t permille, uint32_t timer_period)
{
    const mx_oc_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return MX_OC_STATUS_INVALID_CHANNEL;
    }
    if (permille > 1000U || timer_period == 0U) {
        return MX_OC_STATUS_INVALID_PARAM;
    }
    *regs->rs = (permille * timer_period) / 1000U;
    return MX_OC_STATUS_OK;
}
