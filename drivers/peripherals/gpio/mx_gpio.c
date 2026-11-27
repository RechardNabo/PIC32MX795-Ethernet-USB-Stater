/* mx_gpio.c — see mx_gpio.h. */
#include <xc.h>
#include "mx_gpio.h"
#include "../mx_sfr.h"

typedef struct {
    volatile uint32_t *tris;
    volatile uint32_t *port;
    volatile uint32_t *lat;
} mx_gpio_regs_t;

static const mx_gpio_regs_t regs_tbl[MX_PORT_COUNT] = {
    { &TRISA, &PORTA, &LATA },
    { &TRISB, &PORTB, &LATB },
    { &TRISC, &PORTC, &LATC },
    { &TRISD, &PORTD, &LATD },
    { &TRISE, &PORTE, &LATE },
    { &TRISF, &PORTF, &LATF },
    { &TRISG, &PORTG, &LATG },
};

static const mx_gpio_regs_t *regmap(mx_gpio_port_t port)
{
    return ((unsigned)port >= (unsigned)MX_PORT_COUNT) ? 0 : &regs_tbl[port];
}

mx_gpio_status_t mx_gpio_set_output(mx_gpio_port_t port, uint16_t mask)
{
    const mx_gpio_regs_t *regs = regmap(port);
    if (regs == 0) return MX_GPIO_STATUS_INVALID_PORT;
    mx_sfr_clr(regs->tris, mask);   /* TRIS bit 0 = output */
    return MX_GPIO_STATUS_OK;
}

mx_gpio_status_t mx_gpio_set_input(mx_gpio_port_t port, uint16_t mask)
{
    const mx_gpio_regs_t *regs = regmap(port);
    if (regs == 0) return MX_GPIO_STATUS_INVALID_PORT;
    mx_sfr_set(regs->tris, mask);
    return MX_GPIO_STATUS_OK;
}

mx_gpio_status_t mx_gpio_write(mx_gpio_port_t port, uint16_t mask, uint16_t value)
{
    const mx_gpio_regs_t *regs = regmap(port);
    if (regs == 0) return MX_GPIO_STATUS_INVALID_PORT;
    /* two atomic shadow writes — no RMW window at all */
    mx_sfr_clr(regs->lat, (uint32_t)mask & ~(uint32_t)value);
    mx_sfr_set(regs->lat, (uint32_t)mask & (uint32_t)value);
    return MX_GPIO_STATUS_OK;
}

mx_gpio_status_t mx_gpio_read(mx_gpio_port_t port, uint16_t *value_out)
{
    const mx_gpio_regs_t *regs = regmap(port);
    if (regs == 0 || value_out == 0) return MX_GPIO_STATUS_INVALID_PORT;
    *value_out = (uint16_t)(*regs->port & 0xFFFFU);
    return MX_GPIO_STATUS_OK;
}

mx_gpio_status_t mx_gpio_toggle(mx_gpio_port_t port, uint16_t mask)
{
    const mx_gpio_regs_t *regs = regmap(port);
    if (regs == 0) return MX_GPIO_STATUS_INVALID_PORT;
    mx_sfr_inv(regs->lat, mask);
    return MX_GPIO_STATUS_OK;
}
