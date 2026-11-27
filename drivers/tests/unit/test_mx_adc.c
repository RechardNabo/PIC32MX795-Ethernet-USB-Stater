/* test_mx_adc.c — bit-exact host tests for the ADC driver. */
#include "unity.h"
#include "xc.h"

#include "mx_adc.h"

#define PBCLK  80000000UL

static mx_adc_config_t cfg(void)
{
    mx_adc_config_t c;
    c.pbclk_hz = PBCLK;
    c.sample_cycles = 8U;
    return c;
}

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_adcs_at_80mhz(void)
{
    /* Tad = 2·Tpb·(ADCS+1) ≥ 100ns → ADCS+1 ≥ 100ns·80e6/2 = 4 → ADCS = 3 */
    TEST_ASSERT_EQUAL_UINT8(3U, mx_adc_adcs_value(PBCLK));
}

void test_init_writes_samc_and_adcs(void)
{
    mx_adc_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_ADC_STATUS_OK, mx_adc_init(&c));
    TEST_ASSERT_EQUAL_UINT32(8U, (AD1CON3 >> 8) & 0x1FU);   /* SAMC */
    TEST_ASSERT_EQUAL_UINT32(3U, AD1CON3 & 0xFFU);          /* ADCS */
    TEST_ASSERT_TRUE((AD1CON1 & (1U << 15)) != 0U);         /* ON */
}

void test_init_rejects_null_config(void)
{
    TEST_ASSERT_EQUAL(MX_ADC_STATUS_INVALID_PARAM, mx_adc_init(NULL));
}

void test_init_rejects_sample_cycles_over_31(void)
{
    mx_adc_config_t c = cfg();
    c.sample_cycles = 32U;
    TEST_ASSERT_EQUAL(MX_ADC_STATUS_INVALID_PARAM, mx_adc_init(&c));
}

void test_read_selects_input_on_mux_a(void)
{
    mx_adc_config_t c = cfg();
    (void)mx_adc_init(&c);
    AD1CON1 |= 1U;   /* host mock pre-arms DONE */
    uint16_t result = 0U;
    TEST_ASSERT_EQUAL(MX_ADC_STATUS_OK, mx_adc_read_input(5U, &result));
    TEST_ASSERT_EQUAL_UINT32(5U, (AD1CHS >> 16) & 0xFU);
}

void test_read_returns_result_from_buffer(void)
{
    mx_adc_config_t c = cfg();
    (void)mx_adc_init(&c);
    AD1CON1 |= 1U;      /* DONE pre-armed */
    ADC1BUF3 = 0x03FFU;
    uint16_t result = 0U;
    TEST_ASSERT_EQUAL(MX_ADC_STATUS_OK, mx_adc_read_input(3U, &result));
    TEST_ASSERT_EQUAL_UINT16(0x03FFU, result);
}

void test_read_busy_when_conversion_never_completes(void)
{
    mx_adc_config_t c = cfg();
    (void)mx_adc_init(&c);
    uint16_t result = 0U;
    /* DONE never set — clock-tree fault simulation */
    TEST_ASSERT_EQUAL(MX_ADC_STATUS_BUSY, mx_adc_read_input(0U, &result));
}

void test_read_rejects_input_over_7(void)
{
    uint16_t result = 0U;
    TEST_ASSERT_EQUAL(MX_ADC_STATUS_INVALID_CHANNEL, mx_adc_read_input(8U, &result));
}

void test_samp_bit_cycles_during_read(void)
{
    mx_adc_config_t c = cfg();
    (void)mx_adc_init(&c);
    AD1CON1 |= 1U;
    uint16_t result = 0U;
    (void)mx_adc_read_input(0U, &result);
    /* after the read, SAMP must be clear — sampling ended to convert */
    TEST_ASSERT_EQUAL_UINT32(0U, AD1CON1 & (1U << 1));
}

/* gcc-mirror entry point — Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_adc.c");
    RUN_TEST(test_adcs_at_80mhz);
    RUN_TEST(test_init_writes_samc_and_adcs);
    RUN_TEST(test_init_rejects_null_config);
    RUN_TEST(test_init_rejects_sample_cycles_over_31);
    RUN_TEST(test_read_selects_input_on_mux_a);
    RUN_TEST(test_read_returns_result_from_buffer);
    RUN_TEST(test_read_busy_when_conversion_never_completes);
    RUN_TEST(test_read_rejects_input_over_7);
    RUN_TEST(test_samp_bit_cycles_during_read);
    return UnityEnd();
}
#endif
