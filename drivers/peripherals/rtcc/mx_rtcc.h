/*
 * mx_rtcc.h — real-time clock/calendar driver for PIC32MX795F512L.
 *
 * The silicon keeps time in packed BCD fields inside RTCTIME/RTCDATE.
 * Every field is two nibbles (tens/ones) at a fixed position — the pack/
 * unpack math is exactly where BCD bugs breed, so it lives here once,
 * pinned by tests.
 */
#ifndef MX_RTCC_H
#define MX_RTCC_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_RTCC_STATUS_OK = 0,
    MX_RTCC_STATUS_NOT_PRESENT,
    MX_RTCC_STATUS_INVALID_PARAM
} mx_rtcc_status_t;

typedef struct {
    uint8_t hours;    /* 0-23 */
    uint8_t minutes;  /* 0-59 */
    uint8_t seconds;  /* 0-59 */
} mx_rtcc_time_t;

typedef struct {
    uint16_t year;    /* full year, e.g. 2026 — driver stores the low two digits */
    uint8_t  month;   /* 1-12 */
    uint8_t  day;     /* 1-31 */
    uint8_t  weekday; /* 0-6, application-defined meaning */
} mx_rtcc_date_t;

mx_rtcc_status_t mx_rtcc_init(void);

/* Validation is strict: 24:00 or month 0 never silently wraps — invalid
 * input is rejected before touching hardware. */
mx_rtcc_status_t mx_rtcc_set_time(const mx_rtcc_time_t *time);
mx_rtcc_status_t mx_rtcc_set_date(const mx_rtcc_date_t *date);
mx_rtcc_status_t mx_rtcc_get_time(mx_rtcc_time_t *time_out);
mx_rtcc_status_t mx_rtcc_get_date(mx_rtcc_date_t *date_out);

/* Pack/unpack exposed for the test suite — pure functions, no hardware. */
uint32_t mx_rtcc_pack_time(const mx_rtcc_time_t *time);
uint32_t mx_rtcc_pack_date(const mx_rtcc_date_t *date);
void     mx_rtcc_unpack_time(uint32_t packed, mx_rtcc_time_t *time_out);
void     mx_rtcc_unpack_date(uint32_t packed, mx_rtcc_date_t *date_out);

#endif /* MX_RTCC_H */
