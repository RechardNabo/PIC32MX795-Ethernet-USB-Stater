/* mx_adc.c — see mx_adc.h for the contract. */
#include <xc.h>

#include "mx_adc.h"
#include "../mx_sfr.h"
#include "../../bsp/bsp_board.h"

/* AD1CON1 bits */
#define AC1_ON     (1U << 15)
#define AC1_FORM_SHIFT  8U   /* 000 = integer 16-bit result */
#define AC1_SSRC_SHIFT 5U   /* 000 = manual: clearing SAMP ends sampling */
#define AC1_ASAM   (1U << 2)
#define AC1_SAMP   (1U << 1)
#define AC1_DONE   (1U << 0)

/* AD1CON2 bits */
#define AC2_VCFG_SHIFT  13U  /* 000 = AVdd/AVss reference */
#define AC2_SMPI_SHIFT  2U   /* conversions per interrupt — unused here */

/* AD1CON3 bits */
#define AC3_ADRC   (1U << 15)  /* 1 = internal RC clock (no) — keep 0 = PBCLK */
#define AC3_SAMC_SHIFT  8U
#define AC3_ADCS_SHIFT  0U

/* AD1CHS bits */
#define ACHS_CH0SA_SHIFT  16U  /* positive input select for MUX A */

typedef struct {
    volatile uint32_t *con1;
    volatile uint32_t *con2;
    volatile uint32_t *con3;
    volatile uint32_t *chs;
    volatile uint32_t *cssl;
} mx_adc_regs_t;

static const mx_adc_regs_t regs = {
    &AD1CON1, &AD1CON2, &AD1CON3, &AD1CHS, &AD1CSSL
};

/* Result buffer is sixteen contiguous words in silicon — index directly. */
static volatile uint32_t *result_buf(uint8_t input)
{
    static volatile uint32_t *const bufs[8] = {
        &ADC1BUF0, &ADC1BUF1, &ADC1BUF2, &ADC1BUF3,
        &ADC1BUF4, &ADC1BUF5, &ADC1BUF6, &ADC1BUF7
    };
    return bufs[input & 7U];
}

uint8_t mx_adc_adcs_value(uint32_t pbclk_hz)
{
    /* Tad = 2·Tpb·(ADCS+1) ≥ TAD_MIN → ADCS ≥ TAD_MIN·fPb/2 − 1.
     * Integer ceiling in 64 bits — pbclk·tad_ns overflows 32 bits at any
     * practical peripheral clock (proven by the host suite). */
    const uint32_t num = (uint32_t)(((uint64_t)pbclk_hz * MX_ADC_TAD_MIN_NS
                                     + 999999999UL) / 1000000000UL);
    const uint32_t adcs = (num / 2UL);
    return (uint8_t)(adcs > 0U ? adcs - 1U : 0U);
}

mx_adc_status_t mx_adc_init(const mx_adc_config_t *config)
{
    uint32_t con3;

    if (!bsp_adc_present()) {
        return MX_ADC_STATUS_NOT_PRESENT;
    }
    if (config == 0 || config->pbclk_hz == 0U || config->sample_cycles > 31U) {
        return MX_ADC_STATUS_INVALID_PARAM;
    }

    *regs.con1 = 0U;
    *regs.con2 = 0U;   /* AVdd/AVss reference, no scan, single buffer */
    con3 = ((uint32_t)config->sample_cycles << AC3_SAMC_SHIFT)
         | ((uint32_t)mx_adc_adcs_value(config->pbclk_hz) << AC3_ADCS_SHIFT);
    *regs.con3 = con3;
    *regs.cssl = 0U;   /* no scanned inputs */
    mx_sfr_set(regs.con1, AC1_ON);
    return MX_ADC_STATUS_OK;
}

mx_adc_status_t mx_adc_read_input(uint8_t input, uint16_t *result_out)
{
    uint32_t spin;

    if (input >= 8U || result_out == 0) {
        return MX_ADC_STATUS_INVALID_CHANNEL;
    }
    /* Select the input on MUX A, start sampling, end sampling to convert. */
    *regs.chs = (uint32_t)input << ACHS_CH0SA_SHIFT;
    mx_sfr_set(regs.con1, AC1_SAMP);
    /* Minimum acquisition time — one Tad is the floor for a clean reading
     * on a bench source; feature layers add their own settling delays. */
    for (spin = 0; spin < 16U; spin++) {
        __asm__ volatile ("nop");
    }
    mx_sfr_clr(regs.con1, AC1_SAMP);

    spin = MX_ADC_TIMEOUT;
    while ((*regs.con1 & AC1_DONE) == 0U) {
        if (--spin == 0U) {
            return MX_ADC_STATUS_BUSY;
        }
    }
    *result_out = (uint16_t)(*result_buf(input) & 0xFFFFU);
    return MX_ADC_STATUS_OK;
}
