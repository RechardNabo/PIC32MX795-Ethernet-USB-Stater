/* test_mx_rtcc.c — bit-exact host tests for the RTCC driver.
 * BCD packing is where these bugs live; every field position is pinned. */
#include "unity.h"
#include "xc.h"

#include "mx_rtcc.h"

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_init_sets_rtcc_on(void)
{
    TEST_ASSERT_EQUAL(MX_RTCC_STATUS_OK, mx_rtcc_init());
    TEST_ASSERT_TRUE((RTCCON & (1U << 15)) != 0U);
}

void test_pack_time_places_bcd_fields(void)
{
    /* 23:59:58 → HR10=2 at bits 29:28, HR01=3 at 27:24, etc. */
    mx_rtcc_time_t t = { 23U, 59U, 58U };
    const uint32_t packed = mx_rtcc_pack_time(&t);
    TEST_ASSERT_EQUAL_HEX32(0x23595800UL, packed);
}

void test_pack_date_places_bcd_fields(void)
{
    /* 2026-11-26 weekday 3 → YR "26" at bits 29:24... */
    mx_rtcc_date_t d = { 2026U, 11U, 26U, 3U };
    const uint32_t packed = mx_rtcc_pack_date(&d);
    TEST_ASSERT_EQUAL_HEX32(0x26112603UL, packed);
}

void test_pack_unpack_time_roundtrip(void)
{
    mx_rtcc_time_t in = { 7U, 5U, 9U };
    mx_rtcc_time_t out = { 0U, 0U, 0U };
    mx_rtcc_unpack_time(mx_rtcc_pack_time(&in), &out);
    TEST_ASSERT_EQUAL_UINT8(7U, out.hours);
    TEST_ASSERT_EQUAL_UINT8(5U, out.minutes);
    TEST_ASSERT_EQUAL_UINT8(9U, out.seconds);
}

void test_pack_unpack_date_roundtrip(void)
{
    mx_rtcc_date_t in = { 2031U, 2U, 28U, 6U };
    mx_rtcc_date_t out = { 0U, 0U, 0U, 0U };
    mx_rtcc_unpack_date(mx_rtcc_pack_date(&in), &out);
    /* year stores low two digits — unpack reports the 2000s century */
    TEST_ASSERT_EQUAL_UINT16(2031U, out.year);
    TEST_ASSERT_EQUAL_UINT8(2U, out.month);
    TEST_ASSERT_EQUAL_UINT8(28U, out.day);
    TEST_ASSERT_EQUAL_UINT8(6U, out.weekday);
}

void test_set_time_rejects_hour_24(void)
{
    mx_rtcc_time_t t = { 24U, 0U, 0U };
    TEST_ASSERT_EQUAL(MX_RTCC_STATUS_INVALID_PARAM, mx_rtcc_set_time(&t));
}

void test_set_time_rejects_minutes_60(void)
{
    mx_rtcc_time_t t = { 12U, 60U, 0U };
    TEST_ASSERT_EQUAL(MX_RTCC_STATUS_INVALID_PARAM, mx_rtcc_set_time(&t));
}

void test_set_date_rejects_month_zero(void)
{
    mx_rtcc_date_t d = { 2026U, 0U, 15U, 0U };
    TEST_ASSERT_EQUAL(MX_RTCC_STATUS_INVALID_PARAM, mx_rtcc_set_date(&d));
}

void test_set_date_rejects_month_13(void)
{
    mx_rtcc_date_t d = { 2026U, 13U, 15U, 0U };
    TEST_ASSERT_EQUAL(MX_RTCC_STATUS_INVALID_PARAM, mx_rtcc_set_date(&d));
}

void test_set_time_writes_rtctime_register(void)
{
    mx_rtcc_time_t t = { 12U, 34U, 56U };
    TEST_ASSERT_EQUAL(MX_RTCC_STATUS_OK, mx_rtcc_set_time(&t));
    TEST_ASSERT_EQUAL_HEX32(0x12345600UL, RTCTIME);
}

void test_get_time_reads_back_register(void)
{
    RTCTIME = 0x08153000UL;
    mx_rtcc_time_t t = { 0U, 0U, 0U };
    TEST_ASSERT_EQUAL(MX_RTCC_STATUS_OK, mx_rtcc_get_time(&t));
    TEST_ASSERT_EQUAL_UINT8(8U, t.hours);
    TEST_ASSERT_EQUAL_UINT8(15U, t.minutes);
    TEST_ASSERT_EQUAL_UINT8(30U, t.seconds);
}

/* gcc-mirror entry point — Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_rtcc.c");
    RUN_TEST(test_init_sets_rtcc_on);
    RUN_TEST(test_pack_time_places_bcd_fields);
    RUN_TEST(test_pack_date_places_bcd_fields);
    RUN_TEST(test_pack_unpack_time_roundtrip);
    RUN_TEST(test_pack_unpack_date_roundtrip);
    RUN_TEST(test_set_time_rejects_hour_24);
    RUN_TEST(test_set_time_rejects_minutes_60);
    RUN_TEST(test_set_date_rejects_month_zero);
    RUN_TEST(test_set_date_rejects_month_13);
    RUN_TEST(test_set_time_writes_rtctime_register);
    RUN_TEST(test_get_time_reads_back_register);
    return UnityEnd();
}
#endif
