/*
 * mx_eth.h — Ethernet MAC driver for PIC32MX795F512L.
 *
 * Foundation layer: MIIM PHY register access, MAC configuration, and the
 * DMA descriptor-ring primitives the packet path builds on. The PIC32 MAC
 * owns no frame memory of its own — TX/RX descriptors live in system RAM
 * and are handed to the engine by physical address, so the physical-address
 * translation rule from mx_dma applies here too.
 *
 * The DP83848 on the starter kit straps to PHY address 0x01 — a board
 * fact, parameterised here rather than hardcoded in the driver body.
 */
#ifndef MX_ETH_H
#define MX_ETH_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_ETH_STATUS_OK = 0,
    MX_ETH_STATUS_NOT_PRESENT,
    MX_ETH_STATUS_INVALID_PARAM,
    MX_ETH_STATUS_BUSY
} mx_eth_status_t;

/* TX/RX descriptor — hardware layout, do not reorder fields.
 * In silicon the control word carries byte-count, ownership (EOWN), and
 * the packet-framing bits; the driver exposes helpers rather than asking
 * callers to encode them. */
typedef struct __attribute__((aligned(4))) {
    volatile uint32_t control;
    volatile uint32_t status;
    volatile uint32_t buffer;      /* PHYSICAL address of frame memory */
    volatile uint32_t next;        /* PHYSICAL address of next descriptor */
} mx_eth_descriptor_t;

/* Control-word bits shared across TX/RX descriptors. */
#define MX_ETH_DESC_EOWN   (1U << 7)   /* engine owns the descriptor */
#define MX_ETH_DESC_NPV    (1U << 8)   /* next pointer valid */

typedef struct {
    uint8_t  phy_address;       /* strapped PHY address — 0x01 on the kit */
    uint8_t  mac_address[6];    /* station address written to EMAC1SA* */
    uint32_t pbclk_hz;
} mx_eth_config_t;

#define MX_ETH_MIIM_TIMEOUT  100000U

mx_eth_status_t mx_eth_init(const mx_eth_config_t *config);

/* MIIM (MDIO) PHY register access — the management clock is derived from
 * PBCLK and must not exceed 2.5 MHz per 802.3; init computes the divider.
 * Both primitives bound-spin on MIIMBUSY. */
mx_eth_status_t mx_eth_phy_write(uint8_t phy, uint8_t reg, uint16_t value);
mx_eth_status_t mx_eth_phy_read(uint8_t phy, uint8_t reg, uint16_t *value_out);

/* Hand a descriptor ring to the engine: writes the ring-head physical
 * address into ETHTXST/ETHRXST. Ring construction in RAM is the caller's
 * job — the driver only accepts validated non-null heads. */
mx_eth_status_t mx_eth_tx_ring_start(mx_eth_descriptor_t *head);
mx_eth_status_t mx_eth_rx_ring_start(mx_eth_descriptor_t *head);

/* Engine enables — separated so the feature layer controls sequencing. */
void mx_eth_rx_enable(void);
void mx_eth_tx_request(void);

/* MIIM divider exposed for tests: bits 1:0 of EMAC1MCFG select ÷4/÷6/÷8/÷10
 * ... encoding per family manual — driver picks the smallest legal divider. */
uint32_t mx_eth_miim_clkdiv_bits(uint32_t pbclk_hz);

#endif /* MX_ETH_H */
