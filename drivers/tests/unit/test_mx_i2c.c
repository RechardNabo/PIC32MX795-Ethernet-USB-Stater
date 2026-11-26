/* test_mx_i2c.c — bit-exact host tests for the I2C driver. */
#include "unity.h"
#include "xc.h"

#include "mx_i2c.h"

#define PBCLK  80000000UL

static mx_i2c_config_t cfg(void)
{
    mx_i2c_config_t c;
    c.pbclk_hz = PBCLK;
    c.clock_hz = 400000UL;
    return c;
}

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_init_rejects_invalid_channel(void)
{
    mx_i2c_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_I2C_STATUS_INVALID_CHANNEL,
                      mx_i2c_init((mx_i2c_channel_t)MX_I2C_CHANNEL_COUNT, &c));
}

void test_divisor_400khz_at_80mhz(void)
{
    /* 80e6/(2×400e3) − 2 − (80e6×130ns=10) = 100 − 2 − 10 = 88 */
    TEST_ASSERT_EQUAL_UINT32(88U, mx_i2c_divisor(PBCLK, 400000UL));
}

void test_init_writes_divisor_and_sets_on(void)
{
    mx_i2c_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_I2C_STATUS_OK, mx_i2c_init(MX_I2C1, &c));
    TEST_ASSERT_EQUAL_UINT32(88U, I2C1BRG);
    TEST_ASSERT_TRUE((I2C1CON & (1U << 15)) != 0U);
}

void test_init_rejects_zero_clock(void)
{
    mx_i2c_config_t c = cfg();
    c.clock_hz = 0;
    TEST_ASSERT_EQUAL(MX_I2C_STATUS_INVALID_PARAM, mx_i2c_init(MX_I2C1, &c));
}

void test_start_sets_sen(void)
{
    mx_i2c_config_t c = cfg();
    (void)mx_i2c_init(MX_I2C1, &c);
    TEST_ASSERT_EQUAL(MX_I2C_STATUS_OK, mx_i2c_start(MX_I2C1));
    TEST_ASSERT_TRUE((I2C1CON & 1U) != 0U);
}

void test_start_refuses_when_bus_collision_latched(void)
{
    mx_i2c_config_t c = cfg();
    (void)mx_i2c_init(MX_I2C1, &c);
    I2C1STAT |= (1U << 10);   /* BCL */
    TEST_ASSERT_EQUAL(MX_I2C_STATUS_BUS_COLLISION, mx_i2c_start(MX_I2C1));
}

void test_repeated_start_sets_rsen(void)
{
    mx_i2c_config_t c = cfg();
    (void)mx_i2c_init(MX_I2C2, &c);
    (void)mx_i2c_repeated_start(MX_I2C2);
    TEST_ASSERT_TRUE((I2C2CON & (1U << 1)) != 0U);
}

void test_stop_sets_pen(void)
{
    mx_i2c_config_t c = cfg();
    (void)mx_i2c_init(MX_I2C2, &c);
    (void)mx_i2c_stop(MX_I2C2);
    TEST_ASSERT_TRUE((I2C2CON & (1U << 2)) != 0U);
}

void test_write_byte_loads_trn(void)
{
    mx_i2c_config_t c = cfg();
    (void)mx_i2c_init(MX_I2C3, &c);
    TEST_ASSERT_EQUAL(MX_I2C_STATUS_OK, mx_i2c_write_byte(MX_I2C3, 0xA4U));
    TEST_ASSERT_EQUAL_UINT32(0xA4U, I2C3TRN);
}

void test_write_byte_busy_when_tbf_set(void)
{
    mx_i2c_config_t c = cfg();
    (void)mx_i2c_init(MX_I2C3, &c);
    I2C3STAT |= 1U;   /* TBF */
    TEST_ASSERT_EQUAL(MX_I2C_STATUS_BUSY, mx_i2c_write_byte(MX_I2C3, 0xA4U));
    TEST_ASSERT_EQUAL_UINT32(0U, I2C3TRN);
}

void test_read_byte_final_sends_nack_sequence(void)
{
    mx_i2c_config_t c = cfg();
    (void)mx_i2c_init(MX_I2C4, &c);
    I2C4RCV = 0x77U;
    I2C4STAT |= (1U << 1);   /* RBF — byte waiting */
    uint8_t byte = 0U;
    TEST_ASSERT_EQUAL(MX_I2C_STATUS_OK, mx_i2c_read_byte(MX_I2C4, &byte, true));
    TEST_ASSERT_EQUAL_UINT8(0x77U, byte);
    TEST_ASSERT_TRUE((I2C4CON & (1U << 3)) != 0U);   /* RCEN was triggered */
    TEST_ASSERT_TRUE((I2C4CON & (1U << 6)) != 0U);   /* ACKDT=1 NACK */
    TEST_ASSERT_TRUE((I2C4CON & (1U << 4)) != 0U);   /* ACKEN */
}

void test_read_byte_nonfinal_clears_ackdt_for_ack(void)
{
    mx_i2c_config_t c = cfg();
    (void)mx_i2c_init(MX_I2C4, &c);
    I2C4CON |= (1U << 6);    /* ACKDT starts set */
    I2C4RCV = 0x11U;
    I2C4STAT |= (1U << 1);
    uint8_t byte = 0U;
    TEST_ASSERT_EQUAL(MX_I2C_STATUS_OK, mx_i2c_read_byte(MX_I2C4, &byte, false));
    TEST_ASSERT_EQUAL_UINT32(0U, I2C4CON & (1U << 6));   /* ACKDT cleared */
}

void test_collided_detects_bcl_and_iwcol(void)
{
    TEST_ASSERT_FALSE(mx_i2c_collided(MX_I2C1));
    I2C1STAT |= (1U << 10);
    TEST_ASSERT_TRUE(mx_i2c_collided(MX_I2C1));
    I2C1STAT = 0U;
    I2C1STAT |= (1U << 7);
    TEST_ASSERT_TRUE(mx_i2c_collided(MX_I2C1));
}

/* gcc-mirror entry point — Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_i2c.c");
    RUN_TEST(test_init_rejects_invalid_channel);
    RUN_TEST(test_divisor_400khz_at_80mhz);
    RUN_TEST(test_init_writes_divisor_and_sets_on);
    RUN_TEST(test_init_rejects_zero_clock);
    RUN_TEST(test_start_sets_sen);
    RUN_TEST(test_start_refuses_when_bus_collision_latched);
    RUN_TEST(test_repeated_start_sets_rsen);
    RUN_TEST(test_stop_sets_pen);
    RUN_TEST(test_write_byte_loads_trn);
    RUN_TEST(test_write_byte_busy_when_tbf_set);
    RUN_TEST(test_read_byte_final_sends_nack_sequence);
    RUN_TEST(test_read_byte_nonfinal_clears_ackdt_for_ack);
    RUN_TEST(test_collided_detects_bcl_and_iwcol);
    return UnityEnd();
}
#endif
