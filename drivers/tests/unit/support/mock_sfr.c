/*
 * mock_sfr.c ? host backing memory for the mock <xc.h> registers.
 * GENERATED from xc.h by the support regeneration script ? keep in sync.
 */
#include "xc.h"

volatile uint32_t TRISA, PORTA, LATA, TRISB, PORTB, LATB;
volatile uint32_t TRISC, PORTC, LATC, TRISD, PORTD, LATD;
volatile uint32_t TRISE, PORTE, LATE, TRISF, PORTF, LATF;
volatile uint32_t TRISG, PORTG, LATG;

volatile uint32_t U1MODE;
volatile uint32_t U1STA;
volatile uint32_t U1TXREG;
volatile uint32_t U1RXREG;
volatile uint32_t U1BRG;
volatile uint32_t U2MODE;
volatile uint32_t U2STA;
volatile uint32_t U2TXREG;
volatile uint32_t U2RXREG;
volatile uint32_t U2BRG;
volatile uint32_t U3MODE;
volatile uint32_t U3STA;
volatile uint32_t U3TXREG;
volatile uint32_t U3RXREG;
volatile uint32_t U3BRG;
volatile uint32_t U4MODE;
volatile uint32_t U4STA;
volatile uint32_t U4TXREG;
volatile uint32_t U4RXREG;
volatile uint32_t U4BRG;
volatile uint32_t U5MODE;
volatile uint32_t U5STA;
volatile uint32_t U5TXREG;
volatile uint32_t U5RXREG;
volatile uint32_t U5BRG;
volatile uint32_t U6MODE;
volatile uint32_t U6STA;
volatile uint32_t U6TXREG;
volatile uint32_t U6RXREG;
volatile uint32_t U6BRG;
volatile uint32_t SPI1CON;
volatile uint32_t SPI1STAT;
volatile uint32_t SPI1BUF;
volatile uint32_t SPI1BRG;
volatile uint32_t SPI2CON;
volatile uint32_t SPI2STAT;
volatile uint32_t SPI2BUF;
volatile uint32_t SPI2BRG;
volatile uint32_t SPI3CON;
volatile uint32_t SPI3STAT;
volatile uint32_t SPI3BUF;
volatile uint32_t SPI3BRG;
volatile uint32_t SPI4CON;
volatile uint32_t SPI4STAT;
volatile uint32_t SPI4BUF;
volatile uint32_t SPI4BRG;
volatile uint32_t I2C1CON;
volatile uint32_t I2C1STAT;
volatile uint32_t I2C1BRG;
volatile uint32_t I2C1TRN;
volatile uint32_t I2C1RCV;
volatile uint32_t I2C2CON;
volatile uint32_t I2C2STAT;
volatile uint32_t I2C2BRG;
volatile uint32_t I2C2TRN;
volatile uint32_t I2C2RCV;
volatile uint32_t I2C3CON;
volatile uint32_t I2C3STAT;
volatile uint32_t I2C3BRG;
volatile uint32_t I2C3TRN;
volatile uint32_t I2C3RCV;
volatile uint32_t I2C4CON;
volatile uint32_t I2C4STAT;
volatile uint32_t I2C4BRG;
volatile uint32_t I2C4TRN;
volatile uint32_t I2C4RCV;
volatile uint32_t I2C5CON;
volatile uint32_t I2C5STAT;
volatile uint32_t I2C5BRG;
volatile uint32_t I2C5TRN;
volatile uint32_t I2C5RCV;
volatile uint32_t T1CON;
volatile uint32_t TMR1;
volatile uint32_t PR1;
volatile uint32_t T2CON;
volatile uint32_t TMR2;
volatile uint32_t PR2;
volatile uint32_t T3CON;
volatile uint32_t TMR3;
volatile uint32_t PR3;
volatile uint32_t T4CON;
volatile uint32_t TMR4;
volatile uint32_t PR4;
volatile uint32_t T5CON;
volatile uint32_t TMR5;
volatile uint32_t PR5;
volatile uint32_t IC1CON;
volatile uint32_t IC1BUF;
volatile uint32_t IC2CON;
volatile uint32_t IC2BUF;
volatile uint32_t IC3CON;
volatile uint32_t IC3BUF;
volatile uint32_t IC4CON;
volatile uint32_t IC4BUF;
volatile uint32_t IC5CON;
volatile uint32_t IC5BUF;
volatile uint32_t OC1CON;
volatile uint32_t OC1R;
volatile uint32_t OC1RS;
volatile uint32_t OC2CON;
volatile uint32_t OC2R;
volatile uint32_t OC2RS;
volatile uint32_t OC3CON;
volatile uint32_t OC3R;
volatile uint32_t OC3RS;
volatile uint32_t OC4CON;
volatile uint32_t OC4R;
volatile uint32_t OC4RS;
volatile uint32_t OC5CON;
volatile uint32_t OC5R;
volatile uint32_t OC5RS;
volatile uint32_t AD1CON1;
volatile uint32_t AD1CON2;
volatile uint32_t AD1CON3;
volatile uint32_t AD1CHS;
volatile uint32_t AD1CSSL;
volatile uint32_t ADC1BUF0;
volatile uint32_t ADC1BUF1;
volatile uint32_t ADC1BUF2;
volatile uint32_t ADC1BUF3;
volatile uint32_t ADC1BUF4;
volatile uint32_t ADC1BUF5;
volatile uint32_t ADC1BUF6;
volatile uint32_t ADC1BUF7;
volatile uint32_t DMACON;
volatile uint32_t DCH0CON;
volatile uint32_t DCH0ECON;
volatile uint32_t DCH0SSA;
volatile uint32_t DCH0DSA;
volatile uint32_t DCH0SSIZ;
volatile uint32_t DCH0DSIZ;
volatile uint32_t DCH0CSIZ;
volatile uint32_t DCH0CPTR;
volatile uint32_t DCH1CON;
volatile uint32_t DCH1ECON;
volatile uint32_t DCH1SSA;
volatile uint32_t DCH1DSA;
volatile uint32_t DCH1SSIZ;
volatile uint32_t DCH1DSIZ;
volatile uint32_t DCH1CSIZ;
volatile uint32_t DCH1CPTR;
volatile uint32_t DCH2CON;
volatile uint32_t DCH2ECON;
volatile uint32_t DCH2SSA;
volatile uint32_t DCH2DSA;
volatile uint32_t DCH2SSIZ;
volatile uint32_t DCH2DSIZ;
volatile uint32_t DCH2CSIZ;
volatile uint32_t DCH2CPTR;
volatile uint32_t DCH3CON;
volatile uint32_t DCH3ECON;
volatile uint32_t DCH3SSA;
volatile uint32_t DCH3DSA;
volatile uint32_t DCH3SSIZ;
volatile uint32_t DCH3DSIZ;
volatile uint32_t DCH3CSIZ;
volatile uint32_t DCH3CPTR;
volatile uint32_t RTCCON;
volatile uint32_t RTCTIME;
volatile uint32_t RTCDATE;
volatile uint32_t RTCALRM;
volatile uint32_t ETHCON1;
volatile uint32_t ETHCON2;
volatile uint32_t ETHIRQ;
volatile uint32_t ETHIEN;
volatile uint32_t ETHSTAT;
volatile uint32_t ETHTXST;
volatile uint32_t ETHRXST;
volatile uint32_t ETHRXWM;
volatile uint32_t ETHRXFC;
volatile uint32_t ETHHT0;
volatile uint32_t ETHHT1;
volatile uint32_t ETHPMM0;
volatile uint32_t ETHPMM1;
volatile uint32_t ETHPMCS;
volatile uint32_t EMAC1MCFG;
volatile uint32_t EMAC1MCMD;
volatile uint32_t EMAC1MADR;
volatile uint32_t EMAC1MWTD;
volatile uint32_t EMAC1MRDD;
volatile uint32_t EMAC1MIND;

