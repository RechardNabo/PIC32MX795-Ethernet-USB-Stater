/*
 * mx_ic.h — input capture driver for PIC32MX795F512L.
 *
 * Captures timer values on pin edges into a four-deep FIFO. The driver
 * exposes the raw capture stream; frequency/pulse-width measurement
 * policy lives in the feature layer.
 */
#ifndef MX_IC_H
#define MX_IC_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_IC1 = 0, MX_IC2, MX_IC3, MX_IC4, MX_IC5, MX_IC_CHANNEL_COUNT
} mx_ic_channel_t;

typedef enum {
    MX_IC_STATUS_OK = 0,
    MX_IC_STATUS_INVALID_CHANNEL,
    MX_IC_STATUS_NOT_PRESENT,
    MX_IC_STATUS_INVALID_PARAM
} mx_ic_status_t;

/* Edge selection — the ICM hardware encoding is NOT the enum order;
 * init() translates. Never expose raw ICM values above this header. */
typedef enum {
    MX_IC_EDGE_RISING = 0,
    MX_IC_EDGE_FALLING,
    MX_IC_EDGE_EVERY,
    MX_IC_EDGE_RISING_DIV4,
    MX_IC_EDGE_RISING_DIV16
} mx_ic_edge_t;

typedef enum {
    MX_IC_TIMER3 = 0,   /* ICTMR=0 */
    MX_IC_TIMER2        /* ICTMR=1 */
} mx_ic_timer_t;

typedef struct {
    mx_ic_edge_t  edge;
    mx_ic_timer_t timer;
} mx_ic_config_t;

mx_ic_status_t mx_ic_init(mx_ic_channel_t channel, const mx_ic_config_t *config);

/* Pop one captured timestamp. False when the FIFO is empty — the caller
 * polls, or the feature layer wires the interrupt. */
bool mx_ic_read(mx_ic_channel_t channel, uint32_t *capture_out);

/* FIFO state: buffer-not-empty flag, and the sticky overflow that means
 * captures were lost. Overflow clears on read of the FIFO — same as silicon. */
bool mx_ic_has_data(mx_ic_channel_t channel);
bool mx_ic_overflowed(mx_ic_channel_t channel);

#endif /* MX_IC_H */
