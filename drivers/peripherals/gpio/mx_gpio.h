/* mx_gpio.h — GPIO driver for PIC32MX795: ports A-G, 16-bit masks.
 * Write idiom: LATx is the output latch (never write PORTx — it is the
 * pin-input sampler on PIC32). Read idiom: PORTx. Direction: TRISx, 1=input.
 * All RMW goes through the atomic CLR/SET/INV shadow helpers — interrupt-
 * safe on target, plain RMW on the host mock. */
#ifndef MX_GPIO_H
#define MX_GPIO_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    MX_PORTA = 0, MX_PORTB, MX_PORTC, MX_PORTD,
    MX_PORTE, MX_PORTF, MX_PORTG, MX_PORT_COUNT
} mx_gpio_port_t;

typedef enum {
    MX_GPIO_STATUS_OK = 0,
    MX_GPIO_STATUS_INVALID_PORT
} mx_gpio_status_t;

mx_gpio_status_t mx_gpio_set_output(mx_gpio_port_t port, uint16_t mask);
mx_gpio_status_t mx_gpio_set_input(mx_gpio_port_t port, uint16_t mask);
mx_gpio_status_t mx_gpio_write(mx_gpio_port_t port, uint16_t mask, uint16_t value);
mx_gpio_status_t mx_gpio_read(mx_gpio_port_t port, uint16_t *value_out);
mx_gpio_status_t mx_gpio_toggle(mx_gpio_port_t port, uint16_t mask);

#endif /* MX_GPIO_H */
