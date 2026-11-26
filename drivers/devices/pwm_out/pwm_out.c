/* pwm_out.c — see pwm_out.h. PIC32 Type-B timer prescaler ladder is wider
 * than dsPIC's (adds 2/4/16/32) — finer frequency resolution before the
 * 16-bit period runs out. */
#include "pwm_out.h"
#include "../../peripherals/timer/mx_tim.h"

static const uint16_t prescalers[8] = { 1U, 2U, 4U, 8U, 16U, 32U, 64U, 256U };

uint16_t pwm_out_solve_timer(uint32_t pbclk_hz, uint32_t frequency,
                             uint16_t *prescaler_out, uint32_t *period_out)
{
    uint8_t i;
    if (frequency == 0U || prescaler_out == 0 || period_out == 0) return 0U;
    for (i = 0U; i < 8U; i++) {
        /* 64-bit intermediate — the overflow lesson this suite was built on */
        const uint32_t period = (uint32_t)(((uint64_t)pbclk_hz + ((uint64_t)frequency * prescalers[i] / 2U))
                                           / ((uint64_t)frequency * prescalers[i]));
        if (period >= 1U && period <= 65536U) {
            *prescaler_out = prescalers[i];
            *period_out = period;
            return prescalers[i];
        }
    }
    return 0U;
}

static pwm_out_status_t config_timer(mx_oc_timer_t timer, uint32_t pbclk_hz, uint32_t frequency,
                                     uint32_t *period_out)
{
    mx_tim_config_t tcfg;
    uint16_t prescaler;
    uint32_t period;
    if (pwm_out_solve_timer(pbclk_hz, frequency, &prescaler, &period) == 0U)
        return PWM_OUT_STATUS_INVALID_CONFIG;
    tcfg.prescaler = prescaler;
    tcfg.period_counts = period;
    if (mx_tim_init(timer == MX_OC_TIMER2 ? MX_TIM2 : MX_TIM3, &tcfg) != MX_TIM_STATUS_OK)
        return PWM_OUT_STATUS_INVALID_CONFIG;
    mx_tim_start(timer == MX_OC_TIMER2 ? MX_TIM2 : MX_TIM3);
    *period_out = period;
    return PWM_OUT_STATUS_OK;
}

pwm_out_status_t pwm_out_init_channel(pwm_out_channel_t *ch, uint8_t oc_channel,
                                      mx_oc_timer_t timer, uint32_t pbclk_hz, uint32_t frequency)
{
    mx_oc_config_t ocfg;
    uint32_t period;
    if (ch == 0 || oc_channel >= 5U) return PWM_OUT_STATUS_INVALID_CONFIG;  /* OC1-5 only */
    if (config_timer(timer, pbclk_hz, frequency, &period) != PWM_OUT_STATUS_OK)
        return PWM_OUT_STATUS_INVALID_CONFIG;
    ocfg.mode = MX_OC_MODE_PWM;
    ocfg.timer = timer;
    ocfg.initial_compare = 0U;
    if (mx_oc_init(oc_channel, &ocfg) != MX_OC_STATUS_OK) return PWM_OUT_STATUS_INVALID_CONFIG;
    ch->oc_channel = oc_channel;
    ch->timer = timer;
    ch->timer_period = period;
    return PWM_OUT_STATUS_OK;
}

pwm_out_status_t pwm_out_set_permille(const pwm_out_channel_t *ch, uint32_t permille)
{
    if (ch == 0 || permille > 1000U) return PWM_OUT_STATUS_INVALID_PARAM;
    if (mx_oc_set_pwm_permille(ch->oc_channel, permille, ch->timer_period) != MX_OC_STATUS_OK)
        return PWM_OUT_STATUS_INVALID_CONFIG;
    return PWM_OUT_STATUS_OK;
}

pwm_out_status_t rgb_led_init(rgb_led_t *dev, uint8_t r_oc, uint8_t g_oc, uint8_t b_oc,
                              uint32_t pbclk_hz, uint32_t frequency)
{
    if (dev == 0) return PWM_OUT_STATUS_INVALID_CONFIG;
    if (pwm_out_init_channel(&dev->r, r_oc, MX_OC_TIMER2, pbclk_hz, frequency) != PWM_OUT_STATUS_OK)
        return PWM_OUT_STATUS_INVALID_CONFIG;
    if (pwm_out_init_channel(&dev->g, g_oc, MX_OC_TIMER2, pbclk_hz, frequency) != PWM_OUT_STATUS_OK)
        return PWM_OUT_STATUS_INVALID_CONFIG;
    if (pwm_out_init_channel(&dev->b, b_oc, MX_OC_TIMER2, pbclk_hz, frequency) != PWM_OUT_STATUS_OK)
        return PWM_OUT_STATUS_INVALID_CONFIG;
    return rgb_led_off(dev);
}

pwm_out_status_t rgb_led_set(rgb_led_t *dev, uint8_t red, uint8_t green, uint8_t blue)
{
    if (dev == 0) return PWM_OUT_STATUS_INVALID_CONFIG;
    pwm_out_set_permille(&dev->r, ((uint32_t)red * 1000UL) / 255UL);
    pwm_out_set_permille(&dev->g, ((uint32_t)green * 1000UL) / 255UL);
    pwm_out_set_permille(&dev->b, ((uint32_t)blue * 1000UL) / 255UL);
    return PWM_OUT_STATUS_OK;
}

pwm_out_status_t rgb_led_off(rgb_led_t *dev)
{
    return rgb_led_set(dev, 0U, 0U, 0U);
}

pwm_out_status_t buzzer_init(buzzer_t *dev, uint8_t oc_channel, mx_oc_timer_t timer, uint32_t pbclk_hz)
{
    pwm_out_channel_t tmp;
    if (dev == 0 || oc_channel >= 5U) return PWM_OUT_STATUS_INVALID_CONFIG;
    if (pwm_out_init_channel(&tmp, oc_channel, timer, pbclk_hz, 2000UL) != PWM_OUT_STATUS_OK)
        return PWM_OUT_STATUS_INVALID_CONFIG;
    dev->oc_channel = oc_channel;
    dev->timer = timer;
    dev->pbclk_hz = pbclk_hz;
    dev->sounding = false;
    mx_oc_set_pwm_permille(oc_channel, 0U, tmp.timer_period);
    return PWM_OUT_STATUS_OK;
}

pwm_out_status_t buzzer_tone(buzzer_t *dev, uint32_t frequency)
{
    uint32_t period;
    if (dev == 0 || frequency == 0U) return PWM_OUT_STATUS_INVALID_PARAM;
    if (config_timer(dev->timer, dev->pbclk_hz, frequency, &period) != PWM_OUT_STATUS_OK)
        return PWM_OUT_STATUS_INVALID_PARAM;
    mx_oc_set_pwm_permille(dev->oc_channel, 500U, period);
    dev->sounding = true;
    return PWM_OUT_STATUS_OK;
}

pwm_out_status_t buzzer_off(buzzer_t *dev)
{
    if (dev == 0) return PWM_OUT_STATUS_INVALID_CONFIG;
    mx_oc_set_pwm_permille(dev->oc_channel, 0U, 1000U);
    dev->sounding = false;
    return PWM_OUT_STATUS_OK;
}
