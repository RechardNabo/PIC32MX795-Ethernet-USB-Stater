/* test_mx_tim.c — bit-exact host tests for the timer driver. */
#include "unity.h"
#include "xc.h"

#include "mx_tim.h"

static mx_tim_config_t cfg(void)
{
    mx_tim_config_t c;
    c.prescaler = 64U;
    c.period_counts = 1250U;   /* 1 kHz at 80 MHz/64 */
    return c;
}

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_init_rejects_invalid_channel(void)
{
    mx_tim_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_TIM_STATUS_INVALID_CHANNEL,
                      mx_tim_init((mx_tim_channel_t)MX_TIM_CHANNEL_COUNT, &c));
}

void test_init_writes_period_minus_one(void)
{
    mx_tim_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_TIM_STATUS_OK, mx_tim_init(MX_TIM2, &c));
    /* the off-by-one that makes every loop slightly wrong — pinned */
    TEST_ASSERT_EQUAL_UINT32(1249U, PR2);
}

void test_type_b_prescaler_64_encodes_6(void)
{
    TEST_ASSERT_EQUAL_UINT8(6U, mx_tim_prescaler_bits(MX_TIM2, 64U));
    mx_tim_config_t c = cfg();
    (void)mx_tim_init(MX_TIM2, &c);
    TEST_ASSERT_EQUAL_UINT32(6U << 4, T2CON & (0x7U << 4));
}

void test_type_a_prescaler_64_encodes_2_not_6(void)
{
    /* THE classic PIC32 trap: same divider value, different encoding */
    TEST_ASSERT_EQUAL_UINT8(2U, mx_tim_prescaler_bits(MX_TIM1, 64U));
    TEST_ASSERT_EQUAL_UINT8(6U, mx_tim_prescaler_bits(MX_TIM3, 64U));
}

void test_type_a_rejects_prescaler_2(void)
{
    TEST_ASSERT_EQUAL_UINT8(0xFFU, mx_tim_prescaler_bits(MX_TIM1, 2U));
    mx_tim_config_t c = cfg();
    c.prescaler = 2U;
    TEST_ASSERT_EQUAL(MX_TIM_STATUS_UNSUPPORTED_PRESCALER,
                      mx_tim_init(MX_TIM1, &c));
}

void test_init_zeroes_count_before_enabling(void)
{
    TMR2 = 9999U;
    mx_tim_config_t c = cfg();
    (void)mx_tim_init(MX_TIM2, &c);
    TEST_ASSERT_EQUAL_UINT32(0U, TMR2);
}

void test_start_sets_on_bit(void)
{
    mx_tim_config_t c = cfg();
    (void)mx_tim_init(MX_TIM2, &c);
    TEST_ASSERT_EQUAL(MX_TIM_STATUS_OK, mx_tim_start(MX_TIM2));
    TEST_ASSERT_TRUE((T2CON & (1U << 15)) != 0U);
}

void test_stop_clears_on_bit(void)
{
    mx_tim_config_t c = cfg();
    (void)mx_tim_init(MX_TIM2, &c);
    (void)mx_tim_start(MX_TIM2);
    (void)mx_tim_stop(MX_TIM2);
    TEST_ASSERT_EQUAL_UINT32(0U, T2CON & (1U << 15));
}

void test_32bit_pair_sets_t32_on_even_base(void)
{
    mx_tim_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_TIM_STATUS_OK, mx_tim_init_32bit(MX_TIM2, &c));
    TEST_ASSERT_TRUE((T2CON & (1U << 3)) != 0U);
}

void test_32bit_pair_rejects_odd_base(void)
{
    mx_tim_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_TIM_STATUS_INVALID_CHANNEL,
                      mx_tim_init_32bit(MX_TIM3, &c));
}

void test_count_reads_tmr_register(void)
{
    TMR4 = 4242U;
    TEST_ASSERT_EQUAL_UINT32(4242U, mx_tim_count(MX_TIM4));
}

void test_reset_count_zeroes_tmr(void)
{
    TMR4 = 4242U;
    mx_tim_reset_count(MX_TIM4);
    TEST_ASSERT_EQUAL_UINT32(0U, TMR4);
}

/* gcc-mirror entry point — Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_tim.c");
    RUN_TEST(test_init_rejects_invalid_channel);
    RUN_TEST(test_init_writes_period_minus_one);
    RUN_TEST(test_type_b_prescaler_64_encodes_6);
    RUN_TEST(test_type_a_prescaler_64_encodes_2_not_6);
    RUN_TEST(test_type_a_rejects_prescaler_2);
    RUN_TEST(test_init_zeroes_count_before_enabling);
    RUN_TEST(test_start_sets_on_bit);
    RUN_TEST(test_stop_clears_on_bit);
    RUN_TEST(test_32bit_pair_sets_t32_on_even_base);
    RUN_TEST(test_32bit_pair_rejects_odd_base);
    RUN_TEST(test_count_reads_tmr_register);
    RUN_TEST(test_reset_count_zeroes_tmr);
    return UnityEnd();
}
#endif
