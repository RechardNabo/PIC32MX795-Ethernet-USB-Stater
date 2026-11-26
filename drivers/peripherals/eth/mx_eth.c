/* mx_eth.c — see mx_eth.h for the contract. */
#include <xc.h>

#include "mx_eth.h"
#include "../mx_sfr.h"
#include "../dma/mx_dma.h"
#include "../../bsp/bsp_board.h"

/* ETHCON1 bits */
#define ECON1_ON     (1U << 15)
#define ECON1_TXRTS  (1U << 9)   /* transmit request to send */
#define ECON1_RXEN   (1U << 8)

/* EMAC1MCFG bits */
#define EMCFG_CLKSEL_SHIFT  2U   /* MIIM clock divider select, bits 3:2 */
#define EMCFG_RESETMGMT     (1U << 1)
#define EMCFG_SUPPRESSPREAMBLE 0U

/* EMAC1MCMD bits */
#define EMCMD_READ   (1U << 0)
#define EMCMD_SCAN   (1U << 1)

/* EMAC1MIND bits */
#define EMIND_MIIMBUSY  (1U << 0)
#define EMIND_SCANNING  (1U << 1)
#define EMIND_NOTVALID  (1U << 2)
#define EMIND_LINKFAIL  (1U << 3)

/* MIIM clock must not exceed 2.5 MHz. CLKSEL encoding (family manual):
 *   01=÷4  10=÷6  11=÷8  00=÷10 default… values map smallest-divider-first. */
uint32_t mx_eth_miim_clkdiv_bits(uint32_t pbclk_hz)
{
    if (pbclk_hz / 4U  <= 2500000UL) return 1U;
    if (pbclk_hz / 6U  <= 2500000UL) return 2U;
    if (pbclk_hz / 8U  <= 2500000UL) return 3U;
    if (pbclk_hz / 10U <= 2500000UL) return 0U;
    if (pbclk_hz / 14U <= 2500000UL) return 4U;
    if (pbclk_hz / 20U <= 2500000UL) return 5U;
    return 5U;   /* slowest available — out-of-spec PBCLK is a config bug */
}

mx_eth_status_t mx_eth_init(const mx_eth_config_t *config)
{
    if (!bsp_eth_present()) {
        return MX_ETH_STATUS_NOT_PRESENT;
    }
    if (config == 0 || config->pbclk_hz == 0U || config->phy_address > 31U) {
        return MX_ETH_STATUS_INVALID_PARAM;
    }

    /* Reset the management block, then program a legal MIIM clock before
     * any PHY transaction — a too-fast MDC corrupts every read silently. */
    EMAC1MCFG = EMCFG_RESETMGMT;
    EMAC1MCFG = 0U;
    EMAC1MCFG = mx_eth_miim_clkdiv_bits(config->pbclk_hz) << EMCFG_CLKSEL_SHIFT;

    /* MAC engine off until the feature layer has descriptor rings ready. */
    ETHCON1 = 0U;
    return MX_ETH_STATUS_OK;
}

mx_eth_status_t mx_eth_phy_write(uint8_t phy, uint8_t reg, uint16_t value)
{
    uint32_t spin = MX_ETH_MIIM_TIMEOUT;

    if (phy > 31U || reg > 31U) {
        return MX_ETH_STATUS_INVALID_PARAM;
    }
    while ((EMAC1MIND & EMIND_MIIMBUSY) != 0U) {
        if (--spin == 0U) {
            return MX_ETH_STATUS_BUSY;
        }
    }
    /* Address word: PHY in bits 12:8, register in bits 4:0. */
    EMAC1MADR = ((uint32_t)phy << 8U) | (uint32_t)reg;
    EMAC1MWTD = value;
    spin = MX_ETH_MIIM_TIMEOUT;
    while ((EMAC1MIND & EMIND_MIIMBUSY) != 0U) {
        if (--spin == 0U) {
            return MX_ETH_STATUS_BUSY;
        }
    }
    return MX_ETH_STATUS_OK;
}

mx_eth_status_t mx_eth_phy_read(uint8_t phy, uint8_t reg, uint16_t *value_out)
{
    uint32_t spin = MX_ETH_MIIM_TIMEOUT;

    if (phy > 31U || reg > 31U || value_out == 0) {
        return MX_ETH_STATUS_INVALID_PARAM;
    }
    while ((EMAC1MIND & EMIND_MIIMBUSY) != 0U) {
        if (--spin == 0U) {
            return MX_ETH_STATUS_BUSY;
        }
    }
    EMAC1MADR = ((uint32_t)phy << 8U) | (uint32_t)reg;
    EMAC1MCMD = EMCMD_READ;
    spin = MX_ETH_MIIM_TIMEOUT;
    while ((EMAC1MIND & EMIND_MIIMBUSY) != 0U) {
        if (--spin == 0U) {
            return MX_ETH_STATUS_BUSY;
        }
    }
    EMAC1MCMD = 0U;
    *value_out = (uint16_t)(EMAC1MRDD & 0xFFFFU);
    return MX_ETH_STATUS_OK;
}

mx_eth_status_t mx_eth_tx_ring_start(mx_eth_descriptor_t *head)
{
    if (head == 0) {
        return MX_ETH_STATUS_INVALID_PARAM;
    }
    ETHTXST = MX_DMA_PHYS_ADDR(head);
    return MX_ETH_STATUS_OK;
}

mx_eth_status_t mx_eth_rx_ring_start(mx_eth_descriptor_t *head)
{
    if (head == 0) {
        return MX_ETH_STATUS_INVALID_PARAM;
    }
    ETHRXST = MX_DMA_PHYS_ADDR(head);
    return MX_ETH_STATUS_OK;
}

void mx_eth_rx_enable(void)
{
    mx_sfr_set(&ETHCON1, ECON1_RXEN);
}

void mx_eth_tx_request(void)
{
    /* TXRTS self-clears when the queue drains — never clear it in software. */
    mx_sfr_set(&ETHCON1, ECON1_TXRTS);
}