void mock_sfr_reset(void)
{
    volatile uint32_t *all[] = {
        &U1MODE, &U1STA, &U1TXREG, &U1RXREG, &U1BRG, &U2MODE,
        &U2STA, &U2TXREG, &U2RXREG, &U2BRG, &U3MODE, &U3STA,
        &U3TXREG, &U3RXREG, &U3BRG, &U4MODE, &U4STA, &U4TXREG,
        &U4RXREG, &U4BRG, &U5MODE, &U5STA, &U5TXREG, &U5RXREG,
        &U5BRG, &U6MODE, &U6STA, &U6TXREG, &U6RXREG, &U6BRG,
        &SPI1CON, &SPI1STAT, &SPI1BUF, &SPI1BRG, &SPI2CON, &SPI2STAT,
        &SPI2BUF, &SPI2BRG, &SPI3CON, &SPI3STAT, &SPI3BUF, &SPI3BRG,
        &SPI4CON, &SPI4STAT, &SPI4BUF, &SPI4BRG, &I2C1CON, &I2C1STAT,
        &I2C1BRG, &I2C1TRN, &I2C1RCV, &I2C2CON, &I2C2STAT, &I2C2BRG,
        &I2C2TRN, &I2C2RCV, &I2C3CON, &I2C3STAT, &I2C3BRG, &I2C3TRN,
        &I2C3RCV, &I2C4CON, &I2C4STAT, &I2C4BRG, &I2C4TRN, &I2C4RCV,
        &I2C5CON, &I2C5STAT, &I2C5BRG, &I2C5TRN, &I2C5RCV, &T1CON,
        &TMR1, &PR1, &T2CON, &TMR2, &PR2, &T3CON,
        &TMR3, &PR3, &T4CON, &TMR4, &PR4, &T5CON,
        &TMR5, &PR5, &IC1CON, &IC1BUF, &IC2CON, &IC2BUF,
        &IC3CON, &IC3BUF, &IC4CON, &IC4BUF, &IC5CON, &IC5BUF,
        &OC1CON, &OC1R, &OC1RS, &OC2CON, &OC2R, &OC2RS,
        &OC3CON, &OC3R, &OC3RS, &OC4CON, &OC4R, &OC4RS,
        &OC5CON, &OC5R, &OC5RS, &AD1CON1, &AD1CON2, &AD1CON3,
        &AD1CHS, &AD1CSSL, &ADC1BUF0, &ADC1BUF1, &ADC1BUF2, &ADC1BUF3,
        &ADC1BUF4, &ADC1BUF5, &ADC1BUF6, &ADC1BUF7, &DMACON, &DCH0CON,
        &DCH0ECON, &DCH0SSA, &DCH0DSA, &DCH0SSIZ, &DCH0DSIZ, &DCH0CSIZ,
        &DCH0CPTR, &DCH1CON, &DCH1ECON, &DCH1SSA, &DCH1DSA, &DCH1SSIZ,
        &DCH1DSIZ, &DCH1CSIZ, &DCH1CPTR, &DCH2CON, &DCH2ECON, &DCH2SSA,
        &DCH2DSA, &DCH2SSIZ, &DCH2DSIZ, &DCH2CSIZ, &DCH2CPTR, &DCH3CON,
        &DCH3ECON, &DCH3SSA, &DCH3DSA, &DCH3SSIZ, &DCH3DSIZ, &DCH3CSIZ,
        &DCH3CPTR, &RTCCON, &RTCTIME, &RTCDATE, &RTCALRM, &ETHCON1,
        &ETHCON2, &ETHIRQ, &ETHIEN, &ETHSTAT, &ETHTXST, &ETHRXST,
        &ETHRXWM, &ETHRXFC, &ETHHT0, &ETHHT1, &ETHPMM0, &ETHPMM1,
        &ETHPMCS, &EMAC1MCFG, &EMAC1MCMD, &EMAC1MADR, &EMAC1MWTD, &EMAC1MRDD,
        &EMAC1MIND,
    };
    for (unsigned int i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        *all[i] = 0U;
    }
}
