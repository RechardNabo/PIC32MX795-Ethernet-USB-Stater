/* config_bits.c — baseline configuration words for target builds.
 * Deliberately minimal and board-independent: internal FRC oscillator
 * (no crystal dependency), watchdog off, JTAG off. Boards with a
 * crystal + PLL requirement override this in their own target config
 * later — see README-target.md. */
#include <xc.h>

#pragma config FNOSC    = FRC       /* internal fast RC — always starts */
#pragma config FPLLMUL  = MUL_20    /* (irrelevant under FRC, harmless) */
#pragma config FPLLIDIV = DIV_2
#pragma config FPLLODIV = DIV_1
#pragma config FWDTEN   = OFF       /* watchdog off for bring-up firmware */
#pragma config WDTPS    = PS1
#pragma config FCKSM    = CSDCMD    /* clock switching/monitor disabled */
#pragma config OSCIOFNC = OFF
#pragma config POSCMOD  = OFF       /* no primary oscillator assumed */
#pragma config IESO     = OFF
#pragma config FSOSCEN  = OFF
#pragma config CP       = OFF       /* no code protection */
#pragma config BWP      = OFF       /* boot flash writeable */
#pragma config PWP      = OFF
#pragma config ICESEL   = ICS_PGx2
#pragma config DEBUG    = OFF
