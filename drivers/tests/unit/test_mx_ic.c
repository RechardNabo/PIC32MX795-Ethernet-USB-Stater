/* test_mx_ic.c — bit-exact host tests for the input capture driver. */
#include "unity.h"
#include "xc.h"

#include "mx_ic.h"

static mx_ic_config_t cfg(void)
{
    mx_ic_config_t c;
    c.edge  = MX_IC_EDGE_RISING;
    c.timer = MX_IC_TIMER3;
    return c;
}

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_init_rejects_invalid_channel(void)
{
    mx_ic_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_IC_STATUS_INVALID_CHANNEL,
                      mx_ic_init((mx_ic_channel_t)MX_IC_CHANNEL_COUNT, &c));
}

void test_rising_edge_encodes_icm_3(void)
{
    mx_ic_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_IC_STATUS_OK, mx_ic_init(MX_IC1, &c));
    TEST_ASSERT_EQUAL_UINT32(3U, IC1CON & 0x7U);
    TEST_ASSERT_TRUE((IC1CON & (1U << 15)) != 0U);   /* ON */
}

void test_falling_edge_encodes_icm_2(void)
{
    mx_ic_config_t c = cfg();
    c.edge = MX_IC_EDGE_FALLING;
    (void)mx_ic_init(MX_IC1, &c);
    TEST_ASSERT_EQUAL_UINT32(2U, IC1CON & 0x7U);
}

void test_every_edge_encodes_icm_1(void)
{
    mx_ic_config_t c = cfg();
    c.edge = MX_IC_EDGE_EVERY;
    (void)mx_ic_init(MX_IC1, &c);
    TEST_ASSERT_EQUAL_UINT32(1U, IC1CON & 0x7U);
}

void test_prescaled_edges_encode_icm_4_and_5(void)
{
    mx_ic_config_t c = cfg();
    c.edge = MX_IC_EDGE_RISING_DIV4;
    (void)mx_ic_init(MX_IC1, &c);
    TEST_ASSERT_EQUAL_UINT32(4U, IC1CON & 0x7U);
    c.edge = MX_IC_EDGE_RISING_DIV16;
    (void)mx_ic_init(MX_IC1, &c);
    TEST_ASSERT_EQUAL_UINT32(5U, IC1CON & 0x7U);
}

void test_timer2_sets_ictmr_bit(void)
{
    mx_ic_config_t c = cfg();
    c.timer = MX_IC_TIMER2;
    (void)mx_ic_init(MX_IC2, &c);
    TEST_ASSERT_TRUE((IC2CON & (1U << 7)) != 0U);
}

void test_timer3_leaves_ictmr_clear(void)
{
    mx_ic_config_t c = cfg();
    (void)mx_ic_init(MX_IC2, &c);
    TEST_ASSERT_EQUAL_UINT32(0U, IC2CON & (1U << 7));
}

void test_read_returns_false_when_fifo_empty(void)
{
    mx_ic_config_t c = cfg();
    (void)mx_ic_init(MX_IC1, &c);
    uint32_t cap = 0xDEADU;
    TEST_ASSERT_FALSE(mx_ic_read(MX_IC1, &cap));
    TEST_ASSERT_EQUAL_UINT32(0xDEADU, cap);   /* untouched */
}

void test_read_pops_capture_when_icbne_set(void)
{
    mx_ic_config_t c = cfg();
    (void)mx_ic_init(MX_IC1, &c);
    IC1BUF = 12345U;
    IC1CON |= (1U << 3);   /* ICBNE */
    uint32_t cap = 0U;
    TEST_ASSERT_TRUE(mx_ic_read(MX_IC1, &cap));
    TEST_ASSERT_EQUAL_UINT32(12345U, cap);
}

void test_overflow_flag_visible(void)
{
    TEST_ASSERT_FALSE(mx_ic_overflowed(MX_IC1));
    IC1CON |= (1U << 4);   /* ICOV */
    TEST_ASSERT_TRUE(mx_ic_overflowed(MX_IC1));
}

/* gcc-mirror entry point — Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_ic.c");
    RUN_TEST(test_init_rejects_invalid_channel);
    RUN_TEST(test_rising_edge_encodes_icm_3);
    RUN_TEST(test_falling_edge_encodes_icm_2);
    RUN_TEST(test_every_edge_encodes_icm_1);
    RUN_TEST(test_prescaled_edges_encode_icm_4_and_5);
    RUN_TEST(test_timer2_sets_ictmr_bit);
    RUN_TEST(test_timer3_leaves_ictmr_clear);
    RUN_TEST(test_read_returns_false_when_fifo_empty);
    RUN_TEST(test_read_pops_capture_when_icbne_set);
    RUN_TEST(test_overflow_flag_visible);
    return UnityEnd();
}
#endif
