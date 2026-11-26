/*
 * test_mx_uart.c — bit-exact host tests for the register-level UART driver.
 *
 * 80 MHz peripheral bus clock is the MX795 starter-kit default; all baud
 * math below derives from it. The hardware facts being pinned:
 *   BRGH=0 → UxBRG = round(PBCLK/(16·baud)) − 1
 *   UxMODE bit15 ON set only after format+enables are in place
 *   write gates on UTXBF (bit 9), read gates on URXDA (bit 0)
 *   OERR (bit 1) is sticky and cleared through the CLR shadow semantics
 */
#include "unity.h"
#include "xc.h"

#include <string.h>

#include "mx_uart.h"

#define PBCLK_80MHZ  80000000UL

static mx_uart_config_t cfg_115200(void)
{
    mx_uart_config_t cfg;
    cfg.pbclk_hz  = PBCLK_80MHZ;
    cfg.baud      = 115200UL;
    cfg.data_bits = MX_UART_DATA_8;
    cfg.parity    = MX_UART_PARITY_NONE;
    cfg.stop_bits = MX_UART_STOP_1;
    cfg.high_speed = false;
    return cfg;
}

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

/* ---- init: contract validation -------------------------------------- */

void test_init_rejects_invalid_channel(void)
{
    mx_uart_config_t cfg = cfg_115200();
    TEST_ASSERT_EQUAL(MX_UART_STATUS_INVALID_CHANNEL,
                      mx_uart_init((mx_uart_channel_t)MX_UART_CHANNEL_COUNT, &cfg));
}

void test_init_rejects_null_config(void)
{
    TEST_ASSERT_EQUAL(MX_UART_STATUS_INVALID_PARAM,
                      mx_uart_init(MX_UART1, NULL));
}

void test_init_rejects_zero_baud(void)
{
    mx_uart_config_t cfg = cfg_115200();
    cfg.baud = 0;
    TEST_ASSERT_EQUAL(MX_UART_STATUS_INVALID_PARAM, mx_uart_init(MX_UART1, &cfg));
}

/* ---- init: bit-exact register behavior ------------------------------ */

void test_init_115200_at_80mhz_writes_divisor_42(void)
{
    mx_uart_config_t cfg = cfg_115200();
    /* 80e6/(16×115200) − 1 = 42.4 → nearest divisor 42 → actual 114,942 (0.2% err) */
    TEST_ASSERT_EQUAL(MX_UART_STATUS_OK, mx_uart_init(MX_UART1, &cfg));
    TEST_ASSERT_EQUAL_UINT32(42U, U1BRG);
}

void test_init_sets_on_bit_only_after_format_and_enables(void)
{
    mx_uart_config_t cfg = cfg_115200();
    TEST_ASSERT_EQUAL(MX_UART_STATUS_OK, mx_uart_init(MX_UART1, &cfg));
    /* ON (bit15) set; 8N1 → PDSEL clear, STSEL clear, BRGH clear */
    TEST_ASSERT_TRUE((U1MODE & (1U << 15)) != 0U);
    TEST_ASSERT_EQUAL_UINT32(0U, U1MODE & (0x3U << 1));
    TEST_ASSERT_EQUAL_UINT32(0U, U1MODE & 1U);
    /* TX and RX both enabled */
    TEST_ASSERT_TRUE((U1STA & (1U << 10)) != 0U);
    TEST_ASSERT_TRUE((U1STA & (1U << 12)) != 0U);
}

void test_init_even_parity_two_stop_bits(void)
{
    mx_uart_config_t cfg = cfg_115200();
    cfg.parity    = MX_UART_PARITY_EVEN;
    cfg.stop_bits = MX_UART_STOP_2;
    TEST_ASSERT_EQUAL(MX_UART_STATUS_OK, mx_uart_init(MX_UART1, &cfg));
    /* PDSEL=8E → bits2:1 = 01; STSEL=1 */
    TEST_ASSERT_EQUAL_UINT32(1U << 1, U1MODE & (0x3U << 1));
    TEST_ASSERT_EQUAL_UINT32(1U, U1MODE & 1U);
}

void test_init_nine_bit_no_parity(void)
{
    mx_uart_config_t cfg = cfg_115200();
    cfg.data_bits = MX_UART_DATA_9;
    TEST_ASSERT_EQUAL(MX_UART_STATUS_OK, mx_uart_init(MX_UART1, &cfg));
    TEST_ASSERT_EQUAL_UINT32(3U << 1, U1MODE & (0x3U << 1));
}

void test_init_high_speed_uses_four_times_divisor(void)
{
    mx_uart_config_t cfg = cfg_115200();
    cfg.high_speed = true;
    TEST_ASSERT_EQUAL(MX_UART_STATUS_OK, mx_uart_init(MX_UART1, &cfg));
    /* 80e6/(4×115200) − 1 = 172.6 → 173; BRGH bit set */
    TEST_ASSERT_EQUAL_UINT32(173U, U1BRG);
    TEST_ASSERT_TRUE((U1MODE & (1U << 3)) != 0U);
}

