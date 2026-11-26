/*
 * native_runner_mx_uart.c — Unity runner for the mx_uart test module.
 *
 * Hand-written (no CMock generation step) following the same shape as the
 * existing PIC32_ETH_Kit harness: one executable per module because every
 * Unity module carries its own setUp()/tearDown().
 */
#include "unity.h"

extern void setUp(void);
extern void tearDown(void);

void test_init_rejects_invalid_channel(void);
void test_init_rejects_null_config(void);
void test_init_rejects_zero_baud(void);
void test_init_115200_at_80mhz_writes_divisor_42(void);
void test_init_sets_on_bit_only_after_format_and_enables(void);
void test_init_even_parity_two_stop_bits(void);
void test_init_nine_bit_no_parity(void);
void test_init_high_speed_uses_four_times_divisor(void);
void test_init_rejects_baud_whose_divisor_overflows_16_bits(void);
void test_init_each_channel_writes_its_own_registers(void);
void test_write_byte_lands_in_txreg_when_fifo_has_room(void);
void test_write_byte_refused_when_txbf_set(void);
void test_write_byte_invalid_channel_returns_false(void);
void test_read_byte_returns_false_when_no_data(void);
void test_read_byte_pops_rxreg_when_urxda_set(void);
void test_errors_maps_sticky_flags(void);
void test_clear_errors_resets_oerr_keeps_others(void);
void test_actual_baud_reports_deviation(void);

int main(void)
{
    UnityBegin("test_mx_uart.c");
    RUN_TEST(test_init_rejects_invalid_channel);
    RUN_TEST(test_init_rejects_null_config);
    RUN_TEST(test_init_rejects_zero_baud);
    RUN_TEST(test_init_115200_at_80mhz_writes_divisor_42);
    RUN_TEST(test_init_sets_on_bit_only_after_format_and_enables);
    RUN_TEST(test_init_even_parity_two_stop_bits);
    RUN_TEST(test_init_nine_bit_no_parity);
    RUN_TEST(test_init_high_speed_uses_four_times_divisor);
    RUN_TEST(test_init_rejects_baud_whose_divisor_overflows_16_bits);
    RUN_TEST(test_init_each_channel_writes_its_own_registers);
    RUN_TEST(test_write_byte_lands_in_txreg_when_fifo_has_room);
    RUN_TEST(test_write_byte_refused_when_txbf_set);
    RUN_TEST(test_write_byte_invalid_channel_returns_false);
    RUN_TEST(test_read_byte_returns_false_when_no_data);
    RUN_TEST(test_read_byte_pops_rxreg_when_urxda_set);
    RUN_TEST(test_errors_maps_sticky_flags);
    RUN_TEST(test_clear_errors_resets_oerr_keeps_others);
    RUN_TEST(test_actual_baud_reports_deviation);
    return UnityEnd();
}
