/* test_mx_gpio.c — host tests, PIC32 device layer. */
#include "unity.h"
#include "xc.h"

#include "mx_gpio.h"

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_set_output_clears_tris_bits(void)
{
    TRISD = 0xFFFFU;
    TEST_ASSERT_EQUAL(MX_GPIO_STATUS_OK, mx_gpio_set_output(MX_PORTD, 0x000FU));
    TEST_ASSERT_EQUAL_HEX32(0xFFF0U, TRISD);
}

void test_set_input_sets_tris_bits(void)
{
    TRISA = 0U;
    TEST_ASSERT_EQUAL(MX_GPIO_STATUS_OK, mx_gpio_set_input(MX_PORTA, 0xF000U));
    TEST_ASSERT_EQUAL_HEX32(0xF000U, TRISA);
}

void test_write_masked_preserves_other_pins(void)
{
    LATB = 0xFFFFU;
    mx_gpio_write(MX_PORTB, 0x000FU, 0x0005U);
    TEST_ASSERT_EQUAL_HEX32(0xFFF5U, LATB);
}

void test_write_clears_and_sets_in_one_call(void)
{
    LATD = 0U;
    mx_gpio_write(MX_PORTD, 0x00FFU, 0x00A5U);
    TEST_ASSERT_EQUAL_HEX32(0x00A5U, LATD);
}

void test_read_returns_port_not_latch(void)
{
    PORTC = 0xBEEFU;
    LATC = 0x0000U;
    uint16_t v = 0U;
    TEST_ASSERT_EQUAL(MX_GPIO_STATUS_OK, mx_gpio_read(MX_PORTC, &v));
    TEST_ASSERT_EQUAL_HEX16(0xBEEFU, v);
}

void test_toggle_flips_masked_only(void)
{
    LATA = 0x0000U;
    mx_gpio_toggle(MX_PORTA, 0x0003U);
    TEST_ASSERT_EQUAL_HEX32(0x0003U, LATA);
    mx_gpio_toggle(MX_PORTA, 0x0001U);
    TEST_ASSERT_EQUAL_HEX32(0x0002U, LATA);
}

void test_invalid_port_rejected(void)
{
    TEST_ASSERT_EQUAL(MX_GPIO_STATUS_INVALID_PORT, mx_gpio_set_output(MX_PORT_COUNT, 1U));
    TEST_ASSERT_EQUAL(MX_GPIO_STATUS_INVALID_PORT, mx_gpio_read(MX_PORT_COUNT, 0));
}

#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_gpio.c");
    RUN_TEST(test_set_output_clears_tris_bits);
    RUN_TEST(test_set_input_sets_tris_bits);
    RUN_TEST(test_write_masked_preserves_other_pins);
    RUN_TEST(test_write_clears_and_sets_in_one_call);
    RUN_TEST(test_read_returns_port_not_latch);
    RUN_TEST(test_toggle_flips_masked_only);
    RUN_TEST(test_invalid_port_rejected);
    return UnityEnd();
}
#endif
