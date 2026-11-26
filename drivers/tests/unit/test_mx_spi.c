/* test_mx_spi.c — bit-exact host tests for the SPI driver. */
#include "unity.h"
#include "xc.h"

#include "mx_spi.h"

#define PBCLK  80000000UL

static mx_spi_config_t cfg(void)
{
    mx_spi_config_t c;
    c.pbclk_hz = PBCLK;
    c.clock_hz = 1000000UL;
    c.mode     = MX_SPI_MODE_0;
    c.width    = MX_SPI_WIDTH_8;
    return c;
}

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_init_rejects_invalid_channel(void)
{
    mx_spi_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_INVALID_CHANNEL,
                      mx_spi_init((mx_spi_channel_t)MX_SPI_CHANNEL_COUNT, &c));
}

void test_init_rejects_null_config(void)
{
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_INVALID_PARAM, mx_spi_init(MX_SPI1, NULL));
}

void test_init_1mhz_at_80mhz_writes_divisor_39(void)
{
    mx_spi_config_t c = cfg();
    /* 80e6/(2×1e6) − 1 = 39 exactly, zero error */
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_OK, mx_spi_init(MX_SPI1, &c));
    TEST_ASSERT_EQUAL_UINT32(39U, SPI1BRG);
}

void test_init_mode0_sets_cke_clear_ckp_master_and_smp(void)
{
    mx_spi_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_OK, mx_spi_init(MX_SPI1, &c));
    TEST_ASSERT_TRUE((SPI1CON & (1U << 8)) != 0U);    /* CKE */
    TEST_ASSERT_EQUAL_UINT32(0U, SPI1CON & (1U << 6)); /* CKP clear */
    TEST_ASSERT_TRUE((SPI1CON & (1U << 5)) != 0U);    /* MSTEN */
    TEST_ASSERT_TRUE((SPI1CON & (1U << 9)) != 0U);    /* SMP */
    TEST_ASSERT_TRUE((SPI1CON & (1U << 15)) != 0U);   /* ON */
}

void test_init_mode3_sets_ckp_clears_cke(void)
{
    mx_spi_config_t c = cfg();
    c.mode = MX_SPI_MODE_3;
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_OK, mx_spi_init(MX_SPI1, &c));
    TEST_ASSERT_TRUE((SPI1CON & (1U << 6)) != 0U);     /* CKP set */
    TEST_ASSERT_EQUAL_UINT32(0U, SPI1CON & (1U << 8)); /* CKE clear */
}

void test_init_width16_sets_mode16_bit(void)
{
    mx_spi_config_t c = cfg();
    c.width = MX_SPI_WIDTH_16;
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_OK, mx_spi_init(MX_SPI2, &c));
    TEST_ASSERT_TRUE((SPI2CON & (1U << 10)) != 0U);
    TEST_ASSERT_EQUAL_UINT32(0U, SPI2CON & (1U << 11));
}

void test_init_width32_sets_mode32_bit(void)
{
    mx_spi_config_t c = cfg();
    c.width = MX_SPI_WIDTH_32;
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_OK, mx_spi_init(MX_SPI2, &c));
    TEST_ASSERT_TRUE((SPI2CON & (1U << 11)) != 0U);
}

void test_init_rejects_clock_divisor_overflow(void)
{
    mx_spi_config_t c = cfg();
    c.clock_hz = 500UL;   /* 80e6/(2×500)−1 = 79999 > 65535 */
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_INVALID_CLOCK, mx_spi_init(MX_SPI1, &c));
}

void test_exchange_writes_tx_frame_to_buffer(void)
{
    mx_spi_config_t c = cfg();
    (void)mx_spi_init(MX_SPI3, &c);
    SPI3STAT |= 1U;   /* host mock pre-arms SPIRBF — shift "completes" */
    uint32_t rx = 0U;
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_OK, mx_spi_exchange(MX_SPI3, 0x5AU, &rx));
    TEST_ASSERT_EQUAL_UINT32(0x5AU, SPI3BUF);
}

void test_exchange_returns_busy_when_shift_never_completes(void)
{
    mx_spi_config_t c = cfg();
    (void)mx_spi_init(MX_SPI3, &c);
    /* SPIRBF never set — hardware fault simulation */
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_BUSY, mx_spi_exchange(MX_SPI3, 0x5AU, NULL));
}

void test_overflowed_reads_spirov_flag(void)
{
    TEST_ASSERT_FALSE(mx_spi_overflowed(MX_SPI1));
    SPI1STAT |= (1U << 6);
    TEST_ASSERT_TRUE(mx_spi_overflowed(MX_SPI1));
}

void test_each_channel_writes_own_registers(void)
{
    mx_spi_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_SPI_STATUS_OK, mx_spi_init(MX_SPI4, &c));
    TEST_ASSERT_EQUAL_UINT32(39U, SPI4BRG);
    TEST_ASSERT_EQUAL_UINT32(0U, SPI1BRG);
}

/* gcc-mirror entry point — Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_spi.c");
    RUN_TEST(test_init_rejects_invalid_channel);
    RUN_TEST(test_init_rejects_null_config);
    RUN_TEST(test_init_1mhz_at_80mhz_writes_divisor_39);
    RUN_TEST(test_init_mode0_sets_cke_clear_ckp_master_and_smp);
    RUN_TEST(test_init_mode3_sets_ckp_clears_cke);
    RUN_TEST(test_init_width16_sets_mode16_bit);
    RUN_TEST(test_init_width32_sets_mode32_bit);
    RUN_TEST(test_init_rejects_clock_divisor_overflow);
    RUN_TEST(test_exchange_writes_tx_frame_to_buffer);
    RUN_TEST(test_exchange_returns_busy_when_shift_never_completes);
    RUN_TEST(test_overflowed_reads_spirov_flag);
    RUN_TEST(test_each_channel_writes_own_registers);
    return UnityEnd();
}
#endif
