/*
 * mx_oc.h — output compare / PWM driver for PIC32MX795F512L.
 *
 * Compare and PWM generation against Timer2 or Timer3. In PWM mode the
 * hardware double-buffers the duty value through OCxRS — the primary
 * register OCxR only matters at start-up. That sequence is the classic
 * erratum-adjacent trap and the tests pin it down.
 */
#ifndef MX_OC_H
#define MX_OC_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_OC1 = 0, MX_OC2, MX_OC3, MX_OC4, MX_OC5, MX_OC_CHANNEL_COUNT
} mx_oc_channel_t;

typedef enum {
    MX_OC_STATUS_OK = 0,
    MX_OC_STATUS_INVALID_CHANNEL,
    MX_OC_STATUS_NOT_PRESENT,
    MX_OC_STATUS_INVALID_PARAM
} mx_oc_status_t;

typedef enum {
    MX_OC_MODE_PWM = 0,          /* PWM, fault pin disabled — OCM 110 */
    MX_OC_MODE_PWM_FAULT,        /* PWM, fault pin enabled  — OCM 111 */
    MX_OC_MODE_SINGLE_PULSE,     /* one-shot compare pulse  — OCM 100 */
    MX_OC_MODE_CONTINUOUS_PULSES /* toggle stream           — OCM 011 */
} mx_oc_mode_t;

typedef enum {
    MX_OC_TIMER2 = 0,   /* OCTSEL=0 */
    MX_OC_TIMER3        /* OCTSEL=1 */
} mx_oc_timer_t;

typedef struct {
    mx_oc_mode_t  mode;
    mx_oc_timer_t timer;
    uint32_t      initial_compare;
} mx_oc_config_t;

mx_oc_status_t mx_oc_init(mx_oc_channel_t channel, const mx_oc_config_t *config);

/* PWM duty update — writes the double-buffered OCxRS, hardware moves it
 * at period end. In single/continuous pulse modes this is the next
 * compare value. */
mx_oc_status_t mx_oc_set_compare(mx_oc_channel_t channel, uint32_t value);

/* Duty as a fraction of the timer period, in permille (0-1000) — integer
 * API so no floating point enters motor-control paths. */
mx_oc_status_t mx_oc_set_pwm_permille(mx_oc_channel_t channel,
                                      uint32_t permille, uint32_t timer_period);

#endif /* MX_OC_H */
