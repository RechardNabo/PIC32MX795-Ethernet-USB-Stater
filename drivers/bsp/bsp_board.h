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

#endif /* BSP_BOARD_H */
