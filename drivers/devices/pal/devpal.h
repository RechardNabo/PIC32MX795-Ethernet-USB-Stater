/* devpal.h — device-pin abstraction for PIC32MX795.
 * Pin IDs encode port+pin: (port << 4) | pin. Ports A-G = 0-6, pins 0-15. */
#ifndef DEVPAL_H
#define DEVPAL_H

#include <stdint.h>
#include <stdbool.h>
#include "../../peripherals/gpio/mx_gpio.h"

#define DEVPAL_PIN(port, pin)   ((uint8_t)(((uint8_t)(port) << 4) | ((pin) & 0x0FU)))
#define DEVPAL_PORT_OF(pinid)   ((mx_gpio_port_t)((pinid) >> 4))
#define DEVPAL_MASK_OF(pinid)   ((uint16_t)(1U << ((pinid) & 0x0FU)))

bool devpal_pin_input(uint8_t pinid);
bool devpal_pin_output(uint8_t pinid);
void devpal_pin_write(uint8_t pinid, bool high);
bool devpal_pin_read(uint8_t pinid);

#endif
