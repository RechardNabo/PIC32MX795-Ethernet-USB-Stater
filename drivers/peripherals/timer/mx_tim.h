/*
 * mx_tim.h — register-level timer driver for PIC32MX795F512L.
 *
 * TMR1 is a Type A timer (async-capable, prescaler encoding 1/8/64/256),
 * TMR2-5 are Type B (prescaler encoding 1/2/4/.../256, pairable into
 * 32-bit). The encoding difference is a classic bring-up bug — this
 * driver absorbs it: callers specify the prescaler VALUE, never the bits.
 *
 * Period semantics: the counter resets on TMRx == PRx, so the period in
 * prescaled counts is PRx + 1. API takes period-counts, writes PRx as
 * period_counts - 1. Getting this backwards is the off-by-one that makes
 * every 1 kHz loop run at 999.9x Hz — the tests pin it down.
 */
#ifndef MX_TIM_H
#define MX_TIM_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_TIM1 = 0, MX_TIM2, MX_TIM3, MX_TIM4, MX_TIM5, MX_TIM_CHANNEL_COUNT
} mx_tim_channel_t;

typedef enum {
    MX_TIM_STATUS_OK = 0,
    MX_TIM_STATUS_INVALID_CHANNEL,
    MX_TIM_STATUS_NOT_PRESENT,
    MX_TIM_STATUS_INVALID_PARAM,
    MX_TIM_STATUS_UNSUPPORTED_PRESCALER
} mx_tim_status_t;

typedef struct {
    uint16_t prescaler;      /* the divider VALUE: 1, 2, 4, 8, 16, 32, 64, 256 */
    uint32_t period_counts;  /* prescaled counts per period — PRx + 1 */
} mx_tim_config_t;

mx_tim_status_t mx_tim_init(mx_tim_channel_t channel, const mx_tim_config_t *config);
mx_tim_status_t mx_tim_start(mx_tim_channel_t channel);
mx_tim_status_t mx_tim_stop(mx_tim_channel_t channel);

uint32_t mx_tim_count(mx_tim_channel_t channel);
void        mx_tim_reset_count(mx_tim_channel_t channel);

/* TMR2+3 and TMR4+5 can concatenate into 32-bit timers — the even member
 * owns the control register. init() on the pair base programs both. */
mx_tim_status_t mx_tim_init_32bit(mx_tim_channel_t pair_base,
                                  const mx_tim_config_t *config);

/* Prescaler encoding exposed for tests: returns the TCKPS bit pattern or
 * 0xFF when the divider is not expressible on this timer type. */
uint8_t mx_tim_prescaler_bits(mx_tim_channel_t channel, uint16_t prescaler);

#endif /* MX_TIM_H */
