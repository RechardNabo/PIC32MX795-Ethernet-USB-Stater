/* main.c — kit module #15 KY-040 Encoder — standalone firmware, PIC32MX795.
 * Super-loop over the device layer. Wiring/verification: README.md.
 * Build: XC32. Host-verified logic: drivers/tests/unit/ (154 tests). */
#include <stdint.h>
#include <stdbool.h>
#include "../../drivers/devices/kit/kit.h"
#include "../../drivers/devices/pal/devpal.h"

#define LOOP_PAUSE  200000UL

int main(void)
{
    quad_enc_t enc;
    quad_enc_config_t ecfg = { DEVPAL_PIN(MX_PORTB, 8), DEVPAL_PIN(MX_PORTB, 9), 1 };
    int32_t last = 0;
    quad_enc_init(&enc, &ecfg);
    for (;;) {
        quad_enc_sample(&enc);
        if (quad_enc_detents(&enc) != last) {
            last = quad_enc_detents(&enc);   /* report over UART console */
        }
    }
}
