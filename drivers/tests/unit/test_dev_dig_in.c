/* test_dev_dig_in.c — host tests, PIC32 device layer. */
#include "unity.h"
#include "xc.h"

#include "dig_in.h"
#include "devpal.h"

#define BTN_PIN  DEVPAL_PIN(MX_PORTE, 0)

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_active_low_button_debounces(void)
{
    dig_in_t d;
    dig_in_config_t c = { BTN_PIN, DIG_IN_ACTIVE_LOW, 3U };
    TEST_ASSERT_EQUAL(DIG_IN_STATUS_OK, dig_in_init(&d, &c));
    TEST_ASSERT_EQUAL_HEX32(0x0001U, TRISE & 0x0001U);
    PORTE |= 0x0001U;
    dig_in_sample(&d);
    TEST_ASSERT_FALSE(dig_in_state(&d));
    PORTE &= ~0x0001U;
    dig_in_sample(&d);
    TEST_ASSERT_FALSE(dig_in_state(&d));
    dig_in_sample(&d);
    TEST_ASSERT_FALSE(dig_in_state(&d));
    dig_in_sample(&d);
    TEST_ASSERT_TRUE(dig_in_state(&d));
}

void test_noise_spike_rejected(void)
{
    dig_in_t d;
    dig_in_config_t c = { BTN_PIN, DIG_IN_ACTIVE_LOW, 3U };
    dig_in_init(&d, &c);
    PORTE |= 0x0001U;
    dig_in_sample(&d); dig_in_sample(&d); dig_in_sample(&d);
    PORTE &= ~0x0001U;
    dig_in_sample(&d);
    PORTE |= 0x0001U;
    dig_in_sample(&d);
    TEST_ASSERT_FALSE(dig_in_state(&d));
}

void test_active_high_no_debounce_immediate(void)
{
    dig_in_t d;
    dig_in_config_t c = { DEVPAL_PIN(MX_PORTE, 1), DIG_IN_ACTIVE_HIGH, 0U };
    dig_in_init(&d, &c);
    PORTE |= 0x0002U;
    dig_in_sample(&d);
    TEST_ASSERT_TRUE(dig_in_state(&d));
}

#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_dev_dig_in.c");
    RUN_TEST(test_active_low_button_debounces);
    RUN_TEST(test_noise_spike_rejected);
    RUN_TEST(test_active_high_no_debounce_immediate);
    return UnityEnd();
}
#endif
