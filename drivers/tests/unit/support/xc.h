/*
 * Host-test mock for <xc.h> — the UART Special Function Registers as host
 * memory. The driver compiles against the same symbol names it sees on
 * target; tests poke and inspect the memory to prove bit-exact behavior.
 *
 * Presence-mask control: tests override BSP_UART_PRESENT_MASK at compile
 * time only — the board table is bsp/bsp_board.h and stays a board fact.
 */
#ifndef XC_H
#define XC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

extern volatile uint32_t U1MODE, U1STA, U1TXREG, U1RXREG, U1BRG;
extern volatile uint32_t U2MODE, U2STA, U2TXREG, U2RXREG, U2BRG;
extern volatile uint32_t U3MODE, U3STA, U3TXREG, U3RXREG, U3BRG;
extern volatile uint32_t U4MODE, U4STA, U4TXREG, U4RXREG, U4BRG;
extern volatile uint32_t U5MODE, U5STA, U5TXREG, U5RXREG, U5BRG;
extern volatile uint32_t U6MODE, U6STA, U6TXREG, U6RXREG, U6BRG;

/* Test helpers — implemented in mock_sfr.c. Not part of xc.h on target,
 * but harmless here: only test code calls them. */
void mock_sfr_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* XC_H */
