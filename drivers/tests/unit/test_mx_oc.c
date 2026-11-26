/* test_mx_oc.c — bit-exact host tests for the output compare driver. */
#include "unity.h"
#include "xc.h"

#include "mx_oc.h"

static mx_oc_config_t cfg(void)
{
    mx_oc_config_t c;
    c.mode = MX_OC_MODE_PWM;
    c.timer = MX_OC_TIMER2;
    c.initial_compare = 625U;
    return c;
}

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_init_rejects_invalid_channel(void)
{
    mx_oc_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_OC_STATUS_INVALID_CHANNEL,
                      mx_oc_init((mx_oc_channel_t)MX_OC_CHANNEL_COUNT, &c));
}

void test_pwm_mode_encodes_ocm_6(void)
{
    mx_oc_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_OC_STATUS_OK, mx_oc_init(MX_OC1, &c));
    TEST_ASSERT_EQUAL_UINT32(6U, OC1CON & 0x7U);
    TEST_ASSERT_TRUE((OC1CON & (1U << 15)) != 0U);
}

void test_pwm_fault_mode_encodes_ocm_7(void)
{
    mx_oc_config_t c = cfg();
    c.mode = MX_OC_MODE_PWM_FAULT;
    (void)mx_oc_init(MX_OC1, &c);
    TEST_ASSERT_EQUAL_UINT32(7U, OC1CON & 0x7U);
}

void test_startup_writes_both_r_and_rs(void)
{
    /* the dead-first-period trap: skipping OCxR at init is the classic bug */
    mx_oc_config_t c = cfg();
    (void)mx_oc_init(MX_OC1, &c);
    TEST_ASSERT_EQUAL_UINT32(625U, OC1R);
    TEST_ASSERT_EQUAL_UINT32(625U, OC1RS);
}

void test_timer3_sets_octsel(void)
{
    mx_oc_config_t c = cfg();
    c.timer = MX_OC_TIMER3;
    (void)mx_oc_init(MX_OC2, &c);
    TEST_ASSERT_TRUE((OC2CON & (1U << 3)) != 0U);
}

void test_set_compare_writes_rs_not_r(void)
{
    /* duty updates go through the double buffer — never the primary */
    mx_oc_config_t c = cfg();
    (void)mx_oc_init(MX_OC1, &c);
    (void)mx_oc_set_compare(MX_OC1, 300U);
    TEST_ASSERT_EQUAL_UINT32(300U, OC1RS);
    TEST_ASSERT_EQUAL_UINT32(625U, OC1R);   /* primary untouched */
}

void test_pwm_permille_half_scale(void)
{
    mx_oc_config_t c = cfg();
    (void)mx_oc_init(MX_OC1, &c);
    (void)mx_oc_set_pwm_permille(MX_OC1, 500U, 1250U);
    TEST_ASSERT_EQUAL_UINT32(625U, OC1RS);
}

void test_pwm_permille_rejects_over_1000(void)
{
    TEST_ASSERT_EQUAL(MX_OC_STATUS_INVALID_PARAM,
                      mx_oc_set_pwm_permille(MX_OC1, 1001U, 1250U));
}

void test_pwm_permille_zero_period_rejected(void)
{
    TEST_ASSERT_EQUAL(MX_OC_STATUS_INVALID_PARAM,
                      mx_oc_set_pwm_permille(MX_OC1, 500U, 0U));
}

/* gcc-mirror entry point — Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_oc.c");
    RUN_TEST(test_init_rejects_invalid_channel);
    RUN_TEST(test_pwm_mode_encodes_ocm_6);
    RUN_TEST(test_pwm_fault_mode_encodes_ocm_7);
    RUN_TEST(test_startup_writes_both_r_and_rs);
    RUN_TEST(test_timer3_sets_octsel);
    RUN_TEST(test_set_compare_writes_rs_not_r);
    RUN_TEST(test_pwm_permille_half_scale);
    RUN_TEST(test_pwm_permille_rejects_over_1000);
    RUN_TEST(test_pwm_permille_zero_period_rejected);
    return UnityEnd();
}
#endif
