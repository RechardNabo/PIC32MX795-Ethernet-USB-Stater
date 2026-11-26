/* test_dev_analog_in.c — host tests, PIC32 device layer. */
#include "unity.h"
#include "xc.h"

#include "analog_in.h"
#include "../../devices/kit/kit.h"

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

static void prime_adc(uint16_t raw)
{
    AD1CON1 |= 1U;    /* DONE pre-armed — instant-completion mock model */
    ADC1BUF0 = raw;
}

void test_lm35_scaling_exact_10bit(void)
{
    analog_in_t s;
    analog_in_config_t c = kit_analog_config(KIT_LM35, 0U);
    int32_t centic = 0;
    TEST_ASSERT_EQUAL(ANALOG_IN_STATUS_OK, analog_in_init(&s, &c));
    /* 10-bit silicon: raw 62 -> 62*330000/10230 = exactly 2000 centi = 20.00C */
    prime_adc(62U);
    TEST_ASSERT_EQUAL(ANALOG_IN_STATUS_OK, analog_in_read_scaled(&s, &centic));
    TEST_ASSERT_EQUAL_INT32(2000, centic);
}

void test_joystick_permille_full_scale_10bit(void)
{
    analog_in_t s;
    analog_in_config_t c = kit_analog_config(KIT_JOYSTICK, 0U);
    int32_t permille = 0;
    analog_in_init(&s, &c);
    prime_adc(1023U);   /* 10-bit full scale */
    analog_in_read_scaled(&s, &permille);
    TEST_ASSERT_EQUAL_INT32(1000, permille);
}

void test_invalid_channel_rejected(void)
{
    analog_in_t s;
    analog_in_config_t c = { 16U, 1, 1, 0 };
    TEST_ASSERT_EQUAL(ANALOG_IN_STATUS_INVALID_CONFIG, analog_in_init(&s, &c));
}

#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_dev_analog_in.c");
    RUN_TEST(test_lm35_scaling_exact_10bit);
    RUN_TEST(test_joystick_permille_full_scale_10bit);
    RUN_TEST(test_invalid_channel_rejected);
    return UnityEnd();
}
#endif
