/*
 * mx_sfr.h — atomic Special Function Register access.
 *
 * PIC32MX SFRs carry hardware atomic shadows: for a register at address A,
 * A+0x4 is the write-only CLR shadow (clears bits), A+0x8 the SET shadow,
 * A+0xC the INV shadow. Writing the shadow performs the operation in one
 * bus cycle with no read-modify-write race against interrupt handlers.
 *
 * Drivers must use these helpers rather than open-coded RMW so the same
 * source compiles on target (real shadows) and on the host test rig (mock
 * memory, where shadows do not exist and plain RMW on the base cell is
 * race-free — there are no interrupts on the host).
 */
#ifndef MX_SFR_H
#define MX_SFR_H

#include <stdint.h>

static inline void mx_sfr_clr(volatile uint32_t *reg, uint32_t bits)
{
#ifdef UNIT_TEST_HOST
    *reg &= ~bits;
#else
    reg[1] = bits; /* CLR shadow at +0x4 */
#endif
}

static inline void mx_sfr_set(volatile uint32_t *reg, uint32_t bits)
{
#ifdef UNIT_TEST_HOST
    *reg |= bits;
#else
    reg[2] = bits; /* SET shadow at +0x8 */
#endif
}

static inline void mx_sfr_inv(volatile uint32_t *reg, uint32_t bits)
{
#ifdef UNIT_TEST_HOST
    *reg ^= bits;
#else
    reg[3] = bits; /* INV shadow at +0xC */
#endif
}

#endif /* MX_SFR_H */
