/* main.c — kit module #20 Light-Break — standalone firmware, PIC32MX795.
 * Super-loop over the device layer. Wiring/verification: README.md.
 * Build: XC32. Host-verified logic: drivers/tests/unit/ (154 tests). */
#include <stdint.h>
#include <stdbool.h>
#include "../../drivers/devices/kit/kit.h"
#include "../../drivers/devices/pal/devpal.h"

#define LOOP_PAUSE  200000UL

int main(void)
{
    dig_in_t sensor;
    dig_in_config_t cfg = kit_dig_in_config(KIT_BROKEN_LIGHT, kit_default_pin(KIT_BROKEN_LIGHT));
    uint32_t events = 0U;
    bool was = false;
    dig_in_init(&sensor, &cfg);
    for (;;) {
        dig_in_sample(&sensor);
        if (dig_in_state(&sensor) && !was) events++;
        was = dig_in_state(&sensor);
    }
}
