/* mx_dma.c — see mx_dma.h for the contract. */
#include <xc.h>

#include "mx_dma.h"
#include "../mx_sfr.h"
#include "../../bsp/bsp_board.h"

/* DMACON bits */
#define DMACON_ON  (1U << 15)

/* DCHxCON bits */
#define DCHCON_CHEN  (1U << 7)

/* DCHxECON bits */
#define DCHECON_CFORCE  (1U << 7)
#define DCHECON_CABORT  (1U << 6)

typedef struct {
    volatile uint32_t *con;
    volatile uint32_t *econ;
    volatile uint32_t *ssa;
    volatile uint32_t *dsa;
    volatile uint32_t *ssiz;
    volatile uint32_t *dsiz;
    volatile uint32_t *csiz;
    volatile uint32_t *cptr;
} mx_dma_regs_t;

static const mx_dma_regs_t mx_dma_regs[MX_DMA_CHANNEL_COUNT] = {
    { &DCH0CON, &DCH0ECON, &DCH0SSA, &DCH0DSA, &DCH0SSIZ, &DCH0DSIZ, &DCH0CSIZ, &DCH0CPTR },
    { &DCH1CON, &DCH1ECON, &DCH1SSA, &DCH1DSA, &DCH1SSIZ, &DCH1DSIZ, &DCH1CSIZ, &DCH1CPTR },
    { &DCH2CON, &DCH2ECON, &DCH2SSA, &DCH2DSA, &DCH2SSIZ, &DCH2DSIZ, &DCH2CSIZ, &DCH2CPTR },
    { &DCH3CON, &DCH3ECON, &DCH3SSA, &DCH3DSA, &DCH3SSIZ, &DCH3DSIZ, &DCH3CSIZ, &DCH3CPTR },
};

static const mx_dma_regs_t *regmap(mx_dma_channel_t channel)
{
    if ((unsigned int)channel >= (unsigned int)MX_DMA_CHANNEL_COUNT) {
        return 0;
    }
    return &mx_dma_regs[channel];
}

void mx_dma_engine_enable(void)
{
    mx_sfr_set(&DMACON, DMACON_ON);
}

mx_dma_status_t mx_dma_init(mx_dma_channel_t channel, const mx_dma_config_t *config)
{
    const mx_dma_regs_t *regs = regmap(channel);

    if (regs == 0) {
        return MX_DMA_STATUS_INVALID_CHANNEL;
    }
    if (!bsp_dma_present((unsigned int)channel)) {
        return MX_DMA_STATUS_NOT_PRESENT;
    }
    /* The size relationships are where memory corruption is born:
     * cell size must not exceed either side, and neither side may be zero. */
    if (config == 0 || config->source == 0 || config->destination == 0
        || config->cell_size == 0U || config->source_size == 0U
        || config->destination_size == 0U
        || config->cell_size > config->source_size
        || config->cell_size > config->destination_size) {
        return MX_DMA_STATUS_INVALID_PARAM;
    }

    /* Channel disabled while programming — writing live registers of an
     * active channel is undefined per the family manual. */
    *regs->con = 0U;
    *regs->ssa = MX_DMA_PHYS_ADDR(config->source);
    *regs->dsa = MX_DMA_PHYS_ADDR(config->destination);
    *regs->ssiz = config->source_size;
    *regs->dsiz = config->destination_size;
    *regs->csiz = config->cell_size;
    return MX_DMA_STATUS_OK;
}

mx_dma_status_t mx_dma_enable(mx_dma_channel_t channel)
{
    const mx_dma_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return MX_DMA_STATUS_INVALID_CHANNEL;
    }
    mx_sfr_set(regs->con, DCHCON_CHEN);
    return MX_DMA_STATUS_OK;
}

mx_dma_status_t mx_dma_force(mx_dma_channel_t channel)
{
    const mx_dma_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return MX_DMA_STATUS_INVALID_CHANNEL;
    }
    mx_sfr_set(regs->econ, DCHECON_CFORCE);
    return MX_DMA_STATUS_OK;
}

uint32_t mx_dma_progress(mx_dma_channel_t channel)
{
    const mx_dma_regs_t *regs = regmap(channel);
    if (regs == 0) {
        return 0U;
    }
    return *regs->cptr;
}
