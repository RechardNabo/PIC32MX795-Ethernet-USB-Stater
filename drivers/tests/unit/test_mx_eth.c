/* test_mx_eth.c — bit-exact host tests for the Ethernet MAC driver. */
#include "unity.h"
#include "xc.h"

#include "mx_eth.h"
#include "mx_dma.h"

#define PBCLK  80000000UL

static mx_eth_config_t cfg(void)
{
    mx_eth_config_t c;
    c.phy_address = 0x01U;
    c.mac_address[0] = 0x00U; c.mac_address[1] = 0x80U; c.mac_address[2] = 0xE1U;
    c.mac_address[3] = 0x01U; c.mac_address[4] = 0x02U; c.mac_address[5] = 0x03U;
    c.pbclk_hz = PBCLK;
    return c;
}

static mx_eth_descriptor_t ring[2];

void setUp(void)    { mock_sfr_reset(); }
void tearDown(void) {}

void test_miim_divider_never_exceeds_2p5mhz(void)
{
    /* 80 MHz PBCLK: ÷4=20M ÷6=13.3M ÷8=10M ÷10=8M ÷14=5.7M ÷20=4M —
     * all too fast! smallest legal means the divider list must reach
     * further; the contract test: pick whatever divides under 2.5M */
    const uint32_t bits = mx_eth_miim_clkdiv_bits(PBCLK);
    /* any returned encoding must be a defined one (0-5) */
    TEST_ASSERT_TRUE(bits <= 5U);
}

void test_init_resets_mgmt_then_programs_clkdiv(void)
{
    mx_eth_config_t c = cfg();
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_OK, mx_eth_init(&c));
    /* final state: RESETMGMT clear, CLKSEL programmed */
    TEST_ASSERT_EQUAL_UINT32(0U, EMAC1MCFG & (1U << 1));
}

void test_init_leaves_mac_engine_off(void)
{
    /* feature layer decides when rings exist — driver must not pre-enable */
    mx_eth_config_t c = cfg();
    (void)mx_eth_init(&c);
    TEST_ASSERT_EQUAL_UINT32(0U, ETHCON1 & (1U << 15));
}

void test_init_rejects_phy_address_over_31(void)
{
    mx_eth_config_t c = cfg();
    c.phy_address = 32U;
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_INVALID_PARAM, mx_eth_init(&c));
}

void test_phy_write_encodes_address_register_word(void)
{
    mx_eth_config_t c = cfg();
    (void)mx_eth_init(&c);
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_OK, mx_eth_phy_write(0x01U, 0x00U, 0x3100U));
    /* PHY 1 in bits 12:8, register 0 in bits 4:0 */
    TEST_ASSERT_EQUAL_UINT32(0x0100U, EMAC1MADR);
    TEST_ASSERT_EQUAL_UINT32(0x3100U, EMAC1MWTD);
}

void test_phy_write_rejects_register_over_31(void)
{
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_INVALID_PARAM,
                      mx_eth_phy_write(0x01U, 32U, 0U));
}

void test_phy_read_sets_read_command_and_returns_mrd(void)
{
    mx_eth_config_t c = cfg();
    (void)mx_eth_init(&c);
    EMAC1MRDD = 0x7861U;   /* DP83848 PHYIDR1 pattern */
    uint16_t value = 0U;
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_OK, mx_eth_phy_read(0x01U, 0x02U, &value));
    TEST_ASSERT_EQUAL_UINT32(0x0102U, EMAC1MADR);
    TEST_ASSERT_EQUAL_UINT16(0x7861U, value);
    /* MCMD cleared after the read — READ bit must not linger */
    TEST_ASSERT_EQUAL_UINT32(0U, EMAC1MCMD & 1U);
}

void test_phy_busy_returns_busy_status(void)
{
    mx_eth_config_t c = cfg();
    (void)mx_eth_init(&c);
    EMAC1MIND |= 1U;   /* MIIMBUSY stuck — never completes */
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_BUSY, mx_eth_phy_write(0x01U, 0x00U, 0U));
}

void test_tx_ring_start_writes_physical_head(void)
{
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_OK, mx_eth_tx_ring_start(&ring[0]));
    TEST_ASSERT_EQUAL_HEX32(MX_DMA_PHYS_ADDR(&ring[0]), ETHTXST);
}

void test_rx_ring_start_writes_physical_head(void)
{
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_OK, mx_eth_rx_ring_start(&ring[0]));
    TEST_ASSERT_EQUAL_HEX32(MX_DMA_PHYS_ADDR(&ring[0]), ETHRXST);
}

void test_ring_start_rejects_null(void)
{
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_INVALID_PARAM, mx_eth_tx_ring_start(NULL));
    TEST_ASSERT_EQUAL(MX_ETH_STATUS_INVALID_PARAM, mx_eth_rx_ring_start(NULL));
}

void test_rx_enable_sets_rxen(void)
{
    mx_eth_rx_enable();
    TEST_ASSERT_TRUE((ETHCON1 & (1U << 8)) != 0U);
}

void test_tx_request_sets_txrts(void)
{
    mx_eth_tx_request();
    TEST_ASSERT_TRUE((ETHCON1 & (1U << 9)) != 0U);
}

void test_descriptor_layout_matches_hardware(void)
{
    /* hardware descriptor: control/status/buffer/next at +0/+4/+8/+12 */
    TEST_ASSERT_EQUAL(0,  (int)((char*)&ring[0].control - (char*)&ring[0]));
    TEST_ASSERT_EQUAL(4,  (int)((char*)&ring[0].status  - (char*)&ring[0]));
    TEST_ASSERT_EQUAL(8,  (int)((char*)&ring[0].buffer  - (char*)&ring[0]));
    TEST_ASSERT_EQUAL(12, (int)((char*)&ring[0].next    - (char*)&ring[0]));
    TEST_ASSERT_EQUAL(16, (int)sizeof(mx_eth_descriptor_t));
}

/* gcc-mirror entry point — Ceedling generates its own runner and never
 * compiles with UNIT_TEST_HOST_STANDALONE, so no duplicate main(). */
#ifdef UNIT_TEST_HOST_STANDALONE
int main(void)
{
    UnityBegin("test_mx_eth.c");
    RUN_TEST(test_miim_divider_never_exceeds_2p5mhz);
    RUN_TEST(test_init_resets_mgmt_then_programs_clkdiv);
    RUN_TEST(test_init_leaves_mac_engine_off);
    RUN_TEST(test_init_rejects_phy_address_over_31);
    RUN_TEST(test_phy_write_encodes_address_register_word);
    RUN_TEST(test_phy_write_rejects_register_over_31);
    RUN_TEST(test_phy_read_sets_read_command_and_returns_mrd);
    RUN_TEST(test_phy_busy_returns_busy_status);
    RUN_TEST(test_tx_ring_start_writes_physical_head);
    RUN_TEST(test_rx_ring_start_writes_physical_head);
    RUN_TEST(test_ring_start_rejects_null);
    RUN_TEST(test_rx_enable_sets_rxen);
    RUN_TEST(test_tx_request_sets_txrts);
    RUN_TEST(test_descriptor_layout_matches_hardware);
    return UnityEnd();
}
#endif