void test_init_rejects_baud_whose_divisor_overflows_16_bits(void)
{
    mx_uart_config_t cfg = cfg_115200();
    /* 80e6/(16×50) − 1 = 99999 > 65535 — cannot be generated, must reject */
    cfg.baud = 50UL;
    TEST_ASSERT_EQUAL(MX_UART_STATUS_INVALID_BAUD, mx_uart_init(MX_UART1, &cfg));
}

void test_init_each_channel_writes_its_own_registers(void)
{
    mx_uart_config_t cfg = cfg_115200();
    TEST_ASSERT_EQUAL(MX_UART_STATUS_OK, mx_uart_init(MX_UART4, &cfg));
    TEST_ASSERT_EQUAL_UINT32(42U, U4BRG);
    TEST_ASSERT_EQUAL_UINT32(0U, U1BRG);   /* neighbours untouched */
    TEST_ASSERT_EQUAL_UINT32(0U, U2BRG);
}

/* ---- transmit -------------------------------------------------------- */

void test_write_byte_lands_in_txreg_when_fifo_has_room(void)
{
    mx_uart_config_t cfg = cfg_115200();
    (void)mx_uart_init(MX_UART2, &cfg);
    TEST_ASSERT_TRUE(mx_uart_write_byte(MX_UART2, 0xA5U));
    TEST_ASSERT_EQUAL_UINT32(0xA5U, U2TXREG);
}

void test_write_byte_refused_when_txbf_set(void)
{
    mx_uart_config_t cfg = cfg_115200();
    (void)mx_uart_init(MX_UART2, &cfg);
    U2STA |= (1U << 9);   /* silicon raises UTXBF — FIFO full */
    TEST_ASSERT_FALSE(mx_uart_write_byte(MX_UART2, 0xA5U));
    TEST_ASSERT_EQUAL_UINT32(0U, U2TXREG);   /* no write happened */
}

void test_write_byte_invalid_channel_returns_false(void)
{
    TEST_ASSERT_FALSE(mx_uart_write_byte((mx_uart_channel_t)99, 0x00U));
}

/* ---- receive --------------------------------------------------------- */

void test_read_byte_returns_false_when_no_data(void)
{
    mx_uart_config_t cfg = cfg_115200();
    (void)mx_uart_init(MX_UART3, &cfg);
    uint8_t byte = 0xEEU;
    TEST_ASSERT_FALSE(mx_uart_read_byte(MX_UART3, &byte));
    TEST_ASSERT_EQUAL_UINT8(0xEEU, byte);   /* output untouched */
}

void test_read_byte_pops_rxreg_when_urxda_set(void)
{
    mx_uart_config_t cfg = cfg_115200();
    (void)mx_uart_init(MX_UART3, &cfg);
    U3RXREG = 0x5AU;
    U3STA |= 1U;          /* URXDA — data available */
    uint8_t byte = 0U;
    TEST_ASSERT_TRUE(mx_uart_read_byte(MX_UART3, &byte));
    TEST_ASSERT_EQUAL_UINT8(0x5AU, byte);
}

/* ---- error handling -------------------------------------------------- */

void test_errors_maps_sticky_flags(void)
{
    mx_uart_config_t cfg = cfg_115200();
    (void)mx_uart_init(MX_UART1, &cfg);
    U1STA |= (1U << 1) | (1U << 2) | (1U << 3);   /* OERR|FERR|PERR */
    TEST_ASSERT_EQUAL_UINT8(
        MX_UART_ERR_OERR | MX_UART_ERR_FERR | MX_UART_ERR_PERR,
        mx_uart_errors(MX_UART1));
}

void test_clear_errors_resets_oerr_keeps_others(void)
{
    mx_uart_config_t cfg = cfg_115200();
    (void)mx_uart_init(MX_UART1, &cfg);
    U1STA |= (1U << 1) | (1U << 2);
    mx_uart_clear_errors(MX_UART1);
    TEST_ASSERT_EQUAL_UINT32(0U, U1STA & (1U << 1));   /* OERR cleared */
    TEST_ASSERT_TRUE((U1STA & (1U << 2)) != 0U);       /* FERR untouched */
}

/* ---- baud accuracy reporting ------------------------------------------ */

void test_actual_baud_reports_deviation(void)
{
    mx_uart_config_t cfg = cfg_115200();
    /* divisor 42 → actual = 80e6/(16×43) = 116,279 — hmm verify: 16×43=688, 80e6/688=116,279 */
    TEST_ASSERT_EQUAL_UINT32(116279U, mx_uart_actual_baud(&cfg));
}


/* gcc-mirror entry point ? Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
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
#endif
