/*
 * mock_sfr.c — host backing memory for the mock <xc.h> UART registers.
 * Every test starts from mock_sfr_reset() so register state never leaks
 * between cases.
 */
#include "xc.h"

#include <string.h>

volatile uint32_t U1MODE, U1STA, U1TXREG, U1RXREG, U1BRG;
volatile uint32_t U2MODE, U2STA, U2TXREG, U2RXREG, U2BRG;
volatile uint32_t U3MODE, U3STA, U3TXREG, U3RXREG, U3BRG;
volatile uint32_t U4MODE, U4STA, U4TXREG, U4RXREG, U4BRG;
volatile uint32_t U5MODE, U5STA, U5TXREG, U5RXREG, U5BRG;
volatile uint32_t U6MODE, U6STA, U6TXREG, U6RXREG, U6BRG;

void mock_sfr_reset(void)
{
    volatile uint32_t *all[] = {
        &U1MODE, &U1STA, &U1TXREG, &U1RXREG, &U1BRG,
        &U2MODE, &U2STA, &U2TXREG, &U2RXREG, &U2BRG,
        &U3MODE, &U3STA, &U3TXREG, &U3RXREG, &U3BRG,
        &U4MODE, &U4STA, &U4TXREG, &U4RXREG, &U4BRG,
        &U5MODE, &U5STA, &U5TXREG, &U5RXREG, &U5BRG,
        &U6MODE, &U6STA, &U6TXREG, &U6RXREG, &U6BRG,
    };
    for (unsigned int i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        *all[i] = 0U;
    }
}
