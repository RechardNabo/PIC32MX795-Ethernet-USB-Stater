/* test_dev_pwm_out.c — host tests, PIC32 device layer. */
#include "unity.h"
#include "xc.h"

#include "pwm_out.h"

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

#define PBCLK  80000000UL

void test_solver_picks_prescaler_one_when_fits(void)
{
    uint16_t pre = 0U;
    uint32_t per = 0U;
    /* 2kHz at 80MHz: 40000 counts fits 16 bits at prescaler 1 */
    TEST_ASSERT_EQUAL_HEX16(1U, pwm_out_solve_timer(PBCLK, 2000UL, &pre, &per));
    TEST_ASSERT_EQUAL_HEX16(1U, pre);
    TEST_ASSERT_EQUAL_UINT32(40000U, per);
}

void test_solver_escalates_for_1khz(void)
{
    uint16_t pre = 0U;
    uint32_t per = 0U;
    /* 1kHz at 80MHz = 80000 counts — overflows 16-bit at presc 1, must take 2 */
    const uint16_t result = pwm_out_solve_timer(PBCLK, 1000UL, &pre, &per);
    TEST_ASSERT_TRUE(result >= 2U);
    TEST_ASSERT_TRUE(per <= 65536U || per == 0U);  /* fits or impossible */
    TEST_ASSERT_TRUE(per >= 30000U);   /* sane magnitude for 1kHz */
}

void test_solver_rejects_zero_frequency(void)
{
    uint16_t pre = 0U;
    uint32_t per = 0U;
    TEST_ASSERT_EQUAL_HEX16(0U, pwm_out_solve_timer(PBCLK, 0UL, &pre, &per));
}

void test_channel_init_programs_oc_pwm_mode(void)
{
    pwm_out_channel_t ch;
    TEST_ASSERT_EQUAL(PWM_OUT_STATUS_OK,
        pwm_out_init_channel(&ch, 0U, MX_OC_TIMER2, PBCLK, 2000UL));
    TEST_ASSERT_EQUAL_HEX32(0x0006U, OC1CON & 0x0007U);   /* OCM 110 = PWM */
}

void test_oc_channel_five_rejected(void)
{
    pwm_out_channel_t ch;
    /* PIC32MX795 has OC1-5 (indices 0-4) — channel 5 does not exist */
    TEST_ASSERT_EQUAL(PWM_OUT_STATUS_INVALID_CONFIG,
        pwm_out_init_channel(&ch, 5U, MX_OC_TIMER2, PBCLK, 2000UL));
}

void test_permille_over_range_rejected(void)
{
    pwm_out_channel_t ch;
    pwm_out_init_channel(&ch, 0U, MX_OC_TIMER2, PBCLK, 2000UL);
    TEST_ASSERT_EQUAL(PWM_OUT_STATUS_INVALID_PARAM, pwm_out_set_permille(&ch, 1001U));
}

#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_dev_pwm_out.c");
    RUN_TEST(test_solver_picks_prescaler_one_when_fits);
    RUN_TEST(test_solver_escalates_for_1khz);
    RUN_TEST(test_solver_rejects_zero_frequency);
    RUN_TEST(test_channel_init_programs_oc_pwm_mode);
    RUN_TEST(test_oc_channel_five_rejected);
    RUN_TEST(test_permille_over_range_rejected);
    return UnityEnd();
}
#endif
