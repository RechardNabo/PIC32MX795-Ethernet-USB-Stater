/*
 * Host-test stub for config/default/bsp/bsp.h.
 *
 * The real bsp.h reads PORTD (a PIC32 SFR) for the three board switches.
 * Here PORTD is a mock variable the tests can set; SWITCH*_Get() macros
 * keep the exact same shift/mask semantics as production.
 */
#ifndef BSP_H
#define BSP_H

#include <stdint.h>

extern volatile uint32_t MOCK_PORTD;
#define PORTD MOCK_PORTD

/*** SWITCH Macros for SWITCH3 ***/
#define SWITCH3_Get() ((PORTD >> 13) & 0x1)
#define SWITCH3_STATE_PRESSED 0
#define SWITCH3_STATE_RELEASED 1
/*** SWITCH Macros for SWITCH1 ***/
#define SWITCH1_Get() ((PORTD >> 6) & 0x1)
#define SWITCH1_STATE_PRESSED 0
#define SWITCH1_STATE_RELEASED 1
/*** SWITCH Macros for SWITCH2 ***/
#define SWITCH2_Get() ((PORTD >> 7) & 0x1)
#define SWITCH2_STATE_PRESSED 0
#define SWITCH2_STATE_RELEASED 1

#endif /* BSP_H */
