/* test_mx_dma.c — bit-exact host tests for the DMA driver. */
#include "unity.h"
#include "xc.h"

#include <string.h>

#include "mx_dma.h"

static uint8_t src_buf[256];
static uint8_t dst_buf[256];

static mx_dma_config_t cfg(void)
{
    mx_dma_config_t c;
    c.source = src_buf;
    c.destination = dst_buf;
    c.source_size = 256U;
    c.destination_size = 256U;
    c.cell_size = 64U;
    return c;
}

void setUp(void)
{
    mock_sfr_reset();
    memset(src_buf, 0xA5, sizeof(src_buf));
    memset(dst_buf, 0, sizeof(dst_buf));
}
void tearDown(void) {}

void test_engine_enable_sets_dmacon_on(void)
{
    mx_dma_engine_enable();
    TEST_ASSERT_TRUE((DMACON & (1U << 15)) != 0U);
}

void test_phys_addr_strips_kseg_bits(void)
{
    /* kseg0 0x80000000-based and kseg1 0xA0000000-based both map down */
    TEST_ASSERT_EQUAL_HEX32(0x00001234UL, MX_DMA_PHYS_ADDR(0x80001234UL));
    TEST_ASSERT_EQUAL_HEX32(0x00001234UL, MX_DMA_PHYS_ADDR(0xA0001234UL));
}

void test_init_writes_physical_addresses_and_sizes(void)
{
    mx_dma_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_DMA_STATUS_OK, mx_dma_init(MX_DMA_CH0, &c));
    TEST_ASSERT_EQUAL_HEX32(MX_DMA_PHYS_ADDR(src_buf), DCH0SSA);
    TEST_ASSERT_EQUAL_HEX32(MX_DMA_PHYS_ADDR(dst_buf), DCH0DSA);
    TEST_ASSERT_EQUAL_UINT32(256U, DCH0SSIZ);
    TEST_ASSERT_EQUAL_UINT32(256U, DCH0DSIZ);
    TEST_ASSERT_EQUAL_UINT32(64U, DCH0CSIZ);
}

void test_init_rejects_cell_size_over_source_size(void)
{
    mx_dma_config_t c = cfg();
    c.cell_size = 512U;   /* larger than both 256-byte sides — corruption seed */
    TEST_ASSERT_EQUAL(MX_DMA_STATUS_INVALID_PARAM, mx_dma_init(MX_DMA_CH0, &c));
}

void test_init_rejects_zero_cell_size(void)
{
    mx_dma_config_t c = cfg();
    c.cell_size = 0U;
    TEST_ASSERT_EQUAL(MX_DMA_STATUS_INVALID_PARAM, mx_dma_init(MX_DMA_CH0, &c));
}

void test_init_rejects_null_pointers(void)
{
    mx_dma_config_t c = cfg();
    c.source = NULL;
    TEST_ASSERT_EQUAL(MX_DMA_STATUS_INVALID_PARAM, mx_dma_init(MX_DMA_CH0, &c));
}

void test_enable_sets_chen_bit7(void)
{
    mx_dma_config_t c = cfg();
    (void)mx_dma_init(MX_DMA_CH1, &c);
    (void)mx_dma_enable(MX_DMA_CH1);
    TEST_ASSERT_TRUE((DCH1CON & (1U << 7)) != 0U);
}

void test_force_sets_cforce_bit7_of_econ(void)
{
    mx_dma_config_t c = cfg();
    (void)mx_dma_init(MX_DMA_CH2, &c);
    (void)mx_dma_force(MX_DMA_CH2);
    TEST_ASSERT_TRUE((DCH2ECON & (1U << 7)) != 0U);
}

void test_progress_reads_cptr(void)
{
    DCH0CPTR = 42U;
    TEST_ASSERT_EQUAL_UINT32(42U, mx_dma_progress(MX_DMA_CH0));
}

void test_init_channel_isolation(void)
{
    mx_dma_config_t c = cfg();
    (void)mx_dma_init(MX_DMA_CH3, &c);
    TEST_ASSERT_EQUAL_UINT32(64U, DCH3CSIZ);
    TEST_ASSERT_EQUAL_UINT32(0U, DCH0CSIZ);
    TEST_ASSERT_EQUAL_UINT32(0U, DCH1CSIZ);
}

/* gcc-mirror entry point — Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_dma.c");
    RUN_TEST(test_engine_enable_sets_dmacon_on);
    RUN_TEST(test_phys_addr_strips_kseg_bits);
    RUN_TEST(test_init_writes_physical_addresses_and_sizes);
    RUN_TEST(test_init_rejects_cell_size_over_source_size);
    RUN_TEST(test_init_rejects_zero_cell_size);
    RUN_TEST(test_init_rejects_null_pointers);
    RUN_TEST(test_enable_sets_chen_bit7);
    RUN_TEST(test_force_sets_cforce_bit7_of_econ);
    RUN_TEST(test_progress_reads_cptr);
    RUN_TEST(test_init_channel_isolation);
    return UnityEnd();
}
#endif
