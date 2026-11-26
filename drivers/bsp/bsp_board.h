/*
 * bsp_board.h — board facts for the driver library.
 *
 * Drivers never assume a peripheral channel exists: they ask the BSP.
 * The Ethernet/USB Starter Kit (PIC32MX795F512L) exposes all six UART
 * modules in silicon; whether a given board variant routes a channel's
 * pins out is a board fact, recorded here.
 *
 * MX795F512L has no Peripheral Pin Select — UART pins are fixed-function,
 * so the tables document the fixed pins rather than configure them.
 * A board that does not break a channel out clears its mask bit and the
 * driver reports NOT_PRESENT at init.
 */
#ifndef BSP_BOARD_H
#define BSP_BOARD_H

#include <stdint.h>
#include <stdbool.h>

/* UART channel presence — bit n = UART(n+1) broken out on this board. */
#ifndef BSP_UART_PRESENT_MASK
#define BSP_UART_PRESENT_MASK  0x3FU   /* default: all six channels */
#endif

static inline bool bsp_uart_present(unsigned int channel_index0)
{
    if (channel_index0 >= 6U) {
        return false;
    }
    return (BSP_UART_PRESENT_MASK & (1U << channel_index0)) != 0U;
}

/* SPI — bit n = SPI(n+1). MX795F512L carries SPI1-4 in silicon. */
#ifndef BSP_SPI_PRESENT_MASK
#define BSP_SPI_PRESENT_MASK  0x0FU
#endif
static inline bool bsp_spi_present(unsigned int i)
{
    return i < 4U && (BSP_SPI_PRESENT_MASK & (1U << i)) != 0U;
}

/* I2C — bit n = I2C(n+1). Silicon carries I2C1-5. */
#ifndef BSP_I2C_PRESENT_MASK
#define BSP_I2C_PRESENT_MASK  0x1FU
#endif
static inline bool bsp_i2c_present(unsigned int i)
{
    return i < 5U && (BSP_I2C_PRESENT_MASK & (1U << i)) != 0U;
}

/* Timers — bit n = TMR(n+1). Silicon carries TMR1-5. */
#ifndef BSP_TIM_PRESENT_MASK
#define BSP_TIM_PRESENT_MASK  0x1FU
#endif
static inline bool bsp_tim_present(unsigned int i)
{
    return i < 5U && (BSP_TIM_PRESENT_MASK & (1U << i)) != 0U;
}

/* Input Capture / Output Compare — bit n = IC/OC(n+1), five each. */
#ifndef BSP_IC_PRESENT_MASK
#define BSP_IC_PRESENT_MASK  0x1FU
#endif
static inline bool bsp_ic_present(unsigned int i)
{
    return i < 5U && (BSP_IC_PRESENT_MASK & (1U << i)) != 0U;
}
#ifndef BSP_OC_PRESENT_MASK
#define BSP_OC_PRESENT_MASK  0x1FU
#endif
static inline bool bsp_oc_present(unsigned int i)
{
    return i < 5U && (BSP_OC_PRESENT_MASK & (1U << i)) != 0U;
}

/* DMA — bit n = DMA channel n. MX795 carries 8 in silicon; the library
 * currently models the four general-purpose channels 0-3. */
#ifndef BSP_DMA_PRESENT_MASK
#define BSP_DMA_PRESENT_MASK  0x0FU
#endif
static inline bool bsp_dma_present(unsigned int i)
{
    return i < 4U && (BSP_DMA_PRESENT_MASK & (1U << i)) != 0U;
}

/* ADC, RTCC and Ethernet MAC are singletons on this silicon — the board
 * either routes them or not. */
#ifndef BSP_ADC_PRESENT
#define BSP_ADC_PRESENT  1
#endif
#ifndef BSP_RTCC_PRESENT
#define BSP_RTCC_PRESENT  1
#endif
#ifndef BSP_ETH_PRESENT
#define BSP_ETH_PRESENT  1
#endif
static inline bool bsp_adc_present(void)  { return BSP_ADC_PRESENT != 0; }
static inline bool bsp_rtcc_present(void) { return BSP_RTCC_PRESENT != 0; }
static inline bool bsp_eth_present(void)  { return BSP_ETH_PRESENT != 0; }

#endif /* BSP_BOARD_H */
