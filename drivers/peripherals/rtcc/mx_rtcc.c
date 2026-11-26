/* mx_rtcc.c — see mx_rtcc.h for the contract.
 *
 * RTCTIME bit fields (family manual): HR10 29:28, HR01 27:24,
 * MIN10 22:20, MIN01 19:16, SEC10 14:12, SEC01 11:8.
 * RTCDATE bit fields: YR10 29:28, YR01 27:24, MON10 21:20, MON01 19:16,
 * DAY10 13:12, DAY01 11:8, WDAY 2:0.
 */
#include <xc.h>

#include "mx_rtcc.h"
#include "../mx_sfr.h"
#include "../../bsp/bsp_board.h"

#define RTCCON_ON  (1U << 15)

mx_rtcc_status_t mx_rtcc_init(void)
{
    if (!bsp_rtcc_present()) {
        return MX_RTCC_STATUS_NOT_PRESENT;
    }
    mx_sfr_set(&RTCCON, RTCCON_ON);
    return MX_RTCC_STATUS_OK;
}

static uint32_t bcd(uint8_t value)
{
    return (((uint32_t)(value / 10U) & 0xFU) << 4U) | ((uint32_t)(value % 10U) & 0xFU);
}

static uint8_t unbcd(uint32_t packed)
{
    return (uint8_t)(((packed >> 4U) & 0xFU) * 10U + (packed & 0xFU));
}

uint32_t mx_rtcc_pack_time(const mx_rtcc_time_t *time)
{
    return ((bcd(time->hours)   & 0x3FU) << 24U)
         | ((bcd(time->minutes) & 0x7FU) << 16U)
         | ((bcd(time->seconds) & 0x7FU) << 8U);
}

uint32_t mx_rtcc_pack_date(const mx_rtcc_date_t *date)
{
    const uint8_t year2 = (uint8_t)(date->year % 100U);
    return ((bcd(year2)        & 0x3FU) << 24U)
         | ((bcd(date->month)  & 0x1FU) << 16U)
         | ((bcd(date->day)    & 0x3FU) << 8U)
         | ((uint32_t)date->weekday & 0x7U);
}

void mx_rtcc_unpack_time(uint32_t packed, mx_rtcc_time_t *time_out)
{
    time_out->hours   = unbcd((packed >> 24U) & 0x3FU);
    time_out->minutes = unbcd((packed >> 16U) & 0x7FU);
    time_out->seconds = unbcd((packed >> 8U)  & 0x7FU);
}

void mx_rtcc_unpack_date(uint32_t packed, mx_rtcc_date_t *date_out)
{
    date_out->year    = (uint16_t)(2000U + unbcd((packed >> 24U) & 0x3FU));
    date_out->month   = unbcd((packed >> 16U) & 0x1FU);
    date_out->day     = unbcd((packed >> 8U)  & 0x3FU);
    date_out->weekday = (uint8_t)(packed & 0x7U);
}

static bool valid_time(const mx_rtcc_time_t *time)
{
    return time->hours <= 23U && time->minutes <= 59U && time->seconds <= 59U;
}

static bool valid_date(const mx_rtcc_date_t *date)
{
    return date->month >= 1U && date->month <= 12U
        && date->day >= 1U && date->day <= 31U
        && date->weekday <= 6U;
}

mx_rtcc_status_t mx_rtcc_set_time(const mx_rtcc_time_t *time)
{
    if (time == 0 || !valid_time(time)) {
        return MX_RTCC_STATUS_INVALID_PARAM;
    }
    RTCTIME = mx_rtcc_pack_time(time);
    return MX_RTCC_STATUS_OK;
}

mx_rtcc_status_t mx_rtcc_set_date(const mx_rtcc_date_t *date)
{
    if (date == 0 || !valid_date(date)) {
        return MX_RTCC_STATUS_INVALID_PARAM;
    }
    RTCDATE = mx_rtcc_pack_date(date);
    return MX_RTCC_STATUS_OK;
}

mx_rtcc_status_t mx_rtcc_get_time(mx_rtcc_time_t *time_out)
{
    if (time_out == 0) {
        return MX_RTCC_STATUS_INVALID_PARAM;
    }
    mx_rtcc_unpack_time(RTCTIME, time_out);
    return MX_RTCC_STATUS_OK;
}

mx_rtcc_status_t mx_rtcc_get_date(mx_rtcc_date_t *date_out)
{
    if (date_out == 0) {
        return MX_RTCC_STATUS_INVALID_PARAM;
    }
    mx_rtcc_unpack_date(RTCDATE, date_out);
    return MX_RTCC_STATUS_OK;
}
