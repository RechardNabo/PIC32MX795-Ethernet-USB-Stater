/* main.c — kit module #22 Dual LED — standalone firmware, PIC32MX795.
 * Super-loop over the device layer. Wiring/verification: README.md.
 * Build: XC32. Host-verified logic: drivers/tests/unit/ (154 tests). */
#include <stdint.h>
#include <stdbool.h>
#include "../../drivers/devices/kit/kit.h"
#include "../../drivers/devices/pal/devpal.h"

#define LOOP_PAUSE  200000UL

int main(void)
{
    dig_out_t red, green;
    dig_out_config_t rc = { DEVPAL_PIN(MX_PORTD, 7), DIG_OUT_ACTIVE_HIGH };
    dig_out_config_t gc = { DEVPAL_PIN(MX_PORTD, 8), DIG_OUT_ACTIVE_HIGH };
    bool phase = false;
    uint32_t n = 0U;
    dig_out_init(&red, &rc);
    dig_out_init(&green, &gc);
    for (;;) {
        phase = !phase;
        dig_out_set(&red, phase);
        dig_out_set(&green, !phase);
        for (n = 0U; n < LOOP_PAUSE; n++) { }
    }
}
