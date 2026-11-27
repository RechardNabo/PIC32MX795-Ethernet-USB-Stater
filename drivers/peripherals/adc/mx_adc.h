/*
 * mx_adc.h — ADC driver for PIC32MX795F512L.
 *
 * Manual-sample/manual-convert operation on single channels — the mode
 * every simple analog feature actually uses. Scan/auto modes and DMA
 * streaming are layered on later when a feature needs them; YAGNI.
 *
 * Clock: Tad must satisfy the silicon minimum (65 ns for 10-bit on MX795
 * at full rate; the driver enforces a conservative 100 ns floor). Tad =
 * 2·Tpb·(ADCS+1), so ADCS = Tad/(2·Tpb) − 1. init() computes the smallest
 * legal divisor — fastest conversion that still meets the floor.
 */
#ifndef MX_ADC_H
#define MX_ADC_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_ADC_STATUS_OK = 0,
    MX_ADC_STATUS_NOT_PRESENT,
    MX_ADC_STATUS_INVALID_PARAM,
    MX_ADC_STATUS_INVALID_CHANNEL,
    MX_ADC_STATUS_BUSY
} mx_adc_status_t;

typedef struct {
    uint32_t pbclk_hz;
    uint8_t  sample_cycles;   /* SAMC auto-sample time in Tad, 1-31 */
} mx_adc_config_t;

/* Tad floor in nanoseconds — conservative for the MX795 input stage. */
#define MX_ADC_TAD_MIN_NS  100UL

#define MX_ADC_INPUT_COUNT  16U
#define MX_ADC_TIMEOUT      100000U

mx_adc_status_t mx_adc_init(const mx_adc_config_t *config);

/* One-shot conversion of a single input: select, sample, convert, read.
 * Bounded spin — BUSY means the converter never finished, which on real
 * hardware means a clock-tree fault, not a retry condition. */
mx_adc_status_t mx_adc_read_input(uint8_t input, uint16_t *result_out);

/* Divisor computation exposed for tests. */
uint8_t mx_adc_adcs_value(uint32_t pbclk_hz);

#endif /* MX_ADC_H */
