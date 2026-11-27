/*
 * Host-test mock for <xc.h> — Special Function Registers as host memory.
 *
 * Covers every peripheral implemented by the driver library. The drivers
 * compile against the same symbol names they see on target; tests poke
 * and inspect the memory to prove bit-exact behavior.
 */
#ifndef XC_H
#define XC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- GPIO ports A-G ---- */
extern volatile uint32_t TRISA, PORTA, LATA, TRISB, PORTB, LATB;
extern volatile uint32_t TRISC, PORTC, LATC, TRISD, PORTD, LATD;
extern volatile uint32_t TRISE, PORTE, LATE, TRISF, PORTF, LATF;
extern volatile uint32_t TRISG, PORTG, LATG;

/* ---- UART x6 ---- */
extern volatile uint32_t U1MODE, U1STA, U1TXREG, U1RXREG, U1BRG;
extern volatile uint32_t U2MODE, U2STA, U2TXREG, U2RXREG, U2BRG;
extern volatile uint32_t U3MODE, U3STA, U3TXREG, U3RXREG, U3BRG;
extern volatile uint32_t U4MODE, U4STA, U4TXREG, U4RXREG, U4BRG;
extern volatile uint32_t U5MODE, U5STA, U5TXREG, U5RXREG, U5BRG;
extern volatile uint32_t U6MODE, U6STA, U6TXREG, U6RXREG, U6BRG;

/* ---- SPI x4 ---- */
extern volatile uint32_t SPI1CON, SPI1STAT, SPI1BUF, SPI1BRG;
extern volatile uint32_t SPI2CON, SPI2STAT, SPI2BUF, SPI2BRG;
extern volatile uint32_t SPI3CON, SPI3STAT, SPI3BUF, SPI3BRG;
extern volatile uint32_t SPI4CON, SPI4STAT, SPI4BUF, SPI4BRG;

/* ---- I2C x5 ---- */
extern volatile uint32_t I2C1CON, I2C1STAT, I2C1BRG, I2C1TRN, I2C1RCV;
extern volatile uint32_t I2C2CON, I2C2STAT, I2C2BRG, I2C2TRN, I2C2RCV;
extern volatile uint32_t I2C3CON, I2C3STAT, I2C3BRG, I2C3TRN, I2C3RCV;
extern volatile uint32_t I2C4CON, I2C4STAT, I2C4BRG, I2C4TRN, I2C4RCV;
extern volatile uint32_t I2C5CON, I2C5STAT, I2C5BRG, I2C5TRN, I2C5RCV;

/* ---- Timers x5 ---- */
extern volatile uint32_t T1CON, TMR1, PR1;
extern volatile uint32_t T2CON, TMR2, PR2;
extern volatile uint32_t T3CON, TMR3, PR3;
extern volatile uint32_t T4CON, TMR4, PR4;
extern volatile uint32_t T5CON, TMR5, PR5;

/* ---- Input Capture x5 ---- */
extern volatile uint32_t IC1CON, IC1BUF;
extern volatile uint32_t IC2CON, IC2BUF;
extern volatile uint32_t IC3CON, IC3BUF;
extern volatile uint32_t IC4CON, IC4BUF;
extern volatile uint32_t IC5CON, IC5BUF;

/* ---- Output Compare x5 ---- */
extern volatile uint32_t OC1CON, OC1R, OC1RS;
extern volatile uint32_t OC2CON, OC2R, OC2RS;
extern volatile uint32_t OC3CON, OC3R, OC3RS;
extern volatile uint32_t OC4CON, OC4R, OC4RS;
extern volatile uint32_t OC5CON, OC5R, OC5RS;

/* ---- ADC (ADC1, 16 inputs) ---- */
extern volatile uint32_t AD1CON1, AD1CON2, AD1CON3, AD1CHS, AD1CSSL;
extern volatile uint32_t ADC1BUF0, ADC1BUF1, ADC1BUF2, ADC1BUF3;
extern volatile uint32_t ADC1BUF4, ADC1BUF5, ADC1BUF6, ADC1BUF7;

/* ---- DMA (global + 4 channels) ---- */
extern volatile uint32_t DMACON;
extern volatile uint32_t DCH0CON, DCH0ECON, DCH0SSA, DCH0DSA, DCH0SSIZ, DCH0DSIZ, DCH0CSIZ, DCH0CPTR;
extern volatile uint32_t DCH1CON, DCH1ECON, DCH1SSA, DCH1DSA, DCH1SSIZ, DCH1DSIZ, DCH1CSIZ, DCH1CPTR;
extern volatile uint32_t DCH2CON, DCH2ECON, DCH2SSA, DCH2DSA, DCH2SSIZ, DCH2DSIZ, DCH2CSIZ, DCH2CPTR;
extern volatile uint32_t DCH3CON, DCH3ECON, DCH3SSA, DCH3DSA, DCH3SSIZ, DCH3DSIZ, DCH3CSIZ, DCH3CPTR;

/* ---- RTCC ---- */
extern volatile uint32_t RTCCON, RTCTIME, RTCDATE, RTCALRM;

/* ---- Ethernet MAC + MIIM ---- */
extern volatile uint32_t ETHCON1, ETHCON2, ETHIRQ, ETHIEN, ETHSTAT;
extern volatile uint32_t ETHTXST, ETHRXST, ETHRXWM, ETHRXFC;
extern volatile uint32_t ETHHT0, ETHHT1, ETHPMM0, ETHPMM1, ETHPMCS;
extern volatile uint32_t EMAC1MCFG, EMAC1MCMD, EMAC1MADR, EMAC1MWTD, EMAC1MRDD, EMAC1MIND;

/* Test helper — implemented in mock_sfr.c. */
void mock_sfr_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* XC_H */
